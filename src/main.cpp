#include <SFML/Graphics.hpp>
#include <SFML/Main.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <cmath>
#include <cstdlib>
#include <array>
#include <filesystem>
#include <initializer_list>
#include <random>

// --- platform detection -----------------------------------------------------
// These are the ONLY blocks in the file that care which OS we are on. Below
// them the code says FLAPPY_MOBILE and stops thinking about it. Compilers hand
// us __ANDROID__ for free; Apple needs TargetConditionals.h to tell a phone
// apart from a Mac, since both define __APPLE__.
#if defined(__ANDROID__)
    #include <SFML/System/NativeActivity.hpp>
    #include <android/native_activity.h>
    #include <android/window.h>          // AWINDOW_FLAG_KEEP_SCREEN_ON
#elif defined(__APPLE__)
    #include <TargetConditionals.h>
    #if TARGET_OS_IPHONE
        #define FLAPPY_IOS 1
    #endif
#endif

#if defined(__ANDROID__) || defined(FLAPPY_IOS)
    #define FLAPPY_MOBILE 1
#endif

#include "app/time_step.h"
#include "app/screen.h"
#include "app/sky.h"
#include "app/skin.h"
#include "app/run.h"

#include "gameplay/collision.h"
#include "gameplay/gate_field.h"
#include "gameplay/player.h"
#include "gameplay/tuning.h"
#include "gameplay/scoring.h"
#include "gameplay/difficulty.h"
#include "gameplay/medal.h"

#include "presentation/art.h"
#include "presentation/audio.h"

#include "profile/profile.h"

#include "ui/button.h"

namespace {

// The seed for one run's course.
//
// A run's gates come entirely from its seed, and that stays true: xorshift32 in
// gate_generator.cpp produces the same course from the same seed on every
// machine and every compiler, which is exactly what Milestone 5's daily runs
// and Milestone 6's server-side validation will need.
//
// So the seed is INPUT, not a constant. It used to be a hard-coded 20260808,
// which was right while tuning the feel — you cannot compare two runs on two
// different courses — but as a game it means the player memorises one layout
// instead of reacting. Random per run now; server-supplied later, with nothing
// downstream needing to change.
std::uint32_t next_seed() {
    // random_device only picks the seed. It never generates the course itself,
    // because it — and every std::uniform_*_distribution — is free to differ
    // between platforms and library versions. Determinism lives in xorshift32.
    //
    // A zero here is harmless: GateGenerator::reset already substitutes a
    // constant, because xorshift32 seeded with zero stays zero forever.
    static std::random_device device;
    return device();
}

#if !defined(FLAPPY_MOBILE)
// Desktop only. A phone gets the whole screen, so there is nothing to scale
// down — leaving this defined there would just be an unused-variable warning.
constexpr unsigned kWindowScale = 3;
#endif

// How long each bird animation frame is held, in milliseconds. 100 ms is a
// 10 fps flap, which reads well and is cheap.
//
// This is wall-clock time, not simulation steps, and that is deliberate. The
// flap is pure decoration — no gameplay reads it — so it should keep running on
// the menus, where nothing is simulating at all. Driving it from the step
// counter is what left the bird frozen mid-flap behind the title.
constexpr int kBirdFrameMs = 100;

// Where the saved profile lives.
//
// This has to be a function called from main(), not a global. On Android the
// answer comes from the NativeActivity, and that does not exist yet when
// globals are initialised — the shared library is loaded before Android creates
// the activity, so a global here would dereference a null pointer at startup.
//
// The desktop answer is a bare filename, which resolves against the working
// directory. Neither phone has a writable one:
//   * Android starts the process in "/", which is read-only.
//   * iOS is worse than useless — SFML chdir's into the app bundle, so a bare
//     name would try to write inside the signed, read-only bundle.
// Both platforms hand each app a private writable folder instead. That folder
// is what we want anyway: it survives updates, it is backed up with the device,
// and it disappears when the user uninstalls.
std::filesystem::path profile_path() {
#if defined(__ANDROID__)
    // e.g. /data/data/com.loovik.flappyanimals/files
    return std::filesystem::path(sf::getNativeActivity()->internalDataPath) / "profile.txt";
#elif defined(FLAPPY_IOS)
    // Inside the sandbox, HOME is the app's container, and Documents is the
    // one folder in it meant for user-visible data we create.
    const char* home = std::getenv("HOME");
    return std::filesystem::path(home ? home : ".") / "Documents" / "profile.txt";
#else
    return "profile.txt";
#endif
}

sf::View letterboxed(sf::View view, sf::Vector2u window_size) {
    const float window_ratio = static_cast<float>(window_size.x) / static_cast<float>(window_size.y);
    const float view_ratio = view.getSize().x / view.getSize().y;

    float width = 1.0f, height = 1.0f, left = 0.0f, top = 0.0f;

    if (window_ratio > view_ratio) {
        width = view_ratio / window_ratio;
        left  = (1.0f - width) / 2.0f;
    } else {
        height = window_ratio / view_ratio;
        top    = (1.0f - height) / 2.0f;
    }

    view.setViewport(sf::FloatRect({left, top}, {width, height}));
    return view;
}

// The gameplay camera. Fills the window completely: no bars, and the pipes run
// right out to the screen edges on any shape of display.
//
// HEIGHT is pinned to the design 1920 on every device. That is not a detail —
// the ceiling and the floor are collision boundaries, so they have to sit
// exactly on the screen edges. A bird dying against a line the player cannot
// see is the one unfair thing this must never do. Letting the height float
// would put dead space above the ceiling on a tall phone.
//
// WIDTH is whatever the window's aspect asks for, anchored so the bird stays at
// the same fraction across the visible area everywhere — player_anchor_x now
// means "this far across the SCREEN" rather than "this far across 1080".
//
// The cost, taken deliberately: a wider screen sees further ahead. Every device
// generates the identical course from a seed, but an iPad gets more warning
// than a folded phone. That is simply what filling the screen costs, and it is
// why Milestone 6 should record the aspect ratio a score was set at.
sf::View world_camera(const flappy::GameTuning& tuning, sf::Vector2u window_size) {
    const float ratio = static_cast<float>(window_size.x) / static_cast<float>(window_size.y);
    const float width = tuning.reference_height * ratio;

    const float bird_x = tuning.reference_width * tuning.player_anchor_x;
    const float left   = bird_x - tuning.player_anchor_x * width;

    sf::View view;
    view.setSize({width, tuning.reference_height});
    view.setCenter({left + width * 0.5f, tuning.reference_height * 0.5f});
    view.setViewport(sf::FloatRect({0.0f, 0.0f}, {1.0f, 1.0f}));
    return view;
}

// Blend two colours, for crossfading one sky's edge colour into the next.
sf::Color mixed(sf::Color a, sf::Color b, float t) {
    const auto lerp = [t](std::uint8_t from, std::uint8_t to) {
        return static_cast<std::uint8_t>(static_cast<float>(from) +
                                         (static_cast<float>(to) - static_cast<float>(from)) * t);
    };
    return sf::Color(lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b));
}

// A gate pillar: a seamless tiled shaft with one cap on the end facing the gap.
// cap_at_bottom is true for the pillar hanging from the ceiling.
void draw_pipe(sf::RenderTarget& target, const flappy::Art& art, const flappy::Rect& dest, bool cap_at_bottom) {
    if (dest.w <= 0.0f || dest.h <= 0.0f) return;

    // Derive the scale from the destination width rather than assuming it, so
    // changing gate_width can never desync the art from the collision box.
    const float scale   = dest.w / static_cast<float>(flappy::Art::kPipeTileW);
    const float cap_h   = flappy::Art::kPipeCapH * scale;
    const float shaft_h = std::max(0.0f, dest.h - cap_h);

    if (shaft_h > 0.0f) {
        sf::Sprite shaft(art.pipe_body);
        shaft.setTextureRect(sf::IntRect({0, 0}, {flappy::Art::kPipeTileW, static_cast<int>(std::ceil(shaft_h / scale))}));
        shaft.setScale({scale, scale});
        shaft.setPosition({dest.x, cap_at_bottom ? dest.y : dest.y + cap_h});
        target.draw(shaft);
    }

    // The source cell has a cap at BOTH ends, so a ceiling pillar just reads
    // the lower one. No mirroring, no negative scale.
    const int cap_src_y = cap_at_bottom ? flappy::Art::kPipeCapH + flappy::Art::kPipeBodyH : 0;

    sf::Sprite cap(art.pipe, sf::IntRect({0, cap_src_y}, {flappy::Art::kPipeTileW, flappy::Art::kPipeCapH}));
    cap.setScale({scale, scale});
    cap.setPosition({dest.x, cap_at_bottom ? dest.y + dest.h - cap_h : dest.y});
    target.draw(cap);
}

// One frame out of the bird atlas, tilted by how fast it is rising or falling.
void draw_bird(sf::RenderTarget& target, const sf::Texture& texture,
               const flappy::Rect& dest, int frame, float tilt_degrees) {
    constexpr int kSize = flappy::Art::kBirdFrame;

    sf::Sprite sprite(texture, sf::IntRect({frame * kSize, 0}, {kSize, kSize}));

    // Rotate about the middle of the frame, not the top-left corner, or the
    // bird swings around its own shoulder.
    sprite.setOrigin({kSize * 0.5f, kSize * 0.5f});
    sprite.setScale({dest.w / static_cast<float>(kSize), dest.h / static_cast<float>(kSize)});
    sprite.setPosition({dest.x + dest.w * 0.5f, dest.y + dest.h * 0.5f});
    sprite.setRotation(sf::degrees(tilt_degrees));
    target.draw(sprite);
}

// Buttons keep the artwork's 415x111 shape. Choosing a width and deriving the
// height from it means a button can never come out stretched, whatever size we
// pick — the aspect ratio is computed, not typed in and hoped for.
constexpr float button_height(float width) {
    return width * static_cast<float>(flappy::Art::kButtonH)
                 / static_cast<float>(flappy::Art::kButtonW);
}

// The first button in the list containing the point, or nullptr if none do.
// An initializer_list of pointers allocates nothing, and the order doubles as
// priority if two buttons ever overlap.
const flappy::Button* hit_test(std::initializer_list<const flappy::Button*> buttons, sf::Vector2f point) {
    for (const flappy::Button* button : buttons) {
        if (button->contains(point.x, point.y)) {
            return button;
        }
    }
    return nullptr;
}

// Shift a rect for render interpolation. The simulation only knows whole
// steps; alpha() says how far past the last one we are, so we draw ahead.
flappy::Rect nudged(flappy::Rect r, float dx, float dy) {
    r.x += dx;
    r.y += dy;
    return r;
}

void draw_text(sf::RenderTarget& target, const sf::Font& font, const std::string& value, unsigned size,
               float cx, float cy, sf::Color color = sf::Color::White, float scale = 1.0f)
{
    sf::Text text(font, value, size);
    text.setFillColor(color);
    text.setScale({scale, scale});
    text.setOutlineColor(sf::Color(20, 20, 20));
    text.setOutlineThickness(static_cast<float>(size) * 0.12f);

    const sf::FloatRect bounds = text.getLocalBounds();
    text.setOrigin({bounds.position.x + bounds.size.x * 0.5f, bounds.position.y + bounds.size.y * 0.5f});
    text.setPosition({cx, cy});
    target.draw(text);
}

// A button: its artwork, then its label on top.
//
// Button itself holds no texture, no colour and no font — it is pure geometry
// in flappy_core, which is why it unit tests with no window. Which skin a
// button wears is decided at the call site, so PLAY can be green and HOME red
// without Button knowing either of those words exist.
void draw_button(sf::RenderTarget& target, const sf::Font& font, const flappy::ButtonSkin& skin,
                 const flappy::Button& button, bool pressed, unsigned text_size)
{
    const sf::Texture& texture = pressed ? skin.pressed : skin.normal;

    sf::Sprite sprite(texture);
    sprite.setScale({button.bounds.w / static_cast<float>(flappy::Art::kButtonW),
                     button.bounds.h / static_cast<float>(flappy::Art::kButtonH)});
    sprite.setPosition({button.bounds.x, button.bounds.y});

    // A disabled button is drawn greyed and dimmed rather than swapped for a
    // fourth image — the pack has no disabled state, and washing the colour out
    // is the convention players already read as "not now".
    if (!button.enabled) {
        sprite.setColor(sf::Color(150, 150, 150, 190));
    }
    target.draw(sprite);

    // Follow the face down when the button is pushed. Centring on the whole
    // rectangle would leave the text sitting over the drop shadow.
    const float face = pressed ? flappy::Art::kButtonFacePressed : flappy::Art::kButtonFaceNormal;

    draw_text(target, font, button.label, text_size,
              button.bounds.x + button.bounds.w * 0.5f,
              button.bounds.y + button.bounds.h * face);
}

// The dark wash behind every panel. Two jobs: it makes the panel readable over
// whatever the game was drawing, and it says "the thing underneath is not
// accepting taps right now".
//
// It must be drawn through the BACKDROP view, not the play field. The play
// field's viewport clips everything to its own rectangle, so a dim drawn there
// stops at the strip edges and leaves the scenery beside it at full brightness
// — half the screen dimmed and half not.
void draw_dim(sf::RenderTarget& target, const sf::View& backdrop)
{
    const sf::Vector2f span   = backdrop.getSize();
    const sf::Vector2f centre = backdrop.getCenter();

    sf::RectangleShape dim(span);
    dim.setPosition({centre.x - span.x * 0.5f, centre.y - span.y * 0.5f});
    dim.setFillColor(sf::Color(10, 12, 20, 170));
    target.draw(dim);
}

void draw_panel(sf::RenderTarget& target, float cx, float mid_y, float w, float h)
{
    sf::RectangleShape panel({w, h});
    panel.setOrigin({w * 0.5f, h * 0.5f});
    panel.setPosition({cx, mid_y});
    panel.setFillColor(sf::Color(28, 34, 48, 235));
    panel.setOutlineColor(sf::Color(240, 200, 90));
    panel.setOutlineThickness(6.0f);
    target.draw(panel);
}

void draw_result(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
                 const flappy::Run& run, int best, const flappy::Button& retry, const flappy::Button& home,
                 const flappy::Button* held)
{
    const float cx = tuning.reference_width * 0.5f;
    const sf::Color ink(50, 39, 59);
    const sf::Color accent(172, 67, 17);
    const sf::Color muted(90, 73, 78);

    // Stepped corners and a shallow lower lip match the pixel sprites.
    const auto slab = [&](float width, float top, float height, float step, sf::Color color) {
        sf::RectangleShape band({width - 2 * step, height});
        band.setFillColor(color);
        band.setPosition({cx - width / 2 + step, top});
        target.draw(band);
        band.setSize({width, height - 2 * step});
        band.setPosition({cx - width / 2, top + step});
        target.draw(band);
    };
    slab(880, 500, 896, 22, ink);
    slab(856, 512, 872, 16, sf::Color(228, 173, 103));
    slab(856, 512, 852, 16, sf::Color(255, 246, 216));

    const auto label = [&](const std::string& value, unsigned size, float x, float y, sf::Color color) {
        sf::Text text(art.font, value, size);
        text.setFillColor(color);
        const auto bounds = text.getLocalBounds();
        text.setOrigin(bounds.position + bounds.size * 0.5f);
        text.setPosition({x, y});
        target.draw(text);
    };

    const bool record = run.score > run.previous_best;
    label(record ? "NEW BEST!" : "GAME OVER", 52, cx, 609, record ? accent : ink);
    const auto score = std::to_string(run.score);
    label(score, std::min(128u, 720u / static_cast<unsigned>(score.size())), cx, 773, ink);

    const auto medal = flappy::medal_for_score(run.score);
    std::string stats = "BEST " + std::to_string(best);
    if (medal != flappy::Medal::None) {
        stats += "  /  ";
        stats += flappy::medal_name(medal);
    }
    label(stats, std::min(32u, 730u / static_cast<unsigned>(stats.size())), cx, 915, muted);
    slab(716, 976, 6, 0, sf::Color(232, 205, 159));

    const int next = flappy::next_skin(best);
    const int earned = next - flappy::next_skin(run.previous_best);
    const bool complete = next == flappy::kSkinCount;
    const int preview = earned || complete ? next - 1 : next;
    draw_bird(target, art.birds[preview], {cx - 355, 1030, 108, 108}, 0, 0);
    std::string goal = "ALL SKINS UNLOCKED";
    if (!complete) {
        const auto& skin = flappy::skin_at(next);
        goal = std::string("NEXT ") + skin.name + " AT " + std::to_string(skin.unlock_at);
    }
    if (earned > 0) {
        const std::string reward = earned == 1
            ? std::string(flappy::skin_at(preview).name) + " UNLOCKED!"
            : std::to_string(earned) + " SKINS UNLOCKED!";
        label(reward, 29, cx + 60, 1052, accent);
    }
    label(goal, earned ? 24 : 29, cx + 60, earned ? 1116 : 1084, earned ? muted : ink);

    draw_button(target, art.font, art.button_green, retry, held == &retry, 32);
    draw_button(target, art.font, art.button_blue, home, held == &home, 32);
}

void draw_paused(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
                 int score, const flappy::Button& resume, const flappy::Button& home,
                 const flappy::Button* held)
{
    const float cx      = tuning.reference_width * 0.5f;
    const float panel_w = 800.0f;
    const float panel_h = 640.0f;
    const float mid_y   = tuning.reference_height * 0.45f;

    draw_panel(target, cx, mid_y, panel_w, panel_h);

    const float top = mid_y - panel_h * 0.5f;

    draw_text(target, art.font, "PAUSED", 56, cx, top + 90.0f);
    draw_text(target, art.font, "SCORE",  32, cx, top + 200.0f);
    draw_text(target, art.font, std::to_string(score), 72, cx, top + 275.0f);

    draw_button(target, art.font, art.button_green, resume, held == &resume, 32);
    draw_button(target, art.font, art.button_red,   home,   held == &home,   32);
}

// Local scores only. The online ranks this screen is really for arrive with
// the backend in Milestone 6 — the panel exists now so the navigation around
// it can be built and tested first.
void draw_leaderboard(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
                      int best, const flappy::Button& close, const flappy::Button* held)
{
    const float cx      = tuning.reference_width * 0.5f;
    const float panel_w = 860.0f;
    const float panel_h = 820.0f;
    const float mid_y   = tuning.reference_height * 0.45f;

    draw_panel(target, cx, mid_y, panel_w, panel_h);

    const float top = mid_y - panel_h * 0.5f;

    draw_text(target, art.font, "LEADERBOARD", 44, cx, top + 90.0f);
    draw_text(target, art.font, "YOUR BEST", 32, cx, top + 250.0f);
    draw_text(target, art.font, std::to_string(best), 96, cx, top + 350.0f);
    draw_text(target, art.font, "WORLD RANKS", 24, cx, top + 520.0f);
    draw_text(target, art.font, "COMING SOON", 24, cx, top + 570.0f);

    draw_button(target, art.font, art.button_red, close, held == &close, 32);
}

void draw_home(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
               int best, const flappy::Button& play, const flappy::Button& leaderboard,
               const flappy::Button& skins, const flappy::Button& settings,
               const flappy::Button* held)
{
    const float cx = tuning.reference_width * 0.5f;

    draw_text(target, art.font, "FLAPPY",  72, cx, 420.0f);
    draw_text(target, art.font, "ANIMALS", 72, cx, 530.0f);

    draw_text(target, art.font, "BEST " + std::to_string(best), 28, cx, 660.0f);

    draw_button(target, art.font, art.button_green,  play,        held == &play,        32);
    draw_button(target, art.font, art.button_blue,   leaderboard, held == &leaderboard, 26);
    draw_button(target, art.font, art.button_orange, skins,       held == &skins,       32);
    draw_button(target, art.font, art.button_blue,   settings,    held == &settings,    28);
}

void draw_settings(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
                   bool sound_on, const flappy::Button& sound, const flappy::Button& close,
                   const flappy::Button* held)
{
    const float cx      = tuning.reference_width * 0.5f;
    const float panel_w = 800.0f;
    const float panel_h = 560.0f;
    const float mid_y   = tuning.reference_height * 0.45f;

    draw_panel(target, cx, mid_y, panel_w, panel_h);

    const float top = mid_y - panel_h * 0.5f;
    draw_text(target, art.font, "SETTINGS", 48, cx, top + 80.0f);

    // Green when on, red when off. The label already says which, but colour is
    // read before text — the state should be obvious before you focus on it.
    draw_button(target, art.font, sound_on ? art.button_green : art.button_red,
                sound, held == &sound, 28);

    draw_button(target, art.font, art.button_red, close, held == &close, 32);
}

// The wardrobe: every skin as a cell, locked ones greyed with the score they
// need. The bird in each cell is drawn from the same atlas the game uses, so
// what you pick is exactly what you fly.
void draw_wardrobe(sf::RenderTarget& target, const flappy::Art& art, const flappy::GameTuning& tuning,
                   int best, int selected,
                   const std::array<flappy::Button, flappy::kSkinCount>& cells,
                   const flappy::Button& close, const flappy::Button* held)
{
    const float cx      = tuning.reference_width * 0.5f;
    const float panel_w = 1000.0f;
    const float panel_h = 1180.0f;
    const float mid_y   = 980.0f;

    draw_panel(target, cx, mid_y, panel_w, panel_h);

    const float top = mid_y - panel_h * 0.5f;
    draw_text(target, art.font, "SKINS", 48, cx, top + 70.0f);

    for (int i = 0; i < flappy::kSkinCount; ++i) {
        const flappy::Button& cell     = cells[static_cast<std::size_t>(i)];
        const bool            unlocked = flappy::skin_unlocked(i, best);
        const flappy::Rect&   r        = cell.bounds;

        // The selected cell gets a gold frame — the same gold as the panel
        // outline, so it reads as "this one" rather than as decoration.
        sf::RectangleShape slot({r.w, r.h});
        slot.setPosition({r.x, r.y});
        slot.setFillColor(unlocked ? sf::Color(40, 48, 66, 220) : sf::Color(24, 28, 38, 220));
        slot.setOutlineThickness(-4.0f);
        slot.setOutlineColor(i == selected ? sf::Color(240, 200, 90) : sf::Color(60, 70, 92));
        target.draw(slot);

        constexpr int kSize = flappy::Art::kBirdFrame;
        constexpr float kBirdDraw = 96.0f;

        sf::Sprite bird(art.birds[static_cast<std::size_t>(i)],
                        sf::IntRect({0, 0}, {kSize, kSize}));
        bird.setScale({kBirdDraw / kSize, kBirdDraw / kSize});
        bird.setPosition({r.x + (r.w - kBirdDraw) * 0.5f, r.y + 26.0f});
        if (!unlocked) {
            bird.setColor(sf::Color(90, 90, 100, 150));   // silhouetted, still recognisable
        }
        target.draw(bird);

        // A locked cell shows the price, not the name. The name is a reward.
        const std::string caption = unlocked
            ? std::string(flappy::skin_at(i).name)
            : std::to_string(flappy::skin_at(i).unlock_at);

        draw_text(target, art.font, caption, 16,
                  r.x + r.w * 0.5f, r.y + r.h - 30.0f);
    }

    draw_button(target, art.font, art.button_red, close, held == &close, 32);
}

// ===========================================================================
// DEVELOPMENT TOOLING — TEMPORARY
//
// The collision-box overlay, toggled with H. Before shipping, delete this
// block and its one call site in main().
// ===========================================================================

sf::RectangleShape outlined(const flappy::Rect& r, sf::Color color) {
    sf::RectangleShape shape({r.w, r.h});
    shape.setPosition({r.x, r.y});
    shape.setFillColor(sf::Color::Transparent);
    shape.setOutlineColor(color);
    shape.setOutlineThickness(-2.0f);   // negative draws inward
    return shape;
}

// The 80% collision bodies drawn over the art. Deliberately NOT interpolated:
// these show where the simulation actually thinks things are.
void draw_hitboxes(sf::RenderTarget& target, const flappy::GameTuning& tuning,
                   const flappy::Player& player, const flappy::GateField& field) {
    for (const flappy::Gate& gate : field.gates) {
        if (!gate.active) continue;
        target.draw(outlined(flappy::gate_top_body(tuning, gate),
                             sf::Color(80, 200, 255)));
        target.draw(outlined(flappy::gate_bottom_body(tuning, gate),
                             sf::Color(80, 200, 255)));
    }
    target.draw(outlined(flappy::player_body(tuning, player),
                         sf::Color(255, 80, 80)));
}

}  // namespace

int main() {
    // const again now that nothing mutates it. The compiler will refuse any
    // accidental write, which is exactly what you want from a config object.
    const flappy::GameTuning tuning;

    flappy::Art art;
    if (!art.load("assets")) {
        return 1;   // art.cpp already reported which file was missing
    }

    flappy::Audio audio;
    if(!audio.load("assets"))
    {
        return 1;
    }

#if defined(FLAPPY_MOBILE)
    // A phone has no window manager: the window IS the screen, and any size we
    // ask for is ignored. Saying so explicitly — desktop mode, fullscreen — is
    // clearer than passing a made-up size and hoping, and Fullscreen also hides
    // the status bar so the whole panel is play area.
    sf::RenderWindow window(sf::VideoMode::getDesktopMode(), "FlappyAnimals", sf::State::Fullscreen);

    // Phones ship 90 Hz and 120 Hz panels. Vsync would render every one of
    // those frames — double the GPU work, double the battery, double the heat —
    // for a simulation that only advances 60 times a second. Nothing on screen
    // would look better for it. Cap the frame rate instead.
    window.setFramerateLimit(60);
#else
    sf::RenderWindow window(
        sf::VideoMode({static_cast<unsigned>(tuning.reference_width)  / kWindowScale,
                       static_cast<unsigned>(tuning.reference_height) / kWindowScale}),
        "FlappyAnimals");
    window.setVerticalSyncEnabled(true);
#endif

#if defined(__ANDROID__)
    // Android dims and locks the screen on an inactivity timer, and only counts
    // touches as activity. This game can go a long time between taps, so
    // without this flag the screen dies mid-run.
    ANativeActivity_setWindowFlags(sf::getNativeActivity(), AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
#endif

    // Two views, with deliberately OPPOSITE strategies.
    //
    //   world_view  COVERS the window. Gameplay and scenery, edge to edge.
    //   ui_view     FITS inside it. Buttons, panels, score.
    //
    // The UI must fit rather than cover, because a covering UI view is narrower
    // than 1080 on a tall phone and would clip the wardrobe grid off both
    // sides. Fitting guarantees all 1080x1920 of UI is on screen. It costs
    // nothing visually: the UI has no background of its own, so the area
    // outside it is simply the game showing through, not a bar.
    const sf::View design(sf::FloatRect({0.0f, 0.0f}, {tuning.reference_width, tuning.reference_height}));

    sf::View world_view = world_camera(tuning, window.getSize());
    sf::View ui_view    = letterboxed(design, window.getSize());
    window.setView(ui_view);

    flappy::FixedTimestep timestep;
    sf::Clock frame_clock;

    // Never restarted. It only feeds the cosmetic flap cycle, so it can just
    // count upwards for the whole session.
    sf::Clock anim_clock;

    flappy::Run run;
    run.reset(tuning, next_seed());
    run.screen = flappy::Screen::Home;   // reset() lands in Ready; the app opens on Home

    // Spans runs, so it is not part of Run. load() returns false on a first
    // launch, which is not an error — there is simply nothing saved yet.
    //
    // Loaded BEFORE the UI is laid out, because the UI reads it: the sound
    // button's label has to start out saying what the saved setting actually
    // is, not "ON" until the player opens Settings and finds out otherwise.
    flappy::Profile profile;
    const std::filesystem::path profile_file = profile_path();
    profile.load(profile_file);

    // Apply the saved preference before the first frame. A profile from before
    // version 3 has no sound_on and defaults to true, so an upgrading player
    // hears exactly what they heard yesterday.
    audio.set_muted(!profile.sound_on);

    // --- UI layout ---------------------------------------------------------
    // Built once, in view coordinates (1080 x 1920), never per frame. These are
    // the equivalent of laying out a Canvas in the Unity editor — except the
    // numbers are here in the source instead of in a scene file, so a diff
    // actually shows when a button moves.
    const float ui_cx = tuning.reference_width * 0.5f;

    // Four buttons on Home now, so they shrink from 600 to 540. At 540 a menu
    // button is 144 tall; spaced 174 apart that leaves a 30px gap, which the
    // artwork's drop shadow needs. At 600 they would have overlapped.
    constexpr float kMenuW  = 540.0f;
    // Inside a panel, so narrower — and 440 rather than 480 because the button
    // artwork carries a drop shadow roughly a fifth of its height. Two buttons
    // whose boxes merely do not overlap still read as one squashed control once
    // the shadow of the upper one lands on the lower. Shorter buttons buy the
    // gap without moving anything else.
    constexpr float kPanelW = 440.0f;

    const flappy::Button home_play        = flappy::centered_button("PLAY",        ui_cx, 1100.0f, kMenuW, button_height(kMenuW));
    const flappy::Button home_leaderboard = flappy::centered_button("LEADERBOARD", ui_cx, 1274.0f, kMenuW, button_height(kMenuW));
    const flappy::Button home_skins       = flappy::centered_button("SKINS",       ui_cx, 1448.0f, kMenuW, button_height(kMenuW));
    const flappy::Button home_settings    = flappy::centered_button("SETTINGS",    ui_cx, 1622.0f, kMenuW, button_height(kMenuW));

    const flappy::Button results_retry = flappy::centered_button("RETRY", ui_cx - 190, 1250, 350, button_height(350));
    const flappy::Button results_home  = flappy::centered_button("HOME",  ui_cx + 190, 1250, 350, button_height(350));

    const flappy::Button leaderboard_close = flappy::centered_button("CLOSE", ui_cx, 1130.0f, kPanelW, button_height(kPanelW));

    // The pause panel is 640 tall centred at 45%, so it runs 544..1184. Same
    // 12px gap and a 30px bottom margin as the results panel.
    const flappy::Button paused_resume = flappy::centered_button("RESUME", ui_cx, 950.0f,  kPanelW, button_height(kPanelW));
    const flappy::Button paused_home   = flappy::centered_button("HOME",   ui_cx, 1090.0f, kPanelW, button_height(kPanelW));

    // The one button that shares the screen with gameplay. Small, tucked into
    // the top-right corner away from where a thumb naturally taps to flap.
    // Keep the control below the outer display camera without insetting the world.
#if defined(FLAPPY_IOS)
    constexpr float kPauseY = 245.0f;
#else
    constexpr float kPauseY = 110.0f;
#endif
    constexpr float kPauseW = 220.0f;
    const flappy::Button play_pause = flappy::centered_button(
        "PAUSE",
        tuning.reference_width - kPauseW * 0.5f - 40.0f,
        kPauseY,
        kPauseW, button_height(kPauseW));

    // Four columns, filled left to right in unlock order.
    std::array<flappy::Button, flappy::kSkinCount> skin_cells;
    {
        constexpr int   kCols    = 4;
        constexpr float kCellW   = 220.0f;
        constexpr float kCellH   = 200.0f;
        constexpr float kGapX    = 14.0f;
        constexpr float kGapY    = 12.0f;
        constexpr float kGridTop = 500.0f;

        const float row_w  = kCols * kCellW + (kCols - 1) * kGapX;
        const float left   = (tuning.reference_width - row_w) * 0.5f;

        for (int i = 0; i < flappy::kSkinCount; ++i) {
            const int col = i % kCols;
            const int row = i / kCols;

            flappy::Button cell;
            cell.bounds = flappy::Rect{
                left     + static_cast<float>(col) * (kCellW + kGapX),
                kGridTop + static_cast<float>(row) * (kCellH + kGapY),
                kCellW, kCellH};
            cell.label = flappy::skin_at(i).name;
            skin_cells[static_cast<std::size_t>(i)] = cell;
        }
    }

    const flappy::Button wardrobe_close = flappy::centered_button("CLOSE", ui_cx, 1470.0f, kPanelW, button_height(kPanelW));

    // The settings panel is 560 tall centred at 45%, so it runs 584..1144.
    // The sound button's LABEL changes with the setting, so unlike every other
    // button here it is not const.
    flappy::Button       settings_sound = flappy::centered_button(
        profile.sound_on ? "SOUND  ON" : "SOUND OFF", ui_cx, 850.0f, kPanelW, button_height(kPanelW));
    const flappy::Button settings_close = flappy::centered_button("CLOSE",     ui_cx, 1010.0f, kPanelW, button_height(kPanelW));

    // The button the finger or mouse is currently holding down, if any.
    // Compared by address, which is why the buttons above are stable locals.
    const flappy::Button* held = nullptr;

    bool show_hitboxes = false;  // debug

    // Whether the app is in the foreground. Only ever false on a phone, where
    // the user can switch away mid-run.
    bool has_focus = true;

    while (window.isOpen()) {
        // Three separate facts about this frame's input, because they answer
        // different questions:
        //   tapped         — did a press happen at all? Space counts, and it
        //                    has no position.
        //   press_point    — WHERE the press landed, in view coordinates.
        //   release_point  — where the finger or button came back up.
        //
        // Gameplay uses the press: a flap has to happen the instant you touch
        // the screen. UI uses the release, which is what every real button
        // does — press to arm it, release on it to fire, slide off to cancel.
        bool tapped = false;
        std::optional<sf::Vector2f> press_point;
        std::optional<sf::Vector2f> release_point;

        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                window.close();
            } else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
                world_view = world_camera(tuning, resized->size);
                ui_view    = letterboxed(design, resized->size);
                window.setView(ui_view);
            } else if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
                using K = sf::Keyboard::Key;
                switch (key->code) {
                    case K::Space:  tapped = true;  break;
                    case K::Escape: window.close(); break;
                    case K::H: show_hitboxes = !show_hitboxes; break;   // debug
                    default: break;
                }
            } else if (const auto* mouse = event->getIf<sf::Event::MouseButtonPressed>()) {
                tapped      = true;
                // Pixels are NOT view coordinates. The letterbox puts black
                // bars around the game, so pixel (0,0) is a corner of the
                // window, not of the play area — and on a phone the whole
                // 1080x1920 design is squeezed onto a real panel of some other
                // size. mapPixelToCoords undoes both, using the view currently
                // on the window. Without it every button would be hit in the
                // wrong place, and differently wrong on each screen size.
                press_point = window.mapPixelToCoords(mouse->position);
            } else if (const auto* released = event->getIf<sf::Event::MouseButtonReleased>()) {
                release_point = window.mapPixelToCoords(released->position);
            } else if (const auto* touch = event->getIf<sf::Event::TouchBegan>()) {
                // A phone never sends MouseButtonPressed for a finger — SFML
                // treats touch and mouse as different devices and picks one.
                // Both branches stay: desktop keeps the mouse, phone gets this.
                tapped      = true;
                press_point = window.mapPixelToCoords(touch->position);
            } else if (const auto* lifted = event->getIf<sf::Event::TouchEnded>()) {
                release_point = window.mapPixelToCoords(lifted->position);
            } else if (event->is<sf::Event::FocusLost>()) {
                has_focus = false;

                // The app is going away mid-run. Freezing alone is not enough:
                // the player comes back to a bird already falling and dies to
                // an interruption they did not cause. Put the pause panel up so
                // the run only continues when they say so.
                if (flappy::pauses_on_focus_loss(run.screen)) {
                    run.screen = flappy::Screen::Paused;
                }

                // Whatever was being held is not being held any more — the
                // release will land in another app. Without this the button
                // would still be drawn pushed in when the player comes back.
                held = nullptr;
            } else if (event->is<sf::Event::FocusGained>()) {
                has_focus = true;

                // Android rebuilds its drawing surface here and updates the
                // window size WITHOUT going through Resized, so re-apply the
                // views by hand. Otherwise they keep the pre-suspend size,
                // which is wrong the moment the user rotated, unfolded the
                // device, or opened a split-screen app while away.
                //
                // (Android DOES deliver Resized for a fold or rotation while
                // running — it comes from onContentRectChanged in SFML's
                // MainAndroid.cpp, not from the window backend. This branch is
                // for the resume path specifically.)
                world_view = world_camera(tuning, window.getSize());
                ui_view    = letterboxed(design, window.getSize());
                window.setView(ui_view);

                // Throw away however long the app sat in the background.
                // Without this the next frame reports minutes of elapsed time
                // and the game fast-forwards through the run.
                frame_clock.restart();
            }
        }

        // Backgrounded: the user has moved on. On Android the drawing surface
        // is already destroyed by this point, so there is genuinely nothing to
        // draw to — and spinning the loop at 60 Hz would keep the CPU and GPU
        // hot in someone's pocket. Idle until they come back.
        if (!has_focus) {
            sf::sleep(sf::milliseconds(100));
            continue;
        }

        // --- press: arm whichever button is under the finger ------------------
        // Only the current screen's buttons are live. A press anywhere else
        // arms nothing, which is how a press on the panel background or the
        // letterbox bars quietly does nothing at all.
        if (press_point) {
            switch (run.screen) {
                case flappy::Screen::Home:
                    held = hit_test({&home_play, &home_leaderboard, &home_skins, &home_settings}, *press_point);
                    break;
                case flappy::Screen::Settings:
                    held = hit_test({&settings_sound, &settings_close}, *press_point);
                    break;
                case flappy::Screen::Wardrobe:
                    // Too many cells for an initializer_list, and the grid may
                    // grow. CLOSE is tested first: it sits outside the grid, so
                    // the order only matters if a future layout overlaps them.
                    held = hit_test({&wardrobe_close}, *press_point);
                    for (const flappy::Button& cell : skin_cells) {
                        if (held) break;
                        if (cell.contains(press_point->x, press_point->y)) {
                            held = &cell;
                        }
                    }
                    break;
                case flappy::Screen::Playing:
                    // The only screen where a button and the gameplay share the
                    // surface. Everywhere else it is one or the other.
                    held = hit_test({&play_pause}, *press_point);
                    break;
                case flappy::Screen::Paused:
                    held = hit_test({&paused_resume, &paused_home}, *press_point);
                    break;
                case flappy::Screen::Results:
                    held = hit_test({&results_retry, &results_home}, *press_point);
                    break;
                case flappy::Screen::Leaderboard:
                    held = hit_test({&leaderboard_close}, *press_point);
                    break;
                default:
                    held = nullptr;
                    break;
            }
        }

        // --- flap: gameplay reacts to the PRESS, not the release --------------
        // Waiting for the release would add the length of your own tap to the
        // input latency, and a flap has to feel instant.
        //
        // `!held` is what keeps the pause button from also flapping: if the
        // press landed on it, the press is spoken for. Every other screen has
        // no live buttons during play, so this costs nothing there.
        if (tapped && !held && flappy::accepts_flap(run.screen)) {
            if (run.screen == flappy::Screen::Ready) {
                run.start(tuning);
            }
            run.player.flap(tuning);
            audio.flap->play();
        }

        // --- release: fire the armed button, if the finger is still on it -----
        if (release_point) {
            if (held && held->contains(release_point->x, release_point->y)) {
                if (held == &home_play || held == &results_retry) {
                    run.reset(tuning, next_seed());           // lands in Ready
                } else if (held == &home_leaderboard) {
                    run.screen = flappy::Screen::Leaderboard;
                } else if (held == &home_skins) {
                    run.screen = flappy::Screen::Wardrobe;
                } else if (held == &home_settings) {
                    run.screen = flappy::Screen::Settings;
                } else if (held == &wardrobe_close || held == &settings_close) {
                    run.screen = flappy::Screen::Home;
                } else if (held == &settings_sound) {
                    profile.sound_on = !profile.sound_on;
                    audio.set_muted(!profile.sound_on);
                    settings_sound.label = profile.sound_on ? "SOUND  ON" : "SOUND OFF";
                    profile.save(profile_file);
                } else if (held == &play_pause) {
                    run.screen = flappy::Screen::Paused;
                } else if (held == &paused_resume) {
                    run.screen = flappy::Screen::Playing;
                    // Drop the time spent paused. Without this the first frame
                    // back reports however long the panel was up and the
                    // accumulator runs a burst of catch-up steps — the bird
                    // teleports into whatever is ahead of it.
                    frame_clock.restart();
                } else if (held == &results_home || held == &leaderboard_close ||
                           held == &paused_home) {
                    run.reset(tuning, next_seed());
                    run.screen = flappy::Screen::Home;
                } else if (run.screen == flappy::Screen::Wardrobe) {
                    // A grid cell. Which one is its position in the array —
                    // pointer arithmetic into skin_cells, which is exactly the
                    // skin index because the two are built in lockstep.
                    const int index = static_cast<int>(held - skin_cells.data());

                    if (flappy::skin_unlocked(index, profile.best_standard)) {
                        profile.selected_skin = index;
                        // Saved immediately. The alternative is saving on exit,
                        // and a phone can kill this process without warning —
                        // the player would come back to the old bird and
                        // reasonably conclude the wardrobe is broken.
                        profile.save(profile_file);
                    }
                }
                audio.flap->play();
            }
            held = nullptr;   // released is released, on the button or not
        }

        const double elapsed_seconds = static_cast<double>(frame_clock.restart().asMicroseconds()) / 1'000'000.0;
        const float dt = static_cast<float>(timestep.step_seconds);

        for (int i = 0, steps = timestep.accumulate(elapsed_seconds); i < steps; ++i) {

            if(run.screen == flappy::Screen::Dying)
            {
                run.dead_timer -= dt;
                if(run.dead_timer <= 0.0f)
                {
                    run.previous_best = profile.best_standard;
                    if (run.score > profile.best_standard)
                    {
                        profile.best_standard = run.score;
                        profile.save(profile_file);   // only on a NEW best
                    }
                    run.screen = flappy::Screen::Results;
                }
                continue;
            }

            if(run.screen != flappy::Screen::Playing)
            {
                break;
            }

            run.player.step(tuning, dt);
            run.field.step(tuning, dt, run.score);
            // How many fixed steps this run has lasted. Not the animation any
            // more — this is deterministic run state, and it is what a server
            // would check a submitted score against in Milestone 6: a score of
            // 40 from a run that only lasted 30 steps did not happen.
            ++run.step_count;

            const int gained = flappy::score_passed_gates(tuning, run.field);
            if(gained > 0 )
            {
                run.last_score_step = run.step_count;
                audio.score->play();
            }
            run.score += gained;
            
            //collison between birds and pipe.
            if (flappy::hits_boundary(tuning, run.player) ||
                flappy::hits_any_gate(tuning, run.player, run.field)) {
                run.screen = flappy::Screen::Dying;
                run.dead_timer = 0.2f;
                audio.hit->play();
                break;
            }
        }

        // ---- draw ----------------------------------------------------------
        const flappy::SkyBlend blend = flappy::sky_at(anim_clock.getElapsedTime().asSeconds());

        const std::size_t sky_from = static_cast<std::size_t>(blend.from);
        const std::size_t sky_to   = static_cast<std::size_t>(blend.to);

        // The clear colour is the sky's own top pixel, not a fixed navy, so the
        // area above the artwork on a tall screen reads as more sky rather than
        // as a black bar.
        window.clear(mixed(art.sky_high[sky_from], art.sky_high[sky_to], blend.t));

        // The sky. One copy, scaled to cover, anchored to the bottom so the
        // ground strip sits on the floor. Tiling this vertically is what put
        // orange bands across the sky: the image is a whole scene, not a
        // repeating pattern.
        //
        // The outgoing time of day is drawn solid and the incoming one faded
        // over it, so the change reads as the light shifting rather than as the
        // scene being swapped. Driven by the same wall clock as the bird's
        // flap, which is why the cycle keeps running on the menus and cannot
        // reach anything the gameplay owns.
        {
            // Scenery and gameplay share one camera now, so the city sits in the
            // same world the pipes do and reaches every edge of the screen.
            window.setView(world_view);

            const sf::Vector2f span   = world_view.getSize();
            const sf::Vector2f centre = world_view.getCenter();
            const float visible_left   = centre.x - span.x * 0.5f;
            const float visible_top    = centre.y - span.y * 0.5f;
            const float visible_bottom = centre.y + span.y * 0.5f;

            // Scale the scenery to COVER whatever is visible, the way a CSS
            // background-cover works: pick whichever of width or height needs
            // more, so neither can come up short.
            //
            // The earlier version pinned the image at x=0 and scaled it by a
            // fixed 8. That is fine at 9:16 and wrong everywhere else — an
            // unfolded Fold is WIDER than tall, the view then reaches far to
            // the left of x=0, and the artwork simply is not there. Flat colour
            // on one side, city on the other.
            constexpr float kSrc = static_cast<float>(flappy::Art::kBackground);   // 256

            // Height needed to reach from the top of the view down to the floor
            // line. The image's bottom row IS the ground, so it is anchored to
            // the floor and grown upwards, never centred vertically.
            const float needed_h = tuning.reference_height - visible_top;
            const float bg_scale = std::max(span.x / kSrc, needed_h / kSrc);
            const float bg_size  = kSrc * bg_scale;

            // Centred horizontally on what is visible, so a wide screen gets
            // the same amount of city on both sides.
            const float bg_x = centre.x - bg_size * 0.5f;
            const float bg_y = tuning.reference_height - bg_size;

            // Below the floor line the artwork has run out, so extend its own
            // bottom row downwards. On a 9:16 window this has zero height.
            if (visible_bottom > tuning.reference_height) {
                sf::RectangleShape ground({span.x, visible_bottom - tuning.reference_height});
                ground.setPosition({visible_left, tuning.reference_height});
                ground.setFillColor(mixed(art.sky_low[sky_from], art.sky_low[sky_to], blend.t));
                window.draw(ground);
            }

            const auto draw_sky = [&](flappy::SkyPhase phase, std::uint8_t alpha) {
                if (alpha == 0) return;
                sf::Sprite bg(art.sky[static_cast<std::size_t>(phase)]);
                bg.setScale({bg_scale, bg_scale});
                bg.setPosition({bg_x, bg_y});
                bg.setColor(sf::Color(255, 255, 255, alpha));
                window.draw(bg);
            };

            draw_sky(blend.from, 255);
            draw_sky(blend.to, static_cast<std::uint8_t>(blend.t * 255.0f));
        }

        // The simulation only advances in whole 1/60 s steps, but the display
        // does not land on them — some frames get 0 steps, some get 2, and that
        // is the stutter. alpha() is how far past the last step we are, so we
        // draw everything that fraction ahead.
        //
        // Gates move at a constant speed, so their offset is exact arithmetic.
        // The bird is accelerating, so its offset is a first-order estimate
        // from current velocity — which is what every engine does here.
        const float alpha   = flappy::is_simulating(run.screen) ? static_cast<float>(timestep.alpha()) : 0.0f;
        const float gate_dx = -flappy::current_scroll_speed(tuning, run.score) * alpha * dt;
        const float bird_dy = run.player.velocity_y * alpha * dt;

        for (const flappy::Gate& gate : run.field.gates) {
            if (!gate.active) continue;
            draw_pipe(window, art, nudged(flappy::gate_top_body(tuning, gate), gate_dx, 0.0f), true);
            draw_pipe(window, art, nudged(flappy::gate_bottom_body(tuning, gate), gate_dx, 0.0f), false);
        }

        // Nose up when rising, dive when falling — the whole tilt comes from
        // one number the physics already tracks.
        const float tilt = std::clamp(run.player.velocity_y / tuning.max_fall_speed, -1.0f, 1.0f) * 55.0f;
        const int frame = static_cast<int>(
            (anim_clock.getElapsedTime().asMilliseconds() / kBirdFrameMs) % flappy::Art::kFrameCount);

        // The bird keeps flapping on Home and Leaderboard too — a frozen bird
        // behind the title reads as a crash. It only goes still when it is
        // actually dead.
        const bool alive = (run.screen != flappy::Screen::Dying && run.screen != flappy::Screen::Results);

        // Resolved every frame rather than cached, because best_standard can
        // rise mid-session and a skin the player just earned should be usable
        // without a restart. usable_skin also absorbs a profile.txt that names
        // a skin this build does not have.
        const int active_skin = flappy::usable_skin(profile.selected_skin, profile.best_standard);

        draw_bird(window, art.birds[static_cast<std::size_t>(active_skin)],
                  nudged(flappy::player_sprite(tuning, run.player), 0.0f, bird_dy), alive ? frame : 0, tilt);

        if (show_hitboxes) {   // debug: press H — world rects, so world camera
            draw_hitboxes(window, tuning, run.player, run.field);
        }

        // Everything below is UI, and UI lives in its own view.
        //
        // It is the LAST view set each frame on purpose: mapPixelToCoords in the
        // event loop reads whichever view is current, and every hit-testable
        // button is laid out in these coordinates.
        window.setView(ui_view);

        // The live score belongs to a run in progress. Home and Leaderboard
        // have no run, so a "0" floating there would just be noise.
        if (flappy::is_in_run(run.screen) && run.screen != flappy::Screen::Results)
        {
            const auto age = run.step_count - run.last_score_step;
            const float pulse = run.score > 0 && age < 12 ? 1.0f - age / 12.0f : 0.0f;
            draw_text(window, art.font, std::to_string(run.score), 96, ui_cx, 220.0f,
                      sf::Color::White, 1.0f + 0.22f * pulse);
        }

        if(run.screen == flappy::Screen::Ready)
        {
            draw_text(window, art.font, " TAP TO START", 48, tuning.reference_width * 0.5f, tuning.reference_height * 0.62f);
        }

        // Drawn only while playing. On Ready there is nothing to pause yet, and
        // leaving it up would be a live button sitting under the first tap.
        if(run.screen == flappy::Screen::Playing)
        {
            draw_button(window, art.font, art.button_blue, play_pause, held == &play_pause, 16);
        }

        // Panels last, so they sit over everything the run drew.
        //
        // The wash behind them goes through the world camera, which is the one
        // that fills the window — drawn in the UI view it would stop at the UI's
        // letterbox and leave the edges of a wide screen undimmed.
        const bool panel_open = (run.screen == flappy::Screen::Paused ||
                                 run.screen == flappy::Screen::Results ||
                                 run.screen == flappy::Screen::Leaderboard ||
                                 run.screen == flappy::Screen::Wardrobe ||
                                 run.screen == flappy::Screen::Settings);
        if (panel_open)
        {
            window.setView(world_view);
            draw_dim(window, world_view);
            window.setView(ui_view);
        }

        if(run.screen == flappy::Screen::Home)
        {
            draw_home(window, art, tuning, profile.best_standard,
                      home_play, home_leaderboard, home_skins, home_settings, held);
        }

        if(run.screen == flappy::Screen::Settings)
        {
            draw_settings(window, art, tuning, profile.sound_on, settings_sound, settings_close, held);
        }

        if(run.screen == flappy::Screen::Wardrobe)
        {
            draw_wardrobe(window, art, tuning, profile.best_standard, active_skin,
                          skin_cells, wardrobe_close, held);
        }

        if(run.screen == flappy::Screen::Paused)
        {
            draw_paused(window, art, tuning, run.score, paused_resume, paused_home, held);
        }

        if(run.screen == flappy::Screen::Results)
        {
            draw_result(window, art, tuning, run, profile.best_standard, results_retry, results_home, held);
        }

        if(run.screen == flappy::Screen::Leaderboard)
        {
            draw_leaderboard(window, art, tuning, profile.best_standard, leaderboard_close, held);
        }

        window.display();
    }

    return 0;
}

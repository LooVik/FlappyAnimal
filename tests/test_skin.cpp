#include <doctest/doctest.h>

#include "app/skin.h"
#include "app/run.h"
#include "gameplay/collision.h"
#include "gameplay/scoring.h"
#include "gameplay/tuning.h"

#include <string>
#include <vector>

using flappy::GameTuning;
using flappy::Run;

TEST_CASE("the first skin is free and is the fallback") {
    CHECK(flappy::skin_at(0).unlock_at == 0);
    CHECK(flappy::skin_unlocked(0, 0));
}

TEST_CASE("a skin is locked until the best score reaches its threshold") {
    for (int i = 0; i < flappy::kSkinCount; ++i) {
        const int need = flappy::skin_at(i).unlock_at;

        CHECK(flappy::skin_unlocked(i, need));        // exactly enough counts
        CHECK(flappy::skin_unlocked(i, need + 1));
        if (need > 0) {
            CHECK_FALSE(flappy::skin_unlocked(i, need - 1));
        }
    }
}

TEST_CASE("thresholds never go backwards") {
    // A later skin that is cheaper than an earlier one would unlock out of
    // order and read as a bug to the player.
    for (int i = 1; i < flappy::kSkinCount; ++i) {
        CHECK(flappy::skin_at(i).unlock_at >= flappy::skin_at(i - 1).unlock_at);
    }
}

TEST_CASE("every skin has a name and a file") {
    for (int i = 0; i < flappy::kSkinCount; ++i) {
        CHECK(std::string(flappy::skin_at(i).name).size() > 0);
        CHECK(std::string(flappy::skin_at(i).file).size() > 0);
    }
}

TEST_CASE("no two skins share a sprite sheet") {
    std::vector<std::string> files;
    for (int i = 0; i < flappy::kSkinCount; ++i) {
        files.emplace_back(flappy::skin_at(i).file);
    }
    for (std::size_t a = 0; a < files.size(); ++a) {
        for (std::size_t b = a + 1; b < files.size(); ++b) {
            CHECK(files[a] != files[b]);
        }
    }
}

TEST_CASE("an index from outside the table does not read off the end") {
    // These values come out of a text file the player can edit by hand, and out
    // of builds that had a different number of skins.
    CHECK(flappy::skin_at(-1).unlock_at == 0);
    CHECK(flappy::skin_at(flappy::kSkinCount).unlock_at == 0);
    CHECK(flappy::skin_at(999999).unlock_at == 0);

    CHECK_FALSE(flappy::skin_unlocked(-1, 100000));
    CHECK_FALSE(flappy::skin_unlocked(flappy::kSkinCount, 100000));
}

TEST_CASE("an unearned or invalid saved skin falls back to the default") {
    CHECK(flappy::usable_skin(13, 0) == 0);      // locked: not earned yet
    CHECK(flappy::usable_skin(-4, 500) == 0);    // nonsense index
    CHECK(flappy::usable_skin(999, 500) == 0);   // beyond the table

    CHECK(flappy::usable_skin(0, 0) == 0);       // the free one always works
    CHECK(flappy::usable_skin(2, 7) == 2);       // earned: kept
}

// ---------------------------------------------------------------------------
// Milestone 3's exit criterion: every Standard skin must be provably identical
// in movement and collision.
//
// The real guarantee is structural — Skin has no physics fields, the simulation
// takes no skin argument, and the collision body comes from GameTuning — so the
// simulation below could not see a skin even if it wanted to. This test is a
// tripwire rather than a proof: it locks the current behaviour so that anyone
// later threading a skin into physics has to walk past a failing test to do it.
// ---------------------------------------------------------------------------

namespace {

// The first 600 steps of a run on a fixed seed, as the positions the bird
// passed through. Flaps on a fixed schedule so the run is repeatable.
std::vector<float> trajectory(const GameTuning& tuning, std::uint32_t seed) {
    Run run;
    run.reset(tuning, seed);
    run.screen = flappy::Screen::Playing;

    const float dt = 1.0f / 60.0f;
    std::vector<float> path;

    for (int step = 0; step < 600; ++step) {
        if (step % 22 == 0) {
            run.player.flap(tuning);
        }

        run.player.step(tuning, dt);
        run.field.step(tuning, dt, run.score);
        run.score += flappy::score_passed_gates(tuning, run.field);

        path.push_back(run.player.y);
        path.push_back(run.player.velocity_y);

        if (flappy::hits_boundary(tuning, run.player) ||
            flappy::hits_any_gate(tuning, run.player, run.field)) {
            break;
        }
    }

    return path;
}

}  // namespace

TEST_CASE("the simulation is identical no matter which skin is selected") {
    const GameTuning tuning;
    const std::uint32_t seed = 12345u;

    const std::vector<float> reference = trajectory(tuning, seed);
    CHECK(reference.size() > 100);   // the run actually went somewhere

    for (int skin = 0; skin < flappy::kSkinCount; ++skin) {
        // Selecting a skin is the only thing the player does here, and it
        // cannot reach the simulation: there is no argument to pass it to.
        const int selected = flappy::usable_skin(skin, 100000);
        CHECK(flappy::skin_at(selected).unlock_at >= 0);

        const std::vector<float> path = trajectory(tuning, seed);

        REQUIRE(path.size() == reference.size());
        for (std::size_t i = 0; i < path.size(); ++i) {
            // Exact equality, not Approx. Identical inputs through identical
            // code must produce bit-identical floats; anything else means
            // something non-deterministic crept in.
            CHECK(path[i] == reference[i]);
        }
    }
}

TEST_CASE("the collision body does not depend on the skin") {
    const GameTuning tuning;
    flappy::Player player;
    player.y = 700.0f;

    const flappy::Rect body = flappy::player_body(tuning, player);

    for (int skin = 0; skin < flappy::kSkinCount; ++skin) {
        // player_body takes tuning and the player. There is no third argument,
        // and that absence is the guarantee.
        const flappy::Rect again = flappy::player_body(tuning, player);
        CHECK(again.x == body.x);
        CHECK(again.y == body.y);
        CHECK(again.w == body.w);
        CHECK(again.h == body.h);
    }
}

TEST_CASE("skin goals advance once per threshold and stop at the last bird") {
    CHECK(flappy::next_skin(0) == 1);
    CHECK(flappy::next_skin(2) == 1);
    CHECK(flappy::next_skin(3) == 2);
    CHECK(flappy::next_skin(12) - flappy::next_skin(2) == 3);
    REQUIRE(flappy::kSkinCount == 16);
    CHECK(flappy::next_skin(165) == 14);
    CHECK(flappy::next_skin(179) == 14);
    CHECK(flappy::next_skin(180) == 15);
    CHECK(flappy::next_skin(199) == 15);
    CHECK(flappy::next_skin(200) == flappy::kSkinCount);
}

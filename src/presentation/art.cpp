#include "presentation/art.h"

#include <iostream>

namespace flappy {
namespace {

// Pixel art must never be smoothed. SFML interpolates textures by default,
// which turns a crisp 16x16 sprite into blurred mush the moment it is scaled.
bool load_pixel(sf::Texture& texture, const std::string& path, bool repeating, const sf::IntRect& area = {}) {
    if (!texture.loadFromFile(path, false, area)) {
        std::cerr << "art: failed to load " << path << '\n';
        return false;
    }
    texture.setSmooth(false);
    texture.setRepeated(repeating);
    return true;
}

// The opposite rule to load_pixel, and worth understanding rather than copying.
//
// The bird and pipes are pixel art: a 16x16 image blown up 6x, where every
// source pixel must stay a hard square. Smoothing there is blur.
//
// These buttons are not pixel art. They are smooth gradients and rounded
// corners drawn at 415x111, and we display them at roughly 1.5x. Turning
// smoothing OFF would make those curves stair-step. Same engine, same call,
// opposite correct answer — it depends on what the artwork IS.
bool load_smooth(sf::Texture& texture, const std::string& path) {
    if (!texture.loadFromFile(path)) {
        std::cerr << "art: failed to load " << path << '\n';
        return false;
    }
    texture.setSmooth(true);
    return true;
}

bool load_button(ButtonSkin& skin, const std::string& asset_dir, const std::string& name) {
    return load_smooth(skin.normal,  asset_dir + "/ui/button_" + name + ".png")
        && load_smooth(skin.pressed, asset_dir + "/ui/button_" + name + "_pressed.png");
}

}  // namespace

bool Art::load(const std::string& asset_dir) {
    // Each bird atlas holds four frames side by side; we keep the whole strip
    // and pick a frame with setTextureRect at draw time. All fourteen load at
    // startup — they are 64x16 each, so the whole set is smaller than one of
    // the backgrounds, and loading on demand would stutter the wardrobe.
    for (int i = 0; i < kSkinCount; ++i) {
        if (!load_pixel(birds[static_cast<std::size_t>(i)], asset_dir + skin_at(i).file, false)) {
            return false;
        }
    }

    // The pipe file is an 8-cell atlas of colour variants. We load ONE cell as
    // its own texture, because setRepeated() tiles a whole texture and would
    // otherwise repeat all eight colours. Change the cell offset below to pick
    // a different colour; change the filename to pick a different style.
    const std::string pipe_path = asset_dir + "/Tiles/Style 1/PipeStyle1.png";

    if(!load_pixel(pipe, pipe_path, false, sf::IntRect({0,0}, {kPipeTileW, kPipeBodyH + kPipeCapH + kPipeCapH})))
    {
        return false;
    }
    if(!load_pixel(pipe_body, pipe_path, true, sf::IntRect({0, kPipeCapH + 16}, {kPipeTileW, kPipeShaftSlice})))
    {
        return false;
    }

    // Backgrounds 1-6 are one city skyline in six palettes; 7-9 are a different
    // scene entirely (green hills) and are not part of the cycle. These four
    // read most clearly as day, sunset, night and the blue hour before dawn.
    const std::string sky_files[kSkyPhaseCount] = {
        "/Background/Background2.png",   // Day    — bright cyan, white clouds
        "/Background/Background1.png",   // Sunset — orange
        "/Background/Background6.png",   // Night  — near black, lit windows
        "/Background/Background3.png",   // Dawn   — deep blue, pale clouds
    };

    for (int i = 0; i < kSkyPhaseCount; ++i) {
        const std::size_t s = static_cast<std::size_t>(i);

        if (!load_pixel(sky[s], asset_dir + sky_files[i], false)) {
            return false;
        }

        // Read back the edge colours so the off-screen fill matches whatever
        // art is in the file. Done once at startup; copyToImage is a GPU
        // readback and has no business in a frame.
        const sf::Image image = sky[s].copyToImage();
        const unsigned  w     = image.getSize().x;
        const unsigned  h     = image.getSize().y;

        sky_high[s] = image.getPixel({w / 2u, 0u});
        sky_low[s]  = image.getPixel({w / 2u, h - 1u});
    }

    if (!load_button(button_green,  asset_dir, "green")  ||
        !load_button(button_blue,   asset_dir, "blue")   ||
        !load_button(button_orange, asset_dir, "orange") ||
        !load_button(button_red,    asset_dir, "red")) {
        return false;
    }

    if(!font.openFromFile(asset_dir + "/fonts/PressStart2P-Regular.ttf"))
    {
        std::cerr << "art: failed to load fonts\n";
        return false;
    }
    font.setSmooth(false);

    return true;
}

}  // namespace flappy

#include "app/skin.h"

namespace flappy {
namespace {

// Profiles store the selected index. Keep each bird in its original unlock slot.
constexpr Skin kSkins[kSkinCount] = {
    { "ORANGE", "/Player/StyleBird1/Bird1-1.png",   0 },
    { "SUN",    "/Player/Flyers/Sun.png",           3 },
    { "BLUE",   "/Player/StyleBird1/Bird1-2.png",   7 },
    { "SKY",    "/Player/Flyers/Sky.png",          12 },
    { "RED",    "/Player/StyleBird1/Bird1-3.png",  18 },
    { "ROSE",   "/Player/Flyers/Rose.png",         25 },
    { "LIME",   "/Player/StyleBird1/Bird1-4.png",  35 },
    { "LEAF",   "/Player/Flyers/Leaf.png",         45 },
    { "BROWN",  "/Player/StyleBird1/Bird1-5.png",  60 },
    { "SAND",   "/Player/Flyers/Sand.png",         75 },
    { "WHITE",  "/Player/StyleBird1/Bird1-6.png",  90 },
    { "SNOW",   "/Player/Flyers/Snow.png",        110 },
    { "PURPLE", "/Player/StyleBird1/Bird1-7.png", 135 },
    { "BLUSH",  "/Player/Flyers/Blush.png",       165 },
    { "JADE",   "/Player/Flyers/Jade.png",        180 },
    { "EMBER",  "/Player/Flyers/Ember.png",       200 },
};

bool in_range(int index) {
    return index >= 0 && index < kSkinCount;
}

}  // namespace

const Skin& skin_at(int index) {
    return kSkins[in_range(index) ? index : 0];
}

bool skin_unlocked(int index, int best_score) {
    if (!in_range(index)) {
        return false;
    }
    return best_score >= kSkins[index].unlock_at;
}

int next_skin(int best_score) {
    int index = 1;
    while (index < kSkinCount && skin_unlocked(index, best_score)) {
        ++index;
    }
    return index;
}

int usable_skin(int index, int best_score) {
    return skin_unlocked(index, best_score) ? index : 0;
}

}  // namespace flappy

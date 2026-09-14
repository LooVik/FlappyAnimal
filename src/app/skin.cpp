#include "app/skin.h"

namespace flappy {
namespace {

// The two species alternate so a second bird shape shows up early — a ladder of
// seven recolours before anything changes silhouette would feel like one reward
// repeated. Thresholds are the player's best score, which is the only number
// the game currently tracks across runs. When Milestone 5 adds Feathers, this
// table is where that swap happens, and nothing outside this file needs to know.
constexpr Skin kSkins[kSkinCount] = {
    { "ORANGE", "/Player/StyleBird1/Bird1-1.png",   0 },
    { "SUN",    "/Player/StyleBird2/Bird2-1.png",   3 },
    { "BLUE",   "/Player/StyleBird1/Bird1-2.png",   7 },
    { "SKY",    "/Player/StyleBird2/Bird2-2.png",  12 },
    { "RED",    "/Player/StyleBird1/Bird1-3.png",  18 },
    { "ROSE",   "/Player/StyleBird2/Bird2-3.png",  25 },
    { "LIME",   "/Player/StyleBird1/Bird1-4.png",  35 },
    { "LEAF",   "/Player/StyleBird2/Bird2-4.png",  45 },
    { "BROWN",  "/Player/StyleBird1/Bird1-5.png",  60 },
    { "SAND",   "/Player/StyleBird2/Bird2-5.png",  75 },
    { "WHITE",  "/Player/StyleBird1/Bird1-6.png",  90 },
    { "SNOW",   "/Player/StyleBird2/Bird2-6.png", 110 },
    { "PURPLE", "/Player/StyleBird1/Bird1-7.png", 135 },
    { "BLUSH",  "/Player/StyleBird2/Bird2-7.png", 165 },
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

int usable_skin(int index, int best_score) {
    return skin_unlocked(index, best_score) ? index : 0;
}

}  // namespace flappy

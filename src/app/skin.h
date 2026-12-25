#pragma once

namespace flappy {

inline constexpr int kSkinCount = 16;

// One cosmetic bird.
//
// Note what is NOT here: no speed, no weight, no hitbox, no gravity multiplier.
// The spec is explicit that cosmetics must never change how the game plays, and
// the cleanest way to keep a promise like that is to leave no way to break it.
// There is no field a future change could quietly hang a stat off.
//
// Every sheet is 64x16 — four 16x16 frames — so the sprite rectangle is the
// same whichever one is chosen. The collision body comes from GameTuning, not
// from the texture, so it could not differ even if the art did.
struct Skin {
    const char* name;        // shown in the wardrobe, kept short for the font
    const char* file;        // path under the asset directory
    int         unlock_at;   // best score required; 0 means always available
};

// Details of one skin. Out-of-range indices return the default skin rather than
// reading off the end — this is called with values that came out of a file.
const Skin& skin_at(int index);

// Has the player earned this one?
bool skin_unlocked(int index, int best_score);

// First locked skin, or kSkinCount when the wardrobe is complete.
int next_skin(int best_score);

// The skin to actually use, given what a profile claims.
//
// A saved index cannot be trusted: profile.txt is a plain text file the player
// can edit, an older build may have written an index this build does not have,
// and a future build may write one beyond the end. Anything invalid or
// unearned falls back to the default rather than refusing to start.
int usable_skin(int index, int best_score);

}  // namespace flappy

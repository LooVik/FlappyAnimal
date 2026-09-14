#pragma once

#include <filesystem>

namespace flappy
{
    struct Profile
    {
        // 1: best_standard.  2: + selected_skin.  3: + sound_on.
        //
        // A version number is only worth having if old files still load. The
        // check used to be `version != kSchemaVersion`, which would have thrown
        // away the high score of every player who already had a v1 file —
        // including yours, on the first run of the build that added skins.
        // load() accepts anything from 1 up to this, and fields the older file
        // does not mention simply keep their defaults below.
        //
        // Note how little this bump costs now the range check is in place: one
        // field, one parse branch, one line in save(). That is the whole point
        // of paying for migration once.
        static constexpr int kSchemaVersion = 3;

        int best_standard = 0;

        // Index into the skin table. Deliberately not validated here: load()
        // has no idea what the best score is yet, and a saved index can be
        // stale, hand-edited, or from a build with more skins. Pass it through
        // usable_skin() before using it. See src/app/skin.h.
        int selected_skin = 0;

        // Sound effects. Defaults to ON, which is also what every profile
        // written before version 3 gets when it loads.
        bool sound_on = true;

        bool load(const std::filesystem::path& path);
        bool save(const std::filesystem::path& path) const;
    };
} 

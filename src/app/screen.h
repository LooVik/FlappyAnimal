#pragma once

namespace flappy {
    enum class Screen
    {
        Home,         // title, PLAY and LEADERBOARD — nothing is simulating
        Ready,        // bird placed, waiting for the first tap
        Playing,
        Paused,       // mid-run, deliberately or because the app lost focus
        Dying,
        Results,
        Leaderboard,
        Wardrobe,     // pick a bird
        Settings,
    };

    // What each screen means, as functions rather than comparisons scattered
    // through main.cpp.
    //
    // These are pure, they live in flappy_core, and they are unit tested. That
    // matters more than it looks: adding Screen::Paused meant revisiting every
    // place that asked "is the game running?", and a question asked in five
    // different inline forms is a question that gets answered wrong in one of
    // them. Asked once, in one place, it cannot drift.

    // A tap flies the bird. Everywhere else a tap belongs to a button, so
    // pressing HOME must not also flap the bird behind the panel.
    bool accepts_flap(Screen screen);

    // The physics advance. Exactly one screen, which is the point.
    bool is_simulating(Screen screen);

    // A run exists and its score is meaningful — even while frozen or dead.
    bool is_in_run(Screen screen);

    // Losing focus here must pause rather than silently freeze. Coming back to
    // an instantly-falling bird is a death the player did not cause.
    bool pauses_on_focus_loss(Screen screen);
}

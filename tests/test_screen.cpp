#include <doctest/doctest.h>

#include "app/screen.h"

using flappy::Screen;

// Every screen, so a new one added to the enum without a decision here shows up
// as a compile-time gap in these lists rather than as a bug on a phone.
static const Screen kAllScreens[] = {
    Screen::Home,
    Screen::Ready,
    Screen::Playing,
    Screen::Paused,
    Screen::Dying,
    Screen::Results,
    Screen::Leaderboard,
    Screen::Wardrobe,
    Screen::Settings,
};

TEST_CASE("only Ready and Playing accept a flap") {
    for (Screen screen : kAllScreens) {
        const bool expected = (screen == Screen::Ready || screen == Screen::Playing);
        CHECK(flappy::accepts_flap(screen) == expected);
    }
}

TEST_CASE("a paused game does not accept a flap") {
    // The one that matters: without this, a tap meant for RESUME would also
    // fly the bird into a pipe the moment the panel closed.
    CHECK_FALSE(flappy::accepts_flap(Screen::Paused));
}

TEST_CASE("exactly one screen simulates") {
    int simulating = 0;
    for (Screen screen : kAllScreens) {
        if (flappy::is_simulating(screen)) ++simulating;
    }
    CHECK(simulating == 1);
    CHECK(flappy::is_simulating(Screen::Playing));
}

TEST_CASE("the menus are not part of a run") {
    CHECK_FALSE(flappy::is_in_run(Screen::Home));
    CHECK_FALSE(flappy::is_in_run(Screen::Leaderboard));
    CHECK_FALSE(flappy::is_in_run(Screen::Wardrobe));
    CHECK_FALSE(flappy::is_in_run(Screen::Settings));
}

TEST_CASE("a paused run is still a run") {
    // The score is frozen, not gone, so it must still be drawn.
    CHECK(flappy::is_in_run(Screen::Paused));
    CHECK(flappy::is_in_run(Screen::Ready));
    CHECK(flappy::is_in_run(Screen::Playing));
    CHECK(flappy::is_in_run(Screen::Dying));
    CHECK(flappy::is_in_run(Screen::Results));
}

TEST_CASE("losing focus only pauses an active run") {
    CHECK(flappy::pauses_on_focus_loss(Screen::Playing));

    for (Screen screen : kAllScreens) {
        if (screen == Screen::Playing) continue;
        CHECK_FALSE(flappy::pauses_on_focus_loss(screen));
    }
}

TEST_CASE("pausing cannot pause again") {
    // Backgrounding an already-paused game must be a no-op, or the Home button
    // underneath would be unreachable after a second interruption.
    CHECK_FALSE(flappy::pauses_on_focus_loss(Screen::Paused));
}

TEST_CASE("anything that simulates also accepts a flap and is a run") {
    // A screen that advances physics but ignores input, or that runs physics
    // outside a run, would be incoherent. This pins the relationship.
    for (Screen screen : kAllScreens) {
        if (flappy::is_simulating(screen)) {
            CHECK(flappy::accepts_flap(screen));
            CHECK(flappy::is_in_run(screen));
        }
    }
}

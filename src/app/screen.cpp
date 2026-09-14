#include "app/screen.h"

namespace flappy {

bool accepts_flap(Screen screen) {
    return screen == Screen::Ready || screen == Screen::Playing;
}

bool is_simulating(Screen screen) {
    return screen == Screen::Playing;
}

bool is_in_run(Screen screen) {
    // Paused belongs here: the run has not ended, the score still counts, and
    // the player expects to see it behind the pause panel.
    return screen == Screen::Ready   ||
           screen == Screen::Playing ||
           screen == Screen::Paused  ||
           screen == Screen::Dying   ||
           screen == Screen::Results;
}

bool pauses_on_focus_loss(Screen screen) {
    // Only Playing. Ready has nothing in motion to protect, and Dying is a
    // fifth of a second that has already been decided — interrupting either
    // with a panel would be noise.
    return screen == Screen::Playing;
}

}  // namespace flappy

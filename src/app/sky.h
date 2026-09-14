#pragma once

namespace flappy {

// The four times of day, in the order they cycle.
enum class SkyPhase {
    Day,
    Sunset,
    Night,
    Dawn,
};

inline constexpr int kSkyPhaseCount = 4;

// Which two skies are on screen and how far between them.
//
// Two, not one, because a hard cut between backgrounds is jarring. The outgoing
// sky is drawn solid and the incoming one faded over the top, so the change
// reads as the light shifting rather than as a scene swap.
struct SkyBlend {
    SkyPhase from = SkyPhase::Day;
    SkyPhase to   = SkyPhase::Day;
    float    t    = 0.0f;   // 0 = entirely `from`, 1 = entirely `to`
};

// The sky at a moment in time, from a plain elapsed-seconds clock.
//
// The spec is strict that weather and the day/night cycle are atmosphere only:
// they must never touch movement, hitboxes, obstacle placement, visibility,
// difficulty or scoring. Taking wall-clock seconds as the ONLY input makes that
// rule structural instead of a promise — this function cannot affect gameplay
// because it cannot see any of it. Nothing to police, nothing to regress.
//
// It also means the world keeps its own time. The cycle carries on across the
// menus and between runs rather than resetting every time you die.
SkyBlend sky_at(float seconds);

}  // namespace flappy

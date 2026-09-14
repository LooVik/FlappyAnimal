#include "app/sky.h"

#include <cmath>

namespace flappy {
namespace {

// A full day takes kPhaseSeconds * 4 = one minute. Short on purpose: a run in
// this game lasts seconds, not minutes, and a cycle the player never lives long
// enough to see is a cycle that may as well not exist.
constexpr float kPhaseSeconds = 15.0f;

// How much of each phase is spent fading into the next. The first 11 seconds
// are a settled sky; the last 4 are the change.
constexpr float kFadeSeconds = 4.0f;

SkyPhase phase_at(int index) {
    switch (index % kSkyPhaseCount) {
        case 0:  return SkyPhase::Day;
        case 1:  return SkyPhase::Sunset;
        case 2:  return SkyPhase::Night;
        default: return SkyPhase::Dawn;
    }
}

}  // namespace

SkyBlend sky_at(float seconds) {
    // A clock should never hand us a negative, but clamping costs nothing and
    // fmod of a negative would land us on a phase index below zero.
    if (seconds < 0.0f) {
        seconds = 0.0f;
    }

    constexpr float cycle_seconds = kPhaseSeconds * static_cast<float>(kSkyPhaseCount);

    const float wrapped = std::fmod(seconds, cycle_seconds);
    const int   index   = static_cast<int>(wrapped / kPhaseSeconds);
    const float into    = wrapped - static_cast<float>(index) * kPhaseSeconds;

    SkyBlend blend;
    blend.from = phase_at(index);
    blend.to   = phase_at(index + 1);

    // Settled for most of the phase, then a ramp to the next one. Dawn's `to`
    // is Day again, which is what closes the loop.
    constexpr float fade_start = kPhaseSeconds - kFadeSeconds;

    if (into <= fade_start) {
        blend.t = 0.0f;
    } else {
        blend.t = (into - fade_start) / kFadeSeconds;
        if (blend.t > 1.0f) {
            blend.t = 1.0f;   // only reachable via float rounding at the seam
        }
    }

    return blend;
}

}  // namespace flappy

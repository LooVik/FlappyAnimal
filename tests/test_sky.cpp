#include <doctest/doctest.h>

#include "app/sky.h"

#include <initializer_list>

using flappy::SkyBlend;
using flappy::SkyPhase;

// Mirrors the constants in sky.cpp. Deliberately re-stated rather than exposed:
// these tests should fail loudly if the timing changes, not silently follow it.
static constexpr float kPhase = 15.0f;
static constexpr float kFade  = 4.0f;
static constexpr float kCycle = kPhase * 4.0f;

TEST_CASE("the cycle starts on a settled day") {
    const SkyBlend blend = flappy::sky_at(0.0f);
    CHECK(blend.from == SkyPhase::Day);
    CHECK(blend.t == doctest::Approx(0.0f));
}

TEST_CASE("a phase is settled until the fade begins") {
    // Anywhere in the first 11 seconds of a phase shows one sky, not a blend.
    for (float s : {0.0f, 1.0f, 5.0f, 10.0f, kPhase - kFade}) {
        CHECK(flappy::sky_at(s).t == doctest::Approx(0.0f));
    }
}

TEST_CASE("the fade runs from 0 to 1 across the last seconds of a phase") {
    const float half_fade = kPhase - kFade + kFade * 0.5f;

    CHECK(flappy::sky_at(half_fade).t == doctest::Approx(0.5f));
    CHECK(flappy::sky_at(kPhase - 0.001f).t > 0.99f);
}

TEST_CASE("the phases run day, sunset, night, dawn") {
    CHECK(flappy::sky_at(kPhase * 0.0f).from == SkyPhase::Day);
    CHECK(flappy::sky_at(kPhase * 1.0f).from == SkyPhase::Sunset);
    CHECK(flappy::sky_at(kPhase * 2.0f).from == SkyPhase::Night);
    CHECK(flappy::sky_at(kPhase * 3.0f).from == SkyPhase::Dawn);
}

TEST_CASE("each phase fades into the next one") {
    CHECK(flappy::sky_at(kPhase * 0.0f).to == SkyPhase::Sunset);
    CHECK(flappy::sky_at(kPhase * 1.0f).to == SkyPhase::Night);
    CHECK(flappy::sky_at(kPhase * 2.0f).to == SkyPhase::Dawn);

    // The one that closes the loop: dawn turns back into day.
    CHECK(flappy::sky_at(kPhase * 3.0f).to == SkyPhase::Day);
}

TEST_CASE("the cycle wraps") {
    const SkyBlend first  = flappy::sky_at(3.0f);
    const SkyBlend second = flappy::sky_at(3.0f + kCycle);
    const SkyBlend tenth  = flappy::sky_at(3.0f + kCycle * 10.0f);

    CHECK(first.from == second.from);
    CHECK(first.to   == second.to);
    CHECK(first.from == tenth.from);
}

TEST_CASE("the blend is always a usable alpha") {
    // Swept across several cycles: t outside 0..1 would wrap or clip the
    // sprite's alpha channel and flash the wrong sky for a frame.
    for (float s = 0.0f; s < kCycle * 3.0f; s += 0.37f) {
        const SkyBlend blend = flappy::sky_at(s);
        CHECK(blend.t >= 0.0f);
        CHECK(blend.t <= 1.0f);
    }
}

TEST_CASE("a negative clock does not fall off the start of the cycle") {
    const SkyBlend blend = flappy::sky_at(-5.0f);
    CHECK(blend.from == SkyPhase::Day);
    CHECK(blend.t >= 0.0f);
    CHECK(blend.t <= 1.0f);
}

TEST_CASE("from and to are always adjacent phases") {
    for (float s = 0.0f; s < kCycle * 2.0f; s += 0.5f) {
        const SkyBlend blend = flappy::sky_at(s);
        const int from = static_cast<int>(blend.from);
        const int to   = static_cast<int>(blend.to);
        CHECK(to == (from + 1) % flappy::kSkyPhaseCount);
    }
}

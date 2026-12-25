#include <doctest/doctest.h>

#include "gameplay/difficulty.h"
#include "gameplay/gate_field.h"

using flappy::GameTuning;
using flappy::GateField;

TEST_CASE("difficulty does not move until the first ten points") {
    GameTuning tuning;
    for (int score = 0; score < 10; ++score) {
        CHECK(flappy::current_scroll_speed(tuning, score)
              == doctest::Approx(tuning.scroll_speed));
        CHECK(flappy::current_gate_gap(tuning, score)
              == doctest::Approx(tuning.gate_gap));
    }
}

TEST_CASE("every ten points ramps speed up and the gap down") {
    GameTuning tuning;
    CHECK(flappy::current_scroll_speed(tuning, 10) == doctest::Approx(440.0f));
    CHECK(flappy::current_gate_gap(tuning, 10)     == doctest::Approx(428.0f));
    CHECK(flappy::current_scroll_speed(tuning, 25) == doctest::Approx(460.0f));
    CHECK(flappy::current_gate_gap(tuning, 25)     == doctest::Approx(416.0f));
}

TEST_CASE("the ramp stops at the configured limits") {
    GameTuning tuning;
    CHECK(flappy::current_scroll_speed(tuning, 100000)
          == doctest::Approx(tuning.max_scroll_speed));
    CHECK(flappy::current_gate_gap(tuning, 100000)
          == doctest::Approx(tuning.min_gate_gap));
}

TEST_CASE("difficulty never exceeds its bounds at any score") {
    GameTuning tuning;
    for (int score = 0; score < 5000; ++score) {
        const float speed = flappy::current_scroll_speed(tuning, score);
        const float gap   = flappy::current_gate_gap(tuning, score);
        CHECK(speed >= tuning.scroll_speed);
        CHECK(speed <= tuning.max_scroll_speed);
        CHECK(gap   <= tuning.gate_gap);
        CHECK(gap   >= tuning.min_gate_gap);
    }
}

TEST_CASE("difficulty is monotonic - it never gets easier") {
    GameTuning tuning;
    for (int score = 1; score < 500; ++score) {
        CHECK(flappy::current_scroll_speed(tuning, score)
              >= flappy::current_scroll_speed(tuning, score - 1));
        CHECK(flappy::current_gate_gap(tuning, score)
              <= flappy::current_gate_gap(tuning, score - 1));
    }
}

TEST_CASE("a gate keeps the gap it was born with when difficulty ramps") {
    GameTuning tuning;
    GateField  field;
    field.reset(1u);

    field.step(tuning, 1.0f / 60.0f, 0);
    const float born_with = field.gates[0].gap;
    CHECK(born_with == doctest::Approx(tuning.gate_gap));

    // The player now scores 50, so new gates would be much narrower...
    const float narrowed = flappy::current_gate_gap(tuning, 50);
    CHECK(narrowed < tuning.gate_gap);

    // ...but the gate already in flight must not change shape underneath them.
    for (int i = 0; i < 30; ++i) {
        field.step(tuning, 1.0f / 60.0f, 50);
    }
    CHECK(field.gates[0].gap == doctest::Approx(born_with));
}

TEST_CASE("new pipes schedule the next spawn at the current score tier") {
    const GameTuning tuning;
    constexpr float dt = 1.0f / 60.0f;
    const struct { int score; float seconds; } tiers[] = {
        {0, 2.0f}, {9, 2.0f}, {10, 1.9f}, {19, 1.9f}, {20, 1.8f}, {29, 1.8f},
        {30, 1.7f}, {49, 1.7f}, {50, 1.6f}, {79, 1.6f}, {80, 1.5f}, {99, 1.5f},
        {100, 1.4f}, {100000, 1.4f}
    };
    for (const auto& tier : tiers) {
        CAPTURE(tier.score);
        GateField field;
        field.reset(1u);
        field.step(tuning, dt, tier.score);
        CHECK(field.spawn_timer + dt == doctest::Approx(tier.seconds));
        field.step(tuning, dt, 100000);
        CHECK(field.spawn_timer + 2 * dt == doctest::Approx(tier.seconds));
    }
}

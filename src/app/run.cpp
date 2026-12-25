#include "app/run.h"

#include "app/time_step.h"

namespace flappy
{
    void Run::start(const GameTuning& tuning)
    {
        screen = Screen::Playing;
        // Give the gates a head start without moving the player or advancing the score.
        constexpr float dt = static_cast<float>(FixedTimestep{}.step_seconds);
        constexpr int steps = static_cast<int>(2.9f / dt + 0.5f);
        for (int i = 0; i < steps; ++i)
        {
            field.step(tuning, dt, 0);
        }
    }

    void Run::reset(const GameTuning& tuning, std::uint32_t seed)
    {
        *this = Run{};
        player.y = tuning.reference_height * 0.5f;
        field.reset(seed);
    }
}
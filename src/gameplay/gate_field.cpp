#include "gameplay/gate_field.h"
#include "gameplay/difficulty.h"

namespace flappy {
    void GateField::reset(std::uint32_t seed) {
        for(Gate& gate : gates) {
            gate = Gate{};
        }
        generator.reset(seed);
        spawn_timer = 0.0f;
    }

    void GateField::spawn(const GameTuning& tuning, float gate_gap) {
        for (Gate& gate: gates) {
            if(gate.active) 
            {
                continue;
            }

            gate.x = tuning.gate_spawn_x;
            gate.gap = gate_gap;
            gate.gap_center = generator.next_gap_center(tuning, gate_gap);
            gate.active = true;
            gate.scored = false;
            return;
        }
    }

    void GateField::step(const GameTuning& tuning, float dt, int score) {
        const float scroll_speed = current_scroll_speed(tuning, score);
        for (Gate& gate: gates) {
            if(!gate.active) 
            {
                continue;
            }

            gate.x -=scroll_speed * dt;

            if(gate.x + tuning.gate_width < tuning.gate_retire_x) {
                gate.active = false;
            }
        }

        spawn_timer -= dt;
        if(spawn_timer <= 0.0f)
        {
            // Finish the current countdown before changing the rhythm.
            spawn_timer += current_spawn_interval(tuning, score);
            spawn(tuning, current_gate_gap(tuning, score));
        }
    }

    int GateField::active_count() const {
        int count = 0;
        for (const Gate& gate : gates)
        {
            if(gate.active) 
            {
                ++count;
            }
        }
        return count;
    }
}
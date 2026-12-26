// What driving does to a tyre: heat in the tread and in the carcass, pressure, wear, and what all this does to its grip
#pragma once
#include "core/Math.h"

namespace gcs {

struct TyreState {
    float tread = 40, core = 40; // degrees Celsius: outermost 2 mm of the rubber; carcass and the air in it
    float wear = 0;              // 0 new (8 mm of profile) .. 1 worn down to the legal limit of 1.6 mm, up to 1.25: down to the cord

    float depth() const { return std::max(8 - 6.4f * wear, 0.0f); }                        // mm of profile
    float pressure() const { return 3.35f * (core + 273.15f) / 293.15f - 1; }              // bar above the air outside; 2.35 bar at 20 degrees
    float grip() const {                                                                   // compared with a tyre as the data sheet has it: warm, 40 degrees
        const float t = tread * 0.7f + core * 0.3f;
        float g = t < 40 ? 1 - 0.0021f * (40 - t) : 1 + 0.02f * smoothstep(40, 80, t);     // cold rubber is hard
        if (t > 108) g -= 0.0023f * (t - 108);                                             // too hot: it smears
        g *= 1 + 0.015f * std::min(wear, 1.0f) - 0.55f * std::max(wear - 1, 0.0f);         // less profile moves less, the cord does not hold
        return clamp(g, 0.62f, 1.03f);
    }
    float wetLoss() const { return 1 + 0.75f * saturate(wear); }                           // the water has less room to go
    float stiffness() const { return 0.25f + 0.75f * (pressure() + 0.05f) / 2.628f; }      // of the tyre as a spring, 1 at 40 degrees
    float swims() const { return lerp(1.0f, 0.68f, saturate(wear)); }                      // speed at which it begins to swim, compared with a new one

    // sliding: power that is rubbed off between rubber and road, W. rolling: power that bends the carcass, W. speed: m/s. wet: 0..1
    void update(float sliding, float rolling, float speed, float load, float air, float road, float wet, float dt) {
        constexpr float skin = 2050, body = 15500, between = 130; // J/K, J/K, W/K
        const float contact = load > 50 ? (5 + 0.55f * speed) * (0.6f + 0.4f * std::min(load / 4000, 2.0f)) : 0.0f, wind = 6 + 1.15f * speed;
        const float water = wet * (25 + 6.5f * speed) * (load > 50 ? 1.0f : 0.2f);
        const float exchange = between * (tread - core);
        const float in = 0.55f * sliding + 0.25f * rolling - exchange - contact * (tread - road) - 0.47f * wind * (tread - air) - water * (tread - air);
        // Near its end value the thin skin would swing with long steps: solved for the end of the step
        const float loses = between + contact + 0.47f * wind + water;
        tread += in * dt / (skin + loses * dt);
        core += (0.75f * rolling + exchange - 0.62f * wind * (core - air)) * dt / body;
        tread = clamp(tread, -20, 420), core = clamp(core, -20, 260);
        // Hot rubber is torn off; also a wheel that only rolls loses a little: 40.000 km on the motorway
        wear = std::min(wear + dt * (sliding * (4.5e-9f + 4.5e-8f * smoothstep(85, 190, tread)) + rolling * 4.8e-10f), 1.25f);
    }
};

} // namespace gcs

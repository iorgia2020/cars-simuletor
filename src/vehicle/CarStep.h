// What can be heard of one step of the physics (1/240 s). The sound plays the steps back, so it follows every gear change
// and every bump exactly, however many pictures per second the computer draws.
#pragma once
#include <cstdint>

namespace gcs {

struct CarStep {
    float rpm = 0, load = 0, pedal = 0, turbo = 0, boost = 0, air = 0, blowOff = 0, cold = 0;
    bool running = false, cranking = false, shifting = false;
    float speed = 0; // m/s
    struct Wheel {
        float load = 0;  // N
        float slide = 0; // m/s of the rubber over the road
        float use = 0;   // share of the grip that is used
        float water = 0; // depth of a puddle, m
        uint8_t ground = 0;
        bool touches = false;
    } wheel[4];
};

} // namespace gcs

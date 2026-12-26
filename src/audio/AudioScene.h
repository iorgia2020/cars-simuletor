// What the sound knows about the picture: once per frame from the game
#pragma once
#include "core/Math.h"

namespace gcs {

struct SoundVolumes {
    float master = 1, engine = 1, car = 1, world = 1, menu = 1;
};

struct AudioScene {
    bool drives = false;   // the car moves; otherwise its sounds fade out
    bool preview = false;  // the page with the volumes is open: the car stays audible
    bool inside = false;   // the listener sits in the car
    float quiet = 1;       // of the surroundings, for example while the game is paused
    // The listener in the world and places of the car, relative to the listener
    Vec3 forward{0, 0, -1}, up{0, 1, 0};
    Vec3 front, rear, wheel[4];
    // Car
    int programme = 1;
    int exhaust = 0; // 0 as from the factory, 1 sports, 2 titanium
    bool horn = false, indicator = false, indicatorLit = false;
    // Surroundings
    float rain = 0, wetness = 0, wind = 2, gust = 0.5f;
    float sun = 1;            // height of the sun, -1..1
    float temperature = 20;
    Vec4 season{0, 1, 0, 0};  // spring, summer, autumn, winter
    float hour = 12;
    float sea = 1e4f;         // distance of the sea, m
    float trees = 0.3f, town = 0;
    float tunnel = 0;
    SoundVolumes volume;
};

constexpr int kSoundBlock = 480; // samples that are made at once, 10 ms

struct SoundBuses { // what goes to the loudspeakers: six places in the world and three pairs
    float front[kSoundBlock], rear[kSoundBlock], wheel[4][kSoundBlock];
    float cabin[2][kSoundBlock], world[2][kSoundBlock], menu[2][kSoundBlock];
};

} // namespace gcs

// People who sit in cars: the player, the other drivers, their passengers
#pragma once
#include "people/People.h"

namespace gcs {

struct CarPlaces { // where a person sits and stands, in the space of the car
    Vec3 eye{-0.36f, 1.13f, 0.36f};
    Vec3 foot{0.115f, -0.695f, -0.660f}; // ankle over the accelerator, from the eye
    Rim rim; // of the steering wheel
    float half = 0.93f, front = -2.28f, rear = 2.38f, height = 1.39f;
    Vec3 wheel[4];
};
struct Driving {
    float steering = 0, brake = 0, gas = 0; // of the steering wheel, radians; pedals 0..1
    float sway = 0, nod = 0;                // the body gives way in bends and when braking, radians
};
void sitAtWheel(const PeopleData& data, int person, const CarPlaces& c, const Driving& d, float time, Pose& out); // in the space of the car
void sitBeside(const PeopleData& data, int person, Vec3 eye, const Driving& d, float time, Pose& out);             // a passenger, the hands in the lap

} // namespace gcs

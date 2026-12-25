// Drives the car on a flat test ground without a window and compares it with the real one:  GreeceCarSimulator.exe --test
#pragma once

namespace gcs {
// Writes <save folder>/physics.json, returns the number of failed checks
int testPhysics();
int testCars();
int testEconomy(); // buying, selling, fuel, repairs, challenges, saving // every car of the dealership: starts, drives, brakes, turns, reaches its published figures
} // namespace gcs

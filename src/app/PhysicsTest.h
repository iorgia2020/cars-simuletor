// Drives the car on a flat test ground without a window and compares it with the real one:  GreeceCarSimulator.exe --test
#pragma once

namespace gcs {
// Writes <save folder>/physics.json, returns the number of failed checks
int testPhysics();
} // namespace gcs

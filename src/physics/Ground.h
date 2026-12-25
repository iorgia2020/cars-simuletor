// What the wheels stand on
#pragma once
#include "core/Math.h"

namespace gcs {

enum class Ground : uint8_t { Asphalt, OldAsphalt, Stones, Dirt, Pavement, Grass, Soil, Sand, Hard, Water, Count };

struct GroundProperties {
    float grip;    // compared with dry, clean asphalt
    float wet;     // share of the grip that is lost when it is wet
    float rolling; // additional rolling resistance
    float rough;   // height of the small bumps, m
};
const GroundProperties& properties(Ground g);
float bumps(double x, double z); // -1..1, the same bumps at the same place every time

struct GroundPoint {
    double height = -1e9; // no ground here
    Ground ground = Ground::Asphalt;
    float water = 0; // depth of a puddle, m
};

class GroundSurface {
public:
    virtual ~GroundSurface() = default;
    virtual void prepare(int /*wheel*/, DVec3 /*centre*/, float /*radius*/) {} // once per step for things that take longer
    // The highest surface under the point that is not above "below"
    virtual GroundPoint at(int wheel, double x, double z, double below) const = 0;
    float wetness = 0; // 0 dry .. 1 wet everywhere
};

struct WheelContact {
    bool touches = false;
    float depth = 0; // how far the tyre is pressed in, m
    Vec3 normal{0, 1, 0};
    DVec3 point;
    Ground ground = Ground::Asphalt;
    float water = 0;
};
// A round tyre on any surface, also on edges like kerbs that touch it in front, behind or at the side
WheelContact touch(const GroundSurface& surface, int wheel, DVec3 centre, Vec3 forward, float radius, float width);

} // namespace gcs

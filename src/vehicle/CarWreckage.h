// Parts that came off the car and lie on the road
#pragma once
#include "physics/PhysicsWorld.h"
#include "vehicle/CarDamage.h"

namespace gcs {

struct LoosePart {
    CarPiece piece = CarPiece::Body;
    DVec3 position, before; // of its middle
    Quat rotation, turnedBefore;
    Vec3 velocity, spin;
    Vec3 middle, half; // in the car
    float still = 0;   // s without movement
};

class CarWreckage {
public:
    void add(CarPiece piece, Vec3 middle, Vec3 half, DVec3 car, Quat rotation, Vec3 velocity, Vec3 spin);
    void update(const PhysicsWorld& world, float dt);
    void clear() { m_parts.clear(); }
    const std::vector<LoosePart>& parts() const { return m_parts; }

private:
    std::vector<LoosePart> m_parts;
};

} // namespace gcs

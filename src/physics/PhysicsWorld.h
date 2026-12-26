// Collisions and rigid bodies (Jolt Physics). The landscape is loaded square by square around the car.
#pragma once
#include "physics/Ground.h"
#include <functional>
#include <memory>
#include <vector>

namespace gcs {

struct GroundMesh { // triangles of one square of the map
    std::vector<Vec3> points; // relative to the corner of the square
    std::vector<uint32_t> indices;
    std::vector<uint8_t> ground; // one Ground per triangle
};
struct GroundHit {
    bool hit = false;
    float distance = 0;
    Vec3 normal{0, 1, 0};
    Ground ground = Ground::Asphalt;
};
struct Collision { // of the car with something, strongest one of the step
    float speed = 0; // m/s against the surface
    Vec3 place, normal; // from the centre of mass, in the directions of the world; away from the car
    float slide = 0; // m/s along the surface
    Vec3 across;     // from the middle of the contact to its farthest point
};

class PhysicsWorld {
public:
    PhysicsWorld();
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    struct Shape; // a square that is ready to be added; can be made on any thread
    static std::shared_ptr<Shape> makeShape(const GroundMesh& mesh);
    // structure: bridges and walls, otherwise the ground itself. Returns a number for remove()
    uint32_t add(const std::shared_ptr<Shape>& shape, double x, double z, bool structure);
    void remove(uint32_t body);

    GroundHit ray(DVec3 from, Vec3 way, bool onlyStructures = false) const; // way: direction and length
    // The car: hulls are points of convex bodies around the centre of mass
    void createCar(const std::vector<std::vector<Vec3>>& hulls, float mass, Vec3 inertia);
    void placeCar(DVec3 centreOfMass, Quat rotation, Vec3 velocity, Vec3 spin);
    struct Motion {
        DVec3 position; // centre of mass
        Quat rotation;
        Vec3 velocity, spin; // in the world
    };
    Motion car() const;
    // Cars of other people: they are moved along their way until something hits them, then they are ordinary bodies
    uint32_t addVehicle(Vec3 lo, Vec3 hi, Vec3 frontWheel, Vec3 rearWheel, float radius); // measures of the model, its origin between the axles on the ground
    void guideVehicle(uint32_t body, DVec3 origin, Quat rotation, Vec3 velocity);
    void letGo(uint32_t body);
    bool vehicleWasHit(uint32_t body) const;
    Motion vehicle(uint32_t body) const;
    Vec3 vehicleCentre(uint32_t body) const; // of mass, in the model
    void removeVehicle(uint32_t body);
    void setCarMass(float mass); // of the body without the wheels
    void push(Vec3 force, Vec3 torque); // for the next step, about the centre of mass
    void step(float dt);
    // A person who walks: goes up steps and slopes, is stopped by walls and cars
    struct Walk {
        DVec3 feet;
        Vec3 velocity;
        bool ground = false;
    };
    void placeWalker(DVec3 feet); // makes one when there is none
    Walk walk(Vec3 wanted, float dt); // wanted: m/s along the ground
    void removeWalker();
    const Collision& collision() const { return m_collision; } // of the last step

private:
    struct Data;
    std::unique_ptr<Data> m;
    Collision m_collision;
};

} // namespace gcs

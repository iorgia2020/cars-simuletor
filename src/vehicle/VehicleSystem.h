// The player's car in the world: driver's inputs, physics, lamps, picture
#pragma once
#include "input/InputManager.h"
#include "physics/PhysicsWorld.h"
#include "vehicle/CarRenderer.h"
#include "vehicle/CarStep.h"
#include "vehicle/VehiclePhysics.h"
#include "world/WorldGround.h"

namespace gcs {

struct DrivingSettings {
    bool automatic = true;
    int programme = 1;      // 0 comfort, 1 sport, 2 sport plus
    Stability stability = Stability::Full;
    bool abs = true;
    bool steeringHelp = true; // steers against a slide for players with keys or a gamepad
    float traffic = 0.1f, people = 0.7f;     // computer cars on the roads, 0 none .. 1 many; online there are none
    bool police = true;       // follows whoever drives much too fast
    bool shortTrips = true;   // long ways of the navigation take ten minutes at most: navigation/Journey.h
    bool keySelector = true;  // brake at standstill changes to reverse, throttle back to D
};

// Keys and gamepad: how far the steering wheel turns with the key held down, at this speed
struct SteeringLimit {
    float ease = 0.8f; // less when the front tyres slide: turned too far they only brake
    float most(const VehiclePhysics& car, float dt);
};

class VehicleSystem {
public:
    void init(WorldManager& map);
    void destroy();
    void setCar(const CarData& data, int cylinders); // another car at the same place, standing; the M4 is there from the start
    void reset(DVec3 position, float heading); // on the road, engine running, P or D

    void roll(float speed); // after reset(): the car is moving already, m/s

    // Moves the car in fixed steps; the rest of the time is kept for the next frame
    void update(const DriverInput& input, const DrivingSettings& settings, float dt);
    const DVec3* walker = nullptr; // where the player is while on foot
    void rest(float dt) { if (m_ready) updateLamps(dt); } // instead of update() while the car is only looked at

    // Actions of the driver
    void shiftUp() { m_up = true; }
    void shiftDown() { m_down = true; }
    bool select(Selector s);
    void toggleEngine();
    void startEngine();
    void setLights(int mode) { m_lights = mode; } // 0 automatic, 1 off, 2 parking, 3 low beam
    int lights() const { return m_lights; }
    void toggleHighBeam() { m_high = !m_high; }
    void setFlash(bool on) { m_flash = on; }
    void indicator(int side); // -1 left, 1 right, 2 hazard; again: off
    bool lowBeam() const { return m_lampsNow.low > 0.5f; }
    bool highBeam() const { return m_lampsNow.high > 0.5f; }

    VehiclePhysics& physics() { return m_physics; }
    const VehiclePhysics& physics() const { return m_physics; }
    WorldGround& ground() { return m_ground; }
    const PhysicsWorld& world() const { return *m_world; }
    PhysicsWorld& physicsWorld() { return *m_world; }
    const CarPose& pose() const { return m_pose; } // smooth between the steps of the physics
    const CarLamps& lamps() const { return m_lampsNow; }
    bool ready() const { return m_ready; }
    Vec3 velocity() const { return m_physics.velocity(); }
    int indicatorSide() const { return m_indicator; }
    bool indicatorLit() const { return m_indicator != 0 && m_blink < 0.36f; }
    float steering() const { return m_steering; } // of the steering wheel in radians
    float throttlePedal() const { return m_throttle; }
    float brakePedal() const { return m_brake; }
    Collision takeCollision(); // strongest one since the last call
    float speedOfHit() const { return m_hit.speed; }
    void setDarkness(float d) { m_dark = d; } // 0 day .. 1 night, for the automatic light
    double odometer = 0; // km
    float trip = 0;
    float fuel = 1; // share of the tank; the engine stops at 0
    float tank() const { return m_physics.data().tank; } // litres or kWh
    float condition = 1; // 1 like new .. 0 wreck: less power, the steering pulls to one side
    void setDamage(const CarDamage& d);
    float hoist = 0;     // m above the ground on the lift of a workshop: nothing else moves the car then
    float heat = 0;      // of the cooling water: 0 cold, 0.5 as it should be, 1 boils: the engine stops
    bool boiled() const { return m_boiled; } // it does not start before it has cooled down
    float leak() const { return m_leak; }    // of the cooler, 0..1
    int cylinders() const { return m_cylinders; } // 0: electric
    struct Trace { float time, way, speed, height, pitch, roll, up, travel[4], ground[4], load[4]; };
    std::vector<Trace>* trace = nullptr; // tests: every step of the physics
    std::vector<CarStep> heard; // steps of the physics since the sound took them

private:
    CarPose capture() const;
    CarStep listen();
    void drive(const DriverInput& input, const DrivingSettings& settings, float dt);
    void updateLamps(float dt);

    WorldManager* m_map = nullptr;
    std::unique_ptr<PhysicsWorld> m_world;
    WorldGround m_ground;
    VehiclePhysics m_physics;
    CarPose m_pose, m_old, m_new;
    CarLamps m_lampsNow;
    Collision m_hit;
    SteeringLimit m_most;
    float m_rest = 0, m_steering = 0, m_throttle = 0, m_brake = 0, m_still = 0, m_blink = 0, m_dark = 0, m_turnedBack = 0;
    int m_lights = 0, m_indicator = 0;
    float m_fuelUsed = 0;
    int m_cylinders = 6;
    float m_engineBroken = 0;
    float m_leak = 0;
    bool m_boiled = false;
    bool m_high = false, m_flash = false, m_up = false, m_down = false, m_ready = false, m_hold = false;
    float m_hoisted = 0;
};

} // namespace gcs

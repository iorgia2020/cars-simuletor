// The movement of a car: springs, dampers, tyres, brakes, engine, gearbox, differential, air, stability electronics.
// Everything is calculated 960 times per second; the numbers of the car come from data/cars/<name>/car.ini.
#pragma once
#include "physics/Ground.h"
#include "physics/PhysicsWorld.h"
#include "physics/Tyre.h"
#include "physics/TyreHeat.h"
#include "vehicle/Engine.h"
#include "vehicle/Gearbox.h"
#include <string>

namespace gcs {

struct CarData {
    struct Axle { // 0 front, 1 rear
        TyreData tyre;
        float track = 1.6f, unsprung = 45, inertia = 1.4f;
        float spring = 40000, bar = 10000, bump = 3000, rebound = 4500, travelIn = 0.08f, travelOut = 0.09f, rollCentre = 0.08f;
        float camber = 0, camberGain = 0, toe = 0; // radians
        float brake = 3000, discMass = 11, discRadius = 0.19f, lift = 0;
    } axle[2];
    std::string name;
    float mass = 1800, frontShare = 0.5f, gravityHeight = 0.5f, wheelbase = 2.8f;
    Vec3 inertia;
    float dragArea = 0.75f, topSpeed = 70;
    float lower = 0;           // m, the body hangs lower than from the factory
    float knee = 0.13f, open = 0.4f, bumpStop = 0.04f, antiDive = 0, antiLift = 0, antiSquat = 0;
    float steeringRatio = 14.6f, steeringLock = 8.2f, ackermann = 0.5f, steeringTrail = 0.028f;
    float drive[2] = {0, 1};   // share of the engine for the front and the rear axle
    float driveMost = 0;       // up to this share goes to the front when the rear wheels slip (a clutch, ATTESA E-TS); 0: always the same
    bool launch = true;        // has launch control
    float tank = 59, density = 0.745f; // litres and kg per litre, electric cars: kWh and 1
    Vec3 half{0.93f, 1.36f, 0}; // half width, height
    float front = -2.28f, rear = 2.38f; // ends of the body behind the middle between the axles
    float handBrake = 1500, lockMax = 2500, lockPreload = 60;
    EngineData engine;
    GearboxData gearbox;
    void read(const Ini& ini);
    float gravityZ() const { return -wheelbase * 0.5f + wheelbase * (1 - frontShare); } // centre of mass behind the middle between the axles
};

enum class Stability { Off, Dynamic, Full }; // DSC off, M Dynamic Mode, DSC

struct CarControls { // of the driver
    float steering = 0; // angle of the steering wheel in radians, positive to the right
    float throttle = 0, brake = 0, handBrake = 0;
    bool shiftUp = false, shiftDown = false; // pressed now, for one step
    bool manual = false;
    int programme = 1; // of the gearbox: 0 comfort, 1 sport, 2 sport plus
    Stability stability = Stability::Full;
    bool abs = true;
};

struct WheelState {
    float steer = 0, camber = 0;
    float travel = 0, travelSpeed = 0; // m, positive when the spring is pressed together
    float spin = 0, turned = 0;        // rad/s, rad
    float load = 0, forceX = 0, forceY = 0;
    float slipX = 0, slipY = 0, use = 0, slide = 0, grip = 0; // slide: m/s of the rubber over the road, grip: largest force now
    float brakeTorque = 0, discHeat = 293;          // Nm, K
    bool absWorks = false;
    WheelContact contact;
    TyreState tyre;
    float rubbed = 0, bent = 0; // W, average of the last step: sliding on the road, bending of the carcass
    float spring = 0, damper = 0, bar = 0; // N, forces of the suspension now
};

struct Air { // around the car
    Vec3 wind;                    // m/s, where it blows to
    float temperature = 20, road = 24; // degrees
    float shelter = 0;            // 0..0.6: behind another car the air already moves along
};
struct AirForces { float drag = 0, side = 0, front = 0, rear = 0, angle = 0, speed = 0; }; // N, N to the right, N upwards on both axles, radians, m/s

class VehiclePhysics {
public:
    static constexpr float kStep = 1.0f / 240.0f;
    static constexpr int kParts = 4;

    void init(const CarData& data, PhysicsWorld& world, GroundSurface& ground);
    // On the ground, resting on its springs. position: middle between the axles at the height of the road
    void place(DVec3 position, Quat rotation, float speed = 0);
    void step(); // one step of kStep seconds
    float bent[4] = {}; // wheels after a hit, 0..1
    CarControls controls;
    Air air;
    void setLoad(float kilograms); // more (or less) than the weight of the data sheet: fuel, luggage
    void warm(float degrees);      // all tyres
    void setWear(int i, float wear) { m_wheel[i].tyre.wear = wear; }
    const AirForces& airForces() const { return m_air; }

    const CarData& data() const { return m_d; }
    Engine& engine() { return m_engine; }
    const Engine& engine() const { return m_engine; }
    Gearbox& gearbox() { return m_gearbox; }
    const Gearbox& gearbox() const { return m_gearbox; }
    const WheelState& wheel(int i) const { return m_wheel[i]; }

    DVec3 position() const;  // of the origin of the model
    Quat rotation() const { return m_body.rotation; }
    Vec3 velocity() const { return m_body.velocity; }
    Vec3 spin() const { return m_body.spin; }
    float speed() const { return m_speed; }           // m/s forwards
    float sideSpeed() const { return m_side; }        // m/s to the right
    Vec3 acceleration() const { return m_acceleration; } // felt in the car, m/s2: right, up (without gravity), backwards
    float yawRate() const { return m_yaw; }           // rad/s, positive to the right
    float extraBrakes() const { return m_extraBrake[0] + m_extraBrake[1] + m_extraBrake[2] + m_extraBrake[3]; } // Nm, of the stability control
    float wheelHeight(int i) const;                   // centre of the wheel above the origin of the model
    float steeringTorque() const { return m_steeringTorque; } // Nm at the steering wheel, for force feedback, positive turns to the right
    bool absWorks() const { return m_absTime > 0; }
    bool launching() const { return m_launch && std::fabs(m_speed) < 1; }
    bool stabilityWorks() const { return m_stabilityTime > 0; }
    float mass() const { return m_mass; }
    int wheelsOnGround() const;

private:
    struct Forces {
        Vec3 force, torque;
    };
    void part(float h, bool first, Forces& sum);
    void electronics(float dt);
    void shareDrive(float dt); // between the axles
    float suspension(int w, float& barShare);
    float shaft(const float* spin) const { return m_d.drive[0] * (spin[0] + spin[1]) * 0.5f + m_d.drive[1] * (spin[2] + spin[3]) * 0.5f; } // speed behind the differentials
    float shaft() const { return m_d.drive[0] * (m_wheel[0].spin + m_wheel[1].spin) * 0.5f + m_d.drive[1] * (m_wheel[2].spin + m_wheel[3].spin) * 0.5f; }

    CarData m_d;
    PhysicsWorld* m_world = nullptr;
    GroundSurface* m_ground = nullptr;
    PhysicsWorld::Motion m_body;
    Engine m_engine;
    Gearbox m_gearbox;
    Tyre m_tyre[4];
    WheelState m_wheel[4];
    float m_lastDepth[4] = {}, m_extraBrake[4] = {}, m_trim[4] = {1, 1, 1, 1}, m_brakeLimit[4] = {1e9f, 1e9f, 1e9f, 1e9f};
    float m_mass = 1800, m_sprungMass = 1600, m_rest[2] = {}, m_hub[2] = {}; // force of the spring at rest, height of the wheel centre at rest
    float m_speed = 0, m_side = 0, m_yaw = 0, m_allowed = 1, m_absTime = 0, m_stabilityTime = 0, m_limiter = 1, m_traction = 0.95f, m_torqueLimit = 1e9f, m_startLimit = 1e9f;
    bool m_launch = false;
    float m_driveLeast = 0; // share of the front axle as long as nothing slips
    float m_steeringTorque = 0, m_feel = 0;
    Vec3 m_acceleration;
    AirForces m_air;
};

} // namespace gcs

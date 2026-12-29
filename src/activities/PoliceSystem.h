// The police: whoever drives far too fast for long, or hits other cars, is followed. The patrol cars drive on the way that the player has taken,
// as fast as their engine and the bends allow. One can lose them, or be caught and pay
#pragma once
#include "world/PropSystem.h"
#include <deque>
#include <vector>

namespace gcs {

class PhysicsWorld;
class WorldManager;

class PoliceSystem {
public:
    enum class State { Quiet, Hunt, Caught, Lost };
    struct Now {
        DVec3 place;       // of the player's car
        Vec3 velocity;
        float speed = 0;   // m/s forwards
        float limit = 50;  // km/h
        float hit = 0;     // m/s, in this frame
        float top = 60;    // m/s that the player's car can reach
        bool allowed = true; // no race, not on foot, not online, wanted by the player
        bool night = false, wet = false;
    };
    void init(WorldManager& world) { m_world = &world; }
    void update(const Now& now, PhysicsWorld& physics, float dt);
    void clear(); // at once: after a jump to another place
    void start(int heat, const Now& now) { m_attention = 0, begin(heat, now); } // now
    void cameraFlash(float over) { if (over > 40) m_attention += 0.12f + over * 0.0025f; } // km/h above the limit

    State state() const { return m_state; }
    bool hunts() const { return m_state == State::Hunt; }
    int heat() const { return m_heat; }              // 1 .. 3
    float attention() const { return saturate(m_attention); } // until somebody comes
    float losing() const { return saturate(m_losing); }       // 1: got away
    float catching() const { return saturate(m_catching); }   // 1: caught
    float nearest() const { return m_nearest; }      // m
    float time() const { return m_time; }
    float trail() const { return m_trail.empty() ? 0 : m_end - m_trail.front().s; } // m that they can follow
    // What has just happened, once
    bool began = false, more = false, escaped = false, caught = false; // more: another patrol car has come

    const std::vector<MovingCar>& cars() const { return m_drawn; }
    struct Beacon { // the lights on the roof
        DVec3 place;
        Quat rotation;
        float left, right; // how bright, 0..1
    };
    const std::vector<Beacon>& beacons() const { return m_beacons; }
    struct Heard {
        DVec3 position;
        Vec3 velocity;
        float speed;
        bool siren;
    };
    std::vector<Heard> heard() const;

private:
    struct Patrol {
        float s = 0, v = 0, a = 0, side = 0; // m on the trail; m/s
        DVec3 position;
        Vec3 forward{0, 0, -1}, up{0, 1, 0};
        float spin = 0, steer = 0, lean = 0, yaw = 0;
        float missed = 0, looked = 0; // s that a mistake in a bend still costs; m of the trail up to where bends were judged
        uint32_t body = UINT32_MAX;
        bool free = false, placed = false;
        float away = 0;
        MovingCar shown;
    };
    struct Point {
        DVec3 at;
        float s;
    };
    void begin(int heat, const Now& now);
    bool at(float s, DVec3& p, Vec3& along) const;
    float bend(float s) const; // 1/m of the trail there
    void drive(Patrol& p, size_t number, const Now& now, float dt);
    void settle(Patrol& p, PhysicsWorld& physics, float dt);

    WorldManager* m_world = nullptr;
    PhysicsWorld* m_physics = nullptr;
    std::deque<Point> m_trail; // where the player has been, a point every 2 m
    float m_end = 0;
    std::vector<Patrol> m_patrols;
    std::vector<MovingCar> m_drawn;
    std::vector<Beacon> m_beacons;
    State m_state = State::Quiet;
    int m_heat = 0, m_model = -1;
    float m_attention = 0, m_losing = 0, m_catching = 0, m_nearest = 1e9f, m_time = 0, m_after = 0, m_clock = 0, m_rest = 0;
};

} // namespace gcs

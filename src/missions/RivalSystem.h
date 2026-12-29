// The other drivers of a race. Every one has a car of the catalogue with its acceleration and top speed, and its own courage in the bends.
// They look for a fast line on the real road, overtake, keep away from the others, and are ordinary bodies as soon as somebody hits them.
#pragma once
#include "garage/CarCatalogue.h"
#include "navigation/NavigationSystem.h"
#include "vehicle/VehicleSystem.h"
#include "world/PropSystem.h"

namespace gcs {

class RivalSystem {
public:
    static constexpr int kMost = 5;
    void init(WorldManager& world, const CarCatalogue& cars) { m_world = &world, m_cars = &cars; }
    // They stand in front of the player, who starts last. pace: 0-100 km/h of the player's car in s
    struct Champion { // one driver with a name and a car of its own
        std::string name, car; // car: id
        float skill = 0.8f, tuned = 1; // tuned: its 0-100 km/h against that of a car from the factory
        bool even = false;             // story: against that of the player's car instead, so that every car can win; the others in the race too
        float most = 200;              // m/s, somebody who does not hurry
        int paint = -1;
        int person = -1;               // of data/people
    };
    void line(const MapFile& map, const Route& way, int count, const std::string& playersCar, float pace, uint32_t seed, PhysicsWorld& physics, const Champion* champion = nullptr);
    void go() { m_running = true; }
    void hurry(float share) { m_hurry = share; } // of its speed: somebody who is followed waits at a crossing, or tires
    void end() { m_running = false; } // they slow down and stop
    bool arrived() const { return !m_rivals.empty() && m_rivals[0].finished; } // the first one is at the end
    void clear();
    bool present() const { return !m_rivals.empty(); }
    void update(const VehicleSystem& player, bool night, bool wet, float dt);
    int place() const;                   // of the player, from 1
    int count() const { return int(m_rivals.size()) + 1; }
    std::string name(int place) const;   // who drives at this place; empty: the player
    float gap(int place) const;          // m in front of the player, negative behind
    const std::vector<MovingCar>& cars() const { return m_drawn; }
    std::vector<DVec3> positions() const;
    struct Heard { // for the sound
        DVec3 position;
        Vec3 velocity;
        float speed, top;
        int cylinders;
    };
    std::vector<Heard> heard() const; // always in the same order
    std::string report() const;          // for tests

private:
    struct Point { // every 2 m
        double x, z;
        float rightX, rightZ;  // to the right, length 1
        float left, right;     // the part of the road that can be used, m to the right of the middle
        float best, bend;      // the fast line, m to the right of the middle; its curvature 1/m
    };
    struct Rival {
        std::string name, car;
        int model = 0, cylinders = 4, driver = -1;
        uint32_t number = 0; // for the picture
        Vec3 paint;
        float power = 5, pull = 6, top = 60;        // of the car: a = power / v, at most pull; m/s
        float courage = 8, brakes = 7;              // m/s2
        std::vector<float> speeds;                  // what this driver dares at every point
        float s = 0, v = 0, a = 0, side = 0, sideSpeed = 0, start = 0, patience = 0, avoid = 0;
        float base = 2.6f, half = 2.1f, wide = 0.9f, radius = 0.32f;
        DVec3 position;
        Vec3 forward{0, 0, -1}, up{0, 1, 0};
        float yaw = 0, spin = 0, steer = 0, lean = 0, dive = 0, height = 0;
        bool placed = false, finished = false, out = false;
        float time = 0; // of the finish, s
        uint32_t body = UINT32_MAX;
        bool free = false;
        float away = 0; // s since it was hit
        float stuck = 0, back = 0; // s without getting on; m it still drives backwards to get free
        MovingCar shown;
    };
    DVec3 at(float s, float side) const;
    Vec3 along(float s) const;
    float bestAt(float s) const;
    void drive(Rival& r, size_t number, float playerSide, float playerSpeed, bool wet, float dt);
    void settle(Rival& r, float dt);
    void find(DVec3 p, size_t& index, float& s, float& side) const;

    WorldManager* m_world = nullptr;
    const CarCatalogue* m_cars = nullptr;
    PhysicsWorld* m_physics = nullptr;
    std::vector<Point> m_line;
    std::vector<Rival> m_rivals;
    std::vector<MovingCar> m_drawn;
    bool m_running = false;
    float m_hurry = 1;
    float m_length = 0, m_clock = 0;
    size_t m_index = 0;
    float m_player = 0; // place of the player along the line
};

} // namespace gcs

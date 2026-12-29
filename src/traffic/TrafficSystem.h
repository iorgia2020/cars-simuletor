// The cars of other people: they follow the lanes of the real roads, keep their distance, stop at lights, give way, change lanes,
// and become ordinary rigid bodies when somebody hits them.
#pragma once
#include "core/Jobs.h"
#include "render/LightingSystem.h"
#include "traffic/RoadLanes.h"
#include "vehicle/VehicleSystem.h"
#include "world/PropSystem.h"
#include <deque>
#include <mutex>

namespace gcs {

struct TrafficReport { // for tests
    int cars = 0, waiting = 0, atRed = 0, hit = 0, overlaps = 0, ranRed = 0, offRoad = 0, lost = 0;
    float meanSpeed = 0;
    double kilometres = 0;
};

class TrafficSystem {
public:
    void init(Jobs& jobs, WorldManager& world);
    void destroy();
    void clear(); // after a jump to another place

    // density: 0 none .. 1 a lot. time: of the traffic lights. night: 0..1
    void update(DVec3 eye, Vec3 look, VehicleSystem* player, float density, float hour, double time, float night, bool rain, float dt);
    const std::vector<MovingCar>& cars() const { return m_drawn; }
    void collectLamps(const std::vector<MovingCar>& cars, DVec3 centre, DVec3 origin, std::vector<Lamp>& out) const; // head lamps of the nearest cars
    TrafficReport report() const;
    const RoadLanes* net() const { return m_net.get(); }
    std::vector<DVec3> people; // on the road: everybody stops for them. Set before update()
    struct Crashed { // was hit and stands still now
        uint32_t number;
        float rest = 0; // s
        const MovingCar* car = nullptr;
    };
    std::vector<Crashed> crashed() const;
    void doors(uint32_t number, float open); // of the driver
    bool resume(uint32_t number); // drives on, false: no lane is near
    struct Waiting { // stands behind the player
        uint32_t number;
        float time;
        DVec3 position;
    };
    std::vector<Waiting> waiting() const;

    struct Heard { // for the sound: cars close to the listener
        DVec3 position;
        Vec3 velocity;
        float speed = 0;
        bool horn = false;
        uint32_t number = 0;
    };
    std::vector<Heard> heard(DVec3 ear, float radius) const;

private:
    struct Car {
        uint32_t number = 0;
        int model = 0;
        Vec3 paint;
        float plate = 0;
        std::deque<LanePointer> path; // path[at] is under the front axle
        size_t at = 0;
        float s = 0, v = 0, a = 0;
        float shift = 0, shiftSpeed = 0, shiftGoal = 0; // to the right of the lane
        float hurry = 1, distance = 1.4f, power = 2;    // of the driver
        float v0() const { return path[at]->limit * hurry; } // the speed this driver likes here
        float wait = 0, blocked = 0, change = 0, spin = 0, steer = 0, lean = 0, dive = 0, honk = 0;
        int indicator = 0;
        bool allowed = false, red = false; // may drive through the next junction; stands at a red light
        // Its place, from the axles
        DVec3 position;
        Vec3 forward{0, 0, -1}, up{0, 1, 0}, velocity;
        float half = 2.1f, wide = 0.92f, base = 2.6f, overhang = 0.8f; // measures
        // As a body
        uint32_t body = UINT32_MAX;
        bool free = false; // was hit and moves by itself
        float rest = 0;    // stands still since then
        float age = 0;
        float slow = 0.6f, start = 0, mood = 0; // s until the driver notices that it goes on; counts it; place in the slow changes of the attention
        Vec3 slip;                  // comes back from the place of an accident to the lane
        float slipTurn = 0;
        MovingCar shown;
        // The next junction
        uint32_t node = 0;
        float toNode = 1e6f; // from the front bumper to the end of the lane
        size_t turn = 0;     // place of the way through it in the path, 0: none
    };
    struct Body { // everything a driver has to look out for
        DVec3 position;
        Vec3 forward, velocity;
        float half, wide;
        int car; // -1: the player
    };
    void refresh(DVec3 eye);
    void populate(DVec3 eye, Vec3 look, float density, float hour, float dt);
    bool place(DVec3 eye, Vec3 look, bool anywhere, float hour);
    void extend(Car& c, float metres);
    LanePlace ahead(const Car& c, float metres) const; // from the front axle, also behind it
    void findJunction(Car& c);
    void lights(Lane& lane); // is there a traffic light or a sign at the end of the lane?
    bool mayDrive(Car& c, int index, double time, float dt);
    float headway(const Car& c, int index, float& speed, bool& oncoming, float shift) const; // free way ahead
    void drive(Car& c, int index, double time, float dt);
    void changeLane(Car& c, int index, float gap, float speed);
    void settle(Car& c, float dt); // place and direction from the axles
    void remove(size_t i);

    Jobs* m_jobs = nullptr;
    WorldManager* m_world = nullptr;
    PhysicsWorld* m_physics = nullptr;
    std::shared_ptr<RoadLanes> m_net;
    std::mutex m_mutex;
    std::shared_ptr<RoadLanes> m_next;
    bool m_loading = false;
    std::vector<std::pair<LanePointer, float>> m_places; // lanes and the sum of their weights
    float m_placesHour = -1;
    std::vector<Car> m_cars;
    std::vector<Body> m_bodies;
    std::unordered_map<uint32_t, std::vector<int>> m_near; // cars by junction
    std::vector<MovingCar> m_drawn;
    Random m_random{77};
    uint32_t m_number = 0;
    float m_fill = 0, m_night = 0;
    bool m_fresh = true, m_rain = false;
    DVec3 m_player;
    int m_ranRed = 0, m_lost = 0;
    double m_way = 0;
};

} // namespace gcs

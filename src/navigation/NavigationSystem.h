// The way to a place along the real roads: the line on the map, the next turn, the distance that is left
#pragma once
#include "core/Jobs.h"
#include "core/Math.h"
#include "world/MapFile.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace gcs {

struct Turn {
    float at = 0;      // m from the start of the route
    float angle = 0;   // radians, positive to the right
    bool roundabout = false;
    std::string street; // where it leads
};

struct Route {
    struct Point {
        double x, z;
    };
    std::vector<Point> points;
    std::vector<float> along; // m from the start, of every point
    std::vector<uint8_t> limit;   // km/h, at every point
    std::vector<uint8_t> covered; // 1: on a bridge, in a tunnel or at the side of a junction
    std::vector<Turn> turns;
    float length = 0, time = 0; // m; s for a calm driver
    Point end{};
    float direction = 0;  // of the road at the start
    bool found = false;
};

// Finds a way. Works on any thread. target is moved to the nearest road.
Route findRoute(const MapFile& map, double x, double z, double targetX, double targetZ);

// Number of the group of roads that a crossing belongs to: roads of the same number are joined, without a ferry. Made at the first call
const std::vector<uint32_t>& roadGroups(const MapFile& map);

class NavigationSystem {
public:
    void init(Jobs& jobs, const MapFile& map) { m_jobs = &jobs, m_map = &map; }
    void go(double x, double z, const std::string& name); // calculates in the background
    void take(std::shared_ptr<const Route> route, const std::string& name); // a way that is known already
    void stop();
    bool active() const { return m_active; }
    bool searching() const { return m_active && !m_route; }
    bool failed() const { return m_failed; }
    void update(DVec3 car, float dt);
    void jump(float at) { m_at = at, m_segment = 0; if (m_route) while (m_segment + 2 < m_route->along.size() && m_route->along[m_segment + 1] < at) m_segment++; } // the car was put further along the way
    void stay(bool on) { m_stay = on; } // races: always the same way, never a new one

    const Route* route() const { return m_route.get(); }
    const std::shared_ptr<const Route>& shared() const { return m_route; } // for those who keep it longer than this moment: another way may take its place at any time
    const std::string& name() const { return m_name; }
    float driven() const { return m_at; }                                       // m along the route
    float left() const { return m_route ? std::max(m_route->length - m_at, 0.0f) : 0; }
    float beside() const { return m_beside; }                                   // m from the line
    const Turn* next() const;                                                   // the next turn
    float toTurn() const { const Turn* t = next(); return t ? t->at - m_at : 0; }

private:
    struct Search {
        std::mutex mutex;
        std::shared_ptr<Route> result;
    };
    void search(DVec3 from);
    Jobs* m_jobs = nullptr;
    const MapFile* m_map = nullptr;
    bool m_active = false, m_failed = false, m_stay = false;
    double m_x = 0, m_z = 0;
    std::string m_name;
    std::shared_ptr<const Route> m_route;
    std::shared_ptr<Search> m_search;
    size_t m_segment = 0;
    float m_at = 0, m_beside = 0, m_lost = 0;
    bool m_wanted = false;
};

} // namespace gcs

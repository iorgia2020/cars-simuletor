// Drives along the real road by itself. Only for automated tests and videos (script command "follow"), not a feature of the game.
#pragma once
#include "navigation/NavigationSystem.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

class TestDriver {
public:
    // From the car's place along the road in the direction it points. limit: km/h, bend: sideways acceleration in m/s2
    bool start(const WorldManager& map, const VehicleSystem& car, float limit, float bend, float kilometres);
    bool start(const gr::Core& map, const Route& route, const VehicleSystem& car, float limit, float bend); // along a way of the navigation
    void stop() { m_points.clear(); }
    bool active() const { return !m_points.empty(); }
    DriverInput drive(const VehicleSystem& car, float dt);
    float worst() const { return m_worst; } // largest distance from the wanted line, m
    float driven() const { return m_at * 2.0f; }

private:
    struct Point {
        double x, z;
        float speed;
        float cap = 1e3f;
    };
    struct Raw { // middle of the road and how far to the right of it to drive
        double x, z;
        float offset;
        float cap = 1e3f; // m/s, limit of the road
    };
    bool prepare(const std::vector<Raw>& raw, DVec3 car, float limit, float bend);
    std::vector<Point> m_points; // every 2 m
    size_t m_at = 0;
    float m_worst = 0, m_sum = 0, m_stuck = 0, m_back = 0; // seconds: stands although it wants to drive; goes backwards
};

} // namespace gcs

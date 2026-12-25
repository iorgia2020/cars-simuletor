// Drives along the real road by itself. Only for automated tests and videos (script command "follow"), not a feature of the game.
#pragma once
#include "vehicle/VehicleSystem.h"

namespace gcs {

class TestDriver {
public:
    // From the car's place along the road in the direction it points. limit: km/h, bend: sideways acceleration in m/s2
    bool start(const WorldManager& map, const VehicleSystem& car, float limit, float bend, float kilometres);
    void stop() { m_points.clear(); }
    bool active() const { return !m_points.empty(); }
    DriverInput drive(const VehicleSystem& car, float dt);
    float worst() const { return m_worst; } // largest distance from the wanted line, m
    float driven() const { return m_at * 2.0f; }

private:
    struct Point {
        double x, z;
        float speed;
    };
    std::vector<Point> m_points; // every 2 m
    size_t m_at = 0;
    float m_worst = 0, m_sum = 0;
};

} // namespace gcs

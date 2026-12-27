// Long ways in a short time: the player drives the beginning, the end and some parts in between with real speed;
// the rest of the way passes while the picture is dark. The map itself stays as large as Greece is.
#pragma once
#include "navigation/NavigationSystem.h"

namespace gcs {

class Journey {
public:
    static constexpr float kMinutes = 9;   // of play for the longest way, with everything
    struct Leg {
        float from = 0, to = 0; // m along the route
    };
    void plan(const std::shared_ptr<const Route>& route, float at);
    void clear() { m_legs.clear(), m_route.reset(); }
    bool active() const { return m_legs.size() > 1; }
    bool of(const Route* route) const { return route && route == m_route.get(); }
    // The car is at this place of the route: number of the leg that begins now, -1: goes on driving
    int due(float at) const;
    const std::vector<Leg>& legs() const { return m_legs; }
    float minutes() const { return m_minutes; } // of driving that is expected
    static float speed(const Route& route, size_t point); // m/s that a calm driver has there

private:
    std::shared_ptr<const Route> m_route; // kept, so that no other one can lie at its place in memory
    std::vector<Leg> m_legs;
    float m_minutes = 0;
};

} // namespace gcs

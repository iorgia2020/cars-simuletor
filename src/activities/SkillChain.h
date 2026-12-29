// Points for good (or mad) driving: drifts, near misses, overtaking, jumps, speed. What follows within some seconds adds up to a combo
#pragma once
#include "core/Math.h"
#include <map>
#include <string>
#include <vector>

namespace gcs {

class DriverLog;

struct DrivingNow { // of this frame
    DVec3 place;
    Vec3 forward{0, 0, -1}, velocity; // of the car
    float speed = 0, sideways = 0;    // m/s forwards, to the right
    int wheels = 4;                   // on the ground
    bool upright = true, dirt = false;
    float hit = 0;                    // m/s, of a collision in this frame
    float limit = 50;                 // km/h
    float half = 2.2f, wide = 0.95f;  // half of the length and the width of the car
    struct Other {
        uint32_t number;
        DVec3 place;
        Vec3 velocity;
    };
    std::vector<Other> others; // cars close by
};

class SkillChain {
public:
    void update(const DrivingNow& now, DriverLog& log, float dt);
    void reset(); // after a jump to another place: nothing is counted
    void loose() { m_points = 0, m_factor = 1, m_rest = 0, m_lines.clear(); }

    bool open() const { return m_points > 0; }
    float points() const { return m_points; }
    float factor() const { return m_factor; }
    double total = 0; // all that was counted since the start of the game
    float rest() const { return saturate(m_rest / kWait); } // until it is counted, 1 .. 0
    float drift() const { return m_drift; }                 // points of the drift that goes on
    struct Line {
        std::string text;
        float points, age;
    };
    const std::vector<Line>& lines() const { return m_lines; } // the newest last
    struct Counted {
        float points = 0, xp = 0, age = 100;
        bool lost = false;
    };
    const Counted& last() const { return m_last; }
    static constexpr float kWait = 3.2f, kMostFactor = 6;

private:
    void add(const std::string& what, float points, float factor);
    void bank(DriverLog& log);
    struct Seen {
        float ahead = 0, side = 0, age = 0, quiet = 0;
        bool fresh = true;
    };
    std::map<uint32_t, Seen> m_seen;
    struct Waiting { // counts when nothing was hit
        std::string text;
        float points, wait;
        bool miss;
    };
    std::vector<Waiting> m_waiting;
    std::vector<Line> m_lines;
    Counted m_last;
    float m_points = 0, m_factor = 1, m_rest = 0;
    float m_drift = 0, m_driftRest = 0, m_driftTime = 0;
    float m_air = 0, m_way = 0, m_fast = 0, m_fastPoints = 0;
    float m_shock = 0;
};

} // namespace gcs

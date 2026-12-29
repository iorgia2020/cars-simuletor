// The lanes of all roads around the player, as other drivers see them. Made from the road graph of the map on a worker thread.
#pragma once
#include "core/Math.h"
#include "world/map/CellBuilder.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace gcs {

struct LanePlace {
    DVec3 position;
    Vec3 forward{0, 0, -1};
};

struct Lane { // middle line of one lane between two junctions, or the way through a junction
    uint32_t edge = 0, from = 0, to = 0; // road and its junctions, in the direction of travel
    bool back = false;                   // against the drawn direction of the road
    bool turning = false;                // through a junction (`to`)
    int number = 0, count = 1;           // 0: the right one
    int roadClass = 0;
    uint32_t flags = 0;
    float width = 3, limit = 14;         // m, m/s
    double x = 0, z = 0;
    std::vector<Vec3> points; // relative to x, z
    std::vector<float> along, speed; // metres from the start; speed at which a bend is comfortable
    float length = 0;
    float angle = 0; // of a turn, positive to the right

    // Found out later on the main thread, when the square of the map with the junction is loaded
    int signal = -1;  // -1 not known yet, 0 none, 1 lights for roads from west to east, 2 from north to south
    bool giveWay = false;
    float stop = 0;   // place of the stop line

    LanePlace at(float s) const;
    void finish(); // lengths and speeds from the points
};
using LanePointer = std::shared_ptr<Lane>;

// Middle of the right lane, metres to the right of the middle of the road seen in the direction of travel. back: against the drawn direction
float rightLane(const gr::Edge& road, bool back);

class RoadLanes {
public:
    struct Arm { // a road at a junction
        int road;
        bool start; // of the road
    };
    struct Road {
        gr::Edge edge;
        std::vector<LanePointer> lanes[2]; // forward, back
    };
    double x = 0, z = 0;
    float radius = 0;
    std::vector<Road> roads;
    std::unordered_map<uint32_t, int> numbers; // of the roads by their number on the map
    std::unordered_map<uint32_t, std::vector<Arm>> arms; // by junction
    std::unordered_map<uint32_t, std::vector<Arm>> ways; // the same, with the streets that are only for people: those have no lanes

    static std::shared_ptr<RoadLanes> load(const gr::Core& map, double x, double z, float radius);
    // Where a driver can go from the end of a lane: the lane and how likely
    struct Exit {
        const Road* road;
        bool back;
        float angle, weight;
    };
    std::vector<Exit> exits(const Lane& lane) const;
    static LanePointer turn(const Lane& a, const Lane& b);
    static bool cross(const Lane& a, const Lane& b, float fromB); // do two ways through a junction touch, from this place of b on?
};

} // namespace gcs

#pragma once
#include "world/map/MapCore.h"

namespace gr {
enum {
    I_LAMP = 1,
    I_LAMP_BIG,
    I_SIGNAL,
    I_STOP,
    I_YIELD,
    I_BUS,
    I_PYLON,
    I_SOLAR,
    I_TANK,
    I_ANT,
    I_LIMIT,
    I_CURVE,
    I_BENCH,
    I_BIN,
    I_CROSS,
    I_HEATER,
    I_KIOSK,
    I_PARKED,
    I_KMPOST,
    I_LANTERN, // see Athens.cpp
    I_TROLLEY,
    I_FISHBOAT,
    I_YACHT,
    I_AC,
    I_SAILBOAT,
    I_FUEL,
    I_TOTEM,
    I_WIND, // turbine
    I_LIGHTHOUSE,
    I_TOLL_BOOTH = 32,
    I_TOLL_ARM, // the bar goes up when the car comes, see shaders/prop.hlsl
    I_TOLL_CUSHION,
    I_TOLL_LIGHT,
    I_RIO, // 36 to 39: pylons of the Rio - Antirrio bridge
    I_OLIVE = 40,
    I_PINE,
    I_CYPRESS,
    I_FIR,
    I_PLANE,
    I_OAK,
    I_PALM,
    I_OLEANDER,
    I_SHRUB,
    I_MAQUIS,
    I_CITRUS,
    I_VINE,
    I_ROCK,
    I_REED,
    I_FORESTB,
    I_FORESTC,
    I_OLIVEFAR,
    I_WHEAT,
    I_POPLAR,
    I_TAMARISK,
    I_BOX = 80,
    I_BOLLARD = 90, // see Athens.cpp and PropSystem::slot
    I_CABINET,
    I_PLANTER,
    I_CAFE,
    I_LITTER,
    I_HANGLAMP,
    I_STATUE,
    I_WOODPOLE,
    I_BOUGAINVILLEA,
    I_UMBRELLA, // of straw, with two beds
    I_TAVERNA,  // a table with a cloth and four chairs of blue wood
    I_POTS
};

struct Cell2 : Cell {
    struct Front { // a wall on the street, from left to right seen from inside
        V2 a, b;
        float ground;
        int style, number;
        bool shop;
    };
    std::vector<Front> fronts;
    std::vector<float> glow; /* lit shop fronts at night */
    std::vector<float> bumps;
    std::vector<float> tolls; // every station: x, y, z, direction of the traffic x z, half width, 1 main station
    std::vector<uint8_t> solid, mat;
    std::vector<float> raise, sd;
    std::vector<uint8_t> cover; // kinds of squares, lawns, parks on the same points (see BldTile::Area); empty: none here
    std::vector<std::array<float, 4>> zebras; // crossings: place and direction of the road, the lines between lanes stop there
    int region = 0;             // of the country: 1 Attica, 2 Cyclades, 3 Dodecanese ...
    std::vector<float> z; // heights with a border of latm points around the cell, NAN where the ground is open
    int latm = 0, latn = 0;
    float st = 2;
    bool built(V3 p) const { // is there a house?
        int i = (int)std::floor(p.x / st + latm + .5f), j = (int)std::floor(p.z / st + latm + .5f);
        return solid.size() && i >= 0 && j >= 0 && i < latn && j < latn && solid[(size_t)(j * latn + i)];
    }
};

struct Houses { // the footprints of the houses around a square: roads, posts and trees keep out of them
    struct Wall {
        V2 a, b;
    };
    struct House {
        float x0, z0, x1, z1;
        int first, count; // walls
    };
    std::vector<Wall> walls;
    std::vector<House> houses;

    void load(const Core* core, int ox, int oz, float from, float to); // both axes, metres from the origin
    bool inside(float x, float z) const;
    float distance(float x, float z, float reach) const;                                                 // to the next wall, not more than `reach`; negative inside of a house
    void around(float x, float z, float reach, const std::function<void(const Wall&)>& each) const; // walls near a place

private:
    std::vector<std::vector<int>> cells, homes; // walls and houses in every cell of a grid
    float lo = 0;
    int n = 0;
};

struct Lot { // a parking area near the square, metres from its corner
    std::vector<V2> p;
    float x0, z0, x1, z1;
    bool loose;    // gravel
    int bays;      // 1 across the lane, 2 along it, 3 slanting
    int edge;      // its entry in the list of roads: the ground of the area is drawn like a road
    uint32_t seed; // the same in every square
    float distance(float x, float z) const; // to the border, negative inside
};
std::vector<Lot> lots_near(const Core* core, int ox, int oz, float from, float to, std::vector<Edge>& E);

struct Station { // a petrol station with room for its roof
    uint32_t point; // in the list of the tile
    int tile, edge;
    V3 q, n; // middle of the roof, direction away from the road
    float yaw, away;
    float distance(float x, float z) const; // to the border of its asphalt
};

struct Lat {
    int ox, oz, N, m;
    float st;
    std::vector<float> dem, wsd, lvl, z, sd, raw, lat, jn, al;
    std::vector<float> deck; /* height of a bridge overhead, else 1e9 */
    std::vector<float> side; // distance to the border of a bridge at the same height, 9: none
    std::vector<int> ne;
    std::vector<uint8_t> hole, flat; // hole: 1 nothing here (inside of a tunnel), 2 under the end of a bridge, 4 mouth of a tunnel
    std::unordered_map<int, float> lid; // for the mouths: height of the ground above them
    bool open(int p, int q, int r) const; // no ground between these three points of the grid
    float top(int k) const { auto i = lid.find(k); return i == lid.end() ? z[k] : i->second; }
    Houses houses;
    std::vector<Lot> lots;
    std::vector<Station> stations;
    std::vector<const Venue*> venues; // dealers and workshops that touch these squares
    std::vector<const Site*> sites;   // real buildings with their own model
    struct Ground { // a square, a lawn, a sports ground: metres from the corner of the square of the map
        std::vector<V2> p;
        float x0, z0, x1, z1, area, y; // y: height of a sports ground
        int kind;                      // see BldTile::Area
    };
    std::vector<Ground> grounds;  // the large ones first
    std::vector<uint8_t> cover;   // what lies on every point of the grid: kind of the ground, 0: as the land is
    void lay_grounds(const Core* core, int size);
    int covered(float x, float z) const { // kind of the ground at a place
        const int i = (int)std::floor(x / st + m + .5f), j = (int)std::floor(z / st + m + .5f);
        return cover.empty() || i < 0 || j < 0 || i >= N || j >= N ? 0 : cover[(size_t)(j * N + i)];
    }
    int apron = -1; // entry in the list of roads that stands for the ground of petrol stations
    void fill(const Core* core, int ox, int oz, int size, float step, int margin, const std::vector<Edge>& E, bool fine);
    V3 normal(int i, int j) const;
    float bil(const std::vector<float>& f, float x, float y) const;
    bool under(float x, float z, float y, float height) const; // does something this high, standing at y, touch a bridge?
};

// Width of the pavement beside a road; lat: metres to the right of its middle
inline float walk(const Edge& g, float lat) { return g.sides & (lat >= 0 ? 1 : 2) ? g.pave : 0; }
// What lies between the two carriageways of a street: see Edge::median. Always to the left of the traffic
inline int median(const Edge& g, float lat) { return (g.fl & F_ONEWAY) && g.cls != MOTORWAY && (lat < 0) != bool(g.fl & F_REVERSE) ? g.median : 0; }
constexpr float kIsland = 6.5f; // m, islands up to this width are slabs with straight kerbs
inline bool raised_median(const Edge& g, float lat) { return median(g, lat) == 3; } // the narrow ones are two kerbs, see median_kerbs
inline int parking(const Edge& e) { return e.cls > RESID || e.fl & (F_ROUND | F_BRIDGE | F_TUNNEL | F_UNPAVED | F_LINK) ? 0 : e.park; } // kerbs with parked cars: 1 right, 2 left of the drawn direction

struct LanePlan { // where the lanes of a road lie, metres to the right of its middle
    int n[2] = {0, 0};      // lanes along the drawn direction and against it; none: one lane for both
    float edge[2] = {0, 0}; // left and right border of all lanes
    float middle = 0;       // between the two directions
    float width = 3;
    float centre(int way, int k) const { return way ? edge[0] + width * (k + .5f) : edge[1] - width * (k + .5f); } // k: 0 is the right lane seen in the direction of travel
};
inline LanePlan lane_plan(const Edge& e) {
    static const float WIDE[8] = {3.75f, 3.6f, 3.5f, 3.3f, 3.05f, 2.6f, 2.6f, 2.4f};
    LanePlan p;
    const int parked = parking(e);
    const float left = -e.hw + (parked & 2 ? 1.95f : 0), right = e.hw - (parked & 1 ? 1.95f : 0), room = right - left;
    const bool urban = e.fl & F_URBAN, link = e.fl & F_LINK;
    if (e.fl & F_ONEWAY) {
        const int way = e.fl & F_REVERSE ? 1 : 0, n = std::max<int>(1, way ? e.lb : e.lf);
        float inner = 0; // on the left of the traffic
        if (e.cls == MOTORWAY && !link && e.hw > 3) {
            inner = .8f;
            p.width = std::min(3.75f, (room - 1.3f) / n);
        } else if (e.cls <= TRUNK && !urban) {
            p.width = std::min(e.cls ? 3.6f : 3.75f, (room - .7f) / n);
            inner = link ? (room - p.width * n) * .5f : std::min(.5f, (room - p.width * n) * .5f);
        } else {
            p.width = std::min(room / n, n == 1 ? 9.f : 4.1f);
            inner = (room - p.width * n) * .5f;
        }
        p.n[way] = n;
        p.edge[way] = way ? right - inner : left + inner;
        p.edge[1 - way] = way ? p.edge[1] - p.width * n : p.edge[0] + p.width * n;
        p.middle = p.edge[way];
        return p;
    }
    const int n = e.lf + e.lb;
    const float border = n && !urban ? std::max(.15f, (room - n * WIDE[std::min<int>(e.cls, 7)]) * .5f) : .1f;
    p.edge[0] = left + border;
    p.edge[1] = right - border;
    p.n[0] = e.lf;
    p.n[1] = e.lb;
    p.width = (p.edge[1] - p.edge[0]) / std::max(n, 1);
    p.middle = n ? p.edge[0] + p.width * e.lb : (left + right) * .5f;
    return p;
}

// Where one road goes on as another one with a different slope: a round transition instead of a kink. Changes the heights near the ends of the roads.
void ease_nodes(std::vector<Edge>& E);
// Would a car that stands at q along d be on another road than its own one? Then nobody could turn in there.
bool on_other_road(const std::vector<Edge>& E, int own, V3 q, V3 d, float margin);

// What the measured heights (every 30 m) cannot know: ridges, gullies and ledges of rock. steep: rise per metre of the smooth ground, grid: metres between two points
float crag(double x, double z, float y, float steep, float grid);
void add_inst(Cell& c, int k, V3 p, float yaw, float sx, float sy, float sz, float a = 0, float b = 0, float d = 0, float e = 0);
bool covers(const Edge& e, float x, float z, float more); // is this place on the road, or up to so many metres beside it?
// Paint on the ground: cut along the triangles of the surface, so that it follows them everywhere. corners in order, their heights do not matter
void lay(Mesh& m, const Lat& L, V3 a, V3 b, V3 c, V3 d, const uint8_t* col, float u0, float v0, float u1, float v1, float lift = .009f, float kind = 0);
void qd(Mesh& m, V3 a, V3 b, V3 c, V3 d, const uint8_t* col, float u0, float v0, float u1, float v1, float mat = 0, float mat2 = 0);
void boxm(Mesh& m, V3 c, V3 X, V3 Y, V3 Z, const uint8_t* col, float mat, int skip);
void surface(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void furniture(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void parking_areas(Cell2& c, const Lat& L, const std::vector<Edge>& E);
void clear_venues(Cell2& c, const Lat& L); // nothing else stands on their lots
void clear_sites(Cell2& c, const Core* core);
void retaining_walls(Cell2& c, const Lat& L, const std::vector<Edge>& E);
void tidy_walls(Cell2& c, const Lat& L, const std::vector<Edge>& E);
void tidy_things(Cell2& c, const Lat& L, const std::vector<Edge>& E);
void median_kerbs(Cell2& c, const Lat& L, const std::vector<Edge>& E); // between two carriageways that are close to each other
void sports(Cell2& c, const Lat& L); // lines, goals and baskets
void athens(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E); // railings, trolley wires, harbours
void country_roads(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E); // poles with wires
void street_life(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E);
bool old_lamps(const Cell2& c, const Edge& e);
bool hanging_lamps(const Cell2& c, const Core* core, const Edge& e); // they hang from cables across the street
void lines(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod); // walls, fences, steps
void find_stations(const Core* core, Lat& L, const std::vector<Edge>& E, int size);
void landmarks(Cell2& c);
void toll_station(Cell2& c, const Lat& L, const std::vector<Edge>& E, int ei, V3 p, V3 f);
void parked_car(Cell2& c, const Lat& L, V3 q, V3 forward, uint32_t h);
int near_edge(const std::vector<Edge>& E, float x, float z, float& d, V3& dir, float& lat, int maxc);
void buildings(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void scatter(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void points(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void distant(Cell2& c, const Core* core, int lod, int ci, int cj, int flags);
} // namespace gr

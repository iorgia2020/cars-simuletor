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
    I_FAL,
    I_FWD,
    I_FDOOR,
    I_FSHOP,
    I_AC,
    I_FROLL,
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
    I_BOX = 80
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
    int apron = -1; // entry in the list of roads that stands for the ground of petrol stations
    void fill(const Core* core, int ox, int oz, int size, float step, int margin, const std::vector<Edge>& E, bool fine);
    V3 normal(int i, int j) const;
    float bil(const std::vector<float>& f, float x, float y) const;
    bool under(float x, float z, float y, float height) const; // does something this high, standing at y, touch a bridge?
};

inline float walk(const Edge& g) {
    if (!(g.fl & F_URBAN) || g.fl & (F_UNPAVED | F_DRIVE) || g.cls == MOTORWAY || g.cls >= LIVING) return 0;
    return g.cls <= SECONDARY ? 2.6f : (g.cls == TERTIARY ? 2.0f : (g.hw < 2.2f ? .7f : 1.5f));
}

inline int parking(const Edge& e) { // which kerbs have parked cars: 1 = right of the drawn direction, 2 = left
    if (!(e.fl & F_URBAN) || e.cls < SECONDARY || e.cls > RESID || e.fl & (F_ROUND | F_BRIDGE | F_TUNNEL | F_UNPAVED | F_LINK)) return 0;
    float w = e.hw * 2;
    uint32_t h = hash(e.id ^ 0xabcu);
    bool one = e.fl & F_ONEWAY;
    float need = one ? (e.cls == RESID ? 2.75f : 3.2f) : (e.cls == RESID ? 3.95f : 6.0f);
    if (e.cls == SECONDARY && (h & 24)) return 0;
    if (w - 3.9f >= need) return 3;
    if (w - 1.95f >= need) return h & 32 ? 1 : 2;
    return 0;
}

// Where one road goes on as another one with a different slope: a round transition instead of a kink. Changes the heights near the ends of the roads.
void ease_nodes(std::vector<Edge>& E);
// Would a car that stands at q along d be on another road than its own one? Then nobody could turn in there.
bool on_other_road(const std::vector<Edge>& E, int own, V3 q, V3 d, float margin);

void add_inst(Cell& c, int k, V3 p, float yaw, float sx, float sy, float sz, float a = 0, float b = 0, float d = 0, float e = 0);
void qd(Mesh& m, V3 a, V3 b, V3 c, V3 d, const uint8_t* col, float u0, float v0, float u1, float v1, float mat = 0, float mat2 = 0);
void boxm(Mesh& m, V3 c, V3 X, V3 Y, V3 Z, const uint8_t* col, float mat, int skip);
void surface(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void furniture(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod);
void parking_areas(Cell2& c, const Lat& L, const std::vector<Edge>& E);
void clear_venues(Cell2& c, const Lat& L); // nothing else stands on their lots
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

// Greece map core: pack reader, terrain function, road surface builder, routing. No engine dependencies.
#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <memory>
#include <mutex>
#include <functional>
#include <unordered_map>
#include <cmath>
#include <algorithm>
#include <list>
#include <cstring>
#include <atomic>

namespace gr {
typedef std::vector<uint8_t> Bytes;

struct V2 {
    float x, y;
};

struct V3 {
    float x, y, z;
};

inline V3 operator+(V3 a, V3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

inline V3 operator-(V3 a, V3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline V3 operator*(V3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}

inline float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float len(V3 a) {
    return std::sqrt(dot(a, a));
}

inline V3 norm(V3 a) {
    float l = len(a);
    return l > 1e-9f ? a * (1.f / l) : V3{0, 1, 0};
}

inline float clampf(float v, float a, float b) {
    return v < a ? a : (v > b ? b : v);
}

inline float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}

inline float mixf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline uint32_t hash(uint32_t a) {
    a ^= a >> 16;
    a *= 0x7feb352dU;
    a ^= a >> 15;
    a *= 0x846ca68bU;
    a ^= a >> 16;
    return a;
}

inline uint32_t hash2(int32_t a, int32_t b) {
    return hash((uint32_t)a * 0x9E3779B1U ^ hash((uint32_t)b + 0x85EBCA6BU));
}

inline float rnd(uint32_t& s) {
    s = hash(s + 0x9E3779B9U);
    return (s >> 8) * (1.f / 16777216.f);
}

static const int T = 2048, NI = 456, NJ = 392, I0 = -200, J0 = -192;

enum { MOTORWAY, TRUNK, PRIMARY, SECONDARY, TERTIARY, UNCLASS, RESID, LIVING, SERVICE, TRACK, PEDES, RUNWAY };

enum {
    F_BRIDGE = 1,
    F_TUNNEL = 2,
    F_LINK = 4,
    F_UNPAVED = 8,
    F_ROUND = 16,
    F_PRIVATE = 32,
    F_STONES = 64,
    F_COVER = 128,
    F_DRIVE = 256,
    F_URBAN = 512,
    F_PAVED = 1024,
    F_ONEWAY = 2048,
    F_REVERSE = 4096,
    F_SPLIT = 8192,
    F_TOLL = 16384 // the lanes in front of a toll station
};

struct TileRef {
    uint64_t off[7];
    uint32_t cl[7], ul[7];
    bool have = false;
};

struct RoadTile {
    uint32_t first = 0, n = 0;
    std::vector<uint32_t> off;
    std::vector<int32_t> xz;
    std::vector<int32_t> y;
    std::vector<uint8_t> w;
    std::vector<uint8_t> lanes, walk, state, surf; // of every road, see Edge; empty in maps before 0.8.2
    struct Turn { // where the lanes of a road go at its end (back: at its start)
        uint32_t road;
        bool back;
        uint8_t n, way[8];
    };
    std::vector<Turn> turns;
}; // dm, 2 cm, dm

struct BldTile {
    uint32_t n = 0;
    std::vector<uint32_t> off;
    std::vector<int16_t> xz;
    std::vector<uint8_t> fl, use, roof, tint;
    std::vector<float> hm;
    struct Paint { // a house whose colours are known; 0 0 0: not this one
        uint32_t house;
        uint8_t wall[3], roof[3];
    };
    std::vector<Paint> paint;
    std::vector<float> box;
    struct Area { // a parking area, metres from the corner of the tile
        std::vector<V2> p;
        bool loose; // gravel
        int bays;   // 1 across the lane, 2 along it, 3 slanting
        int kind;   // 12, 13 parking area; ground of towns: 14 slabs 15 marble 16 cobbles 17 lawn 18 beaten earth 19 park 21 football 22 courts 23 tennis
    };
    std::vector<Area> areas;
}; // 0.2 m units

struct PtTile {
    uint32_t n = 0;
    std::vector<uint8_t> kind;
    std::vector<uint16_t> x, z;
    std::vector<uint32_t> name;
    std::vector<uint8_t> par;
    struct Line { // a wall, a fence, steps: metres from the corner of the tile
        int kind;   // 1 wall 2 dry stone 3 retaining wall 4 railing 5 wire fence 6 hedge 7 steps 8 footpath 9 wall of a castle 12 wooden fence
        float h, w; // height and width, 0: not known
        std::vector<V2> p;
    };
    std::vector<Line> lines;
};

struct Tile {
    int i, j;
    bool land = false;
    uint8_t style = 0;
    std::vector<int16_t> dem;
    std::vector<int8_t> sdf;
    std::vector<uint8_t> cls;
    std::shared_ptr<RoadTile> roads;
    std::shared_ptr<BldTile> blds;
    std::shared_ptr<PtTile> pts;
    std::atomic<uint64_t> used{0};
};

typedef std::shared_ptr<Tile> TileP;

struct Edge {
    uint32_t id, a, b;
    uint8_t cls;
    uint16_t fl;
    int8_t lev;
    float hw;
    float wa = 0, wb = 0; // half width at both ends: where a wider road goes on, the borders meet
    // From the real road (OpenStreetMap)
    uint8_t lf = 1, lb = 1;       // lanes along the drawn direction and against it; none: one lane for everybody
    uint8_t sides = 3, park = 0;  // 1 right, 2 left of the drawn direction: pavement, parked cars
    uint8_t median = 0;           // between the two carriageways: 0 no other one, 1 a kerb, 2 a strip of 1.3 to 3 m, 3 a wide one
    uint8_t surf = 0, smooth = 0; // 1 asphalt 2 concrete 3 paving stones 4 cobbles 5 gravel 6 compacted 7 earth 8 sand 9 grass; 1 excellent ... 8 impassable
    bool lit = false, unlit = false, bare = false, bus = false; // lamps, surely none, no lines, bus lane on the right
    float pave = 0;               // width of the pavement
    uint8_t turns[2][8] = {}, turnLanes[2] = {}; // from left to right: 1 left 2 straight 4 right 8, 16 slightly 32, 64 the lane ends towards the left, right 128 back
    std::vector<V3> p;
    std::vector<float> s;
    float x0, z0, x1, z1;
    float len_ = 0;
    bool flatA = false, flatB = false;
    struct Joint { // at both ends: the slope of the junction, which this road takes over
        bool on = false;
        float gx = 0, gz = 0; // rise per metre to the east and to the south
        float full = 0, fade = 0; // m from the node: completely, and until it is gone
    } joint[2];
    float half(float along) const {
        float t = std::min(10.f, len_ * .5f);
        if (t < .1f) return hw;
        if (along < t) return wa + (hw - wa) * std::max(along, 0.f) / t;
        if (along > len_ - t) return wb + (hw - wb) * std::max(len_ - along, 0.f) / t;
        return hw;
    }
}; // relative to the cell origin

struct Mesh {
    std::vector<float> v, n, uv, uv2;
    std::vector<uint8_t> c;
    std::vector<float> cu;
    std::vector<int32_t> i;

    size_t nv() const { return v.size() / 3; }
};

struct Inst {
    std::vector<float> t;
}; // 12 floats transform + 4 custom

struct Cell { // everything one map cell needs, relative to its origin
    int ox, oz, size, step, n;
    std::vector<float> h;
    std::vector<float> hf;
    std::vector<int8_t> dbg;
    Mesh ground, road, mark, deck, wall, roof, detail, water, rail;
    std::vector<V3> lids; // four corners each: slabs over the mouths of tunnels, see retaining_walls
    std::unordered_map<int, Inst> inst;
    std::vector<float> col;
    std::vector<float> cbox;

    struct Lab {
        V3 p;
        float yaw;
        uint32_t name;
        int kind;
        float wide = 0; // of the band above a shop window, 0: as wide as the text needs
    };

    std::vector<Lab> labs;
    float ymin = 1e9, ymax = -1e9;
    std::vector<float> lights;
    std::vector<float> sig;
};

struct Venue { // a building that can be entered: 1 car dealer, 2 workshop. Its lot is kept free: see src/world/map/Venues.cpp
    int kind;
    double x, z; // middle of the building
    float yaw, y; // its front, +z, looks to the road
    std::string name;
    float half() const { return kind == 1 ? 13.f : 9.f; }
    float deep() const { return kind == 1 ? 15.f : 13.f; }
    float yard() const { return kind == 1 ? 13.f : 12.f; }
    // distance to the border of the lot, negative inside; more: metres that are added towards the road
    float distance(double px, double pz, float more = 0) const {
        float s = std::sin(yaw), c = std::cos(yaw), wx = (float)(px - x), wz = (float)(pz - z), a = std::fabs(wx * c - wz * s) - half(), lz = wx * s + wz * c, b = std::max(-lz - deep() * .5f, lz - deep() * .5f - yard() - more);
        return std::hypot(std::max(a, 0.f), std::max(b, 0.f)) + std::min(std::max(a, b), 0.f);
    }
};

struct Site { // the ground of a real building or sight with a model of its own: src/world/Landmarks.cpp
    double x, z;          // its corners are metres from here
    std::vector<V2> p;
    float x0, z0, x1, z1; // around it
    float y, blend;       // height of the level ground, metres until it goes over into the land
    bool alone, level;    // no other house stands here; the ground is made level
    float distance(double px, double pz) const; // to the border, negative inside
};

struct Core {
    std::vector<Site> sites;
    std::unordered_multimap<int64_t, int> siteSquares; // by all squares of 256 m that they touch
    void add_site(Site s);
    void sites_near(double x0, double z0, double x1, double z1, std::vector<const Site*>& out) const;
    bool on_site(double x, double z, float margin = 0) const {
        auto r = siteSquares.equal_range(venueKey(x, z));
        for (auto q = r.first; q != r.second; ++q)
            if (sites[q->second].alone && sites[q->second].distance(x, z) < margin) return true;
        return false;
    }
    std::vector<Venue> venues;
    std::unordered_multimap<int64_t, int> venueSquares; // by squares of 256 m
    static int64_t venueKey(double x, double z) { return (int64_t)std::floor(x / 256) * 1000003 + (int64_t)std::floor(z / 256); }
    void set_venues(const Bytes& b); // game/data/map/venues.bin
    struct Rocks { // the pillars of Meteora: heights every two metres in 1/32 m, the lowest bit says that it is bare rock
        int x0 = 0, z0 = 0, nx = 0, nz = 0;
        float step = 2;
        std::vector<uint16_t> v;
        bool in(double x, double z, double more = 0) const { return nx > 0 && x >= x0 - more && z >= z0 - more && x <= x0 + (nx - 1.) * step + more && z <= z0 + (nz - 1.) * step + more; }
        float height(double x, double z) const; // only where in() is true
        bool bare(double x, double z) const { return in(x, z) && v[(size_t)std::lround((z - z0) / step) * nx + (size_t)std::lround((x - x0) / step)] & 1; }
    } rocks;
    void set_rocks(const Bytes& b); // game/data/map/rocks.bin, see tools/build_rocks.py
    void venues_near(double x, double z, float reach, std::vector<const Venue*>& out) const;
    std::function<bool(uint64_t, uint32_t, uint32_t, Bytes&)> read; // offset, compressed length, raw length -> raw bytes
    std::vector<TileRef> idx;
    std::vector<uint32_t> first;
    std::vector<uint8_t> style;
    mutable std::mutex mu;
    mutable std::unordered_map<int, TileP> cache;
    mutable uint64_t tick = 0;
    // graph
    uint32_t NN = 0, NE = 0;
    std::vector<int32_t> nx, nz;
    std::vector<uint32_t> ea, eb, ename;
    std::vector<uint16_t> eref;
    std::vector<uint8_t> ecl, espd;
    std::vector<uint16_t> efl;
    std::vector<int8_t> elev;
    std::vector<float> elen;
    std::vector<uint32_t> adj0, adj;
    std::vector<uint8_t> nflag;
    std::vector<uint32_t> etile;
    std::vector<uint8_t> garage; // roads: 1 below ground in a car park, 2 the way down to it. The game leaves them out, its ground stays closed
    void find_garages();
    void clear_roads(BldTile& b, int ox, int oz) const; // corners of houses that stand on a road move back to its border

    struct Air {
        float hw;
        uint32_t kind;
        std::vector<double> x, z;
        std::vector<float> y;
        double x0, z0, x1, z1;
        uint32_t a, b;
    };

    std::vector<Air> air;
    void airports(const Bytes& b);
    std::vector<float> low;

    int storeys(double x, double z, int fl) const {
        for (size_t i = 0; i + 3 < low.size(); i += 4) {
            double a = x - low[i], b = z - low[i + 1];
            if (a * a + b * b < low[i + 2] * (double)low[i + 2]) fl = std::min(fl, (int)low[i + 3]);
        }
        return fl;
    }

    bool by_runway(double x, double z, double r) const {
        for (auto& q : air) {
            if ((q.kind & 15) != 0 || x < q.x0 - r || x > q.x1 + r || z < q.z0 - r || z > q.z1 + r) continue;
            for (size_t i = 0; i + 1 < q.x.size(); i++) {
                double ax = q.x[i], az = q.z[i], bx = q.x[i + 1] - ax, bz = q.z[i + 1] - az, l = bx * bx + bz * bz,
                       t = l > 0 ? ((x - ax) * bx + (z - az) * bz) / l : 0;
                if (t < -.02 - 150 / std::sqrt(l + 1)) continue;
                if (t > 1.02 + 150 / std::sqrt(l + 1)) continue;
                double dx = ax + bx * t - x, dz = az + bz * t - z;
                if (dx * dx + dz * dz < r * r) return true;
            }
        }
        return false;
    }

    float veg = 1.f;
    std::vector<float> clr;

    bool cleared(double x, double z) const {
        for (size_t i = 0; i + 2 < clr.size(); i += 3) {
            double a = x - clr[i], b = z - clr[i + 1];
            if (a * a + b * b < clr[i + 2] * (double)clr[i + 2]) return true;
        }
        if (on_site(x, z)) return true;
        if (rocks.bare(x, z)) return true; // nobody lives on the pillars of Meteora but the monks, whose houses are models of their own
        for (int i = -1; i <= 1 && !venues.empty(); i++)
            for (int j = -1; j <= 1; j++) {
                auto r = venueSquares.equal_range(venueKey(x + i * 256, z + j * 256));
                for (auto q = r.first; q != r.second; ++q)
                    if (venues[q->second].distance(x, z) < 5.4f) return true;
            }
        return false;
    }

    std::vector<int16_t> farHeights;
    int FW = 0, FH = 0; // 128 m heights
    bool open_index(const Bytes& toc);
    void graph(const Bytes& g);
    TileP tile(int i, int j, int need) const; // need: 1 ground, 2 roads, 4 buildings, 8 points
    void edges_in(int ox, int oz, float x0, float z0, float x1, float z1, std::vector<Edge>& out) const;
    bool edge(uint32_t id, int ox, int oz, Edge& e) const;
    void roundc(const std::vector<V3>& in, Edge& e) const;
    std::shared_ptr<Cell> build(int lod, int ci, int cj, int flags) const;
    int nearest(double x, double z, float rad, float& dist, float& along, int skip_mask) const;
    bool route(uint32_t e0, float s0, uint32_t e1, float s1, std::vector<int32_t>& path, float& length, float& time,
               const std::vector<uint32_t>* ferry = nullptr) const; // signed edge ids +1, negative = reverse
    std::vector<uint32_t> fa, fb;
    std::vector<float> flen;
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> fadj;
    std::unordered_map<uint32_t, std::vector<uint32_t>> fat; // ferries
    bool berth(double nx_, double nz_, double lx, double lz, float rx, float rz, double* out) const;

    void set_ferries(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, const std::vector<float>& l) {
        fa = a;
        fb = b;
        flen = l;
        fat.clear();
        for (uint32_t i = 0; i < a.size(); i++) {
            fat[a[i]].push_back(i);
            fat[b[i]].push_back(i);
        }
        for (auto& q : fat) {
            std::vector<std::pair<uint32_t, float>> st{{q.first, 0.f}};
            std::unordered_map<uint32_t, float> seen;
            while (!st.empty()) {
                auto [n, d] = st.back();
                st.pop_back();
                auto it = seen.find(n);
                if (it != seen.end() && it->second <= d) continue;
                seen[n] = d;
                nflag[n] |= 8;
                for (uint32_t k = adj0[n]; k < adj0[n + 1]; k++) {
                    uint32_t e = adj[k];
                    if (ecl[e] > SERVICE) continue;
                    float w = d + elen[e];
                    if (w < 2600) st.push_back({ea[e] == n ? eb[e] : ea[e], w});
                }
                if (seen.size() > 6000) break;
            }
        }
    } // small streets around every harbour stay open to the planner
};

// raw terrain sampler over a window of tiles
struct Terrain {
    const Core* c;
    std::vector<TileP> t;
    int i0, j0, ni, nj;
    Terrain(const Core* c, int x0, int z0, int x1, int z1);
    float dem(double x, double z) const;
    float sdf(double x, double z) const;
    int cls(double x, double z) const;
    float shore(double x, double z, float& wsd, float& level) const;
    int style(double x, double z) const;
};

float vnoise(double x, double z, uint32_t seed);
bool in_harbour(double x, double z, double more); // in one of the harbours of Athens that have quays and boats, see Athens.cpp, or so many metres beside it
inline float behind_quay(float sea, float road) { return std::max(sea - 5.f, 2.4f - road); } // metres behind the wall of such a harbour; it stays in front of a street
constexpr float kQuay = 7.f; // metres from the sea up to where the ground of such a harbour is as low as its quay
} // namespace gr

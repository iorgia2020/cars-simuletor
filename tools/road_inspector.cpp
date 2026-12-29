// Inspects every road of the map. It builds the same squares as the game, with the same code, and looks for faults:
// roads that float or are buried, joints with a step, holes in the surface, houses, walls and posts on the carriageway,
// low bridges, ground inside of tunnels, missing markings, roads that end nowhere and places where traffic would be trapped.
//
//   road_inspector <greece.map> <report folder> [-r x0 z0 x1 z1] [-t threads] [-s] [-v fault]
//   -d   x z radius: lists the roads there and does nothing else; with -g the grid of the ground, with -h the houses
//   -r   only this rectangle (metres, as in the game), -s without the squares (network and profiles only)
//
// The program has no dependencies on Windows or the engine: see tools/build_inspector.sh
#include "world/map/CellBuilder.h"
#include <zstd.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <numeric>
#include <set>
#include <thread>

using namespace gr;

namespace {

// ---------------------------------------------------------------- the map file
struct MapParts {
    struct Part {
        FILE* file;
        uint64_t start, size;
    };
    std::vector<Part> parts;
    std::mutex mutex;
    uint64_t total = 0;

    bool open(const std::string& path) {
        std::string base = path.substr(0, path.rfind('.'));
        for (int i = 0; i < 16; i++) {
            FILE* f = fopen((i ? base + "-" + std::to_string(i) + ".map" : path).c_str(), "rb");
            if (!f) break;
            fseek(f, 0, SEEK_END);
            uint64_t size = uint64_t(ftello(f));
            parts.push_back({f, total, size});
            total += size;
        }
        return !parts.empty();
    }
    bool read(uint64_t offset, uint8_t* out, uint64_t size) {
        std::lock_guard lock(mutex);
        for (Part& p : parts) {
            if (!size) break;
            if (offset < p.start || offset >= p.start + p.size) continue;
            uint64_t local = offset - p.start, n = std::min(size, p.size - local);
            fseeko(p.file, off_t(local), SEEK_SET);
            if (fread(out, 1, n, p.file) != n) return false;
            offset += n;
            out += n;
            size -= n;
        }
        return size == 0;
    }
    bool block(uint64_t offset, uint32_t compressed, uint32_t raw, Bytes& out) {
        out.resize(raw);
        if (compressed == raw) return read(offset, out.data(), raw);
        Bytes packed(compressed);
        return read(offset, packed.data(), compressed) && ZSTD_decompress(out.data(), raw, packed.data(), compressed) == raw;
    }
};

struct Section {
    uint64_t offset, compressed, size;
};

// ---------------------------------------------------------------- faults
enum Fault {
    STEP_AT_JOINT,
    GAP_AT_JOINT,
    STEEP,
    KINK,
    ABOVE_GROUND,
    BELOW_GROUND,
    HOLE,
    HOUSE_ON_ROAD,
    HOUSE_ON_CORNER,
    RAIL_ON_ROAD,
    POST_ON_ROAD,
    TREE_ON_ROAD,
    CAR_BLOCKS,
    LOW_BRIDGE,
    GROUND_IN_THE_WAY,
    ROUGH,
    INTERRUPTED,
    NO_MARKINGS,
    SQUARE_EDGE,
    ENDS_NOWHERE,
    ALMOST_JOINED,
    TRAPPED,
    FAULTS
};
const char* const kNames[FAULTS][2] = {
    {"step at a joint", "the ends of joined roads differ in height by more than 5 cm"},
    {"gap at a joint", "the ends of joined roads are more than 0.5 m apart"},
    {"too steep", "a slope above 32 % on a paved road for more than 6 m"},
    {"kink in height", "the slope changes by more than 22 % within 3 m on a road for traffic"},
    {"above the ground", "a road without a bridge more than 9 m above the measured ground"},
    {"below the ground", "a road without a tunnel more than 12 m below the measured ground"},
    {"hole", "a part of the surface is missing"},
    {"house on the road", "the wall of a house stands more than 0.35 m inside of the carriageway"},
    {"house on a corner", "the wall of a house stands on the rounded corner of a junction"},
    {"rail on the road", "a guard rail, parapet, pier or tunnel wall stands on the carriageway"},
    {"post on the road", "a lamp, sign, bench or something like it stands on the carriageway"},
    {"tree on the road", "a trunk stands on the carriageway"},
    {"blocked by a parked car", "a parked car leaves less than 2.3 m"},
    {"low bridge", "less than 3.6 m under a bridge"},
    {"ground in the way", "ground on a bridge or inside of a tunnel"},
    {"rough", "a step of more than 42 cm within one metre on the surface of a paved road"},
    {"interrupted", "there is no surface in the middle of the road"},
    {"no markings", "a road that needs markings has none for 60 m"},
    {"step between squares", "two squares of the map do not meet"},
    {"ends nowhere", "a motorway, national or main road ends without a connection"},
    {"almost joined", "a road ends less than 1.5 m beside another one of the same height without a junction"},
    {"trap for traffic", "one-way streets without a way out or in"},
};

struct Place {
    float size;
    uint32_t edge;
    double x, z;
    int what;
};

const char* const kThings[] = {"", "lamp", "large lamp", "traffic light", "stop sign", "yield sign", "bus stop", "pylon", "solar heater", "tank", "antenna", "speed limit", "chevron", "bench", "container", "shrine", "heater", "kiosk", "parked car", "kilometre stone", "", "", "", "", "air conditioner", "", "petrol station", "price sign", "wind turbine", "lighthouse"};

struct Report {
    std::mutex mutex;
    std::vector<Place> places[FAULTS];
    std::vector<uint32_t> roads[FAULTS]; // bit field: roads with this fault
    void init(uint32_t n) {
        for (auto& r : roads) r.assign(n / 32 + 1, 0);
    }
    void add(Fault f, uint32_t edge, double x, double z, float size, int what = 0) {
        std::lock_guard lock(mutex);
        if (edge / 32 < roads[f].size()) roads[f][edge / 32] |= 1u << (edge % 32);
        places[f].push_back({size, edge, x, z, what});
    }
    uint32_t count(int f) const {
        uint32_t n = 0;
        for (uint32_t v : roads[f]) n += uint32_t(__builtin_popcount(v));
        return n;
    }
};

struct Inspector {
    MapParts file;
    std::map<std::string, Section> sections;
    Core core;
    std::vector<std::string> names;
    Report report;
    int threads = int(std::thread::hardware_concurrency());
    double x0 = -1e9, z0 = -1e9, x1 = 1e9, z1 = 1e9;
    std::atomic<uint64_t> squares{0}, samples{0};
    std::vector<float> yMin, yMax;

    Bytes section(const char* name) {
        Bytes b;
        auto it = sections.find(name);
        if (it != sections.end()) file.block(it->second.offset, uint32_t(it->second.compressed), uint32_t(it->second.size), b);
        return b;
    }

    bool open(const std::string& path) {
        uint8_t head[24];
        if (!file.open(path) || !file.read(0, head, 24)) return false;
        uint64_t at, size;
        memcpy(&at, head + 8, 8);
        memcpy(&size, head + 16, 8);
        Bytes toc(size);
        if (!file.read(at, toc.data(), size)) return false;
        uint32_t count;
        memcpy(&count, toc.data(), 4);
        for (uint32_t i = 0; i < count; i++) {
            char name[9] = {};
            Section s;
            memcpy(name, &toc[4 + i * 32], 8);
            memcpy(&s, &toc[12 + i * 32], 24);
            sections[name] = s;
        }
        core.read = [this](uint64_t o, uint32_t c, uint32_t r, Bytes& b) { return file.block(o, c, r, b); };
        if (!core.open_index(section("INDEX"))) return false;
        core.graph(section("GRAPH"));
        core.airports(section("AIR"));
        Bytes h = section("FARDEM");
        uint32_t W, H;
        memcpy(&W, h.data(), 4);
        memcpy(&H, h.data() + 4, 4);
        core.FW = int(W);
        core.FH = int(H);
        size_t n = size_t(W) * H;
        core.farHeights.resize(n);
        for (uint32_t j = 0; j < H; j++) {
            int16_t v = 0;
            for (uint32_t i = 0; i < W; i++) {
                size_t k = size_t(j) * W + i;
                v = int16_t(v + int16_t(h[8 + k] | h[8 + n + k] << 8));
                core.farHeights[k] = v;
            }
        }
        Bytes t = section("NAMES");
        std::string s;
        for (uint8_t c : t) {
            if (c) s += char(c);
            else names.push_back(s), s.clear();
        }
        names.push_back(s);
        report.init(core.NE);
        return core.NE > 0;
    }

    std::string name(uint32_t e) const {
        uint32_t n = e < core.NE ? core.ename[e] : 0;
        return n < names.size() && !names[n].empty() ? names[n] : "(no name)";
    }

    // calls f(tile number) on all threads
    template <class F> void parallel(int n, const char* title, F f) {
        std::atomic<int> next{0};
        std::vector<std::thread> list;
        auto start = std::chrono::steady_clock::now();
        std::atomic<int> done{0};
        for (int t = 0; t < threads; t++)
            list.emplace_back([&] {
                for (int k; (k = next++) < n;) {
                    f(k);
                    int d = ++done;
                    if (d % std::max(1, n / 20) == 0) {
                        double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                        fprintf(stderr, "%s: %3d %%, %.0f s\n", title, int(100.0 * d / n), s);
                    }
                }
            });
        for (auto& t : list) t.join();
    }

    bool wanted(double x, double z) const { return x >= x0 && x < x1 && z >= z0 && z < z1; }
    static bool isGround(const Edge& e) { return !(e.fl & (F_BRIDGE | F_TUNNEL)); }
    static bool paved(const Edge& e) { return !(e.fl & F_UNPAVED) && e.cls <= SERVICE; }

    std::vector<int> tiles() const {
        std::vector<int> v;
        for (int j = 0; j < NJ; j++)
            for (int i = 0; i < NI; i++) {
                double x = double(i + I0) * T, z = double(j + J0) * T;
                if (core.idx[size_t(j) * NI + i].have && x + T > x0 && x < x1 && z + T > z0 && z < z1) v.push_back(j * NI + i);
            }
        return v;
    }

    bool waves = false;
    std::vector<float> shake[9][2][3]; // class, inside of the road or near its ends: surface, profile, difference
    void profiles();
    void network();
    void inspectSquares();
    void square(int ci, int cj, std::vector<float>& east, std::vector<float>& south, const std::vector<float>* west, const std::vector<float>* north);
    void write(const std::string& folder, double seconds);
};

// ---------------------------------------------------------------- every road by itself: heights, slopes, joints
void Inspector::profiles() {
    std::vector<int> list = tiles();
    std::vector<std::mutex> locks(1024);
    yMin.assign(core.NN, 1e9f);
    yMax.assign(core.NN, -1e9f);
    parallel(int(list.size()), "profiles", [&](int k) {
        int t = list[size_t(k)], ox = (t % NI + I0) * T, oz = (t / NI + J0) * T;
        TileP p = core.tile(t % NI, t / NI, 2);
        if (!p || !p->roads) return;
        Terrain ground(&core, ox - 64, oz - 64, ox + T + 64, oz + T + 64);
        for (uint32_t i = 0; i < p->roads->n; i++) {
            Edge e;
            uint32_t id = p->roads->first + i;
            if (!core.edge(id, ox, oz, e)) continue;
            for (int end = 0; end < 2; end++) {
                V3 q = end ? e.p.back() : e.p.front();
                uint32_t n = end ? e.b : e.a;
                double dx = ox + double(q.x) - core.nx[n] * 0.1, dz = oz + double(q.z) - core.nz[n] * 0.1;
                float d = float(std::hypot(dx, dz));
                if (d > 0.5f) report.add(GAP_AT_JOINT, id, ox + double(q.x), oz + double(q.z), d);
                std::lock_guard lock(locks[n % 1024]);
                yMin[n] = std::min(yMin[n], q.y);
                yMax[n] = std::max(yMax[n], q.y);
            }
            // every 1.5 m along the road
            std::vector<V3> v;
            size_t s = 0;
            int m = std::max(1, int(std::ceil(e.len_ / 1.5f)));
            for (int q = 0; q <= m; q++) {
                float at = e.len_ * float(q) / float(m);
                while (s + 2 < e.p.size() && e.s[s + 1] < at) s++;
                float u = clampf((at - e.s[s]) / std::max(e.s[s + 1] - e.s[s], 1e-5f), 0, 1);
                v.push_back(e.p[s] + (e.p[s + 1] - e.p[s]) * u);
            }
            samples += v.size();
            float step = e.len_ / float(m), steep = 0, kink = 0, high = 0, low = 0;
            V3 ps{}, pk{}, ph{}, pl{};
            const int w = 4; // slopes over 6 m
            for (int q = 0; q + w <= m; q++) {
                float g = std::fabs(v[size_t(q + w)].y - v[size_t(q)].y) / (step * w);
                if (g > steep) steep = g, ps = v[size_t(q)];
            }
            for (int q = 1; q < m; q++) {
                float g = std::fabs(v[size_t(q + 1)].y - 2 * v[size_t(q)].y + v[size_t(q - 1)].y) / std::max(step, 0.5f);
                if (g > kink && step > 0.8f) kink = g, pk = v[size_t(q)];
            }
            if (paved(e) && steep > 0.32f) report.add(STEEP, id, ox + double(ps.x), oz + double(ps.z), steep * 100);
            if (paved(e) && e.cls <= LIVING && kink > 0.22f) report.add(KINK, id, ox + double(pk.x), oz + double(pk.z), kink * 100);
            if (isGround(e) && e.cls <= LIVING)
                for (size_t q = 0; q < v.size(); q += 4) {
                    float d = v[q].y - ground.dem(ox + double(v[q].x), oz + double(v[q].z));
                    if (d > high) high = d, ph = v[q];
                    if (-d > low) low = -d, pl = v[q];
                }
            if (high > 9) report.add(ABOVE_GROUND, id, ox + double(ph.x), oz + double(ph.z), high);
            if (low > 12) report.add(BELOW_GROUND, id, ox + double(pl.x), oz + double(pl.z), low);
        }
    });
    for (uint32_t n = 0; n < core.NN; n++)
        if (yMax[n] - yMin[n] > 0.05f && yMax[n] > -1e8f) {
            uint32_t e = core.adj[core.adj0[n]];
            report.add(STEP_AT_JOINT, e, core.nx[n] * 0.1, core.nz[n] * 0.1, yMax[n] - yMin[n]);
        }
}

// ---------------------------------------------------------------- the network: ends, almost joined roads, traps
void Inspector::network() {
    const uint32_t N = core.NN, E = core.NE;
    auto inside = [&](uint32_t n) { return wanted(core.nx[n] * 0.1, core.nz[n] * 0.1); };
    std::vector<uint8_t> degree(N, 0);
    for (uint32_t e = 0; e < E; e++) degree[core.ea[e]] = uint8_t(std::min(degree[core.ea[e]] + 1, 255)), degree[core.eb[e]] = uint8_t(std::min(degree[core.eb[e]] + 1, 255));
    for (uint32_t e = 0; e < E; e++)
        if (core.ecl[e] <= PRIMARY)
            for (uint32_t n : {core.ea[e], core.eb[e]})
                if (degree[n] == 1 && inside(n) && !(core.nflag[n] & 12)) report.add(ENDS_NOWHERE, e, core.nx[n] * 0.1, core.nz[n] * 0.1, core.elen[e], core.ecl[e]);

    // Ends that lie next to another road: found with squares of 64 m
    std::vector<std::vector<uint32_t>> ends(1);
    std::vector<int> list = tiles();
    parallel(int(list.size()), "ends", [&](int k) {
        int t = list[size_t(k)], ox = (t % NI + I0) * T, oz = (t / NI + J0) * T;
        std::vector<Edge> near;
        core.edges_in(ox, oz, -20, -20, T + 20, T + 20, near);
        near.erase(std::remove_if(near.begin(), near.end(), [](const Edge& e) { return e.cls >= PEDES || e.id >= 0xE0000000u; }), near.end());
        const int G = 34;
        std::vector<std::vector<uint32_t>> grid(size_t(G) * G);
        for (uint32_t i = 0; i < near.size(); i++) {
            const Edge& e = near[i];
            for (size_t s = 0; s + 1 < e.p.size(); s++) {
                V3 a = e.p[s], b = e.p[s + 1];
                int i0 = int(std::floor((std::min(a.x, b.x) - 8) / 64)) + 1, i1 = int(std::floor((std::max(a.x, b.x) + 8) / 64)) + 1;
                int j0 = int(std::floor((std::min(a.z, b.z) - 8) / 64)) + 1, j1 = int(std::floor((std::max(a.z, b.z) + 8) / 64)) + 1;
                for (int j = std::max(j0, 0); j <= std::min(j1, G - 1); j++)
                    for (int q = std::max(i0, 0); q <= std::min(i1, G - 1); q++) {
                        auto& g = grid[size_t(j) * G + size_t(q)];
                        if (g.empty() || g.back() != i) g.push_back(i);
                    }
            }
        }
        for (const Edge& e : near) {
            if (e.cls >= TRACK) continue;
            for (int end = 0; end < 2; end++) {
                uint32_t n = end ? e.b : e.a;
                V3 p = end ? e.p.back() : e.p.front();
                if (degree[n] != 1 || p.x < 0 || p.z < 0 || p.x >= T || p.z >= T || !wanted(ox + double(p.x), oz + double(p.z))) continue;
                int gi = int(p.x / 64) + 1, gj = int(p.z / 64) + 1;
                float best = 1e9f;
                for (uint32_t o : grid[size_t(gj) * G + size_t(gi)]) {
                    const Edge& g = near[o];
                    if (g.id == e.id) continue;
                    for (size_t s = 0; s + 1 < g.p.size(); s++) {
                        V3 a = g.p[s], b = g.p[s + 1];
                        float dx = b.x - a.x, dz = b.z - a.z, L = dx * dx + dz * dz;
                        float u = L > 0 ? clampf(((p.x - a.x) * dx + (p.z - a.z) * dz) / L, 0, 1) : 0;
                        float d = std::hypot(p.x - a.x - dx * u, p.z - a.z - dz * u) - g.hw, h = a.y + (b.y - a.y) * u;
                        if (std::fabs(h - p.y) < 1.2f) best = std::min(best, d);
                    }
                }
                if (best < 1.5f) report.add(ALMOST_JOINED, e.id, ox + double(p.x), oz + double(p.z), best, e.cls);
            }
        }
    });

    // Strongly connected parts (Tarjan without recursion) of all roads for cars
    std::vector<uint32_t> index(N, 0), low(N, 0), part(N, 0xffffffffu), stack;
    std::vector<uint8_t> on(N, 0);
    uint32_t counter = 1, parts = 0;
    auto can = [&](uint32_t e, uint32_t from) {
        if (core.ecl[e] >= TRACK) return false;
        if (!(core.efl[e] & F_ONEWAY)) return true;
        bool forward = core.ea[e] == from;
        return forward != bool(core.efl[e] & F_REVERSE);
    };
    std::vector<uint32_t> size;
    for (uint32_t r = 0; r < N; r++) {
        if (index[r]) continue;
        std::vector<std::pair<uint32_t, uint32_t>> work{{r, core.adj0[r]}};
        index[r] = low[r] = counter++;
        stack.push_back(r);
        on[r] = 1;
        while (!work.empty()) {
            auto& [n, k] = work.back();
            if (k < core.adj0[n + 1]) {
                uint32_t e = core.adj[k++];
                if (!can(e, n)) continue;
                uint32_t m = core.ea[e] == n ? core.eb[e] : core.ea[e];
                if (!index[m]) {
                    index[m] = low[m] = counter++;
                    stack.push_back(m);
                    on[m] = 1;
                    work.push_back({m, core.adj0[m]});
                } else if (on[m]) {
                    low[n] = std::min(low[n], index[m]);
                }
                continue;
            }
            uint32_t done = n;
            work.pop_back();
            if (!work.empty()) low[work.back().first] = std::min(low[work.back().first], low[done]);
            if (low[done] == index[done]) {
                uint32_t c = 0, m;
                do {
                    m = stack.back();
                    stack.pop_back();
                    on[m] = 0;
                    part[m] = parts;
                    c++;
                } while (m != done);
                size.push_back(c);
                parts++;
            }
        }
    }
    // A road for cars is a trap if its two ends are not in the same strongly connected part
    for (uint32_t e = 0; e < E; e++)
        if (core.ecl[e] < TRACK && part[core.ea[e]] != part[core.eb[e]] && inside(core.ea[e]))
            report.add(TRAPPED, e, core.nx[core.ea[e]] * 0.1, core.nz[core.ea[e]] * 0.1, core.elen[e], core.ecl[e]);
}

// ---------------------------------------------------------------- the squares of the game
struct Over { // a bridge or tunnel over a point of the grid
    float y;
    int edge, next;
};

struct Near {
    float distance, lateral;
};
Near nearest(const Edge& e, float x, float z) { // distance from the middle of a road
    Near r{1e9f, 0};
    for (size_t i = 0; i + 1 < e.p.size(); i++) {
        float dx = e.p[i + 1].x - e.p[i].x, dz = e.p[i + 1].z - e.p[i].z, l = dx * dx + dz * dz;
        float t = l > 0 ? clampf(((x - e.p[i].x) * dx + (z - e.p[i].z) * dz) / l, 0, 1) : 0;
        float d = std::hypot(x - e.p[i].x - dx * t, z - e.p[i].z - dz * t);
        if (d < r.distance) r = {d, d};
    }
    return r;
}

void Inspector::square(int ci, int cj, std::vector<float>& east, std::vector<float>& south, const std::vector<float>* west, const std::vector<float>* north) {
    Cell2 c;
    c.size = 256;
    c.ox = ci * 256;
    c.oz = cj * 256;
    c.step = 2;
    const int m = 8;
    std::vector<Edge> E;
    float mg = m * 2.0f + 44;
    core.edges_in(c.ox, c.oz, -mg, -mg, 256 + mg, 256 + mg, E);
    ease_nodes(E);
    bool any = false;
    for (const Edge& e : E) any |= e.x1 > 0 && e.z1 > 0 && e.x0 < 256 && e.z0 < 256 && e.cls <= SERVICE;
    if (!any) {
        east.clear();
        south.clear();
        return;
    }
    squares++;
    Lat L;
    L.fill(&core, c.ox, c.oz, 256, 2, m, E, true);
    c.n = 129;
    surface(c, &core, L, E, 0);
    furniture(c, &core, L, E, 0);
    median_kerbs(c, L, E), athens(c, &core, L, E), tidy_walls(c, L, E), retaining_walls(c, L, E);
    const size_t rails = c.col.size(); // up to here: guard rails, parapets, piers and tunnels
    buildings(c, &core, L, E, 0);
    scatter(c, &core, L, E, 0);
    const size_t walls = c.col.size(); // after that: the islands of toll stations
    points(c, &core, L, E, 0);
    tidy_things(c, L, E);

    auto place = [&](Fault f, int e, float x, float z, float size, int what = 0) { report.add(f, e >= 0 ? E[size_t(e)].id : 0xffffffffu, c.ox + double(x), c.oz + double(z), size, what); };

    // The border has to be the same as that of the neighbours
    east.resize(129);
    south.resize(129);
    for (int k = 0; k < 129; k++) {
        east[size_t(k)] = L.z[size_t((k + m) * L.N + m + 128)];
        south[size_t(k)] = L.z[size_t((m + 128) * L.N + m + k)];
    }
    for (int side = 0; side < 2; side++) {
        const std::vector<float>* other = side ? north : west;
        if (!other || other->empty()) continue;
        for (int k = 0; k < 129; k++) {
            size_t q = side ? size_t(m * L.N + m + k) : size_t((k + m) * L.N + m);
            float d = std::fabs((*other)[size_t(k)] - L.z[q]);
            if (d > 0.03f && L.sd[q] < 0 && !(L.hole[q] & 1)) {
                place(SQUARE_EDGE, L.ne[q], side ? k * 2.0f : 0, side ? 0 : k * 2.0f, d);
                break;
            }
        }
    }

    // Where cars drive: every half metre, on the ground and on bridges and in tunnels
    const int G = 512;
    std::vector<float> road(size_t(G) * G, NAN);
    std::vector<int> owner(size_t(G) * G, -1), head(size_t(G) * G, -1);
    std::vector<Over> over;
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) {
            float x = float(i) * 0.5f + 0.25f, z = float(j) * 0.5f + 0.25f;
            if (L.bil(L.sd, x, z) > -0.35f) continue;
            int k = (int(z / 2 + 0.5f) + m) * L.N + int(x / 2 + 0.5f) + m, e = L.ne[size_t(k)];
            if (e < 0 || E[size_t(e)].cls > SERVICE) continue;
            size_t q = size_t(j) * G + size_t(i);
            road[q] = L.bil(L.z, x, z);
            owner[q] = e;
        }
    for (int e = 0; e < int(E.size()); e++) {
        const Edge& g = E[size_t(e)];
        if (isGround(g) || g.cls > SERVICE) continue;
        for (size_t s = 0; s + 1 < g.p.size(); s++) {
            V3 a = g.p[s], b = g.p[s + 1];
            float l = std::hypot(b.x - a.x, b.z - a.z);
            if (l < 1e-3f) continue;
            V3 n{-(b.z - a.z) / l, 0, (b.x - a.x) / l};
            for (float t = 0; t < l; t += 0.4f)
                for (float o = -g.hw + 0.35f; o <= g.hw - 0.35f; o += 0.4f) {
                    V3 p = a + (b - a) * (t / l) + n * o;
                    int i = int(std::floor(p.x * 2)), j = int(std::floor(p.z * 2));
                    if (i < 0 || j < 0 || i >= G || j >= G) continue;
                    size_t q = size_t(j) * G + size_t(i);
                    if (head[q] >= 0 && over[size_t(head[q])].edge == e) continue;
                    over.push_back({p.y, e, head[q]});
                    head[q] = int(over.size()) - 1;
                }
        }
    }
    std::set<std::pair<int, int>> told; // one report per road and kind of fault in a square
    auto tell = [&](Fault f, int e, float x, float z, float size, int what = 0) {
        if (told.insert({f * 100 + what, e}).second) place(f, e, x, z, size, what);
    };

    // Holes: the lattice point is a road, but no triangle is drawn there
    for (int j = m; j <= m + 128; j++)
        for (int i = m; i <= m + 128; i++) {
            size_t k = size_t(j) * size_t(L.N) + size_t(i);
            int e = L.ne[k];
            if (L.sd[k] < -0.6f && (L.hole[k] & 1) && e >= 0 && E[size_t(e)].cls <= SERVICE) tell(HOLE, e, (i - m) * 2.0f, (j - m) * 2.0f, 1);
        }

    // Things in the way of a car: height above the road between 0.3 and 2.6 m
    struct Hit {
        Fault fault;
        int edge, what;
        float x, z, depth;
    };
    std::map<std::array<int, 3>, Hit> hits; // the deepest one of every kind and road
    auto obstacle = [&](float x, float z, float y0, float y1, Fault f, int what) {
        int i = int(std::floor(x * 2)), j = int(std::floor(z * 2));
        if (i < 0 || j < 0 || i >= G || j >= G) return;
        size_t q = size_t(j) * G + size_t(i);
        auto put = [&](Fault g, int e, float depth) {
            Hit& h = hits[{int(g), e, what}];
            if (depth > h.depth) h = {g, e, what, x, z, depth};
        };
        if (owner[q] >= 0 && y1 > road[q] + 0.30f && y0 < road[q] + 2.6f) {
            float depth = -L.bil(L.sd, x, z), own = -L.bil(L.raw, x, z);
            if (depth > 0.35f) put(f == HOUSE_ON_ROAD && own < 0.35f ? HOUSE_ON_CORNER : f, owner[q], f == HOUSE_ON_ROAD && own >= 0.35f ? own : depth);
        }
        for (int o = head[q]; o >= 0; o = over[size_t(o)].next)
            if (y1 > over[size_t(o)].y + 0.30f && y0 < over[size_t(o)].y + 2.6f) put(f, over[size_t(o)].edge, 1);
    };
    for (size_t t = 0; t + 8 < walls; t += 9) {
        V3 p[3];
        for (int k = 0; k < 3; k++) p[k] = {c.col[t + size_t(k) * 3], c.col[t + size_t(k) * 3 + 1], c.col[t + size_t(k) * 3 + 2]};
        V3 n = norm(cross(p[1] - p[0], p[2] - p[0]));
        if (std::fabs(n.y) > 0.75f) continue; // decks and roofs; the space under bridges is measured below
        // the longest side seen from above
        int a = 0, b = 1;
        float best = -1;
        for (int k = 0; k < 3; k++) {
            float d = std::hypot(p[(k + 1) % 3].x - p[k].x, p[(k + 1) % 3].z - p[k].z);
            if (d > best) best = d, a = k, b = (k + 1) % 3;
        }
        int steps = std::max(1, int(best / 0.4f));
        for (int s = 0; s <= steps; s++) {
            V3 q = p[a] + (p[b] - p[a]) * (float(s) / float(steps));
            const bool slope = std::fabs(n.y) > 0.1f; // of the ground: its height is only that of the point
            float low = slope ? q.y : 1e9f, high = slope ? q.y : -1e9f; // of the wall at this point
            if (!slope) {
                const float dx = p[b].x - p[a].x, dz = p[b].z - p[a].z, l = std::max(dx * dx + dz * dz, 1e-6f), at = float(s) / float(steps);
                float u[3];
                for (int k = 0; k < 3; k++) u[k] = ((p[k].x - p[a].x) * dx + (p[k].z - p[a].z) * dz) / l;
                for (int k = 0; k < 3; k++) {
                    const int o = (k + 1) % 3;
                    if (std::fabs(u[k] - at) < 1e-3f) low = std::min(low, p[k].y), high = std::max(high, p[k].y);
                    if ((u[k] - at) * (u[o] - at) >= 0) continue;
                    const float y = p[k].y + (p[o].y - p[k].y) * (at - u[k]) / (u[o] - u[k]);
                    low = std::min(low, y), high = std::max(high, y);
                }
            }
            obstacle(q.x, q.z, low, high, t < rails ? RAIL_ON_ROAD : HOUSE_ON_ROAD, t < rails && slope ? 1 : 0); // 1: ground at the mouth of a tunnel
        }
    }
    for (auto& [kind, list] : c.inst) {
        if ((kind >= I_AC && kind != I_FUEL && kind != I_TOTEM && kind != I_WIND && kind != I_LIGHTHOUSE && kind < I_OLIVE) || kind == I_SOLAR || kind == I_TANK || kind == I_ANT || kind == I_HEATER) continue;
        if (kind == I_MAQUIS || kind == I_SHRUB || kind == I_WHEAT || kind == I_REED || kind == I_VINE || kind == I_FORESTB || kind == I_FORESTC || kind >= I_BOX) continue;
        for (size_t i = 0; i + 15 < list.t.size(); i += 16) {
            const float* t = &list.t[i];
            V3 p{t[3], t[7], t[11]};
            if (kind == I_PARKED || kind == I_BIN) {
                // the free width beside the car: from its inner side to the other edge of the road, or to a car there
                int gi = int(p.x / 2 + 0.5f) + m, gj = int(p.z / 2 + 0.5f) + m;
                if (gi < 0 || gj < 0 || gi >= L.N || gj >= L.N) continue;
                size_t k = size_t(gj) * size_t(L.N) + size_t(gi);
                int e = L.ne[k];
                if (e < 0 || L.sd[k] > 1.5f) continue;
                Near at = nearest(E[size_t(e)], p.x, p.z);
                float off = at.lateral - 0.95f, free = off + E[size_t(e)].hw;
                if (parking(E[size_t(e)]) == 3) free = off * 2;
                if (kind == I_PARKED && on_other_road(E, e, p, {t[2], 0, t[10]}, .4f)) free = 0; // it stands in a junction
                if (free < 2.3f) tell(CAR_BLOCKS, e, p.x, p.z, free, kind);
                if (free < 2.3f && getenv("CARS")) printf("CAR %.1f %.1f free %.2f lateral %.2f road %u half %.2f park %d sd %.2f jn %.2f\n", c.ox + double(p.x), c.oz + double(p.z), double(free), double(at.lateral), E[size_t(e)].id, double(E[size_t(e)].hw), parking(E[size_t(e)]), double(L.sd[k]), double(L.jn[k]));
                continue;
            }
            float r = kind == I_FUEL ? 4.5f : (kind == I_BUS ? 1.6f : (kind == I_KIOSK ? 1.5f : 0.15f));
            float cs = t[0], sn = -t[8], l = std::max(std::hypot(cs, sn), 1e-3f);
            for (float s : {-r, 0.0f, r}) obstacle(p.x + cs / l * s, p.z + sn / l * s, p.y, p.y + 2.4f, kind >= I_OLIVE ? TREE_ON_ROAD : POST_ON_ROAD, std::min(kind, 60));
        }
    }

    for (auto& [k, h] : hits) tell(h.fault, h.edge, h.x, h.z, h.depth, h.what);

    // Under bridges, and ground on bridges and in tunnels
    for (size_t q = 0; q < head.size(); q++) {
        float x = float(q % G) * 0.5f + 0.25f, z = float(q / G) * 0.5f + 0.25f;
        for (int o = head[q]; o >= 0; o = over[size_t(o)].next) {
            const Over& v = over[size_t(o)];
            const Edge& g = E[size_t(v.edge)];
            bool bridge = g.fl & F_BRIDGE;
            auto joined = [&](const Edge& h) { return h.a == g.a || h.b == g.a || h.a == g.b || h.b == g.b; };
            if (bridge) {
                if (owner[q] >= 0 && !joined(E[size_t(owner[q])])) {
                    float space = v.y - 1.15f - road[q];
                    if (space < 3.6f && space > -1.15f - 2.6f && std::fabs(v.y - road[q]) > 0.35f) tell(LOW_BRIDGE, owner[q], x, z, space); // surfaces of the same height join
                }
                for (int w = head[q]; w >= 0; w = over[size_t(w)].next) {
                    const Over& u = over[size_t(w)];
                    if (u.edge == v.edge || joined(E[size_t(u.edge)])) continue;
                    float space = v.y - 1.15f - u.y;
                    if (space < 3.6f && v.y > u.y + 0.35f) tell(LOW_BRIDGE, u.edge, x, z, space);
                }
            }
            float h = L.bil(L.z, x, z);
            const int first = (int(z / 2) + m) * L.N + int(x / 2) + m, across = first + L.N + 1, third = x / 2 - std::floor(x / 2) >= z / 2 - std::floor(z / 2) ? first + 1 : first + L.N;
            const bool open = L.open(first, across, third) || (L.hole[size_t(first)] | L.hole[size_t(across)] | L.hole[size_t(third)]) & 4; // the mouth of a tunnel is measured with the triangles
            if (!open && h > v.y + 0.30f && h < v.y + (bridge ? 3.0f : 3.3f)) tell(GROUND_IN_THE_WAY, v.edge, x, z, h - v.y, bridge ? 1 : 0);
        }
    }

    // Steps on the surface of paved roads
    for (int j = 0; j < G; j++)
        for (int i = 0; i + 2 < G; i++) {
            size_t q = size_t(j) * G + size_t(i);
            if (owner[q] < 0) continue;
            for (size_t w : {q + 2, q + 2 * size_t(G)}) {
                if (w >= road.size() || owner[w] < 0) continue;
                const Edge &a = E[size_t(owner[q])], &b = E[size_t(owner[w])];
                if (!paved(a) || !paved(b) || a.cls > LIVING || b.cls > LIVING) continue;
                float d = std::fabs(road[q] - road[w]);
                if (d > 0.42f) tell(ROUGH, owner[q], float(i) * 0.5f, float(j) * 0.5f, d);
            }
        }

    // The middle of every road has to be on a road surface
    for (size_t e = 0; e < E.size(); e++) {
        const Edge& g = E[e];
        if (!isGround(g) || g.cls > SERVICE || g.len_ < 6) continue;
        for (size_t v = 0; v + 1 < g.p.size(); v++) {
            V3 a = g.p[v], b = g.p[v + 1];
            float l = std::hypot(b.x - a.x, b.z - a.z);
            for (float t = 0; t < l; t += 1) {
                float along = g.s[v] + t;
                V3 p = a + (b - a) * (t / l);
                if (along < 3 || along > g.len_ - 3 || p.x < 0 || p.z < 0 || p.x >= 256 || p.z >= 256) continue;
                int k = (int(p.z / 2 + 0.5f) + m) * L.N + int(p.x / 2 + 0.5f) + m;
                if (L.bil(L.sd, p.x, p.z) > -0.03f && !(L.hole[size_t(k)] & 2)) tell(INTERRUPTED, int(e), p.x, p.z, L.bil(L.sd, p.x, p.z), int(g.hw * 100));
            }
        }
    }

    // How a car is shaken: the surface of the right lane, as the physics sees it, second difference over 2 m at the usual speed of the road
    if (waves) {
        const float speeds[9] = {33, 28, 22, 19, 17, 15, 11, 6, 7};
        auto limited = [](float a, float b) {
            if (a * b <= 0) return 0.f;
            float s = std::min({std::fabs(a + b) * 0.5f, 2 * std::fabs(a), 2 * std::fabs(b)});
            return a > 0 ? s : -s;
        };
        auto round = [&](float p0, float p1, float p2, float p3, float t) {
            float d = p2 - p1, a = limited(p1 - p0, d), b = limited(d, p3 - p2), t2 = t * t, t3 = t2 * t;
            return p1 + a * (t3 - 2 * t2 + t) + (3 * t2 - 2 * t3) * d + b * (t3 - t2);
        };
        auto surface = [&](float x, float z) {
            float u = x / 2 + m, v = z / 2 + m;
            int a = int(u), b = int(v);
            float row[4];
            for (int i = -1; i < 3; i++) {
                const float* r = &L.z[size_t((b + i) * L.N + a)];
                row[i + 1] = round(r[-1], r[0], r[1], r[2], u - float(a));
            }
            return round(row[0], row[1], row[2], row[3], v - float(b));
        };
        for (const Edge& g : E) {
            if (!isGround(g) || g.cls > SERVICE || g.len_ < 8) continue;
            const float side = std::min(g.hw * 0.5f, 1.8f);
            std::vector<float> y, plain;
            std::vector<V3> at;
            for (float s = 0; s <= g.len_; s += 0.5f) {
                size_t v = size_t(std::upper_bound(g.s.begin(), g.s.end(), s) - g.s.begin());
                v = std::clamp<size_t>(v, 1, g.p.size() - 1);
                V3 a = g.p[v - 1], b = g.p[v];
                float l = std::max(g.s[v] - g.s[v - 1], 1e-4f), t = (s - g.s[v - 1]) / l;
                V3 p = a + (b - a) * t;
                p.x -= (b.z - a.z) / l * side, p.z += (b.x - a.x) / l * side;
                at.push_back(p);
                plain.push_back(p.y);
                const bool in = p.x > 0 && p.z > 0 && p.x < 256 && p.z < 256;
                y.push_back(in ? surface(p.x, p.z) : NAN);
            }
            float k = speeds[g.cls] * speeds[g.cls] / 4;
            for (size_t i = 4; i + 4 < y.size(); i++) {
                float a = std::fabs(y[i + 4] - 2 * y[i] + y[i - 4]) * k, b = std::fabs(plain[i + 4] - 2 * plain[i] + plain[i - 4]) * k;
                if (a != a) continue;
                const float s = float(i) * 0.5f;
                const int where = s < 15 || s > g.len_ - 15 ? 1 : 0;
                if (a > 5 && b < 1 && g.cls <= 4 && getenv("WHERE")) {
                    const V3 q = at[i];
                    int kk = int(q.z / 2 + m + 0.5f) * L.N + int(q.x / 2 + m + 0.5f);
                    printf("AT %.0f %.0f class %d along %.0f of %.0f a %.2f profile %.2f surface %.3f plain %.3f jn %.2f sd %.2f raw %.2f owner %u me %u\n", c.ox + double(q.x), c.oz + double(q.z), g.cls, double(s), double(g.len_), double(a), double(b), double(y[i]), double(plain[i]), double(L.jn[size_t(kk)]), double(L.sd[size_t(kk)]), double(L.raw[size_t(kk)]), L.ne[size_t(kk)] >= 0 ? E[size_t(L.ne[size_t(kk)])].id : 0u, g.id);
                }
                std::lock_guard lock(report.mutex);
                shake[g.cls][where][0].push_back(a), shake[g.cls][where][1].push_back(b), shake[g.cls][where][2].push_back(std::fabs(y[i] - plain[i]));
            }
        }
    }

    // Markings: length of the lines on every road that must have some
    std::vector<float> painted(E.size(), 0), needed(E.size(), 0);
    for (size_t t = 0; t + 2 < c.mark.i.size(); t += 3) {
        V3 mid{0, 0, 0};
        for (size_t k = 0; k < 3; k++) {
            size_t v = size_t(c.mark.i[t + k]) * 3;
            mid = mid + V3{c.mark.v[v], c.mark.v[v + 1], c.mark.v[v + 2]} * (1.0f / 3);
        }
        int i = int(std::floor(mid.x * 2)), j = int(std::floor(mid.z * 2));
        if (i < 0 || j < 0 || i >= G || j >= G) continue;
        size_t q = size_t(j) * G + size_t(i);
        if (owner[q] >= 0) painted[size_t(owner[q])] += 1;
        for (int o = head[q]; o >= 0; o = over[size_t(o)].next) painted[size_t(over[size_t(o)].edge)] += 1;
    }
    for (size_t e = 0; e < E.size(); e++) {
        const Edge& g = E[e];
        if (g.cls > TERTIARY || !paved(g) || g.hw < 2.7f || g.fl & (F_ROUND | F_STONES) || (g.bare && g.cls > PRIMARY)) continue; // bare: the map says that it has no lines
        const LanePlan lanes = lane_plan(g);
        if (lanes.n[0] + lanes.n[1] < 2 && !(g.cls <= PRIMARY && !(g.fl & F_URBAN))) continue; // one lane needs no line
        V3 last{};
        bool have = false;
        for (size_t s = 0; s < g.p.size(); s++) {
            V3 p = g.p[s];
            bool in = p.x > 0 && p.z > 0 && p.x < 256 && p.z < 256 && L.bil(L.jn, p.x, p.z) < 0.05f;
            if (in && have) needed[e] += std::hypot(p.x - last.x, p.z - last.z);
            have = in;
            last = p;
        }
        if (needed[e] > 60 && painted[e] == 0) {
            for (V3 p : g.p)
                if (p.x > 0 && p.z > 0 && p.x < 256 && p.z < 256) {
                    tell(NO_MARKINGS, int(e), p.x, p.z, needed[e]);
                    break;
                }
        }
    }
}

void Inspector::inspectSquares() {
    std::vector<int> list = tiles();
    parallel(int(list.size()), "squares", [&](int k) {
        int t = list[size_t(k)], ti = t % NI + I0, tj = t / NI + J0;
        std::vector<std::vector<float>> souths(8), row(8);
        for (int j = 0; j < 8; j++) {
            std::vector<float> west;
            for (int i = 0; i < 8; i++) {
                double x = double(ti) * T + i * 256, z = double(tj) * T + j * 256;
                std::vector<float> east, south;
                if (x + 256 > x0 && x < x1 && z + 256 > z0 && z < z1) square(ti * 8 + i, tj * 8 + j, east, south, i ? &west : nullptr, j ? &souths[size_t(i)] : nullptr);
                west = east;
                row[size_t(i)] = south;
            }
            souths = row;
        }
    });
}

void Inspector::write(const std::string& folder, double seconds) {
    FILE* f = fopen((folder + "/roads.txt").c_str(), "w");
    if (!f) return;
    double km[12] = {};
    uint64_t n[12] = {};
    static const char* kinds[12] = {"motorway", "trunk", "primary", "secondary", "tertiary", "unclassified", "residential", "living street", "service", "track", "pedestrian", "runway"};
    uint32_t total = 0;
    for (uint32_t e = 0; e < core.NE; e++) {
        if (!wanted(core.nx[core.ea[e]] * 0.1, core.nz[core.ea[e]] * 0.1)) continue;
        total++;
        n[std::min<int>(core.ecl[e], 11)]++;
        km[std::min<int>(core.ecl[e], 11)] += double(core.elen[e]) / 1000;
    }
    for (FILE* out : {f, stdout}) {
        fprintf(out, "Inspection of every road: %u roads, %.0f km, %llu squares of 256 m built and checked, %llu heights measured, %.0f minutes\n\n", total, std::accumulate(km, km + 12, 0.0), (unsigned long long)squares.load(), (unsigned long long)samples.load(), seconds / 60);
        for (int k = 0; k < 11; k++) fprintf(out, "  %-14s %9llu roads %9.0f km\n", kinds[k], (unsigned long long)n[k], km[k]);
        fprintf(out, "\n  %-26s %8s %8s   %s\n", "fault", "roads", "places", "meaning");
        for (int k = 0; k < FAULTS; k++) fprintf(out, "  %-26s %8u %8zu   %s\n", kNames[k][0], report.count(k), report.places[k].size(), kNames[k][1]);
    }
    for (int k = 0; k < FAULTS; k++) {
        auto& v = report.places[k];
        if (v.empty()) continue;
        bool small = k == LOW_BRIDGE || k == CAR_BLOCKS;
        std::sort(v.begin(), v.end(), [&](const Place& a, const Place& b) { return a.size != b.size ? (small ? a.size < b.size : a.size > b.size) : a.x < b.x; });
        fprintf(f, "\n%s\n", kNames[k][0]);
        std::map<int, int> things;
        for (const Place& p : v) things[p.what]++;
        if (k == POST_ON_ROAD || k == TREE_ON_ROAD)
            for (auto& t : things) fprintf(f, "    %d x %s\n", t.second, t.first < 30 ? kThings[t.first] : ("plant " + std::to_string(t.first)).c_str());
        if (k == ENDS_NOWHERE || k == TRAPPED || k == ALMOST_JOINED)
            for (auto& t : things) fprintf(f, "    %d x %s\n", t.second, kinds[std::min(t.first, 11)]);
        for (size_t i = 0; i < v.size() && i < 400; i++) {
            const Place& p = v[i];
            fprintf(f, "  %8.2f  %10.1f %10.1f  %s %s\n", double(p.size), p.x, p.z, p.edge < core.NE ? kinds[std::min<int>(core.ecl[p.edge], 11)] : "runway", name(p.edge).c_str());
        }
    }
    fclose(f);
    // All places for the program that repairs the map
    f = fopen((folder + "/faults.csv").c_str(), "w");
    fprintf(f, "fault,road,x,z,size,what\n");
    for (int k = 0; k < FAULTS; k++)
        for (const Place& p : report.places[k]) fprintf(f, "%s,%u,%.1f,%.1f,%.3f,%d\n", kNames[k][0], p.edge, p.x, p.z, double(p.size), p.what);
    fclose(f);
}

} // namespace

int main(int count, char** a) {
    if (count < 3) {
        fprintf(stderr, "road_inspector <greece.map> <report folder> [-r x0 z0 x1 z1] [-t threads] [-s]\n");
        return 2;
    }
    Inspector p;
    bool squares = true, grid = false, houses = false, things = false;
    double look[3] = {0, 0, 0};
    std::string stations;
    for (int i = 3; i < count; i++) {
        std::string s = a[i];
        if (s == "-r" && i + 4 < count) p.x0 = atof(a[i + 1]), p.z0 = atof(a[i + 2]), p.x1 = atof(a[i + 3]), p.z1 = atof(a[i + 4]), i += 4;
        else if (s == "-t" && i + 1 < count) p.threads = atoi(a[++i]);
        else if (s == "-s") squares = false;
        else if (s == "-w") p.waves = true;
        else if (s == "-p" && i + 1 < count) stations = a[++i];
        else if (s == "-g") grid = true;
        else if (s == "-h") houses = true;
        else if (s == "-i") things = true; // with -d: what stands there
        else if (s == "-d" && i + 3 < count) look[0] = atof(a[i + 1]), look[1] = atof(a[i + 2]), look[2] = atof(a[i + 3]), i += 3;
    }
    if (stations.empty() && look[2] <= 0) { // nobody wants to find out after half an hour that the report cannot be written
        std::error_code e;
        std::filesystem::create_directories(a[2], e);
        const std::string test = std::string(a[2]) + "/faults.csv";
        FILE* f = fopen(test.c_str(), "ab");
        if (!f) {
            fprintf(stderr, "cannot write %s\n", test.c_str());
            return 1;
        }
        fclose(f);
    }
    if (!p.open(a[1])) {
        fprintf(stderr, "cannot open %s\n", a[1]);
        return 1;
    }
    { // lots of dealers and workshops, as in the game
        Bytes b;
        if (FILE* f = fopen("game/data/map/venues.bin", "rb")) {
            uint8_t part[4096];
            for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) b.insert(b.end(), part, part + n);
            fclose(f);
        }
        p.core.set_venues(b);
        b.clear();
        if (FILE* f = fopen("game/data/map/rocks.bin", "rb")) {
            uint8_t part[4096];
            for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;) b.insert(b.end(), part, part + n);
            fclose(f);
        }
        p.core.set_rocks(b);
        printf("%zu dealers and workshops\n", p.core.venues.size());
    }
    if (things && look[2] > 0) {
        for (int j = (int)std::floor((look[1] - look[2]) / 256); j <= (int)std::floor((look[1] + look[2]) / 256); j++)
            for (int i = (int)std::floor((look[0] - look[2]) / 256); i <= (int)std::floor((look[0] + look[2]) / 256); i++) {
                const auto c = p.core.build(0, i, j, 7);
                for (const auto& [kind, group] : c->inst)
                    for (size_t t = 0; t + 15 < group.t.size(); t += 16) printf("%d %.1f %.1f %.1f\n", kind, c->ox + (double)group.t[t + 3], c->oz + (double)group.t[t + 11], group.t[t + 7]);
                for (size_t v = 0; v < c->rail.nv(); v += 24)
                    if (int(c->rail.uv2[v * 2] + .5f) == 18) printf("cable %.1f %.1f %.1f\n", c->ox + (double)c->rail.v[v * 3], c->oz + (double)c->rail.v[v * 3 + 2], c->rail.v[v * 3 + 1]);
                for (size_t v = 0; v < c->mark.nv(); v += 40)
                    if (c->mark.uv2[v * 2] > 1.5f) printf("ditch %.1f %.1f %.1f\n", c->ox + (double)c->mark.v[v * 3], c->oz + (double)c->mark.v[v * 3 + 2], c->mark.v[v * 3 + 1]);
                for (const Cell::Lab& l : c->labs) printf("label %d %.1f %.1f %.1f %s\n", l.kind, c->ox + (double)l.p.x, c->oz + (double)l.p.z, l.p.y, l.name < p.names.size() ? p.names[l.name].c_str() : "");
            }
        return 0;
    }
    if (stations == "venues") { // is every lot of a dealer or workshop free and level, and can a car drive in from the road?
        std::atomic<size_t> next{0};
        std::mutex lock;
        std::vector<std::thread> pool;
        int blocked = 0, uneven = 0, inside = 0, noRoad = 0;
        const auto& V = p.core.venues;
        for (int i = 0; i < p.threads; i++)
            pool.emplace_back([&] {
                for (size_t k; (k = next++) < V.size();) {
                    const Venue& v = V[k];
                    const float s = std::sin(v.yaw), c = std::cos(v.yaw);
                    int walls = 0, things = 0;
                    float lowest = 1e9f, highest = -1e9f, step = 0;
                    std::set<std::pair<int, int>> cells;
                    for (float a : {-1.f, 1.f})
                        for (float b : {-.5f, 1.f}) {
                            const float lx = a * v.half(), lz = b > 0 ? v.deep() * .5f + v.yard() + 3 : -v.deep() * .5f;
                            cells.insert({(int)std::floor((v.x + lx * c + lz * s) / 256), (int)std::floor((v.z + lz * c - lx * s) / 256)});
                        }
                    float old[3] = {NAN, NAN, NAN};
                    std::vector<std::shared_ptr<Cell>> list;
                    for (auto [a, b] : cells) list.push_back(p.core.build(0, a, b, 7));
                    for (auto& cell : list) {
                        for (size_t t = 0; t + 8 < cell->col.size(); t += 9) {
                            float x = 0, y = 0, z = 0;
                            for (int q = 0; q < 3; q++) x += cell->col[t + q * 3] / 3, y += cell->col[t + q * 3 + 1] / 3, z += cell->col[t + q * 3 + 2] / 3;
                            const float d = v.distance(cell->ox + (double)x, cell->oz + (double)z, 1.6f);
                            if (d < -.4f && y > v.y - 1 && y < v.y + 5) walls++;
                        }
                        for (auto& [kind, group] : cell->inst)
                            for (size_t t = 0; t + 15 < group.t.size(); t += 16)
                                if (v.distance(cell->ox + (double)group.t[t + 3], cell->oz + (double)group.t[t + 11], .4f) < -.2f && std::fabs(group.t[t + 7] - v.y) < 4) things++;
                    }
                    bool road = false;
                    for (float lz = -v.deep() * .5f; lz < v.deep() * .5f + v.yard() + 4; lz += .5f) // from the back of the building onto the road
                        for (int w = 0; w < 3; w++) {
                            const float lx = float(w - 1) * v.half() * .6f;
                            const double x = v.x + lx * c + lz * s, z = v.z + lz * c - lx * s;
                            for (auto& q : list) {
                                const Cell2& cell = *std::static_pointer_cast<Cell2>(q);
                                if (x < cell.ox || z < cell.oz || x >= cell.ox + 256 || z >= cell.oz + 256) continue;
                                const int i2 = (int)((x - cell.ox) / cell.st + cell.latm + .5f), j2 = (int)((z - cell.oz) / cell.st + cell.latm + .5f);
                                const float h = cell.z[(size_t)j2 * cell.latn + i2];
                                if (lz < v.deep() * .5f) lowest = std::min(lowest, h - v.y), highest = std::max(highest, h - v.y);
                                if (old[w] == old[w]) step = std::max(step, std::fabs(h - old[w]));
                                old[w] = h;
                                if (lz > v.deep() * .5f + v.yard() + 2 && cell.sd[(size_t)j2 * cell.latn + i2] < 0) road = true;
                            }
                        }
                    std::lock_guard g(lock);
                    blocked += walls > 0, inside += things > 0, noRoad += !road;
                    const bool bad = highest > .02f || lowest < -.4f || step > .20f;
                    uneven += bad;
                    if (walls || things || bad || !road) printf("%s at %.0f %.0f: %d triangles of walls, %d things, ground %.2f..%.2f, largest step %.2f%s\n", v.kind == 1 ? "dealer" : "workshop", v.x, v.z, walls, things, lowest, highest, step, road ? "" : ", no road before it");
                }
            });
        for (std::thread& t : pool) t.join();
        printf("%zu buildings: %d with walls or rails on the lot, %d with things on it, %d uneven, %d without a road\n", V.size(), blocked, inside, uneven, noRoad);
        return 0;
    }
    if (!stations.empty()) { // where the petrol stations have room for pumps: x, z, height, direction of each
        std::vector<std::pair<int, int>> cells;
        for (int t : p.tiles()) {
            TileP q = p.core.tile(t % NI, t / NI, 8);
            if (!q || !q->pts) continue;
            for (uint32_t k = 0; k < q->pts->n; k++)
                if (q->pts->kind[k] == 10) cells.push_back({(int)std::floor(((t % NI + I0) * (double)T + q->pts->x[k] * .05) / 256), (int)std::floor(((t / NI + J0) * (double)T + q->pts->z[k] * .05) / 256)});
        }
        std::sort(cells.begin(), cells.end());
        cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
        std::vector<float> out;
        std::mutex lock;
        std::atomic<size_t> next{0};
        std::vector<std::thread> pool;
        for (int i = 0; i < p.threads; i++)
            pool.emplace_back([&] {
                for (size_t k; (k = next++) < cells.size();) {
                    auto c = p.core.build(0, cells[k].first, cells[k].second, 7);
                    std::lock_guard g(lock);
                    for (const Cell::Lab& l : c->labs)
                        if (l.kind == 10) out.insert(out.end(), {float(c->ox) + l.p.x, float(c->oz) + l.p.z, l.p.y, l.yaw});
                }
            });
        for (std::thread& t : pool) t.join();
        FILE* f = fopen(stations.c_str(), "wb");
        const uint32_t n = uint32_t(out.size() / 4);
        fwrite("GCPS", 1, 4, f), fwrite(&n, 4, 1, f), fwrite(out.data(), 4, out.size(), f);
        fclose(f);
        printf("%u petrol stations in %zu squares\n", n, cells.size());
        return 0;
    }
    if (look[2] > 0) {
        std::vector<Edge> E;
        const float r = float(look[2]);
        const int ox = int(look[0]), oz = int(look[1]);
        if (grid) { // the grid of the ground there: height / measured height / distance to water / kind of the ground + mouth or hole
            const int cx = int(std::floor(look[0] / 256)) * 256, cz = int(std::floor(look[1] / 256)) * 256;
            p.core.edges_in(cx, cz, -60, -60, 316, 316, E);
            ease_nodes(E);
            Lat L;
            L.fill(&p.core, cx, cz, 256, 2, 8, E, true);
            const int n = int(r / 2), i0 = (ox - cx) / 2 + L.m, j0 = (oz - cz) / 2 + L.m;
            if (const auto made = p.core.build(0, cx / 256, cz / 256, 7); made) // as the game has it
                L.cover = static_cast<const Cell2&>(*made).cover, L.sd = static_cast<const Cell2&>(*made).sd;
            for (int j = j0 - n; j <= j0 + n; j++) {
                for (int i = i0 - n; i <= i0 + n; i++) {
                    if (i < 0 || j < 0 || i >= L.N || j >= L.N) continue;
                    const size_t k = size_t(j * L.N + i);
                    printf("%5.1f/%4.1f/%3.0f/%d+%d ", double(L.z[k]), double(L.dem[k]), std::min(double(L.sd[k]), 99.0), L.cover.empty() ? 0 : L.cover[k], L.hole[k]);
                }
                printf("\n");
            }
            return 0;
        }
        if (houses) { // the houses there: place, storeys, kind of use, height, size
            const int a = int(std::floor(look[0] / T)), b = int(std::floor(look[1] / T));
            if (TileP t = p.core.tile(a - I0, b - J0, 4); t && t->blds)
                for (uint32_t k = 0; k < t->blds->n; k++) {
                    double x = 0, z = 0;
                    const uint32_t from = t->blds->off[k], to = t->blds->off[k + 1];
                    for (uint32_t v = from; v < to; v++) x += t->blds->xz[v * 2] * .2 / (to - from), z += t->blds->xz[v * 2 + 1] * .2 / (to - from);
                    x += a * T, z += b * T;
                    if (std::hypot(x - look[0], z - look[1]) < look[2]) printf("house %u at %.0f %.0f corners %u storeys %d use %d roof %d height %.1f\n", k, x, z, to - from, t->blds->fl[k], t->blds->use[k], t->blds->roof[k], double(t->blds->hm[k]));
                }
            return 0;
        }
        p.core.edges_in(ox, oz, -r, -r, r, r, E);
        Terrain ground(&p.core, ox - 400, oz - 400, ox + 400, oz + 400);
        for (const Edge& e : E) {
            printf("%u %s class %d%s%s%s%s level %d half %.1f median %d%s nodes %u %u length %.0f:", e.id, p.name(e.id).c_str(), e.cls, e.fl & F_BRIDGE ? " bridge" : "", e.fl & F_TUNNEL ? " tunnel" : "", e.fl & F_LINK ? " link" : "", e.fl & F_ONEWAY ? " oneway" : "", e.lev, double(e.hw), int(e.median), e.fl & F_REVERSE ? " reverse" : "", e.a, e.b, double(e.len_));
            for (size_t k = 0; k < e.p.size(); k += std::max<size_t>(1, (e.p.size() - 1) / 5)) printf(" (%.0f %.0f %.1f/%.1f)", double(e.p[k].x), double(e.p[k].z), double(e.p[k].y), double(ground.dem(ox + double(e.p[k].x), oz + double(e.p[k].z))));
            printf("\n");
        }
        // The grid along the tunnels: height above the road / distance to the border of a road on the ground / hole
        Lat L;
        E.clear();
        p.core.edges_in(ox - 128, oz - 128, -60, -60, 316, 316, E);
        ease_nodes(E);
        L.fill(&p.core, ox - 128, oz - 128, 256, 2, 8, E, true);
        for (const Edge& e : E) {
            if (!(e.fl & F_TUNNEL) || e.x0 > 128 + r || e.x1 < 128 - r || e.z0 > 128 + r || e.z1 < 128 - r) continue;
            printf("%u:\n", e.id);
            for (float at = 0; at <= e.len_; at += 2) {
                size_t k = 0;
                while (k + 2 < e.p.size() && e.s[k + 1] < at) k++;
                V3 d = e.p[k + 1] - e.p[k], q = e.p[k] + d * ((at - e.s[k]) / std::max(e.s[k + 1] - e.s[k], 1e-3f));
                float l = std::max(std::hypot(d.x, d.z), 1e-3f);
                printf("%5.0f m", double(at));
                for (int w = -2; w <= 2; w++) {
                    float x = q.x - d.z / l * e.hw * 0.5f * float(w), z = q.z + d.x / l * e.hw * 0.5f * float(w);
                    int i = int(x / 2 + 8.5f), j = int(z / 2 + 8.5f);
                    if (i < 0 || j < 0 || i >= L.N || j >= L.N) continue;
                    size_t c = size_t(j) * size_t(L.N) + size_t(i);
                    printf("  %5.1f/%5.1f/%d", double(L.z[c] - q.y), double(L.sd[c]), int(L.hole[c]));
                }
                printf("\n");
            }
        }
        return 0;
    }
    auto start = std::chrono::steady_clock::now();
    p.profiles();
    p.network();
    if (squares) p.inspectSquares();
    if (p.waves)
        for (int c = 0; c < 9; c++)
            for (int w = 0; w < 2; w++) {
                printf("%s %s", c < 9 ? std::to_string(c).c_str() : "", w ? "near a junction" : "on the way    ");
                for (int k = 0; k < 3; k++) {
                    auto& v = p.shake[c][w][k];
                    if (v.empty()) continue;
                    std::sort(v.begin(), v.end());
                    auto q = [&](double f) { return double(v[size_t(f * double(v.size() - 1))]); };
                    printf("  | %s 50 %% %.2f  90 %% %.2f  99 %% %.2f", k == 0 ? "surface m/s2" : k == 1 ? "profile m/s2" : "apart m", q(0.5), q(0.9), q(0.99));
                }
                printf("\n");
            }
    p.write(a[2], std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    return 0;
}

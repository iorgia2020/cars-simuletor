#include <array>
#include "world/map/CellBuilder.h"

namespace gr {
// instance kinds shared with the game
static inline void inst(Cell& c, int k, V3 p, float yaw, float sx, float sy, float sz, float a = 0, float b = 0, float d = 0, float e = 0) {
    auto& t = c.inst[k].t;
    float cs = std::cos(yaw), sn = std::sin(yaw);
    float m[16] = {cs * sx, 0, sn * sz, p.x, 0, sy, 0, p.y, -sn * sx, 0, cs * sz, p.z, a, b, d, e};
    t.insert(t.end(), m, m + 16);
}

void add_inst(Cell& c, int k, V3 p, float yaw, float sx, float sy, float sz, float a, float b, float d, float e) {
    inst(c, k, p, yaw, sx, sy, sz, a, b, d, e);
}

static const float PRI[12] = {30, 24, 18, 12, 8, 5, 4, 3, 2, 1, 1.5f, 40};

static inline float sqr(float v) {
    return v * v;
}

static inline bool ground_edge(const Edge& e) {
    return !(e.fl & (F_BRIDGE | F_TUNNEL));
}

struct Near {
    float d, lat, s, z;
    bool past;
    float x = 0, y = 0;
}; // lateral distance, signed side, chainage, height, the point on the middle line

static Near closest(const Edge& e, float x, float z) {
    Near r{1e9f, 0, 0, 0, false};
    size_t n = e.p.size();
    for (size_t i = 0; i + 1 < n; i++) {
        const V3 &a = e.p[i], &b = e.p[i + 1];
        float dx = b.x - a.x, dz = b.z - a.z, L = dx * dx + dz * dz;
        if (L < 1e-8f) continue;
        float t = ((x - a.x) * dx + (z - a.z) * dz) / L;
        bool pa = (i == 0 && t < 0) || (i + 2 == n && t > 1);
        t = clampf(t, 0, 1);
        float qx = x - a.x - dx * t, qz = z - a.z - dz * t, d = std::sqrt(qx * qx + qz * qz);
        if (d < r.d) {
            r.d = d;
            float cr = dx * (z - a.z) - dz * (x - a.x);
            r.lat = cr >= 0 ? d : -d;
            r.s = mixf(e.s[i], e.s[i + 1], t);
            r.z = mixf(a.y, b.y, t);
            r.past = pa;
            r.x = a.x + dx * t;
            r.y = a.z + dz * t;
        }
    }
    return r;
}

bool covers(const Edge& e, float x, float z, float more) {
    const float R = e.hw + more;
    if (x < e.x0 - R || x > e.x1 + R || z < e.z0 - R || z > e.z1 + R) return false;
    const Near n = closest(e, x, z);
    return !n.past && n.d < R;
}

// How much a road decides about the height at a point: s metres from its border (negative inside), half: of its width
static inline float inner(float s, float half) {
    const float c = clampf(-s / std::max(half, .5f), 0, 1);
    return .02f + .98f * c * c * (3 - 2 * c);
}

void ease_nodes(std::vector<Edge>& E) {
    struct End {
        int edge, side;
        V3 way;      // direction in which the road leaves the node
        float slope; // up, leaving the node
    };
    std::unordered_map<uint32_t, std::vector<End>> nodes;
    for (int e = 0; e < (int)E.size(); e++) {
        const Edge& g = E[e];
        const size_t n = g.p.size();
        if (n < 2 || g.len_ < 1 || g.cls > PEDES) continue;
        for (int side = 0; side < 2; side++) {
            const V3 o = side ? g.p[n - 1] : g.p[0];
            V3 t = o;
            float way = 0;
            for (size_t k = 1; k < n && way < std::min(5.f, g.len_ * .5f); k++) t = g.p[side ? n - 1 - k : k], way = side ? g.len_ - g.s[n - 1 - k] : g.s[k];
            const float l = std::max(std::hypot(t.x - o.x, t.z - o.z), 1e-3f);
            nodes[side ? g.b : g.a].push_back({e, side, {(t.x - o.x) / l, 0, (t.z - o.z) / l}, (t.y - o.y) / std::max(way, 1e-3f)});
        }
    }
    struct Bend {
        float d = 0, f = 0, l = 0; // height at the node, change of the slope there, length
    };
    std::vector<Bend> bend(E.size() * 2);
    static const float LONG[12] = {26, 26, 24, 20, 18, 16, 12, 10, 10, 8, 8, 20};
    for (auto& [id, v] : nodes) {
        if (v.size() < 2 || v.size() > 12) continue;
        std::sort(v.begin(), v.end(), [&](const End& a, const End& b) { return E[a.edge].id != E[b.edge].id ? E[a.edge].id < E[b.edge].id : a.side < b.side; });
        std::vector<uint8_t> used(v.size(), 0);
        bool main = true;
        float d = 0;
        V3 G{0, 0, 0};    // slope of the junction as a whole
        int lead = -1;    // the road that gives it
        auto adapt = [&](const End& q, float full) {
            Edge& g = E[q.edge];
            const float room = std::min(g.len_ * .5f, 27.f), f = std::min({full, room, 11.f}); // a square of the map sees no junction further away
            g.joint[q.side] = {true, G.x, G.z, f, std::min(std::max(LONG[g.cls] * .6f, 9.f), std::max(room - f, .5f))};
        };
        auto across = [&](const End& q) { // how far the road that leads reaches along this one
            const V3 a = v[lead].way;
            return (E[v[lead].edge].hw + .8f) / std::max(std::fabs(a.x * q.way.z - a.z * q.way.x), .35f);
        };
        for (;;) { // the most important way straight through the node first
            int a = -1, b = -1;
            float best = 0;
            for (size_t i = 0; i < v.size(); i++)
                for (size_t j = i + 1; j < v.size(); j++) {
                    if (used[i] || used[j]) continue;
                    const float c = -dot(v[i].way, v[j].way);
                    if (c < .75f) continue;
                    const float score = (PRI[E[v[i].edge].cls] + PRI[E[v[j].edge].cls]) * (c - .5f);
                    if (score > best) best = score, a = (int)i, b = (int)j;
                }
            if (a < 0) break;
            used[a] = used[b] = 1;
            const Edge &g = E[v[a].edge], &h = E[v[b].edge];
            const float kink = v[a].slope + v[b].slope;
            const float la = std::min(LONG[g.cls], g.len_ * .5f), lb = std::min(LONG[h.cls], h.len_ * .5f), l = std::min(la, lb);
            if (main) {
                d = clampf(kink * l * .25f, -.5f, .5f);
                lead = a;
                G = v[a].way * ((v[a].slope - v[b].slope) * .5f); // of the way straight through, at the node
                adapt(v[a], 0), adapt(v[b], 0);
            } else {
                adapt(v[a], across(v[a])), adapt(v[b], across(v[b]));
            }
            bend[v[a].edge * 2 + v[a].side] = {d, main ? -kink * .5f : -2 * d / std::max(la, .5f), la};
            bend[v[b].edge * 2 + v[b].side] = {d, main ? -kink * .5f : -2 * d / std::max(lb, .5f), lb};
            main = false;
        }
        if (lead < 0) { // nothing goes straight on: a plane that suits the two most important roads
            int a = 0, b = -1;
            for (size_t i = 1; i < v.size(); i++)
                if (PRI[E[v[i].edge].cls] > PRI[E[v[a].edge].cls]) a = (int)i;
            for (size_t i = 0; i < v.size(); i++)
                if ((int)i != a && (b < 0 || PRI[E[v[i].edge].cls] > PRI[E[v[b].edge].cls])) b = (int)i;
            const V3 p = v[a].way, q = v[b].way;
            const float det = p.x * q.z - p.z * q.x;
            if (std::fabs(det) > .35f) G = {(v[a].slope * q.z - v[b].slope * p.z) / det, 0, (p.x * v[b].slope - q.x * v[a].slope) / det};
            else G = p * v[a].slope;
            lead = a;
            adapt(v[a], E[v[a].edge].hw);
        }
        const float steep = std::hypot(G.x, G.z);
        if (steep > .22f) G = G * (.22f / steep);
        for (size_t i = 0; i < v.size(); i++) // roads that end here follow
            if (!used[i]) {
                const Edge& g = E[v[i].edge];
                const float l = std::min(LONG[g.cls], g.len_ * .5f);
                bend[v[i].edge * 2 + v[i].side] = {d, -2 * d / std::max(l, .5f), l};
                if ((int)i != lead) adapt(v[i], across(v[i]));
            }
    }
    for (size_t e = 0; e < E.size(); e++) {
        const Bend &a = bend[e * 2], &b = bend[e * 2 + 1];
        auto still = [](const Bend& q) { return std::fabs(q.d) < .003f && std::fabs(q.f) * q.l < .012f; };
        if (still(a) && still(b)) continue;
        Edge& g = E[e];
        std::vector<V3> p;
        std::vector<float> s;
        auto rise = [&](const Bend& q, float at) { // Hermite curve from the node to nothing
            if (q.l <= .01f || at >= q.l) return 0.f;
            const float t = at / q.l, u = 1 - t;
            return q.d * (1 + 2 * t) * u * u + q.f * q.l * t * u * u;
        };
        for (size_t k = 0; k < g.p.size(); k++) {
            if (k) {
                const V3 o = g.p[k - 1], w = g.p[k];
                const float from = g.s[k - 1], to = g.s[k];
                const bool near = from < a.l || to > g.len_ - b.l;
                const int parts = near ? std::max(1, (int)std::ceil((to - from) / 2.f)) : 1;
                for (int i = 1; i < parts; i++) {
                    const float t = (float)i / parts, at = from + (to - from) * t;
                    if (at > a.l + 2 && at < g.len_ - b.l - 2) continue;
                    p.push_back(o + (w - o) * t);
                    s.push_back(at);
                }
            }
            p.push_back(g.p[k]);
            s.push_back(g.s[k]);
        }
        for (size_t k = 0; k < p.size(); k++) p[k].y += rise(a, s[k]) + rise(b, g.len_ - s[k]);
        g.p = std::move(p);
        g.s = std::move(s);
    }
}

static float smin(float a, float b, float k) {
    if (k < .01f) return std::min(a, b);
    float h = std::max(k - std::fabs(a - b), 0.f) / k;
    return std::min(a, b) - h * h * k * .25f;
}

V3 Lat::normal(int i, int j) const {
    int a = std::max(i - 1, 0), b = std::min(i + 1, N - 1), c = std::max(j - 1, 0), d = std::min(j + 1, N - 1);
    const int k = j * N + i;
    auto h = [&](int q) { return ((hole[q] ^ hole[k]) & 4) && std::fabs(z[q] - z[k]) > 2.6f ? z[k] : z[q]; }; // the mouth of a tunnel is no slope
    return norm({(h(j * N + a) - h(j * N + b)) / ((b - a) * st), 1, (h(c * N + i) - h(d * N + i)) / ((d - c) * st)});
}

bool Lat::open(int p, int q, int r) const {
    const int h = (hole[p] & 3 ? 1 : 0) + (hole[q] & 3 ? 1 : 0) + (hole[r] & 3 ? 1 : 0);
    return h == 3 || (h && sd[p] >= 0 && sd[q] >= 0 && sd[r] >= 0 && (hole[p] | hole[q] | hole[r]) & 1);
}

float Lat::bil(const std::vector<float>& f, float x, float y) const {
    float u = clampf(x / st + m, 0, N - 1.001f), v = clampf(y / st + m, 0, N - 1.001f);
    int a = (int)u, b = (int)v;
    float fu = u - a, fv = v - b;
    const float* p = &f[b * N + a];
    if (fu >= fv) return p[0] + (p[1] - p[0]) * fu + (p[N + 1] - p[1]) * fv;
    return p[0] + (p[N] - p[0]) * fv + (p[N + 1] - p[N]) * fu;
} // same diagonal as the mesh

bool Lat::under(float x, float z_, float y, float height) const {
    int i = (int)(clampf(x / st + m, 0, N - 1.001f) + .5f), j = (int)(clampf(z_ / st + m, 0, N - 1.001f) + .5f);
    float d = deck[j * N + i];
    return d < 1e8f && d - 1.2f < y + height;
}

void Lat::fill(const Core* core, int ox_, int oz_, int size, float step, int margin, const std::vector<Edge>& E, bool fine) {
    ox = ox_;
    oz = oz_;
    st = step;
    m = margin;
    N = (int)(size / step) + 1 + 2 * m;
    int NN = N * N;
    float x0 = -m * st;
    dem.resize(NN);
    wsd.resize(NN);
    lvl.resize(NN);
    z.resize(NN);
    sd.assign(NN, 1e4f);
    lat.assign(NN, 1e4f);
    al.assign(NN, 0);
    ne.assign(NN, -1);
    jn.assign(NN, 0);
    hole.assign(NN, 0);
    deck.assign(NN, 1e9f);
    side.assign(NN, 9);
    struct Above { // a point of the grid under or beside a bridge, or in a tunnel
        int k, edge;
        float z, s, end; // height of its road, distance to its border, distance to the end that joins the ground
        bool past;
    };
    std::vector<Above> over, under, fz; // fz: the first metres inside of a tunnel
    struct Claim { // one of the roads that want a point of the grid
        int edge;
        float a, lat, along, z, v;
    };
    const int CL = 5;
    std::vector<Claim> claims((size_t)NN * CL);
    std::vector<uint8_t> count(NN, 0);
    std::vector<float> lo(NN, -1e9f), hi(NN, 1e9f), W(NN, 0), WZ(NN, 0), cap(NN, 1e9f), dmin(NN, 1e9f);
    Terrain T_(core, ox + (int)x0 - 40, oz + (int)x0 - 40, ox + size - (int)x0 + 40, oz + size - (int)x0 + 40);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            double x = ox + x0 + i * (double)st, y = oz + x0 + j * (double)st;
            int k = j * N + i;
            dem[k] = T_.shore(x, y, wsd[k], lvl[k]);
        }
    const float sh = std::max(2.9f, st * 1.45f);
    std::vector<float> bd(NN, 1e9f);
    std::vector<Near> bn(NN);
    std::vector<int> touched;
    touched.reserve(NN);
    std::unordered_map<uint32_t, std::vector<std::pair<int, int>>> nodes;
    for (int e = 0; e < (int)E.size(); e++) {
        nodes[E[e].a].push_back({e, 0});
        nodes[E[e].b].push_back({e, 1});
    }
    flat.assign(E.size(), 0);
    for (auto& q : nodes) {
        bool br = false;
        for (auto& p : q.second)
            if (!ground_edge(E[p.first])) br = true;
        if (br)
            for (auto& p : q.second)
                if (ground_edge(E[p.first])) flat[p.first] |= 1 << p.second;
    }
    // A wide road that ends at a narrow cross street does not reach beyond its far kerb
    std::vector<std::array<float, 2>> beyond(E.size(), {99.f, 99.f});
    for (auto& q : nodes) {
        if (q.second.size() < 3) continue;
        for (auto& p : q.second) {
            float w = 0;
            for (auto& o : q.second)
                if (o.first != p.first && ground_edge(E[o.first])) w = std::max(w, E[o.first].hw);
            if (w > 0) beyond[p.first][p.second] = w;
        }
    }
    for (int e = 0; e < (int)E.size(); e++) {
        const Edge& g = E[e];
        bool gnd = ground_edge(g);
        touched.clear();
        const float widest = std::max(g.hw, std::max(g.wa, g.wb)), RM = widest + sh + 62.f, hiB = x0 + (N - 1) * st;
        for (size_t s = 0; s + 1 < g.p.size(); s++) {
            const V3 &a = g.p[s], &b = g.p[s + 1];
            if (std::max(a.x, b.x) + RM < x0 || std::min(a.x, b.x) - RM > hiB || std::max(a.z, b.z) + RM < x0 || std::min(a.z, b.z) - RM > hiB)
                continue;
            float R = widest + 5.f;
            if (gnd) {
                float w0, l0;
                float mx = 0;
                int nq = 1 + (int)(std::hypot(b.x - a.x, b.z - a.z) / 12.f);
                for (int q = 0; q <= nq; q++) {
                    V3 v = a + (b - a) * ((float)q / nq);
                    mx = std::max(mx, std::fabs(T_.shore(ox + (double)v.x, oz + (double)v.z, w0, l0) - v.y));
                }
                R = widest + sh + 3.f + std::min(58.f, mx * 1.7f + 1.f);
            }
            float ax = std::min(a.x, b.x) - R, bx = std::max(a.x, b.x) + R, ay = std::min(a.z, b.z) - R, by = std::max(a.z, b.z) + R;
            int i0 = std::max(0, (int)std::ceil((ax - x0) / st)), i1 = std::min(N - 1, (int)std::floor((bx - x0) / st)),
                j0 = std::max(0, (int)std::ceil((ay - x0) / st)), j1 = std::min(N - 1, (int)std::floor((by - x0) / st));
            if (i0 > i1 || j0 > j1) continue;
            float dx = b.x - a.x, dz = b.z - a.z, L = dx * dx + dz * dz;
            if (L < 1e-8f) continue;
            float iL = 1 / L;
            bool f = s == 0, l = s + 2 == g.p.size();
            for (int j = j0; j <= j1; j++) {
                float y = x0 + j * st;
                for (int i = i0; i <= i1; i++) {
                    float x = x0 + i * st;
                    float t = ((x - a.x) * dx + (y - a.z) * dz) * iL;
                    bool pa = (f && t < 0) || (l && t > 1);
                    float tc = clampf(t, 0, 1);
                    float qx = x - a.x - dx * tc, qz = y - a.z - dz * tc, d = std::sqrt(qx * qx + qz * qz);
                    int k = j * N + i;
                    if (d >= bd[k] || d > R) continue;
                    if (bd[k] > 1e8f) touched.push_back(k);
                    bd[k] = d;
                    float cr = dx * (y - a.z) - dz * (x - a.x);
                    bn[k] = {d, cr >= 0 ? d : -d, mixf(g.s[s], g.s[s + 1], tc), mixf(a.y, b.y, tc), pa};
                    if (pa) {
                        float un = std::sqrt(L);
                        float al = (t < 0 ? -t : t - 1) * un;
                        bn[k].lat = cr / un;
                        bn[k].d = d;
                        if (flat[e] >> (t < 0 ? 0 : 1) & 1) bn[k].s = t < 0 ? -al : g.len_ + al;
                    }
                }
            }
        }
        float kc = g.cls >= SERVICE ? 1.3f : 1.05f, kf = .66f, pr = PRI[g.cls];
        for (int k : touched) {
            Near& q = bn[k];
            const float half = g.half(q.s);
            if (gnd)
                for (int side = 0; side < 2; side++) { // near a junction the road lies in the plane of the junction
                    const Edge::Joint& o = g.joint[side];
                    const float way = side ? g.len_ - q.s : q.s;
                    if (!o.on || way > o.full + o.fade || (o.full == 0 && !q.past)) continue;
                    const V3& p = side ? g.p.back() : g.p.front();
                    const float plane = p.y + clampf((x0 + (k % N) * st - p.x) * o.gx + (x0 + (k / N) * st - p.z) * o.gz, -1.5f, 1.5f);
                    q.z = mixf(plane, q.z, sstep(o.full, o.full + o.fade, way));
                }
            float s = q.d - half;
            if (const float reach = beyond[e][q.s > g.len_ * .5f]; q.past && q.s >= 0 && q.s <= g.len_ && reach < half) s = std::max(s, std::sqrt(std::max(q.d * q.d - q.lat * q.lat, 0.f)) - reach);
            float a = s;
            if (q.past && (q.s < 0 || q.s > g.len_)) {
                float al = q.s < 0 ? -q.s : q.s - g.len_;
                a = std::max(std::fabs(q.lat) - half, al);
                s = std::max(s, al);
            }
            bd[k] = 1e9f;
            if (gnd) {
                if (a < sd[k]) {
                    sd[k] = a;
                    lat[k] = q.lat;
                    ne[k] = e;
                    al[k] = clampf(q.s, 0, g.len_);
                }
                if (a < 8) {
                    Claim* c = &claims[(size_t)k * CL];
                    int at = count[k];
                    if (at == CL) {
                        at = 0;
                        for (int i = 1; i < CL; i++)
                            if (c[i].a > c[at].a) at = i;
                        if (c[at].a <= a) at = -1;
                    } else
                        count[k]++;
                    if (at >= 0) c[at] = {e, a, q.lat, clampf(q.s, 0, g.len_), q.z, a};
                }
                float u = std::max(0.f, s + .5f);
                float w = pr * (inner(s, half) * std::exp(-2.f * u * u) + 1e-4f / (1 + s * s)); // each road counts most in its own middle, so that nothing jumps at its border
                W[k] += w;
                WZ[k] += w * q.z;
                float o = std::max(0.f, s - sh);
                float kff = wsd[k] < 3 ? 2.6f : kf;
                lo[k] = std::max(lo[k], q.z - kff * o);
                hi[k] = std::min(hi[k], q.z + kc * o);
                dmin[k] = std::min(dmin[k], s);
            } else {
                auto chk = [&](uint32_t n) {
                    for (auto& p : nodes[n])
                        if (ground_edge(E[p.first])) return true;
                    return false;
                };
                if (g.fl & F_BRIDGE) {
                    if (s < 4.8f) {
                        bool g0 = q.s < 6 && chk(g.a), g1 = q.s > g.len_ - 6 && chk(g.b);
                        over.push_back({k, e, q.z, s, g0 ? q.s : (g1 ? g.len_ - q.s : 99.f), q.past});
                    }
                } else if (s < 2.4f && !q.past) {
                    float se = std::min(q.s, g.len_ - q.s);
                    if (se < 4.6f && chk(q.s < g.len_ * .5f ? g.a : g.b))
                        fz.push_back({k, e, q.z, s, se, false});
                    else if (s < 1.0f)
                        under.push_back({k, e, q.z, s, se, false});
                }
            }
        }
    }
    // Roads beside each other at different heights need room for the slope between them: both borders step back, that of the smaller road more
    for (int k = 0; k < NN; k++) {
        if (count[k] < 2) continue;
        Claim* c = &claims[(size_t)k * CL];
        bool any = false;
        for (int i = 0; i < count[k]; i++) {
            const Edge& e = E[c[i].edge];
            float cut = 0;
            for (int j = 0; j < count[k]; j++) {
                if (i == j) continue;
                float dz = std::fabs(c[i].z - c[j].z), need = std::min(dz * 2, 2.8f), gap = c[i].a + c[j].a;
                if (dz < .3f || gap >= need) continue;
                float share = PRI[E[c[j].edge].cls] / (PRI[e.cls] + PRI[E[c[j].edge].cls]);
                cut = std::max(cut, (need - gap) * share * sstep(.3f, .8f, dz));
            }
            c[i].v = c[i].a + std::min(cut, std::max(e.hw - 1.1f, 0.f)); // one lane stays in any case
            any |= cut > 0;
        }
        if (!any) continue;
        int own = 0;
        float w = 0, h = 0;
        for (int i = 0; i < count[k]; i++) {
            if (c[i].v < c[own].v) own = i;
            float u = PRI[E[c[i].edge].cls] * inner(c[i].a, E[c[i].edge].hw) / sqr(.35f + std::max(c[i].v, 0.f));
            w += u;
            h += u * c[i].z;
        }
        sd[k] = c[own].v;
        lat[k] = c[own].lat;
        ne[k] = c[own].edge;
        al[k] = c[own].along;
        W[k] = 1;
        WZ[k] = h / w;
    }
    houses.load(core, ox, oz, x0 - 32, x0 + (N - 1) * st + 32);
    lay_grounds(core, size);
    if (fine && apron >= 0) find_stations(core, *this, E, size);
    auto pave = [&](float ax, float az, float bx, float bz, int edge, const std::function<float(float, float)>& distance) { // more ground that belongs to the road
        for (int j = std::max(0, (int)std::ceil((az - 3 - x0) / st)); j <= std::min(N - 1, (int)std::floor((bz + 3 - x0) / st)); j++)
            for (int i = std::max(0, (int)std::ceil((ax - 3 - x0) / st)); i <= std::min(N - 1, (int)std::floor((bx + 3 - x0) / st)); i++) {
                int k = j * N + i;
                float d = distance(x0 + i * st, x0 + j * st);
                dmin[k] = std::min(dmin[k], std::max(d, 0.f));
                if (d >= sd[k]) continue;
                sd[k] = d;
                lat[k] = al[k] = 0;
                ne[k] = edge;
            }
    };
    for (const Lot& l : lots) pave(l.x0, l.z0, l.x1, l.z1, l.edge, [&](float x, float z) { return std::max(l.distance(x, z), .4f - houses.distance(x, z, 3)); });
    for (const Station& o : stations) pave(o.q.x - 14, o.q.z - 14, o.q.x + 14, o.q.z + 14, apron, [&](float x, float z) { return o.distance(x, z); });
    venues.clear();
    core->venues_near(ox + size * .5, oz + size * .5, size * .72f + 60, venues);
    if (apron >= 0)
        for (const Venue* o : venues) {
            const float vx = (float)(o->x - ox), vz = (float)(o->z - oz);
            pave(vx - 28, vz - 28, vx + 28, vz + 28, apron, [&](float x, float z) { return o->distance(ox + (double)x, oz + (double)z, 1.8f); });
        }
    raw = sd;
    if (fine) // the asphalt ends at the walls of houses; a lane in the middle stays, except where the road ends at the house
        for (int k = 0; k < NN; k++) {
            if (sd[k] > .2f || ne[k] < 0 || E[ne[k]].p.empty()) continue;
            const Edge& e = E[ne[k]];
            const bool last = (al[k] < 7 && nodes[e.a].size() == 1) || (al[k] > e.len_ - 7 && nodes[e.b].size() == 1);
            if (std::fabs(lat[k]) < 1.2f && !last) continue;
            const float d = houses.distance(x0 + (k % N) * st, x0 + (k / N) * st, 3);
            if (d < 3) sd[k] = std::max(sd[k], .15f - d);
        }
    // junction corner radii
    for (auto& q : nodes) {
        auto& v = q.second;
        if (v.size() < 2) continue;
        std::vector<std::pair<int, int>> g;
        for (auto& p : v)
            if (ground_edge(E[p.first])) g.push_back(p);
        if (g.size() < 2) continue;
        const Edge& e0 = E[g[0].first];
        V3 c = g[0].second ? e0.p.back() : e0.p.front();
        float mh = 0;
        std::vector<V3> dir;
        std::vector<float> kk;
        for (auto& p : g) {
            const Edge& e = E[p.first];
            mh = std::max(mh, e.hw);
            size_t n = e.p.size();
            size_t i = p.second ? n - 1 : 0;
            V3 o = e.p[i];
            V3 t = o;
            for (size_t h = 1; h < n; h++) {
                t = e.p[p.second ? n - 1 - h : h];
                if (std::hypot(t.x - o.x, t.z - o.z) > e.hw + 2) break;
            }
            float l = std::max(std::hypot(t.x - o.x, t.z - o.z), 1e-3f);
            dir.push_back({(t.x - o.x) / l, 0, (t.z - o.z) / l});
        }
        float R = mh * 1.3f + 11.f;
        int i0 = std::max(0, (int)std::ceil((c.x - R - x0) / st)), i1 = std::min(N - 1, (int)std::floor((c.x + R - x0) / st)),
            j0 = std::max(0, (int)std::ceil((c.z - R - x0) / st)), j1 = std::min(N - 1, (int)std::floor((c.z + R - x0) / st));
        if (i0 > i1 || j0 > j1) continue;
        std::vector<float> ds(g.size()), hs(g.size()), widest(g.size() * g.size(), 1e9f); // rounding of every pair of roads, less where a house stands at the corner
        houses.around(c.x, c.z, R, [&](const Houses::Wall& w) {
            float dx = w.b.x - w.a.x, dz = w.b.y - w.a.y;
            int steps = std::max(1, (int)std::ceil(std::hypot(dx, dz) / .8f));
            for (int q = 0; q <= steps; q++) {
                float x = w.a.x + dx * q / steps, y = w.a.y + dz * q / steps;
                if (std::hypot(x - c.x, y - c.z) > R) continue;
                for (size_t a = 0; a < g.size(); a++) ds[a] = closest(E[g[a].first], x, y).d - E[g[a].first].hw;
                for (size_t a = 0; a < g.size(); a++)
                    for (size_t b = a + 1; b < g.size(); b++) {
                        float apart = std::fabs(ds[a] - ds[b]), room = std::max(std::min(ds[a], ds[b]) - .9f, 0.f); // smin() may come so much closer to the wall
                        float& k = widest[a * g.size() + b];
                        k = std::min(k, apart + 2 * room + 2 * std::sqrt(room * (room + apart)));
                    }
            }
        });
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                float x = x0 + i * st, y = x0 + j * st;
                float r = std::hypot(x - c.x, y - c.z);
                if (r > R) continue;
                int k = j * N + i;
                if (g.size() >= 3) jn[k] = std::max(jn[k], 1 - sstep(mh * .9f + 1, mh * 1.3f + 7, r));
                float fade = 1 - sstep(R * .75f, R, r);
                for (size_t a = 0; a < g.size(); a++) {
                    const Edge& e = E[g[a].first];
                    Near w = closest(e, x, y);
                    ds[a] = w.d - e.hw;
                    hs[a] = w.z;
                }
                float best = 1e9f;
                for (size_t a = 0; a < g.size(); a++)
                    for (size_t b = a + 1; b < g.size(); b++) {
                        float cr = std::fabs(dir[a].x * dir[b].z - dir[a].z * dir[b].x);
                        float dt = dir[a].x * dir[b].x + dir[a].z * dir[b].z;
                        float f = sstep(.25f, .85f, cr);
                        if (dt > .3f) f *= .6f;
                        const Edge &ea = E[g[a].first], &eb = E[g[b].first];
                        float rad = (ea.cls <= SECONDARY && eb.cls <= SECONDARY) ? 7.5f : (ea.cls <= TERTIARY || eb.cls <= TERTIARY ? 5.5f : 3.6f);
                        if (ea.cls >= SERVICE || eb.cls >= SERVICE) rad = 2.6f;
                        float first = std::min(ds[a], ds[b]), more = first - smin(ds[a], ds[b], std::min(rad * 1.15f * f, widest[a * g.size() + b]) * fade);
                        more *= 1 - sstep(.3f, .8f, std::fabs(hs[a] - hs[b]));
                        if (more > 0) best = std::min(best, first - more);
                    }
                if (best < sd[k]) sd[k] = best;
            }
    }
    for (int k = 0; k < NN; k++) {
        float h = dem[k];
        int e = ne[k];
        if (fine) {
            double wx = ox + x0 + (k % N) * (double)st, wz = oz + x0 + (k / N) * (double)st;
            float am = sstep(5, 24, dmin[k]) * sstep(2, 30, wsd[k]);
            if (!cover.empty() && cover[k] >= 14) am = 0; // a square is laid even
            else if (houses.distance(x0 + (k % N) * st, x0 + (k / N) * st, 14) < 14) am *= .25f; // between houses the ground was levelled
            if (am > 0) {
                int c = T_.cls(wx, wz);
                float a =
                    c == 1
                        ? .75f
                        : (c == 2 || c == 4 ? .32f : (c == 5 || c == 6 || c == 16 ? .25f : (c == 11 || c == 12 || c == 7 || c == 18 ? .03f : .12f)));
                h += am * a * (vnoise(wx * .11, wz * .11, 1) + .5f * vnoise(wx * .29, wz * .29, 2));
            }
        }
        if (e >= 0) {
            float env;
            if (lo[k] > hi[k])
                env = W[k] > 0 ? WZ[k] / W[k] : (lo[k] + hi[k]) * .5f;
            else
                env = clampf(h, lo[k], core->rocks.bare(ox + x0 + (k % N) * (double)st, oz + x0 + (k / N) * (double)st) && dmin[k] > 2.2f ? std::max(hi[k], h) : hi[k]); // the road goes round the rocks of Meteora, they are not cut away for it
            float zr = W[k] > 0 ? WZ[k] / W[k] : env;
            h = mixf(zr, env, sstep(.4f, sh, dmin[k]));
        }
        z[k] = h;
    }
    if (fine && !cover.empty()) { // squares and paved places: one calm slope from street to street
        std::vector<double> sum((size_t)(N + 1) * (N + 1)), num(sum.size());
        for (int pass = 0; pass < 2; pass++) {
            for (int j = 0; j < N; j++) {
                double a = 0, b = 0;
                for (int i = 0; i < N; i++) {
                    const int k = j * N + i;
                    const bool on = cover[k] >= 14 || (ne[k] >= 0 && sd[k] < 0);
                    a += on ? z[k] : 0, b += on;
                    sum[(size_t)(j + 1) * (N + 1) + i + 1] = sum[(size_t)j * (N + 1) + i + 1] + a, num[(size_t)(j + 1) * (N + 1) + i + 1] = num[(size_t)j * (N + 1) + i + 1] + b;
                }
            }
            std::vector<float> was = z;
            for (int j = 0; j < N; j++)
                for (int i = 0; i < N; i++) {
                    const int k = j * N + i;
                    if (cover[k] < 14 || (ne[k] >= 0 && sd[k] < .3f)) continue;
                    const int R = 4, i0 = std::max(i - R, 0), i1 = std::min(i + R, N - 1) + 1, j0 = std::max(j - R, 0), j1 = std::min(j + R, N - 1) + 1;
                    auto box = [&](const std::vector<double>& f) { return f[(size_t)j1 * (N + 1) + i1] - f[(size_t)j0 * (N + 1) + i1] - f[(size_t)j1 * (N + 1) + i0] + f[(size_t)j0 * (N + 1) + i0]; };
                    const float mean = (float)(box(sum) / std::max(box(num), 1.));
                    z[k] = mixf(was[k], mean, ne[k] >= 0 ? sstep(.3f, 4.f, sd[k]) : 1.f);
                }
        }
    }
    { // Slopes of rock. All of it looks at most eight points far, so that neighbouring squares agree
        auto far = [&](int k) { return dmin[k] > sh + .8f && wsd[k] > 2 && !(ne[k] >= 0 && sd[k] < 1) && !core->rocks.in(ox + x0 + (k % N) * (double)st, oz + x0 + (k / N) * (double)st, 1); };
        std::vector<float> was;
        for (int pass = 0; pass < 4; pass++) { // where the influence of a road ends no curtain of walls stays
            was = z;
            for (int j = 1; j + 1 < N; j++)
                for (int i = 1; i + 1 < N; i++) {
                    const int k = j * N + i;
                    if (!far(k)) continue;
                    const float a = was[k - 1], b = was[k + 1], c = was[k - N], d = was[k + N], most = std::max({std::fabs(a - was[k]), std::fabs(b - was[k]), std::fabs(c - was[k]), std::fabs(d - was[k])});
                    z[k] = mixf(was[k], (a + b + c + d) * .25f, .75f * sstep(1.15f, 1.9f, most / st));
                }
        }
        was = z;
        const int w = std::max(1, (int)std::lround(4 / st));
        for (int j = w; j + w < N; j++)
            for (int i = w; i + w < N; i++) {
                const int k = j * N + i;
                if (!far(k)) continue;
                const float steep = std::hypot(was[k + w] - was[k - w], was[k + w * N] - was[k - w * N]) / (2 * w * st);
                if (steep < .22f) continue;
                float much = sstep(sh + .8f, sh + 9.f, dmin[k]) * sstep(2, 20, wsd[k]);
                if (fine && much > 0) much *= sstep(2, 9, houses.distance(x0 + i * st, x0 + j * st, 9.5f));
                if (much > 0) z[k] = was[k] + much * crag(ox + x0 + i * (double)st, oz + x0 + j * (double)st, was[k], steep, st);
            }
    }
    for (const Venue* o : venues) { // level ground below the building, the yard goes over into the road
        const float vx = (float)(o->x - ox), vz = (float)(o->z - oz), s = std::sin(o->yaw), c = std::cos(o->yaw);
        for (int j = std::max(0, (int)std::ceil((vz - 34 - x0) / st)); j <= std::min(N - 1, (int)std::floor((vz + 34 - x0) / st)); j++)
            for (int i = std::max(0, (int)std::ceil((vx - 34 - x0) / st)); i <= std::min(N - 1, (int)std::floor((vx + 34 - x0) / st)); i++) {
                const int k = j * N + i;
                const float px = x0 + i * st, pz = x0 + j * st, d = o->distance(ox + (double)px, oz + (double)pz);
                if (d > 5 || (d > 0 && ne[k] >= 0 && ne[k] != apron && sd[k] < .5f)) continue;
                const float lz = (px - vx) * s + (pz - vz) * c - o->deep() * .5f;
                const float own = 1 - sstep(1.5f, o->yard() + .8f, lz); // 1 at the building, 0 at the road
                z[k] = mixf(z[k], o->y - .03f, own * (1 - sstep(.4f, 5.f, d)));
            }
    }
    for (const Ground& g : grounds) { // sports grounds are level
        if (g.kind < 21) continue;
        for (int j = std::max(0, (int)std::ceil((g.z0 - 5 - x0) / st)); j <= std::min(N - 1, (int)std::floor((g.z1 + 5 - x0) / st)); j++)
            for (int i = std::max(0, (int)std::ceil((g.x0 - 5 - x0) / st)); i <= std::min(N - 1, (int)std::floor((g.x1 + 5 - x0) / st)); i++) {
                const int k = j * N + i;
                if (ne[k] >= 0 && sd[k] < 1.f) continue;
                const float x = x0 + i * st, y = x0 + j * st;
                float best = 1e9f;
                if (cover[k] == g.kind) best = 0;
                else
                    for (size_t a = 0, b = g.p.size() - 1; a < g.p.size(); b = a++) {
                        const V2 &u = g.p[b], &v = g.p[a];
                        const float dx = v.x - u.x, dz = v.y - u.y, l = dx * dx + dz * dz, t = l > 0 ? clampf(((x - u.x) * dx + (y - u.y) * dz) / l, 0, 1) : 0;
                        best = std::min(best, std::hypot(x - u.x - dx * t, y - u.y - dz * t));
                    }
                if (best < 5) z[k] = mixf(z[k], g.y, (1 - sstep(1.f, 5.f, best)) * (ne[k] >= 0 ? sstep(1.f, 4.f, sd[k]) : 1.f));
            }
    }
    sites.clear();
    core->sites_near(ox + (double)x0, oz + (double)x0, ox + x0 + (N - 1) * (double)st, oz + x0 + (N - 1) * (double)st, sites);
    for (const Site* o : sites) { // level ground below real buildings
        if (!o->level) continue;
        const float vx = (float)(o->x - ox), vz = (float)(o->z - oz), m1 = o->blend + 1;
        for (int j = std::max(0, (int)std::ceil((vz + o->z0 - m1 - x0) / st)); j <= std::min(N - 1, (int)std::floor((vz + o->z1 + m1 - x0) / st)); j++)
            for (int i = std::max(0, (int)std::ceil((vx + o->x0 - m1 - x0) / st)); i <= std::min(N - 1, (int)std::floor((vx + o->x1 + m1 - x0) / st)); i++) {
                const int k = j * N + i;
                const float d = o->distance(ox + (double)(x0 + i * st), oz + (double)(x0 + j * st));
                if (d > o->blend || (ne[k] >= 0 && sd[k] < 1.f && d > -1.5f)) continue;
                const float road = ne[k] >= 0 ? sstep(1.f, 4.f, sd[k]) : 1.f; // the street beside it keeps its height
                z[k] = mixf(z[k], o->y - .04f, (1 - sstep(.2f, std::max(o->blend, .3f), d)) * (d < 0 ? 1.f : road));
            }
    }
    auto beside = [&](const Above& o) { // is the middle of the road on the ground outside of the bridge or tunnel?
        Near r = closest(E[ne[o.k]], x0 + (o.k % N) * st, x0 + (o.k / N) * st);
        return closest(E[o.edge], r.x, r.y).d > E[o.edge].hw + .4f;
    };
    for (const Above& o : over) {
        deck[o.k] = std::min(deck[o.k], o.z);
        float up = o.z - z[o.k];
        bool road = sd[o.k] < .6f && ne[o.k] >= 0, close = std::fabs(up) < .6f;
        if (!o.past && close) side[o.k] = std::min(side[o.k], o.s);
        if (o.s < -.15f && !o.past && o.end <= 3.2f) hole[o.k] |= 2;
        if (o.past) continue;
        if (road && close) { // a carriageway that joins the bridge or runs beside it: both surfaces meet
            z[o.k] = mixf(z[o.k], o.z - .04f, (1 - sstep(.2f, 4.4f, o.s)) * (1 - sstep(.3f, .6f, std::fabs(up))));
            continue;
        }
        if (road && up > -4.f && up < 4.4f && o.s < 2.4f && beside(o)) sd[o.k] = std::max(sd[o.k], std::min(.9f - o.s, sd[o.k] + std::max(E[ne[o.k]].hw - 1.1f, 0.f))); // the wall of the ramp narrows the road at its foot
        if (o.s < 1.6f && o.end > 3.2f && !(sd[o.k] < 0 && up < 0)) cap[o.k] = std::min(cap[o.k], o.z - 1.35f);
    }
    for (int k = 0; k < NN; k++)
        if (cap[k] < 1e7f) z[k] = std::min(z[k], cap[k]);
    // iron out height differences where roads meet
    std::vector<int> js;
    for (int j = 1; j < N - 1; j++)
        for (int i = 1; i < N - 1; i++) {
            int k = j * N + i;
            if (sd[k] < 1.f) js.push_back(k);
        }
    if (!js.empty() && st < 3) {
        std::vector<float> t(js.size());
        for (int it = 0; it < 7; it++) {
            for (size_t q = 0; q < js.size(); q++) {
                int k = js[q];
                float mean = 0, weight = 0;
                for (int o : {1, N, N + 1, N - 1}) { // pairs of opposite points, so that a slope stays as it is
                    if (sd[k - o] > 1.f || sd[k + o] > 1.f) continue; // the ground beside the road
                    const float a = z[k - o] - z[k], b = z[k + o] - z[k], w = 1 - sstep(1.2f, 2.5f, std::max(std::fabs(a), std::fabs(b))); // not the road below
                    mean += (a + b) * .5f * w, weight += w;
                }
                mean = weight > 0 ? mean / std::max(weight, 1.f) : 0;
                t[q] = z[k] + mean * .7f * sstep(.0015f, .008f, std::fabs(mean)); // only where it is not even
            }
            for (size_t q = 0; q < js.size(); q++) z[js[q]] = t[q];
        }
    }
    for (auto& q : fz) {
        if (q.s > 1.0f && (sd[q.k] < 1.5f && z[q.k] - q.z < 4.5f)) continue; // a street beside the mouth
        const bool high = z[q.k] - q.z > 2.6f;
        if (!(sd[q.k] < 2.9f && high) || q.end < 2.9f) { // the first metres inside a tunnel stay level with the road
            if (high) lid.emplace(q.k, z[q.k]), hole[q.k] |= 4;
            z[q.k] = q.z - .03f;
        } // otherwise a road passes right above
        else if (q.s < 1.0f) under.push_back(q);
    }
    if (in_harbour(ox + size * .5, oz + size * .5, size * .8)) // the ground is as low as the quay up to its wall, marble behind it
        for (int k = 0; k < NN; k++) {
            if (wsd[k] > 18 || sd[k] < .3f || !in_harbour(ox + x0 + (k % N) * (double)st, oz + x0 + (k / N) * (double)st, 0)) continue;
            if (behind_quay(wsd[k], sd[k]) < 2.05f) z[k] = std::min(dem[k], 1.12f);
            else if (!cover.empty() && cover[k] < 14) cover[k] = 15;
        }
    if (fine) { // splinters of ground between two carriageways, smaller than one step of the grid: asphalt
        std::vector<int> small;
        for (int j = 1; j + 1 < N; j++)
            for (int i = 1; i + 1 < N; i++) {
                const int k = j * N + i;
                if (sd[k] < 0 || sd[k] > .9f || ne[k] < 0 || hole[k]) continue;
                int road = 0;
                float low = z[k], high = z[k]; // between roads of different height it is the slope
                for (int b = -1; b <= 1; b++)
                    for (int a = -1; a <= 1; a++) road += sd[k + b * N + a] < 0, low = std::min(low, z[k + b * N + a]), high = std::max(high, z[k + b * N + a]);
                if (road >= 6 && high - low < .45f && houses.distance(x0 + i * st, x0 + j * st, 2) > 1.6f) small.push_back(k); // beside a house the ground stays
            }
        for (int k : small) sd[k] = -.4f;
    }
    for (const Above& q : under) {
        float up = z[q.k] - q.z;
        if (up > (q.end < 7 ? 5.4f : 4.1f) || up < -3.f) continue; // enough ground above it: the roof of the tunnel is made lower there, see room()
        if (sd[q.k] < .6f && ne[q.k] >= 0) {
            if (up > 4.1f) continue; // a street on the roof of the tunnel
            if (q.s > -.3f || beside(q)) { // a street beside the way down
                sd[q.k] = std::max(sd[q.k], 1.3f - q.s);
                if (q.s > .4f) continue;
            }
        }
        hole[q.k] |= 1;
    }
}

struct Bld { // mesh writer with shared lattice and cut vertices
    Cell& c;
    const Lat& L;
    int kx;
    std::vector<int> gv, rv, gc, rc; // lattice and cut-point indices

    Bld(Cell& c_, const Lat& l) : c(c_), L(l), kx(l.N) {
        gv.assign(l.N * l.N, -1);
        rv = gv;
        gc.assign(l.N * l.N * 3, -1);
        rc = gc;
    }
};

static void vert(Mesh& m, V3 p, V3 n, float u, float v, const uint8_t* col, float u2, float v2) {
    m.v.insert(m.v.end(), {p.x, p.y, p.z});
    m.n.insert(m.n.end(), {n.x, n.y, n.z});
    m.uv.insert(m.uv.end(), {u, v});
    m.uv2.insert(m.uv2.end(), {u2, v2});
    m.c.insert(m.c.end(), col, col + 4);
}

static void quad(Mesh& m, V3 a, V3 b, V3 c, V3 d, V3 n, const uint8_t* col, float u0, float v0, float u1, float v1, float mat = 0, float mat2 = 0) {
    int k = (int)m.nv();
    vert(m, a, n, u0, v0, col, mat, mat2);
    vert(m, b, n, u1, v0, col, mat, mat2);
    vert(m, c, n, u1, v1, col, mat, mat2);
    vert(m, d, n, u0, v1, col, mat, mat2);
    m.i.insert(m.i.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
}

void qd(Mesh& m, V3 a, V3 b, V3 c, V3 d, const uint8_t* col, float u0, float v0, float u1, float v1, float mat, float mat2) {
    V3 n = norm(cross(d - a, b - a));
    quad(m, a, b, c, d, n, col, u0, v0, u1, v1, mat, mat2);
}

float crag(double x, double z, float y, float steep, float grid) {
    const float rocky = sstep(.22f, .78f, steep) * (.75f + .55f * std::min(steep, 1.2f));
    if (rocky <= 0) return 0;
    auto ridge = [](double u, double v, uint32_t seed) { const float n = 1 - std::fabs(vnoise(u, v, seed)); return n * n - .45f; }; // sharp above, round below
    const double bx = x + 14 * (double)vnoise(x / 61, z / 61, 31), bz = z + 14 * (double)vnoise(x / 61, z / 61, 32); // nothing lies in straight rows
    float h = 11.f * ridge(bx / 96, bz / 96, 33) + (grid <= 20 ? 5.4f * ridge(bx / 41, bz / 41, 34) : 0.f);
    if (grid <= 5) {
        h += 2.1f * ridge(bx / 15, bz / 15, 35);
        const float cliff = sstep(.55f, 1.1f, steep); // layers of limestone: ledges and small walls, a little slanting
        if (cliff > 0) {
            const float high = 5.5f + 2.5f * vnoise(x / 140, z / 140, 36), t = (y + (float)(x * .05 - z * .035) + 5 * vnoise(x / 47, z / 47, 37)) / high, f = t - std::floor(t);
            h += cliff * high * .62f * (sstep(.30f, .72f, f) - f);
        }
    }
    if (grid <= 2.5f) h += .75f * ridge(x / 5.7, z / 5.7, 38) + .30f * vnoise(x / 2.9, z / 2.9, 39);
    return h * rocky;
}

void lay(Mesh& m, const Lat& L, V3 a, V3 b, V3 c, V3 d, const uint8_t* col, float u0, float v0, float u1, float v1, float lift, float kind_) {
    struct P {
        float x, z, u, v; // x and z in steps of the grid
    };
    auto grid = [&](V3 p, float u, float v) { return P{p.x / L.st, p.z / L.st, u, v}; };
    std::array<P, 16> poly{grid(a, u0, v0), grid(b, u1, v0), grid(c, u1, v1), grid(d, u0, v1)}; // a convex piece never gets more corners than 4 + 6
    float area = 0;
    for (int i = 0; i < 4; i++) area += poly[i].x * poly[(i + 1) & 3].z - poly[(i + 1) & 3].x * poly[i].z;
    if (std::fabs(area) < 1e-7f) return;
    if (area < 0) std::reverse(poly.begin(), poly.begin() + 4); // seen from above
    auto put = [&](const std::array<P, 16>& q, int n) {
        const int first = (int)m.nv();
        for (int i = 0; i < n; i++) {
            const float x = q[i].x * L.st, z = q[i].z * L.st;
            vert(m, {x, L.bil(L.z, x, z) + lift, z}, {0, 1, 0}, q[i].u, q[i].v, col, kind_, 0);
        }
        for (int i = 1; i + 1 < n; i++) m.i.insert(m.i.end(), {first, first + i, first + i + 1});
    };
    // lines of the grid along x, along z and the diagonals, one kind after the other
    auto split = [&](auto&& self, const std::array<P, 16>& q, int n, int kind) -> void {
        if (kind == 3) return put(q, n);
        auto at = [&](const P& p) { return kind == 0 ? p.x : (kind == 1 ? p.z : p.x - p.z); };
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < n; i++) lo = std::min(lo, at(q[i])), hi = std::max(hi, at(q[i]));
        const int from = (int)std::floor(lo + 1e-4f), to = (int)std::ceil(hi - 1e-4f);
        if (to - from <= 1) return self(self, q, n, kind + 1);
        for (int k = from; k < to; k++) {
            std::array<P, 16> part = q, next;
            int count = n;
            for (int side = 0; side < 2 && count; side++) {
                if (side ? k + 1 >= to : k <= from) continue;
                const float line = float(k + side), sign = side ? -1.f : 1.f;
                int out = 0;
                for (int i = 0; i < count && out < 15; i++) {
                    const P &g = part[i], &h = part[(i + 1) % count];
                    const float dg = (at(g) - line) * sign, dh = (at(h) - line) * sign;
                    if (dg >= 0) next[out++] = g;
                    if ((dg > 0 && dh < 0) || (dg < 0 && dh > 0)) {
                        const float t = dg / (dg - dh);
                        next[out++] = {g.x + (h.x - g.x) * t, g.z + (h.z - g.z) * t, g.u + (h.u - g.u) * t, g.v + (h.v - g.v) * t};
                    }
                }
                part = next, count = out;
            }
            if (count > 2) self(self, part, count, kind + 1);
        }
    };
    split(split, poly, 4, 0);
}

void boxm(Mesh& m, V3 c, V3 X, V3 Y, V3 Z, const uint8_t* col, float mat, int skip) { // half extents, faces: +X -X +Y -Y +Z -Z
    V3 ax[3] = {X, Y, Z};
    for (int f = 0; f < 6; f++) {
        if (skip >> f & 1) continue;
        int a = f / 2;
        float s = f % 2 ? -1.f : 1.f;
        V3 n = ax[a] * s, u = ax[(a + 1) % 3], v = ax[(a + 2) % 3] * s;
        float lu = len(u) * 2, lv = len(v) * 2;
        V3 o = c + n;
        quad(m, o - u - v, o - u + v, o + u + v, o + u - v, norm(n), col, 0, 0, lv, lu, mat, 0);
    }
}

static void tri_col(Cell& c, V3 a, V3 b, V3 d) {
    for (V3 p : {a, b, d}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
}

static void quad_col(Cell& c, V3 a, V3 b, V3 d, V3 e) {
    tri_col(c, a, b, d);
    tri_col(c, a, d, e);
}

struct Line {
    std::vector<V3> p;
    std::vector<V3> n;
    std::vector<float> s;
}; // resampled edge centreline with left normals

static Line resample(const Edge& e, float step) {
    Line r;
    int k = std::max(1, (int)std::ceil(e.len_ / step));
    size_t i = 0;
    for (int q = 0; q <= k; q++) {
        float s = e.len_ * q / k;
        while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
        float t = clampf((s - e.s[i]) / std::max(e.s[i + 1] - e.s[i], 1e-5f), 0, 1);
        r.p.push_back(e.p[i] + (e.p[i + 1] - e.p[i]) * t);
        r.s.push_back(s);
    }
    for (size_t q = 0; q < r.p.size(); q++) {
        V3 d = r.p[std::min(q + 1, r.p.size() - 1)] - r.p[q ? q - 1 : 0];
        float l = std::max(std::hypot(d.x, d.z), 1e-5f);
        r.n.push_back({-d.z / l, 0, d.x / l});
    }
    return r;
} // n points to +lat (right-hand side when looking along the edge with +Z down)

static const uint8_t WHITE[4] = {235, 235, 230, 255}, CONC[4] = {176, 172, 164, 255}, STEEL[4] = {168, 172, 176, 255};

static bool own(const Cell& c, V3 p) {
    return p.x >= 0 && p.z >= 0 && p.x < c.size && p.z < c.size;
}

// Two bridges side by side whose surfaces overlap at the same height: the road of the higher class lies on top
static bool on_top(const Edge& g, const Edge& e) {
    return g.cls != e.cls ? g.cls < e.cls : g.id < e.id;
}

static void strip(Cell& c, const Lat& L, const std::vector<Edge>& E, int ei, const Line& l, float off, float w, float dash, float gap, bool deck,
                  float smin_, float smax_, const uint8_t* col = WHITE) { // painted line, following the surface, cut where another road crosses
    const Edge& e = E[ei];
    const float lift = .006f + L.st * L.st * .0006f; // thickness of the paint; coarser squares need more
    int last = -1;
    V3 pa, pb;
    for (size_t q = 0; q < l.p.size(); q++) {
        float s = l.s[q];
        V3 c0 = l.p[q] + l.n[q] * (deck ? off : off * e.half(s) / e.hw);
        bool ok = s >= smin_ && s <= smax_;
        if (deck)
            for (int o = 0; o < (int)E.size() && ok; o++) {
                const Edge& g = E[o];
                if (o == ei || ground_edge(g) || !on_top(g, e) || c0.x < g.x0 - g.hw || c0.x > g.x1 + g.hw || c0.z < g.z0 - g.hw || c0.z > g.z1 + g.hw) continue;
                Near n = closest(g, c0.x, c0.z);
                ok = n.past || n.d > g.hw || std::fabs(n.z - c0.y) > 1;
            }
        if (ok && !deck) {
            float x = c0.x, z = c0.z;
            if (L.bil(L.jn, x, z) > .06f) {
                for (int o = 0; o < (int)E.size() && ok; o++) {
                    if (o == ei || !ground_edge(E[o])) continue;
                    const Edge& g = E[o];
                    if (x < g.x0 - 12 || x > g.x1 + 12 || z < g.z0 - 12 || z > g.z1 + 12) continue;
                    bool share = g.a == e.a || g.b == e.a || g.a == e.b || g.b == e.b;
                    Near n = closest(g, x, z);
                    if (n.d < g.hw + .35f) {
                        if (share && n.past) continue;
                        if (share && g.cls == e.cls && std::fabs(n.lat - off) < 1.2f) continue;
                        if (share && g.cls > e.cls + 1 && g.cls >= SERVICE) continue;
                        ok = false;
                    }
                }
            }
            if (ok && L.bil(L.sd, x, z) > -.02f) ok = false;
            for (const auto& o : static_cast<const Cell2&>(c).zebras) {
                const float dx = x - o[0], dz = z - o[1];
                if (std::fabs(dx * o[2] + dz * o[3]) < 2.f && std::fabs(dz * o[2] - dx * o[3]) < e.hw + 1) ok = false;
            }
        }
        V3 A = c0 - l.n[q] * (w * .5f), B = c0 + l.n[q] * (w * .5f);
        if (!deck) {
            A.y = L.bil(L.z, A.x, A.z);
            B.y = L.bil(L.z, B.x, B.z);
        }
        A.y += lift;
        B.y += lift;
        if (ok && last == (int)q - 1 && q > 0) {
            V3 mid = (pa + pb) * .5f;
            if (own(c, mid)) {
                float a = std::fmod(l.s[q - 1], dash + gap), b = a + (l.s[q] - l.s[q - 1]);
                auto piece = [&](V3 a0, V3 b0, V3 b1, V3 a1, float v0, float v1) {
                    if (deck) qd(c.mark, a0, b0, b1, a1, col, 0, v0, 1, v1, 0, 0);
                    else lay(c.mark, L, a0, b0, b1, a1, col, 0, v0, 1, v1, lift);
                };
                if (gap <= 0)
                    piece(pa, pb, B, A, l.s[q - 1], l.s[q]);
                else
                    for (float base = 0; base < b; base += dash + gap) {
                        float x0 = std::max(a, base), x1 = std::min(b, base + dash);
                        if (x1 > x0 + .02f) {
                            float t0 = (x0 - a) / (b - a), t1 = (x1 - a) / (b - a);
                            piece(pa + (A - pa) * t0, pb + (B - pb) * t0, pb + (B - pb) * t1, pa + (A - pa) * t1, x0, x1);
                        }
                    }
            }
        }
        if (ok) last = (int)q;
        pa = A;
        pb = B;
    }
}

// Paint of any shape on the ground: corners in order
static void paint(Cell& c, const Lat& L, V3 p0, V3 p1, V3 p2, V3 p3, const uint8_t* col = WHITE) {
    lay(c.mark, L, p0, p1, p2, p3, col, .2f, 0, .8f, 1);
}

// Arrows as the Greek road code draws them, 5 m long; o: their foot, f: the way of the traffic, way: see Edge::turns
static void arrow(Cell& c, const Lat& L, V3 o, V3 f, uint8_t way) {
    const V3 r{-f.z, 0, f.x};
    auto at = [&](float x, float y) { return o + r * x + f * y; };
    auto quad4 = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) { paint(c, L, at(x0, y0), at(x1, y1), at(x2, y2), at(x3, y3)); };
    auto head = [&](float x, float y, float dx, float dy, float length, float half) { // a triangle, its tip at x + dx * length
        quad4(x - dy * half, y + dx * half, x + dx * length * .5f - dy * half * .5f, y + dy * length * .5f + dx * half * .5f, x + dx * length, y + dy * length, x + dy * half, y - dx * half);
    };
    const float w = .075f;
    const bool left = way & (1 | 8), right = way & (4 | 16), on = way & 2, back = way & 128, merge = way & (32 | 64);
    if (merge && !left && !right) { // this lane ends
        const float s = way & 32 ? -1.f : 1.f;
        quad4(-w * 1.6f, 0, w * 1.6f, 0, s * .75f + w * 1.6f, 3.1f, s * .75f - w * 1.6f, 3.1f);
        head(s * .75f, 3.1f, s * .24f, .97f, 1.7f, .42f);
        return;
    }
    if (back && !on && !left && !right) {
        quad4(-w + .35f, 0, w + .35f, 0, w + .35f, 3.2f, -w + .35f, 3.2f);
        quad4(-.35f - w, 3.2f - 2 * w, .35f + w, 3.2f - 2 * w, .35f + w, 3.2f, -.35f - w, 3.2f);
        quad4(-w - .35f, 2.1f, w - .35f, 2.1f, w - .35f, 3.2f, -w - .35f, 3.2f);
        head(-.35f, 2.1f, 0, -1, 1.3f, .34f);
        return;
    }
    const float top = on ? 3.3f : 2.75f;
    quad4(-w, 0, w, 0, w, top, -w, top);
    if (on || !(left || right)) head(0, top, 0, 1, 1.75f, .40f);
    for (float s : {-1.f, 1.f}) {
        if (!(s < 0 ? left : right)) continue;
        const bool slight = !(way & (s < 0 ? 1 : 4));
        const float y = on ? 1.5f : 2.6f;
        if (slight) {
            quad4(-w, y - .1f, w, y + .1f, s * .55f + w, y + .95f, s * .55f - w, y + .75f);
            head(s * .5f, y + .8f, s * .62f, .78f, 1.1f, .34f);
        } else {
            quad4(0, y - w * 1.6f, 0, y + w * 1.6f, s * .42f, y + .16f + w * 1.6f, s * .42f, y + .16f - w * 1.6f);
            head(s * .42f, y + .16f, s, 0, .72f, .62f);
        }
    }
}

// Do other roads cross at this end of the road?
static bool crossing(const std::vector<Edge>& E, int ei, bool end) {
    const Edge& e = E[ei];
    if (e.p.size() < 2) return false;
    const uint32_t node = end ? e.b : e.a;
    const V3 d = end ? e.p.back() - e.p[e.p.size() - 2] : e.p.front() - e.p[1];
    const float l = std::max(std::hypot(d.x, d.z), 1e-4f);
    for (int i = 0; i < (int)E.size(); i++) {
        const Edge& g = E[i];
        if (i == ei || g.cls > TERTIARY || g.p.size() < 2 || (g.a != node && g.b != node)) continue;
        const V3 q = g.a == node ? g.p[1] - g.p[0] : g.p[g.p.size() - 2] - g.p.back();
        if (std::fabs(d.x * q.x + d.z * q.z) < .77f * l * std::max(std::hypot(q.x, q.z), 1e-4f)) return true;
    }
    return false;
}

static void markings(Cell& c, const Lat& L, const std::vector<Edge>& E, int ei, const Line& l, bool deck, int lod) {
    const Edge& e = E[ei];
    if (e.cls == RUNWAY) {
        static const uint8_t YL[4] = {214, 176, 50, 255};
        if (e.hw < 12) {
            strip(c, L, E, ei, l, 0, .3f, 1, 0, deck, 0, e.len_, YL);
            return;
        }
        strip(c, L, E, ei, l, 0, .9f, 30, 20, deck, (e.lev & 1) ? 60.f : 0, (e.lev & 2) ? e.len_ - 60 : e.len_);
        for (float s : {-1.f, 1.f}) strip(c, L, E, ei, l, s * (e.hw - 1.2f), .9f, 1, 0, deck, 0, e.len_);
        int m = (int)(e.hw / 3.6f);
        for (int k = 0; k < m; k++)
            for (float s : {-1.f, 1.f}) {
                float o = s * (2.7f + k * 3.6f);
                if (e.lev & 1) strip(c, L, E, ei, l, o, 1.8f, 1, 0, deck, 6, 36);
                if (e.lev & 2) strip(c, L, E, ei, l, o, 1.8f, 1, 0, deck, e.len_ - 36, e.len_ - 6);
            }
        return;
    }
    if (e.cls > RESID || e.fl & (F_UNPAVED | F_DRIVE | F_STONES) || (e.bare && e.cls > PRIMARY)) return;
    if (e.fl & F_TOLL && e.cls > RESID) return;
    const LanePlan p = lane_plan(e);
    const bool one = e.fl & F_ONEWAY, rev = e.fl & F_REVERSE, urb = e.fl & F_URBAN, link = e.fl & F_LINK;
    const float A = 0, B = e.len_;
    const int n = p.n[0] + p.n[1];
    if (e.cls > TERTIARY && (n < 2 || (!one && n < 3))) return; // small streets have no lines
    float lw = e.cls <= TRUNK ? .15f : .12f;
    if (lod) lw *= 1.7f;
    if (e.fl & F_TOLL) { // before a toll station the lanes are free
        for (float s : {-1.f, 1.f}) strip(c, L, E, ei, l, s * (e.hw - .4f), lw, 1, 0, deck, A, B);
        return;
    }
    // Before a junction the lines between lanes are solid: nobody changes the lane there any more
    const bool lines = !lod && e.cls <= SECONDARY && !(e.cls == MOTORWAY && !link);
    const float ahead = lines && p.n[0] > 1 && crossing(E, ei, true) ? std::min(22.f, B * .45f) : 0, behind = lines && p.n[1] > 1 && crossing(E, ei, false) ? std::min(22.f, B * .45f) : 0;
    const float dash = e.cls == MOTORWAY && !link ? 6.f : (urb ? 3.f : 4.5f), gap = e.cls == MOTORWAY && !link ? 12.f : (urb ? 4.5f : 7.5f);
    for (int way = 0; way < 2; way++)
        for (int k = 1; k < p.n[way]; k++) {
            const float o = way ? p.edge[0] + p.width * k : p.edge[1] - p.width * k, a = way ? behind : 0, b = way ? B : B - ahead;
            strip(c, L, E, ei, l, o, lw, dash, gap, deck, a, b);
            if (way ? behind > 0 : ahead > 0) strip(c, L, E, ei, l, o, lw, 1, 0, deck, way ? 0 : B - ahead, way ? behind : B);
        }
    if (e.cls <= TRUNK || (!urb && e.cls <= SECONDARY)) { // borders of the lanes
        const float right = one && e.cls == MOTORWAY && !link ? 1.35f : 1.f;
        strip(c, L, E, ei, l, p.edge[0], lw * (one && rev ? right : 1.f), 1, 0, deck, A, B);
        strip(c, L, E, ei, l, p.edge[1], lw * (one && !rev ? right : 1.f), 1, 0, deck, A, B);
    }
    if (!lod && !deck && !(e.fl & F_ROUND)) // where the lanes go
        for (int way = 0; way < 2; way++) {
            const int m = e.turnLanes[way];
            if (!m || m != p.n[way]) continue;
            for (int turn = 0; turn < 2; turn++) {
                const float s = turn ? B - 45.f : B - 9.f; // from the start of the road in the direction of travel to the foot of the arrow
                if (s < (turn ? 8.f : 1.f)) break;
                const float at = way ? B - s : s;
                size_t q = (size_t)(std::upper_bound(l.s.begin(), l.s.end(), at) - l.s.begin());
                q = std::min(std::max<size_t>(q, 1), l.s.size() - 1);
                const float t = clampf((at - l.s[q - 1]) / std::max(l.s[q] - l.s[q - 1], 1e-3f), 0, 1);
                const V3 mid = l.p[q - 1] + (l.p[q] - l.p[q - 1]) * t, side = l.n[q];
                if (!own(c, mid) || L.bil(L.jn, mid.x, mid.z) > .3f) continue;
                const V3 f = V3{side.z, 0, -side.x} * (way ? -1.f : 1.f);
                for (int k = 0; k < m; k++) // turns are written from left to right
                    if (e.turns[way][k]) arrow(c, L, mid + side * p.centre(way, m - 1 - k), f, e.turns[way][k]);
            }
        }
    if (one || !n || e.hw < 2.5f || (e.fl & F_ROUND)) return;
    // Between the two directions
    if (n > 2 || (urb && e.cls <= PRIMARY && n == 2 && p.width > 3.6f)) { // two solid lines
        for (float s : {-1.f, 1.f}) strip(c, L, E, ei, l, p.middle + s * .14f, lw, 1, 0, deck, A, B);
        return;
    }
    // solid on bends, crests and before junctions, broken elsewhere
    const size_t count = l.p.size();
    std::vector<char> sol(count, 0);
    for (size_t q = 1; q + 1 < count; q++) {
        float cr = std::fabs(l.n[q + 1].x * l.n[q - 1].z - l.n[q + 1].z * l.n[q - 1].x), ds = l.s[q + 1] - l.s[q - 1];
        float g0 = (l.p[q].y - l.p[q - 1].y) / std::max(l.s[q] - l.s[q - 1], .1f), g1 = (l.p[q + 1].y - l.p[q].y) / std::max(l.s[q + 1] - l.s[q], .1f);
        if (!urb && (cr / ds > 1 / 230.f || g0 - g1 > .012f))
            for (int d = -9; d <= 9; d++) {
                int r = (int)q + d;
                if (r >= 0 && r < (int)count) sol[r] = 1;
            }
    }
    if (!lod && e.cls <= TERTIARY)
        for (int end = 0; end < 2; end++)
            if (crossing(E, ei, end))
                for (size_t q = 0; q < count; q++)
                    if ((end ? B - l.s[q] : l.s[q]) < std::min(18.f, B * .4f)) sol[q] = 1;
    for (size_t q = 0; q < count;) {
        size_t r = q;
        while (r + 1 < count && sol[r + 1] == sol[q]) r++;
        strip(c, L, E, ei, l, p.middle, lw, sol[q] ? 1.f : (urb ? 3.f : 4.5f), sol[q] ? 0.f : (urb ? 4.5f : 7.5f), deck, q ? l.s[q - 1] : 0, l.s[r]);
        q = r + 1;
    }
}

static void rail_run(Cell& c, const std::vector<V3>& p, const std::vector<V3>& n, float side,
                     int lod) { // steel W-beam with posts; n points outwards for side=+1
    float to = 0; // metres from the start
    for (size_t q = 0; q + 1 < p.size(); q++) {
        V3 a = p[q], b = p[q + 1];
        float from = to;
        to += len(b - a);
        if (!own(c, (a + b) * .5f)) continue;
        V3 na = n[q] * side, nb = n[q + 1] * side;
        const float hs[5] = {.42f, .50f, .58f, .66f, .74f}, os[5] = {.0f, -.055f, .0f, -.055f, .0f};
        if (lod) {
            qd(c.rail, a + V3{0, .42f, 0}, b + V3{0, .42f, 0}, b + V3{0, .74f, 0}, a + V3{0, .74f, 0}, STEEL, from, 0, to, 4, 10);
            continue;
        }
        for (int k = 0; k < 4; k++) {
            V3 A = a + na * os[k] + V3{0, hs[k], 0}, B = b + nb * os[k] + V3{0, hs[k], 0}, C = b + nb * os[k + 1] + V3{0, hs[k + 1], 0},
               D = a + na * os[k + 1] + V3{0, hs[k + 1], 0};
            if (side > 0)
                qd(c.rail, A, B, C, D, STEEL, from, (float)k, to, k + 1.f, 9);
            else
                qd(c.rail, B, A, D, C, STEEL, to, (float)k, from, k + 1.f, 9);
        }
        V3 u = norm({b.x - a.x, 0, b.z - a.z});
        boxm(c.rail, a + na * .10f + V3{0, .20f, 0}, u * .05f, {0, .55f, 0}, na * .055f, STEEL, 0, 8);
        quad_col(c, a + V3{0, -.2f, 0}, b + V3{0, -.2f, 0}, b + V3{0, .8f, 0}, a + V3{0, .8f, 0});
    }
}

static void jersey(Cell& c, V3 a, V3 b, V3 na, V3 nb, bool col) {
    if (!own(c, (a + b) * .5f)) return;
    const float w[4] = {.30f, .17f, .09f, .08f}, h[4] = {0, .30f, .82f, .84f};
    for (float s : {-1.f, 1.f})
        for (int k = 0; k < 3; k++) {
            V3 A = a + na * (s * w[k]) + V3{0, h[k], 0}, B = b + nb * (s * w[k]) + V3{0, h[k], 0}, C = b + nb * (s * w[k + 1]) + V3{0, h[k + 1], 0},
               D = a + na * (s * w[k + 1]) + V3{0, h[k + 1], 0};
            if (s < 0)
                qd(c.detail, A, B, C, D, CONC, 0, h[k], len(b - a), h[k + 1], 1);
            else
                qd(c.detail, B, A, D, C, CONC, 0, h[k], len(b - a), h[k + 1], 1);
        }
    qd(c.detail, a - na * .08f + V3{0, .84f, 0}, b - nb * .08f + V3{0, .84f, 0}, b + nb * .08f + V3{0, .84f, 0}, a + na * .08f + V3{0, .84f, 0}, CONC,
       0, 0, 1, 1, 1);
    if (col) quad_col(c, a + V3{0, -.2f, 0}, b + V3{0, -.2f, 0}, b + V3{0, .9f, 0}, a + V3{0, .9f, 0});
}

static void deck(Cell& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int ei, int lod) { // bridges and tunnels
    const Edge& e = E[ei];
    bool tun = e.fl & F_TUNNEL;
    Line l = resample(e, lod ? 8.f : 4.f);
    float hw = e.hw, W = hw + (tun ? .9f : .55f);
    size_t n = l.p.size();
    const uint8_t A[4] = {(uint8_t)((e.fl & F_UNPAVED) ? 170 : 0), (uint8_t)(hash(e.id) & 255), 255, 255};
    const uint8_t TW[4] = {150, 148, 142, 255}, TC[4] = {96, 95, 92, 255};
    Terrain tr(core, c.ox - 300, c.oz - 300, c.ox + c.size + 300, c.oz + c.size + 300);
    std::vector<int> others; // bridges and tunnels beside this one
    for (int o = 0; o < (int)E.size(); o++) {
        const Edge& g = E[o];
        float r = W + g.hw + 3;
        if (o != ei && !ground_edge(g) && (g.fl & (F_BRIDGE | F_TUNNEL)) == (e.fl & (F_BRIDGE | F_TUNNEL)) && g.x0 < e.x1 + r && g.x1 > e.x0 - r && g.z0 < e.z1 + r && g.z1 > e.z0 - r) others.push_back(o);
    }
    auto open = [&](V3 p) { // another carriageway of the same height is here: no wall between them
        for (int o : others) {
            Near r = closest(E[o], p.x, p.z);
            if (r.d < E[o].hw + .4f && std::fabs(r.z - p.y) < 1.2f) return true;
        }
        return L.bil(L.sd, p.x, p.z) < .1f && std::fabs(L.bil(L.z, p.x, p.z) - p.y) < (tun ? 1.5f : .7f);
    };
    auto under = [&](V3 p, bool& moved) { // the surface goes just below that of a more important bridge
        for (int o : others) {
            if (!on_top(E[o], e)) continue;
            Near r = closest(E[o], p.x, p.z);
            float up = r.z - p.y, w = r.past ? 0 : (1 - sstep(0, 3, r.d - E[o].hw)) * (1 - sstep(.5f, 1, std::fabs(up)));
            if (w > .01f) p.y = mixf(p.y, r.z - .03f, w), moved = true;
        }
        return p;
    };
    auto room = [&](V3 p, V3 m) { // height of the roof of a tunnel: less where a street lies on it
        float r = 6.1f;
        for (int w = -2; w <= 2; w++) {
            V3 q = p + m * (W * .31f * w);
            int k = ((int)std::floor(q.z / L.st + .5f) + L.m) * L.N + (int)std::floor(q.x / L.st + .5f) + L.m;
            if (k >= 0 && k < L.N * L.N && !(L.hole[k] & 1) && L.top(k) - q.y > 3) r = std::min(r, L.top(k) - q.y - .4f);
        }
        return std::max(r, 3.3f);
    };
    float since = 12;
    for (size_t q = 0; q + 1 < n; q++) {
        V3 a = l.p[q], b = l.p[q + 1];
        V3 na = l.n[q], nb = l.n[q + 1];
        V3 mid = (a + b) * .5f;
        bool mine = own(c, mid);
        since += l.s[q + 1] - l.s[q];
        if (!mine) continue;
        int k = (int)c.road.nv();
        V3 up{0, 1, 0}, row[2][5];
        bool moved = false;
        for (int s = 0; s < 2; s++) {
            V3 p = s ? b : a, m = s ? nb : na;
            float ch = s ? l.s[q + 1] : l.s[q]; // distance along the road; below -1: without kerbs
            for (int w = -2; w <= 2; w++) {
                float o = hw * w * .5f;
                V3 v = row[s][w + 2] = under(p + m * o, moved);
                vert(c.road, v, up, o, hw, A, -(hw - std::fabs(o)), -1.f - ch);
            }
        }
        for (int w = 0; w < 4; w++) {
            c.road.i.insert(c.road.i.end(), {k + w, k + w + 5, k + w + 6, k + w, k + w + 6, k + w + 1});
            if (!lod && moved) quad_col(c, row[0][w], row[1][w], row[1][w + 1], row[0][w + 1]);
        }
        if (!lod && !moved) quad_col(c, a - na * W, b - nb * W, b + nb * W, a + na * W);
        bool free[2]; // left and right: there is nothing beside the road
        for (int s = 0; s < 2; s++) {
            V3 m = (na + nb) * (s ? .5f : -.5f);
            free[s] = !open(mid + m * (W + .35f)) && !open(mid + m * (W - .35f));
        }
        V3 a0 = a - na * hw, b0 = b - nb * hw, a1 = a + na * hw, b1 = b + nb * hw, A0 = a - na * W, B0 = b - nb * W, A1 = a + na * W, B1 = b + nb * W;
        float u0 = l.s[q], u1 = l.s[q + 1];
        if (tun) {
            float ra = room(a, na), rb = room(b, nb); // in the middle
            V3 h{0, std::min(4.4f, ra - .25f), 0}, g{0, std::min(4.4f, rb - .25f), 0};
            V3 ca0 = a - na * (W * .62f) + up * ra, cb0 = b - nb * (W * .62f) + up * rb, ca1 = a + na * (W * .62f) + up * ra, cb1 = b + nb * (W * .62f) + up * rb;
            if (free[0]) qd(c.detail, B0, A0, A0 + h, B0 + g, TW, u1, 0, u0, 4.4f, 3);
            if (free[1]) qd(c.detail, A1, B1, B1 + g, A1 + h, TW, u0, 0, u1, 4.4f, 3);
            qd(c.detail, B0 + g, A0 + h, ca0, cb0, TC, u1, 4.4f, u0, 6, 1);
            qd(c.detail, A1 + h, B1 + g, cb1, ca1, TC, u0, 4.4f, u1, 6, 1);
            qd(c.detail, cb0, ca0, ca1, cb1, TC, u1, 0, u0, 4, 1);
            V3 cu{0, .18f, 0};
            if (free[0]) {
                qd(c.detail, a0 + cu, b0 + cu, B0 + cu, A0 + cu, CONC, u0, 0, u1, 1, 1);
                qd(c.detail, b0, a0, a0 + cu, b0 + cu, CONC, u0, 0, u1, .2f, 1);
            }
            if (free[1]) {
                qd(c.detail, b1 + cu, a1 + cu, A1 + cu, B1 + cu, CONC, u0, 0, u1, 1, 1);
                qd(c.detail, a1, b1, b1 + cu, a1 + cu, CONC, u0, 0, u1, .2f, 1);
            }
            for (int s = 0; s < 2; s++) {
                V3 P = s ? A1 : A0, Q = s ? B1 : B0;
                if (!lod && free[s]) quad_col(c, P, Q, Q + g, P + h);
            }
            if (q % 4 == 0) {
                const uint8_t LT[4] = {255, 214, 150, 255};
                V3 o = a + V3{0, ra - .15f, 0};
                V3 t = norm({b.x - a.x, 0, b.z - a.z});
                boxm(c.detail, o, t * .8f, {0, .06f, 0}, na * .16f, LT, 5, 0);
                if (q % 8 == 0) c.lights.insert(c.lights.end(), {o.x, o.y - .3f, o.z, 2.f});
            }
        } else {
            V3 d{0, -1.15f, 0}, lip{0, .02f, 0};
            if (free[0]) qd(c.detail, A0 + lip, B0 + lip, b0 + lip, a0 + lip, CONC, u0, 0, u1, .5f, 1);
            if (free[1]) qd(c.detail, a1 + lip, b1 + lip, B1 + lip, A1 + lip, CONC, u0, 0, u1, .5f, 1);
            V3 l0 = free[0] ? lip : V3{0, -.06f, 0}, l1 = free[1] ? lip : V3{0, -.06f, 0};
            qd(c.detail, A0 + d, B0 + d, B0 + l0, A0 + l0, CONC, u0, 0, u1, 1.1f, 1);
            qd(c.detail, B1 + d, A1 + d, A1 + l1, B1 + l1, CONC, u1, 0, u0, 1.1f, 1);
            qd(c.detail, B0 + d, A0 + d, A1 + d, B1 + d, CONC, u0, 0, u1, 2 * W, 1);
            if (e.cls <= TERTIARY && !(e.fl & F_URBAN && e.cls > PRIMARY)) {
                if (free[0]) jersey(c, A0 + na * .32f, B0 + nb * .32f, na, nb, !lod);
                if (free[1]) jersey(c, A1 - na * .32f, B1 - nb * .32f, na, nb, !lod);
            } else
                for (int s = 0; s < 2; s++) {
                    if (!free[s]) continue;
                    float g = s ? 1.f : -1.f;
                    V3 P = a + na * (g * (W - .08f)), Q = b + nb * (g * (W - .08f));
                    V3 t = norm({Q.x - P.x, 0, Q.z - P.z});
                    for (float h : {.35f, .7f, 1.05f})
                        boxm(c.rail, (P + Q) * .5f + V3{0, h, 0}, t * (len(Q - P) * .5f), {0, .025f, 0}, na * .025f, STEEL, 0, 3);
                    boxm(c.rail, P + V3{0, .53f, 0}, t * .035f, {0, .53f, 0}, na * .035f, STEEL, 0, 8);
                    if (!lod) quad_col(c, P, Q, Q + V3{0, 1.1f, 0}, P + V3{0, 1.1f, 0});
                }
            float gy = tr.shore(c.ox + (double)a.x, c.oz + (double)a.z, *std::make_unique<float>(), *std::make_unique<float>());
            float clr = a.y - gy;
            float span = clampf(clr * 1.6f, 22, 70);
            if (e.len_ > 900 && clr > 12) span = 60;
            if (clr > 3.4f && since > span && l.s[q] > 9 && e.len_ - l.s[q] > 9 &&
                !(clr > 24 && tr.sdf(c.ox + (double)a.x, c.oz + (double)a.z) < -90)) {
                bool ok = true;
                for (int o = 0; o < (int)E.size() && ok; o++)
                    if (o != ei) {
                        Near r = closest(E[o], a.x, a.z);
                        if (r.d < E[o].hw + W * .8f + 1.2f && r.z < a.y - 2.5f) ok = false;
                    }
                if (ok) {
                    since = 0;
                    V3 t = norm({b.x - a.x, 0, b.z - a.z});
                    float top = a.y - 1.15f, bot = std::min(gy, a.y - 3) - 2.5f;
                    float pw = clampf(hw * .28f, .5f, 1.6f), pt = clampf(clr * .03f, .45f, 1.6f);
                    boxm(c.detail, {a.x, (top - 1.1f + bot) * .5f, a.z}, na * pw, {0, (top - 1.1f - bot) * .5f, 0}, t * pt, CONC, 1, 12);
                    boxm(c.detail, {a.x, top - .55f, a.z}, na * (hw * .82f), {0, .55f, 0}, t * (pt * 1.15f), CONC, 1, 0);
                    if (!lod) {
                        V3 x = na * pw, y = t * pt, o{a.x, 0, a.z};
                        V3 cs[4] = {o - x - y, o + x - y, o + x + y, o - x + y};
                        for (int k2 = 0; k2 < 4; k2++) {
                            V3 g0 = cs[k2], g1 = cs[(k2 + 1) % 4];
                            quad_col(c, {g0.x, bot, g0.z}, {g1.x, bot, g1.z}, {g1.x, top, g1.z}, {g0.x, top, g0.z});
                        }
                    }
                }
            }
        }
    }
    if (tun)
        for (int s = 0; s < 2; s++) {
            uint32_t nd = s ? e.b : e.a;
            bool portal = false;
            for (auto& g : E)
                if (ground_edge(g) && (g.a == nd || g.b == nd)) portal = true;
            size_t q = s ? n - 1 : 0;
            if (!portal || !own(c, l.p[q])) continue;
            V3 p = l.p[q], m = l.n[q];
            V3 f = norm(cross(m, {0, 1, 0})) * (s ? 1.f : -1.f);
            V3 tq = l.p[s ? n - 2 : 1] - p;
            if (dot(f, tq) > 0) f = f * -1.f;
            p = p + f * .15f;
            V3 up{0, 1, 0};
            float wide[2], roof = room(l.p[q] - f * 2.f, m), side = std::min(4.4f, roof - .25f);
            for (int w = 0; w < 2; w++) // the wall around the opening ends where a street runs beside it
                for (wide[w] = W + 3.4f; wide[w] > W + .1f; wide[w] -= .4f) {
                    bool clear = true;
                    for (float o = W + .2f; o <= wide[w] + .3f; o += .4f) {
                        V3 v = p + m * (w ? o : -o);
                        {
                            const int k = ((int)std::floor(v.z / L.st + .5f) + L.m) * L.N + (int)std::floor(v.x / L.st + .5f) + L.m;
                            const bool over = k >= 0 && k < L.N * L.N && (L.hole[k] & 4);
                            if (!over && L.bil(L.sd, v.x, v.z) < .2f && L.bil(L.z, v.x, v.z) < p.y + 5.5f) clear = false;
                        }
                        for (int g : others) {
                            Near r = closest(E[g], v.x, v.z);
                            if (r.d < E[g].hw + .4f && std::fabs(r.z - p.y) < 5) clear = false;
                        }
                    }
                    if (clear) break;
                }
            auto ground = [&](V3 v) { // above the mouth
                const int i = (int)(clampf(v.x / L.st + L.m, 0, L.N - 1.001f) + .5f), j = (int)(clampf(v.z / L.st + L.m, 0, L.N - 1.001f) + .5f);
                return L.top(j * L.N + i);
            };
            V3 back = l.p[q] - f * 3.f;
            float O = wide[1], U = wide[0], high = -1e9f;
            for (float w : {-W, 0.f, W})
                for (float o : {0.f, 2.5f}) high = std::max(high, ground(back + m * w - f * o));
            float H = clampf(high - p.y + 1, roof + .5f, 8.4f);
            for (float o = -U; o <= O; o += .5f) // the wall ends below a road that starts right here
                for (float w : {-.3f, 1.f, 2.f}) {
                    const V3 v = p + m * o - f * w;
                    const float up = ground(v) - p.y;
                    if (up > roof + .1f && L.bil(L.sd, v.x, v.z) < .3f) H = std::min(H, up - .06f);
                }
            auto P = [&](float x, float y) { return p + m * x + up * y; };
            auto Q = [&](V3 a, V3 b, V3 cc, V3 d) {
                V3 nn = norm(cross(d - a, b - a));
                if (dot(nn, f) < 0)
                    qd(c.detail, b, a, d, cc, CONC, 0, 0, len(b - a), len(d - a), 1);
                else
                    qd(c.detail, a, b, cc, d, CONC, 0, 0, len(b - a), len(d - a), 1);
            };
            Q(P(-U, -1), P(-W, -1), P(-W, side), P(-U, side));
            Q(P(W, -1), P(O, -1), P(O, side), P(W, side));
            Q(P(-U, side), P(-W, side), P(-W * .62f, roof), P(-U, roof));
            Q(P(W, side), P(O, side), P(O, roof), P(W * .62f, roof));
            Q(P(-U, roof), P(O, roof), P(O, H), P(-U, H));
            qd(c.detail, P(-U, H), P(O, H), P(O, H) - f * 2.f, P(-U, H) - f * 2.f, CONC, 0, 0, 1, 1, 1);
            qd(c.detail, P(O, H), P(-U, H), P(-U, H) - f * 2.f, P(O, H) - f * 2.f, CONC, 0, 0, 1, 1, 1);
            // The grid of the ground ends in teeth where the tunnel begins: a slab with straight edges lies over them, level with the ground
            auto level = [&](V3 v) {
                const float x = clampf(v.x / L.st + L.m, 0, L.N - 1.001f), z = clampf(v.z / L.st + L.m, 0, L.N - 1.001f);
                const int i = (int)x, j = (int)z, k = j * L.N + i;
                return mixf(mixf(L.top(k), L.top(k + 1), x - i), mixf(L.top(k + L.N), L.top(k + L.N + 1), x - i), z - j);
            };
            const int across = std::max(2, (int)std::ceil((U + O) / 1.6f));
            constexpr int kDeep = 10;
            std::vector<std::array<float, kDeep + 1>> tops((size_t)across + 1);
            auto spot = [&](int x, int d) { return p + m * (-U + (U + O) * float(x) / float(across)) - f * (.3f + 1.1f * float(d)); };
            for (int x = 0; x <= across; x++) { // heights of the ground from the back to the front; where it is open: as behind
                float last = NAN;
                for (int d = kDeep; d >= 0; d--) {
                    const V3 at = spot(x, d);
                    const float y = level(at);
                    const bool good = y > p.y + roof + .02f && y < p.y + 9.5f && (last != last || std::fabs(y - last) < 1.1f);
                    if (good) last = y;
                    tops[(size_t)x][(size_t)d] = good ? y : last;
                }
            }
            for (int pass = 0; pass < across; pass++) // where nothing is known: as beside it
                for (int x = 0; x <= across; x++)
                    for (float& y : tops[(size_t)x]) {
                        if (y == y) continue;
                        const size_t d = size_t(&y - tops[(size_t)x].data());
                        if (x > 0 && tops[(size_t)x - 1][d] == tops[(size_t)x - 1][d]) y = tops[(size_t)x - 1][d];
                        else if (x < across && tops[(size_t)x + 1][d] == tops[(size_t)x + 1][d]) y = tops[(size_t)x + 1][d];
                    }
            auto teeth = [&](int x, int d) { // is one of the points of the grid around open?
                const V3 at = (spot(x, d) + spot(x + 1, d + 1)) * .5f;
                const int i = (int)(at.x / L.st + L.m), j = (int)(at.z / L.st + L.m);
                for (int b2 = j - 1; b2 <= j + 2; b2++)
                    for (int a2 = i - 1; a2 <= i + 2; a2++)
                        if (a2 >= 0 && b2 >= 0 && a2 < L.N && b2 < L.N && (L.hole[(size_t)b2 * L.N + a2] & 5)) return true;
                return false;
            };
            for (int d = 0; d < kDeep; d++)
                for (int x = 0; x < across; x++) {
                    const float y[4] = {tops[x][d], tops[x + 1][d], tops[x + 1][d + 1], tops[x][d + 1]};
                    if (!(y[0] + y[1] + y[2] + y[3] > -1e9f) || !(teeth(x, d) || (x && teeth(x - 1, d)) || (x + 1 < across && teeth(x + 1, d)))) continue;
                    V3 v[4] = {spot(x, d), spot(x + 1, d), spot(x + 1, d + 1), spot(x, d + 1)};
                    for (int q2 = 0; q2 < 4; q2++) v[q2].y = std::min(y[q2] + .03f, p.y + H - .01f);
                    const float road = L.bil(L.sd, (v[0].x + v[2].x) * .5f, (v[0].z + v[2].z) * .5f);
                    static const uint8_t WAY[4] = {74, 74, 76, 255};
                    const uint8_t* colour = road < -.2f ? WAY : CONC;
                    if (norm(cross(v[3] - v[0], v[1] - v[0])).y > 0) qd(c.detail, v[0], v[1], v[2], v[3], colour, 0, 0, 1.6f, 1.1f, 1);
                    else qd(c.detail, v[1], v[0], v[3], v[2], colour, 0, 0, 1.6f, 1.1f, 1);
                    if (!lod) quad_col(c, v[0], v[1], v[2], v[3]), c.lids.insert(c.lids.end(), v, v + 4);
                }
            if (!lod) {
                if (U > W + .2f) quad_col(c, P(-U, -1), P(-W, -1), P(-W, H), P(-U, H));
                if (O > W + .2f) quad_col(c, P(W, -1), P(O, -1), P(O, H), P(W, H));
            }
        }
    markings(c, L, E, ei, l, true, lod);
}

// A road that lies lower than the street or the square beside it: the grid of the ground makes teeth of the step. An upright wall of concrete with
// a parapet stands there instead, with asphalt up to its foot and slabs behind its top
void retaining_walls(Cell2& c, const Lat& L, const std::vector<Edge>& E) {
    constexpr float kStep = .5f;
    const int side = (int)(c.size / kStep);
    std::vector<uint8_t> strip((size_t)side * side, 0); // where the teeth go away
    std::vector<float> foot((size_t)side * side, 0.f); // height of the lower road there
    struct Wall {
        V3 a, b, na, nb; // at the foot; directions away from the road
        float ta, tb;    // the ground above
        float ha, hb;    // half width of the road
        float s;
        int edge, way;
    };
    std::vector<Wall> walls;
    constexpr float kBack = 4.4f, kFront = 2.5f, kFar = 4.6f;
    auto inside = [&](V3 p) { return p.x > -13 && p.z > -13 && p.x < c.size + 13 && p.z < c.size + 13; };
    for (int ei = 0; ei < (int)E.size(); ei++) {
        const Edge& e = E[ei];
        if (!ground_edge(e) || e.cls > RESID || e.p.size() < 2 || e.fl & (F_UNPAVED | F_ROUND) || e.len_ < 8) continue;
        if (e.x1 < -12 || e.z1 < -12 || e.x0 > c.size + 12 || e.z0 > c.size + 12) continue;
        // Only beside the way down into a tunnel of a town: in the country a slope of earth is there
        std::vector<V3> mouths;
        for (const Edge& g : E)
            if (g.fl & F_TUNNEL && g.cls <= RESID && !g.p.empty()) mouths.push_back(g.p.front()), mouths.push_back(g.p.back());
        const Line l = resample(e, 2);
        auto down = [&](V3 p) {
            for (const V3& v : mouths)
                if (std::hypot(p.x - v.x, p.z - v.z) < (e.fl & F_URBAN ? 110 : 80) && p.y - v.y < 7 && p.y - v.y > -2) return true;
            return false;
        };
        for (int way : {-1, 1}) {
            std::vector<float> top(l.p.size(), NAN);
            for (size_t q = 0; q < l.p.size(); q++) {
                const V3 n = l.n[q] * (float)way;
                auto at = [&](float o) { return l.p[q] + n * o; };
                const float hw = e.half(l.s[q]), y = l.p[q].y;
                const bool way_down = down(l.p[q]); // or a street of a town close below a larger road
                if (!inside(at(hw + 6.5f)) || (!way_down && !(e.fl & F_URBAN && e.cls >= TERTIARY))) continue;
                auto height = [&](float o) { const V3 v = at(o); return L.bil(L.z, v.x, v.z); };
                const float h0 = height(std::max(hw - 2.6f, hw * .3f)), h1 = height(hw + 2.7f), h2 = height(hw + 4.4f), h3 = height(hw + 6), up = h2 - y;
                if (up < (way_down ? 1.4f : 2.2f) || up > 8.5f || h0 - y > .35f * up || h1 - y < .4f * up || h3 - h2 > .7f || h3 - y < .5f * up) continue; // a slope, or no step
                const V3 near_ = at(hw + 2.7f), far = at(hw + 4.4f), last = at(hw + 6);
                if (std::min({L.bil(L.sd, near_.x, near_.z), L.bil(L.sd, far.x, far.z), L.bil(L.sd, last.x, last.z)}) > (way_down ? 2.6f : 1.2f)) continue; // no street up there
                const int k = ((int)std::floor(near_.z / L.st + .5f) + L.m) * L.N + (int)std::floor(near_.x / L.st + .5f) + L.m;
                if (L.hole[(size_t)k] & 5 || L.houses.distance(near_.x, near_.z, 3) < .3f) continue;
                bool stands = true; // not across another road, and only on the edge of the street up there
                for (int o = 0; o < (int)E.size() && stands; o++) {
                    const Edge& g = E[o];
                    if (o == ei || g.cls > SERVICE || g.p.empty()) continue;
                    for (const float reach : {.1f, .4f}) {
                        const V3 w = at(hw + reach);
                        if (w.x < g.x0 - g.hw || w.x > g.x1 + g.hw || w.z < g.z0 - g.hw || w.z > g.z1 + g.hw) continue;
                        const Near r = closest(g, w.x, w.z);
                        if (r.z < y - 5) continue;
                        if (r.d < g.hw - (r.z > y + 1.2f ? std::min(1.f, g.hw * .28f) : .3f)) stands = false;
                    }
                }
                for (const float reach : {.1f, .4f}) { // the ground as it is made there: rounded corners of junctions
                    const V3 w = at(hw + reach);
                    const float in = -L.bil(L.sd, w.x, w.z);
                    if (in > (L.bil(L.z, w.x, w.z) > y + .5f * up ? 1.f : .4f)) stands = false;
                }
                if (!stands) continue;
                top[q] = std::fabs(h1 - h2) < .8f ? h1 : h2;
            }
            for (size_t q = 1; q + 1 < top.size(); q++) // gaps of one piece
                if (top[q] != top[q] && top[q - 1] == top[q - 1] && top[q + 1] == top[q + 1]) top[q] = (top[q - 1] + top[q + 1]) * .5f;
            for (size_t q = 0; q < top.size();) { // short pieces are worse than none
                size_t z = q;
                while (z < top.size() && top[z] == top[z]) z++;
                if (z > q && z - q < 5) std::fill(top.begin() + (ptrdiff_t)q, top.begin() + (ptrdiff_t)z, NAN);
                q = std::max(z, q + 1);
            }
            { // the top is a calm line
                for (int pass = 0; pass < 6; pass++) {
                    const std::vector<float> was = top;
                    for (size_t q = 1; q + 1 < top.size(); q++)
                        if (was[q] == was[q] && was[q - 1] == was[q - 1] && was[q + 1] == was[q + 1]) top[q] = was[q] * .4f + (was[q - 1] + was[q + 1]) * .3f;
                }
            }
            for (size_t q = 1; q < top.size(); q++) {
                if (top[q] != top[q] || top[q - 1] != top[q - 1]) continue;
                const bool more = (q > 1 && top[q - 2] == top[q - 2]) || (q + 1 < top.size() && top[q + 1] == top[q + 1]);
                if (!more) continue;
                const float ha = e.half(l.s[q - 1]), hb = e.half(l.s[q]);
                const V3 na = l.n[q - 1] * (float)way, nb = l.n[q] * (float)way;
                bool clear = true;
                for (float t = 0; t < 1.01f && clear; t += .25f)
                    for (const float reach : {.1f, .4f}) {
                        const V3 w = l.p[q - 1] + (l.p[q] - l.p[q - 1]) * t + (na + (nb - na) * t) * (ha + (hb - ha) * t + reach);
                        const float y = l.p[q - 1].y + (l.p[q].y - l.p[q - 1].y) * t, high = top[q - 1] + (top[q] - top[q - 1]) * t;
                        if (-L.bil(L.sd, w.x, w.z) > (L.bil(L.z, w.x, w.z) > (y + high) * .5f ? 1.f : .35f)) clear = false;
                    }
                if (!clear) continue;
                walls.push_back({l.p[q - 1] + na * (ha + .1f), l.p[q] + nb * (hb + .1f), na, nb, top[q - 1], top[q], ha, hb, l.s[q - 1], ei, way});
            }
        }
    }
    if (walls.empty() && c.lids.empty()) return;
    for (const Wall& w : walls)
        for (float t = 0; t <= 1; t += .1f)
            for (float o = -kFar + .1f; o < kBack - .1f; o += .25f) {
                const V3 p = w.a + (w.b - w.a) * t + (w.na + (w.nb - w.na) * t) * o;
                const int i = (int)std::floor(p.x / kStep), j = (int)std::floor(p.z / kStep);
                if (o < .3f && -o > 2 * std::min(w.ha, w.hb) - .4f) continue; // the far side of a narrow road
                if (i >= 0 && j >= 0 && i < side && j < side) foot[(size_t)j * side + i] = p.y, strip[(size_t)j * side + i] = std::max<uint8_t>(strip[(size_t)j * side + i], o < -kFront ? 1 : o < .3f ? 3 : 2); // 3: the lower road, 1: only what leans there
            }
    for (size_t q = 0; q + 3 < c.lids.size(); q += 4)
        for (float a = .1f; a < 1; a += .2f)
            for (float b = .1f; b < 1; b += .2f) {
                const V3 u = c.lids[q] + (c.lids[q + 1] - c.lids[q]) * a, w = c.lids[q + 3] + (c.lids[q + 2] - c.lids[q + 3]) * a, p = u + (w - u) * b;
                const int i = (int)std::floor(p.x / kStep), j = (int)std::floor(p.z / kStep);
                if (i >= 0 && j >= 0 && i < side && j < side && !strip[(size_t)j * side + i]) strip[(size_t)j * side + i] = 4;
            }
    auto tooth = [&](const V3 (&p)[3], bool kerb, bool ground) {
        const float lean = std::max({p[0].y, p[1].y, p[2].y}) - std::min({p[0].y, p[1].y, p[2].y});
        const bool steep = lean >= .5f;
        const float x = (p[0].x + p[1].x + p[2].x) / 3, z = (p[0].z + p[1].z + p[2].z) / 3;
        const int i = (int)std::floor(x / kStep), j = (int)std::floor(z / kStep);
        const int here = i >= 0 && j >= 0 && i < side && j < side ? strip[(size_t)j * side + i] : 0;
        if (here == 1 || here == 3) { // nothing but asphalt on the lower road
            const float y = foot[(size_t)j * side + i];
            if (ground && p[0].y > y - 1 && p[0].y < y + 9) return true;
            if (here == 1) return std::max({p[0].y, p[1].y, p[2].y}) > y + .25f && std::min({p[0].y, p[1].y, p[2].y}) < y + 2 && std::min({p[0].y, p[1].y, p[2].y}) > y - 1;
        }
        return here == 4 ? steep && !kerb : here > 0 && (steep || kerb);
    };
    for (Mesh* m : {&c.road, &c.ground, &c.detail, &c.mark}) { // the walls and slabs of the tunnels themselves stay: only what lies on the grid 3 is ground
        size_t to = 0;
        for (size_t i = 0; i + 2 < m->i.size(); i += 3) {
            V3 p[3];
            for (int k = 0; k < 3; k++) {
                const size_t v = (size_t)m->i[i + k] * 3;
                p[k] = {m->v[v], m->v[v + 1], m->v[v + 2]};
            }
            if (tooth(p, m == &c.detail, m == &c.ground)) continue;
            for (int k = 0; k < 3; k++) m->i[to++] = m->i[i + k];
        }
        m->i.resize(to);
    }
    for (const Wall& w : walls) {
        if (!own(c, (w.a + w.b) * .5f)) continue;
        const Edge& e = E[w.edge];
        const V3 up{0, 1, 0};
        const uint8_t A[4] = {0, (uint8_t)(hash(e.id) & 255), 255, 255};
        const float u0 = w.s, u1 = w.s + len(w.b - w.a), parapet = .85f, thick = .3f;
        auto facing = [&](V3 a, V3 b, V3 cc, V3 d, V3 to, float v1) { // seen from the side of `to`
            if (dot(norm(cross(d - a, b - a)), to) > 0) qd(c.detail, a, b, cc, d, CONC, u0, 0, u1, v1, 1);
            else qd(c.detail, b, a, d, cc, CONC, u1, 0, u0, v1, 1);
        };
        { // the asphalt goes on to the foot of the wall
            const int k = (int)c.road.nv();
            for (int s = 0; s < 2; s++)
                for (float o : {-kFront, 0.f}) {
                    V3 v = (s ? w.b : w.a) + (s ? w.nb : w.na) * o;
                    const float h = s ? w.hb : w.ha, lateral = (h + .1f + o) * (float)w.way;
                    v.y += .012f;
                    vert(c.road, v, up, lateral, h, A, -(h - std::min(std::fabs(lateral), h)), -1.f - (s ? u1 : u0));
                }
            const V3 a{c.road.v[(size_t)k * 3], 0, c.road.v[(size_t)k * 3 + 2]}, b{c.road.v[(size_t)k * 3 + 3], 0, c.road.v[(size_t)k * 3 + 5]}, d{c.road.v[(size_t)k * 3 + 6], 0, c.road.v[(size_t)k * 3 + 8]};
            if (cross(d - a, b - a).y > 0) c.road.i.insert(c.road.i.end(), {k, k + 1, k + 3, k, k + 3, k + 2});
            else c.road.i.insert(c.road.i.end(), {k, k + 3, k + 1, k, k + 2, k + 3});
        }
        auto asphalt = [&](V3 a, V3 b, V3 g, V3 f, float lateral, float h) { // a piece of road: a and b on one side, f and g on the other
            const int k = (int)c.road.nv();
            const float half = std::max(h, 1.f), at[4] = {u0, u1, u1, u0};
            const V3 corner[4] = {a, b, g, f};
            for (int q = 0; q < 4; q++) vert(c.road, corner[q], up, lateral, half, A, -(half - std::min(std::fabs(lateral), half)), -1.f - at[q]);
            if (cross(f - a, b - a).y > 0) c.road.i.insert(c.road.i.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
            else c.road.i.insert(c.road.i.end(), {k, k + 2, k + 1, k, k + 3, k + 2});
        };
        { // where leaning pieces were taken away further out: just below the surface
            const V3 low{0, -.03f, 0}, more = (w.b - w.a) * (1.3f / std::max(len(w.b - w.a), .5f));
            const float reach = std::min(kFar + .6f, 2 * std::min(w.ha, w.hb) - .2f);
            if (reach > kFront) asphalt(w.a - more - w.na * reach + low, w.b + more - w.nb * reach + low, w.b + more - w.nb * .1f + low, w.a - more - w.na * .1f + low, std::max(w.ha - 3.5f, 0.f) * (float)w.way, w.ha);
        }
        const V3 fa{w.a.x, w.a.y - .3f, w.a.z}, fb{w.b.x, w.b.y - .3f, w.b.z}, ta{w.a.x, w.ta + parapet, w.a.z}, tb{w.b.x, w.tb + parapet, w.b.z};
        const V3 ba = ta + w.na * thick, bb = tb + w.nb * thick, ga{ba.x, w.ta - .2f, ba.z}, gb{bb.x, w.tb - .2f, bb.z};
        facing(fa, fb, tb, ta, w.na * -1.f, ta.y - fa.y);
        facing(ga, gb, bb, ba, w.na, parapet + .2f);
        facing(ta, tb, bb, ba, up, thick);
        for (int k = 0; k < 3; k++) { // behind it: slabs, or the asphalt of the street up there
            const float o0 = k ? .1f + 1.43f * k : thick, o1 = .1f + 1.43f * (k + 1);
            auto level = [&](V3 v, float y) { const float h = L.bil(L.z, v.x, v.z); return V3{v.x, (std::fabs(h - y) < .9f && k ? h : y) + .045f, v.z}; };
            const V3 a = level(w.a + w.na * o0, w.ta), b = level(w.b + w.nb * o0, w.tb), g = level(w.b + w.nb * o1, w.tb), f = level(w.a + w.na * o1, w.ta), mid = (a + b + g + f) * .25f;
            const V3 last = (w.a + w.b) * .5f + w.na * kBack;
            const uint8_t* colour = CONC;
            if ((k || L.bil(L.sd, mid.x, mid.z) < 0) && L.bil(L.sd, last.x, last.z) < 0) asphalt(a, b, g, f, 2.5f, 5);
            else if (norm(cross(f - a, b - a)).y > 0) qd(c.detail, a, b, g, f, colour, u0, o0, u1, o1, 1);
            else qd(c.detail, b, a, f, g, colour, u1, o0, u0, o1, 1);
        }
        quad_col(c, fa, fb, tb, ta);
        quad_col(c, ga, gb, bb, ba);
    }
}

// Is the island beside this carriageway too narrow for the grid of the ground? Then median_kerbs makes it
static bool narrow_median(const std::vector<Edge>& E, int own, float x, float z) {
    const Edge& e = E[(size_t)own];
    const Near a = closest(e, x, z);
    for (const Edge& o : E) {
        if (&o == &e || !(o.fl & F_ONEWAY) || !o.median || o.fl & (F_BRIDGE | F_TUNNEL) || o.p.size() < 2) continue;
        const float R = o.hw + kIsland;
        if (x < o.x0 - R || x > o.x1 + R || z < o.z0 - R || z > o.z1 + R) continue;
        const Near b = closest(o, x, z);
        if (b.d - o.hw + a.d - e.hw < kIsland) return true;
    }
    return false;
}

void surface(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) {
    int N = L.N, m = L.m, K = N - 2 * m;
    float st = L.st;
    Bld b(c, L);
    auto raise = [&](int k) -> float {
        int e = L.ne[k];
        if (lod) return 0;
        if (e < 0) return !L.cover.empty() && L.cover[k] >= 14 ? .13f : 0.f;
        const Edge& g = E[e];
        if (!L.cover.empty() && L.cover[k] >= 14 && L.cover[k] <= 16) return .13f;
        if (L.sd[k] < 9 && median(g, L.lat[k])) return raised_median(g, L.lat[k]) && !narrow_median(E, e, (k % N - m) * st, (k / N - m) * st) ? .14f : 0.f;
        if (!L.cover.empty() && L.cover[k] >= 14) return .13f;
        float sw = walk(g, L.lat[k]);
        if (sw <= 0 || L.sd[k] < -1.5f) return sw > 0 ? .13f : 0.f;
        return .13f * (1 - sstep(sw + 1.f, sw + 3.5f, L.sd[k]));
    };
    std::vector<float> rz(N * N);
    for (int k = 0; k < N * N; k++) rz[k] = raise(k);
    c.raise = rz;
    c.sd = L.sd;
    if (!lod) {
        c.cover = L.cover;
        c.z = L.z;
        for (int k = 0; k < N * N; k++)
            if (L.hole[k] & 1) c.z[k] = NAN;
        if (in_harbour(c.ox + c.size * .5, c.oz + c.size * .5, c.size * .75)) // see cut() below: wheels do not feel the quay under the border of the street
            for (int j = 1; j + 1 < N; j++)
                for (int i = 1; i + 1 < N; i++) {
                    const int k = j * N + i;
                    if (L.sd[k] < 0 || L.sd[k] > 3) continue;
                    for (int w : {k - N - 1, k - N, k - N + 1, k - 1, k + 1, k + N - 1, k + N, k + N + 1})
                        if (L.sd[w] < 0 && L.z[w] > c.z[k] + .6f) c.z[k] = L.z[w];
                }
    }
    c.mat.assign(N * N, 0);
    for (int k = 0; k < N * N; k++) {
        int e = L.ne[k];
        if (e >= 0) {
            const Edge& g = E[e];
            c.mat[k] =
                (g.fl & F_UNPAVED || (g.cls == TRACK && !(g.fl & F_PAVED))) ? 2 : ((g.fl & F_STONES || g.cls == PEDES || g.cls == LIVING) ? 1 : 0);
        }
    }
    c.latm = m;
    c.latn = N;
    c.st = st;
    auto pos = [&](int k) { return V3{(k % N - m) * st, L.z[k], (k / N - m) * st}; };
    // Where the lanes lie, for the paths of the tyres: strips without traffic on the left and on the right in steps of 27 cm, width of a lane in steps of 10 cm above 2.4 m
    std::vector<std::array<uint8_t, 2>> lanes(E.size());
    for (size_t k = 0; k < E.size(); k++) {
        const LanePlan p = lane_plan(E[k]);
        const int n = p.n[0] + p.n[1];
        float a = p.edge[0], b = p.edge[1], w = p.width;
        if (n <= 1) w = std::min(b - a, 3.6f), a = (a + b) * .5f - w * .5f, b = a + w;
        auto steps = [](float metres, float step, int most) { return std::min(std::max((int)std::lround(metres / step), 0), most); };
        lanes[k] = {(uint8_t)steps(E[k].hw - b, .27f, 15), (uint8_t)(steps(w - 2.4f, .1f, 14) << 4 | steps(a + E[k].hw, .27f, 15))};
    }
    std::vector<float> tone(N * N, -1);
    auto toneof = [&](const Edge& g) {
        const uint32_t name = core->ename.size() > g.id ? core->ename[g.id] : 0xffffffffu, h = hash(name != 0xffffffffu ? name * 7u + 3u : g.id >> 2); // a street has one asphalt from end to end
        const int t = (g.cls <= TRUNK ? 20 + (h & 31) : (g.cls <= SECONDARY ? 50 + (h & 127) : 100 + h % 156)) & ~7;
        return (float)(t | (hash(g.id) & 7)); // other repairs on every piece
    };
    for (int k = 0; k < N * N; k++)
        if (L.ne[k] >= 0) tone[k] = toneof(E[L.ne[k]]);
    if (!lod)
        for (int pass = 0; pass < 3; pass++) {
            const std::vector<float> was = tone;
            for (int j = 1; j + 1 < N; j++)
                for (int i = 1; i + 1 < N; i++) {
                    const int k = j * N + i;
                    if (was[k] < 0 || L.sd[k] > 3) continue;
                    float sum = 0, n = 0;
                    bool same = true;
                    for (int b = -1; b <= 1; b++)
                        for (int a = -1; a <= 1; a++) {
                            const float v = was[k + b * N + a];
                            if (v < 0 || L.sd[k + b * N + a] > 0) continue;
                            sum += v, n++, same &= v == was[k];
                        }
                    if (!same && n > 0) tone[k] = sum / n;
                }
        }
    // Where two carriageways lie side by side or one road leads into another, nobody drives in fixed paths
    std::vector<uint8_t> mixed(N * N, 0);
    if (!lod) {
        auto other = [&](int a, int b) { // does one not simply go on as the other?
            if (a == b || a < 0 || b < 0) return false;
            const Edge &g = E[a], &h = E[b];
            if (g.p.empty() || h.p.empty()) return true;
            if (std::fabs(g.hw - h.hw) > .3f || lanes[(size_t)a] != lanes[(size_t)b]) return true;
            const bool joined = g.a == h.a || g.a == h.b || g.b == h.a || g.b == h.b;
            const V3 u = norm(g.p.back() - g.p.front()), v = norm(h.p.back() - h.p.front());
            return !joined || std::fabs(u.x * v.x + u.z * v.z) < .8f;
        };
        for (int j = 3; j + 3 < N; j++)
            for (int i = 3; i + 3 < N; i++) {
                const int k = j * N + i;
                if (L.sd[k] > 1) continue;
                for (int b = -3; b <= 3; b++)
                    for (int a = -3; a <= 3; a++) {
                        const int w = k + b * N + a;
                        if (L.sd[w] < 1 && other(L.ne[k], L.ne[w])) mixed[k] = std::max<uint8_t>(mixed[k], std::max(std::abs(a), std::abs(b)) < 3 ? 2 : 1);
                    }
            }
    }
    auto rcol = [&](int k, int e, uint8_t* q) {
        q[0] = 0;
        q[1] = 128;
        if (e >= 0) {
            const Edge& g = E[e];
            q[0] = (g.fl & F_UNPAVED || (g.cls == TRACK && !(g.fl & F_PAVED))) ? 170
                                                                               : ((g.fl & F_STONES || (g.cls == PEDES || g.cls == LIVING)) ? 85 : 0);
            q[1] = (uint8_t)clampf(std::round(tone[k] < 0 ? 128.f : tone[k]), 0, 255);
        }
        q[2] = e >= 0 && E[e].p.empty() ? 0 : (uint8_t)(255 * (1 - clampf(L.jn[k], 0, 1))); // no wheel tracks on parking areas
        if (e >= 0 && !E[e].p.empty()) { // no repairs and covers where two pieces of a road meet
            const float s = e == L.ne[k] ? L.al[k] : 0;
            if (std::min(s, E[e].len_ - s) < 7) q[2] = std::min<uint8_t>(q[2], 228);
        }
        if (mixed[k]) q[2] = std::min<uint8_t>(q[2], mixed[k] == 2 ? 0 : 128);
        q[0] += e >= 0 ? lanes[(size_t)e][0] : 0;
        q[3] = e >= 0 ? lanes[(size_t)e][1] : 255;
    };
    const int region = core->style[std::min(std::max((int)std::floor((double)c.oz / T) - J0, 0), NJ - 1) * NI + std::min(std::max((int)std::floor((double)c.ox / T) - I0, 0), NI - 1)];
    c.region = region;
    const bool athens = region == 1 && !lod;
    const uint8_t city = region == 1 ? 255 : region == 8 ? 235 : (region == 2 ? 100 : (region == 3 ? 85 : 0)); // for the shader of the ground: blocks of flats, bare islands
    // In Athens the tiles and the stripes of the kerbs run along the street: its direction in steps of 3 degrees, 1 to 60
    auto bearing = [&](int k) -> float {
        const int e = L.ne[k];
        if (!athens || e < 0 || L.sd[k] > 14 || E[e].p.size() < 2) return 0;
        const Edge& g = E[e];
        const size_t v = std::min(std::max<size_t>(std::upper_bound(g.s.begin(), g.s.end(), L.al[k]) - g.s.begin(), 1), g.p.size() - 1);
        float turn = std::atan2(g.p[v].z - g.p[v - 1].z, g.p[v].x - g.p[v - 1].x) / 3.14159265f;
        turn -= std::floor(turn);
        return 1.f + (float)((int)std::lround(turn * 60) % 60);
    };
    auto along = [&](V3 p, float b) { // the same place in metres along the street as in the shader
        const float t = (b - 1) * 3.14159265f / 60;
        return p.x * std::cos(t) + p.z * std::sin(t);
    };
    const bool chora = region == 2 && std::hypot(c.ox + c.size * .5 - 117460, c.oz + c.size * .5 - 104830) < 430 && !lod; // the old town of Mykonos: slabs everywhere between the houses
    std::vector<int8_t> between(athens || chora ? N * N : 0, -1); // streets for people on foot are paved from house to house
    auto footway = [&](int k) {
        const int e = L.ne[k];
        if (chora) {
            if ((!L.cover.empty() && L.cover[k]) || L.wsd[k] < 5 || L.hole[k]) return false;
            if (between[k] < 0) {
                const V3 p = pos(k);
                between[k] = L.houses.distance(p.x, p.z, 11) < 11 && L.normal(k % N, k / N).y > .86f;
            }
            return between[k] > 0;
        }
        if (!athens || e < 0 || E[e].cls != PEDES || E[e].fl & F_UNPAVED || L.sd[k] > 6 || (!L.cover.empty() && L.cover[k])) return false;
        if (between[k] < 0) {
            const V3 p = pos(k);
            between[k] = L.houses.distance(p.x, p.z, 7) < 7;
        }
        return between[k] > 0;
    };
    auto gval = [&](int k, float* o) {
        int e = L.ne[k];
        o[0] = std::min(L.sd[k], 60.f);
        o[1] = e >= 0 ? walk(E[e], L.lat[k]) : 0;
        if (const int v = L.cover.empty() ? 0 : L.cover[k]; v >= 14 && v != 17 && v != 18 && v != 19 && v != 21) o[1] = 40.f + 10 * (v <= 16 ? v - 14 : v - 19); // 40 slabs 50 marble 60 cobbles 70 courts 80 tennis
        if (footway(k)) o[1] = 40;
        if (int between = e >= 0 && L.sd[k] < 9 && !(o[1] >= 40) ? median(E[e], L.lat[k]) : 0) o[1] = between == 1 ? (athens ? 1.6f : 3.f) : -2.f; // slabs, or earth and plants inside a kerb
        o[2] = e >= 0 && E[e].fl & F_URBAN ? 1.f : 0.f;
    };
    if (athens || chora) { // nothing grows there
        if (c.cover.empty()) c.cover.assign(N * N, 0);
        for (int k = 0; k < N * N; k++)
            if (footway(k)) c.cover[k] = 14;
    }
    auto gcol = [&](int k, float town, uint8_t* q) { // colour.b: paved, colour.a: 60 beaten earth, 140 park, 255 lawn; the kind of the pavement is in its width
        const int v = L.cover.empty() ? 0 : L.cover[k];
        q[0] = (uint8_t)(town * 255), q[1] = city, q[2] = (v >= 14 && v <= 16) || v >= 22 || footway(k) ? 255 : 0, q[3] = !v && core->rocks.bare(c.ox + (k % N - m) * (double)st, c.oz + (k / N - m) * (double)st) ? 10 : v == 17 || v == 21 ? 255 : (v == 19 ? 140 : (v == 18 ? 60 : 0));
    };
    auto gvert = [&](int k) {
        if (b.gv[k] < 0) {
            b.gv[k] = (int)c.ground.nv();
            V3 p = pos(k);
            p.y += rz[k];
            if (L.hole[k] & 2) p.y -= .22f; /* under the first metres of a bridge deck */
            float o[3];
            gval(k, o);
            uint8_t q[4];
            gcol(k, o[2], q);
            vert(c.ground, p, L.normal(k % N, k / N), o[0], o[1], q, L.wsd[k], bearing(k));
        }
        return b.gv[k];
    };
    auto rvert = [&](int k) {
        if (b.rv[k] < 0) {
            b.rv[k] = (int)c.road.nv();
            uint8_t q[4];
            int e = L.ne[k];
            rcol(k, e, q);
            vert(c.road, pos(k), L.normal(k % N, k / N), L.lat[k], e >= 0 ? E[e].half(L.al[k]) : 3, q, L.sd[k], e < 0 ? -1.f : (walk(E[e], L.lat[k]) > 0 || median(E[e], L.lat[k]) ? L.al[k] : -1.f - L.al[k]));
        }
        return b.rv[k];
    };
    std::vector<V2> course; // direction of every road, for the islands between two carriageways
    for (const Edge& g : E) {
        const V3 v = g.p.size() > 1 ? g.p.back() - g.p.front() : V3{0, 0, 0};
        const float l = std::max(std::hypot(v.x, v.z), 1e-3f);
        course.push_back({v.x / l, v.z / l});
    }
    auto cutt = [&](int a, int d) {
        float sa = L.sd[a], sd = L.sd[d];
        float t = sa / (sa - sd);
        int ea = L.ne[a];
        if (ea >= 0 && ea == L.ne[d] && L.sd[a] == L.raw[a] && L.sd[d] == L.raw[d]) {
            float hw = E[ea].half((L.al[a] + L.al[d]) * .5f), la = L.lat[a], ld = L.lat[d];
            float o = sa > sd ? la : ld;
            float tg = o > 0 ? hw : -hw;
            float q = ld - la;
            if (std::fabs(q) > .2f) {
                float u = (tg - la) / q;
                if (u > .02f && u < .98f) t = u;
            }
        }
        else if (const int in = sa < 0 ? a : d, out = sa < 0 ? d : a, e = L.ne[in]; e >= 0 && L.ne[out] >= 0 && L.ne[out] != e && L.sd[in] == L.raw[in] && !E[e].p.empty() && L.lat[in] != 0 && std::fabs(course[(size_t)e].x * course[(size_t)L.ne[out]].x + course[(size_t)e].y * course[(size_t)L.ne[out]].y) > .94f) { // the point outside belongs to another road, as in the middle of an avenue: the border of this one counts
            const V3 p = pos(out);
            const Near n = closest(E[e], p.x, p.z);
            const float li = L.lat[in], hw = E[e].half((L.al[in] + n.s) * .5f), border = li > 0 ? hw : -hw, q = n.lat - li;
            if (!n.past && std::fabs(q) > .2f) {
                const float u = (border - li) / q;
                if (u > .02f && u < .98f) t = in == a ? u : 1 - u;
            }
        }
        return clampf(t, .03f, .97f);
    };
    const bool quays = in_harbour(c.ox + c.size * .5, c.oz + c.size * .5, c.size * .75);
    auto beside = [](const Edge& e, float x, float z, float& s) { // metres to the right of the middle line, which goes on beyond its ends
        float best = 1e9f, lat = 0;
        for (size_t i = 0; i + 1 < e.p.size(); i++) {
            const V3 &a = e.p[i], &b = e.p[i + 1];
            const float dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
            if (l2 < 1e-6f) continue;
            const float t = ((x - a.x) * dx + (z - a.z) * dz) / l2, in = clampf(t, i ? 0.f : -1e9f, i + 2 < e.p.size() ? 1.f : 1e9f), near = clampf(t, 0, 1);
            const float d = std::hypot(x - a.x - dx * near, z - a.z - dz * near), open = std::hypot(x - a.x - dx * in, z - a.z - dz * in);
            if (d < best) best = d, lat = dx * (z - a.z) - dz * (x - a.x) >= 0 ? open : -open, s = mixf(e.s[i], e.s[i + 1], in);
        }
        return lat;
    };
    auto cut = [&](int a, int d, bool road) {
        if (a > d) std::swap(a, d);
        int ty = d == a + 1 ? 0 : (d == a + N ? 1 : 2);
        int id = a * 3 + ty;
        auto& tab = road ? b.rc : b.gc;
        if (tab[id] >= 0) return tab[id];
        float t = cutt(a, d);
        V3 A = pos(a), D = pos(d), p = A + (D - A) * t;
        if (quays && std::fabs(A.y - D.y) > .6f) p.y = L.sd[a] < 0 ? A.y : D.y; // the street above a quay keeps its height up to its border
        V3 n = norm(L.normal(a % N, a / N) * (1 - t) + L.normal(d % N, d / N) * t);
        if (road) {
            tab[id] = (int)c.road.nv();
            int in = L.sd[a] < 0 ? a : d;
            uint8_t q[4];
            int e = L.ne[in];
            rcol(in, e, q);
            float hw = e >= 0 ? E[e].half(L.al[in]) : 3;
            float side = L.lat[in] > 0 ? hw : -hw, s = L.al[in];
            if (e >= 0 && !E[e].p.empty()) side = beside(E[e], p.x, p.z, s), s = std::max(s, 0.f);
            vert(c.road, p, n, side, hw, q, 0, e < 0 ? -1.f : (walk(E[e], L.lat[in]) > 0 || median(E[e], L.lat[in]) ? s : -1.f - s));
        } else {
            tab[id] = (int)c.ground.nv();
            float o[3], w[3];
            gval(a, o);
            gval(d, w);
            uint8_t q[4];
            gcol(L.sd[a] < 0 ? d : a, mixf(o[2], w[2], t), q);
            p.y += mixf(rz[a], rz[d], t);
            vert(c.ground, p, n, 0, L.sd[a] < 0 ? w[1] : o[1], q, mixf(L.wsd[a], L.wsd[d], t), bearing(L.sd[a] < 0 ? d : a));
        }
        return tab[id];
    };
    // Every triangle belongs to one road and to one side of it: where two roads meet, or the pavement is only on one side, its corners get places of their own
    std::unordered_map<uint64_t, int> split;
    auto fork = [&](int k, int v, int e, bool kerb) { // k: point of the grid that gives the colours, v: vertex with the place
        const uint64_t id = (uint64_t)(uint32_t)v << 32 | (uint32_t)e << 1 | (kerb ? 1u : 0u);
        const auto old = split.find(id);
        if (old != split.end()) return old->second;
        const V3 p{c.road.v[(size_t)v * 3], c.road.v[(size_t)v * 3 + 1], c.road.v[(size_t)v * 3 + 2]}, n{c.road.n[(size_t)v * 3], c.road.n[(size_t)v * 3 + 1], c.road.n[(size_t)v * 3 + 2]};
        const Edge& g = E[e];
        float s = 0;
        const float side = beside(g, p.x, p.z, s), to = c.road.uv2[(size_t)v * 2];
        uint8_t q[4];
        rcol(k, e, q);
        const int made = (int)c.road.nv();
        vert(c.road, p, n, side, g.half(clampf(s, 0, g.len_)), q, to, kerb ? std::max(s, 0.f) : -1.f - std::max(s, 0.f));
        split[id] = made;
        return made;
    };
    struct Corner {
        int k, v; // point of the grid, vertex
    };
    auto asphalt = [&](Corner x, Corner y, Corner z) {
        Corner q[3] = {x, y, z};
        const int e = L.ne[x.k];
        const bool kerb = c.road.uv2[(size_t)x.v * 2 + 1] >= 0;
        bool same = true, known = true;
        for (const Corner& o : q) same &= L.ne[o.k] == e && (c.road.uv2[(size_t)o.v * 2 + 1] >= 0) == kerb, known &= L.ne[o.k] >= 0 && !E[L.ne[o.k]].p.empty();
        if (!lod && !same && known) {
            float mx = 0, mz = 0, best = 1e9f, side = 0;
            for (const Corner& o : q) mx += c.road.v[(size_t)o.v * 3] / 3, mz += c.road.v[(size_t)o.v * 3 + 2] / 3;
            int own_ = e;
            for (const Corner& o : q) {
                const Near n = closest(E[L.ne[o.k]], mx, mz);
                if (n.d - E[L.ne[o.k]].hw < best) best = n.d - E[L.ne[o.k]].hw, own_ = L.ne[o.k], side = n.lat;
            }
            const bool edge = walk(E[own_], side) > 0 || median(E[own_], side);
            for (Corner& o : q) o.v = fork(o.k, o.v, own_, edge);
        }
        c.road.i.insert(c.road.i.end(), {q[0].v, q[1].v, q[2].v});
    };
    struct Kerb { // a piece of the border with a step
        int x, y;      // number of the cut
        V3 r0, r1, g0, g1;
        const uint8_t* colour;
        float kind, u0, u1;
        bool striped;
    };
    std::vector<Kerb> kerbs;
    auto cutid = [&](int a, int d) {
        if (a > d) std::swap(a, d);
        return a * 3 + (d == a + 1 ? 0 : (d == a + N ? 1 : 2));
    };
    auto ptc = [&](Mesh& g, int i) { return V3{g.v[i * 3], g.v[i * 3 + 1], g.v[i * 3 + 2]}; };
    auto tri = [&](int p, int q, int r) {
        int v[3] = {p, q, r};
        if (!lod && ((L.hole[p] | L.hole[q] | L.hole[r]) & 4)) { // at the mouth of a tunnel: the ground above it, or the road that leads into it
            float low = 1e9f;
            int mouths = 0;
            bool above = true;
            for (int k : v)
                if (L.hole[k] & 4) low = std::min(low, L.z[k]), mouths++;
            for (int k : v)
                if (!(L.hole[k] & 4) && L.z[k] < low + 2.6f) above = false;
            if (above) {
                int in = 0;
                bool room = true; // for the roof of the tunnel under the ground
                for (int k : v) in += L.sd[k] < 0, room &= L.top(k) > low + 5.6f;
                if (!in && !room) return;
                V3 o[3];
                for (int w = 0; w < 3; w++) {
                    const int k = v[w], e = L.ne[k];
                    o[w] = pos(k);
                    o[w].y = L.top(k);
                    uint8_t col[4];
                    if (in >= 2) {
                        rcol(k, e, col);
                        c.road.i.push_back((int)c.road.nv());
                        vert(c.road, o[w], {0, 1, 0}, L.lat[k], e >= 0 ? E[e].half(L.al[k]) : 3, col, L.sd[k], -1.f - L.al[k]);
                    } else {
                        float g[3];
                        gval(k, g);
                        gcol(k, g[2], col);
                        c.ground.i.push_back((int)c.ground.nv());
                        vert(c.ground, o[w], {0, 1, 0}, std::max(g[0], 0.f), g[1], col, L.wsd[k], 0);
                    }
                }
                tri_col(c, o[0], o[1], o[2]);
                if (mouths < 3) return;
            } else {
                int up = -1, down = -1;
                for (int w = 0; w < 3; w++)
                    if (!(L.hole[v[w]] & 4)) (L.z[v[w]] > low + 2.6f ? up : down) = w;
                if (up >= 0 && down >= 0) { // beside the mouth: the floor goes on, and the ground ends in a wall
                    V3 o[3];
                    for (int w = 0; w < 3; w++) {
                        const int k = v[w];
                        o[w] = pos(k);
                        if (w == up) o[w].y = low;
                        float g[3];
                        gval(k, g);
                        uint8_t col[4];
                        gcol(k, g[2], col);
                        c.ground.i.push_back((int)c.ground.nv());
                        vert(c.ground, o[w], {0, 1, 0}, std::max(g[0], 0.f), g[1], col, L.wsd[k], 0);
                    }
                    tri_col(c, o[0], o[1], o[2]);
                    const V3 a = pos(v[down]), b = pos(v[up]), d = o[up];
                    static const uint8_t WALL[4] = {96, 95, 92, 255};
                    qd(c.detail, a, d, b, b, WALL, 0, 0, 2.8f, 3, 1);
                    qd(c.detail, d, a, b, b, WALL, 0, 0, 2.8f, 3, 1);
                    return;
                }
            }
            tri_col(c, pos(p), pos(q), pos(r));
        }
        int in = 0;
        for (int k : v) in += L.sd[k] < 0;
        if (L.open(p, q, r)) return;
        if (in == 3) {
            asphalt({p, rvert(p)}, {q, rvert(q)}, {r, rvert(r)});
            return;
        }
        if (in == 0) {
            for (int k : v) c.ground.i.push_back(gvert(k));
            return;
        }
        int s = 0;
        bool one = in == 1;
        for (int k = 0; k < 3; k++)
            if ((L.sd[v[k]] < 0) == one) s = k;
        int A = v[s], B = v[(s + 1) % 3], C = v[(s + 2) % 3];
        auto lone = [&](bool road) {
            if (road) return asphalt({A, rvert(A)}, {A, cut(A, B, true)}, {A, cut(A, C, true)});
            auto V = [&](int k) { return road ? rvert(k) : gvert(k); };
            auto& I = road ? c.road.i : c.ground.i;
            I.push_back(V(A));
            I.push_back(cut(A, B, road));
            I.push_back(cut(A, C, road));
        };
        auto pair = [&](bool road) {
            auto V = [&](int k) { return road ? rvert(k) : gvert(k); };
            auto& I = road ? c.road.i : c.ground.i;
            int x = cut(A, B, road), y = cut(A, C, road), g = V(B), w = V(C);
            if (road) {
                asphalt({B, x}, {B, g}, {C, w});
                return asphalt({B, x}, {C, w}, {C, y});
            }
            I.insert(I.end(), {x, g, w, x, w, y});
        };
        lone(one);
        pair(!one);
        if (!lod) {
            V3 r0 = ptc(c.road, cut(A, B, true)), r1 = ptc(c.road, cut(A, C, true)), g0 = ptc(c.ground, cut(A, B, false)),
               g1 = ptc(c.ground, cut(A, C, false));
            if (g0.y - r0.y > .01f || g1.y - r1.y > .01f) {
                static const uint8_t PLAIN[4] = {188, 184, 176, 255}, STRIPES[4] = {236, 196, 60, 255}; // see kKerb in shaders/structure.hlsl
                const int out = one ? B : A, own_ = L.ne[one ? A : B];
                const float way = own_ >= 0 && E[own_].fl & F_URBAN ? bearing(out) : 0;
                const uint8_t* KB = way > 0 ? STRIPES : PLAIN;
                const float kind = way > 0 && median(E[own_], L.lat[out]) ? 1.f : 0.f; // an island: always striped
                const float u0 = way > 0 ? along(r0, way) : 0, u1 = way > 0 ? along(r1, way) : 0;
                const int i0 = cutid(A, B), i1 = cutid(A, C);
                if (one) kerbs.push_back({i0, i1, r0, r1, g0, g1, KB, kind, u0, u1, way > 0});
                else kerbs.push_back({i1, i0, r1, r0, g1, g0, KB, kind, u1, u0, way > 0});
            }
        }
    };
    for (int j = m; j < m + K - 1; j++)
        for (int i = m; i < m + K - 1; i++) {
            int a = j * N + i, d = a + 1, e = a + N, f = a + N + 1;
            tri(a, f, e);
            tri(a, d, f);
        }
    if (!lod) { // roads of the country below a slope: a flat ditch of concrete takes the water
        static const uint8_t DITCH[4] = {150, 148, 142, 255};
        for (const Edge& e : E) {
            if (e.p.size() < 2 || e.cls > TERTIARY || e.cls == MOTORWAY || e.fl & (F_URBAN | F_BRIDGE | F_TUNNEL | F_UNPAVED | F_ROUND | F_LINK) || e.len_ < 20) continue;
            if (e.x1 < -10 || e.z1 < -10 || e.x0 > c.size + 10 || e.z0 > c.size + 10) continue;
            const Line l = resample(e, 3);
            for (float side : {-1.f, 1.f}) {
                std::vector<char> free(l.p.size(), 0), steep(l.p.size(), 0);
                auto border = [&](size_t q, float more) { return l.p[q] + l.n[q] * (side * (e.half(l.s[q]) + .06f + more)); };
                for (size_t q = 0; q < l.p.size(); q++) {
                    const V3 in = border(q, 0), out = border(q, .95f), far = border(q, 6);
                    if (far.x < -13 || far.z < -13 || far.x > c.size + 13 || far.z > c.size + 13) continue;
                    free[q] = L.bil(L.jn, in.x, in.z) < .05f && L.bil(L.sd, out.x, out.z) > .5f && L.houses.distance(out.x, out.z, 1) > .8f && !L.under(in.x, in.z, l.p[q].y, 3);
                    steep[q] = L.bil(L.z, far.x, far.z) - L.bil(L.z, in.x, in.z) > 1.1f;
                }
                for (size_t q = 1; q < l.p.size(); q++) {
                    if (!free[q] || !free[q - 1]) continue;
                    int sum = 0, all = 0; // it does not stop for a small gap in the slope
                    for (int d = -4; d <= 4; d++)
                        if ((int)q + d >= 0 && (int)q + d < (int)l.p.size()) all++, sum += steep[(size_t)((int)q + d)];
                    if (sum * 2 < all) continue;
                    const V3 a = border(q - 1, 0), b = border(q - 1, .95f), o = border(q, .95f), i = border(q, 0);
                    if (own(c, (a + o) * .5f)) lay(c.mark, L, a, b, o, i, DITCH, 0, l.s[q - 1], 1, l.s[q], .012f, 2);
                }
            }
        }
    }
    if (!kerbs.empty()) { // The grid of the ground makes little waves of a kerb that is not parallel to it, and of small islands: the line is drawn tight
        struct Node {
            V3 r, g, first;  // on the road, on the pavement; where it was
            int before = -1, after = -1;
        };
        std::unordered_map<int, Node> line;
        for (const Kerb& k : kerbs) {
            Node &a = line[k.x], &b = line[k.y];
            a.r = a.first = k.r0, a.g = k.g0, b.r = b.first = k.r1, b.g = k.g1;
            a.after = k.y, b.before = k.x;
        }
        for (int pass = 0; pass < 16; pass++) {
            const float much = pass & 1 ? -.52f : .5f; // there and back again: corners and small islands do not shrink
            std::vector<std::pair<int, V3>> moves;
            for (const auto& [id, n] : line) {
                if (n.before < 0 || n.after < 0) continue; // the border of the square, or the end of a kerb
                const V3 &a = line[n.before].r, &b = line[n.after].r;
                V3 to = n.r + ((a + b) * .5f - n.r) * much;
                const float dx = to.x - n.first.x, dz = to.z - n.first.z, d = std::hypot(dx, dz);
                if (d > .75f) to.x = n.first.x + dx * .75f / d, to.z = n.first.z + dz * .75f / d;
                moves.push_back({id, to});
            }
            for (const auto& [id, to] : moves) line[id].r.x = to.x, line[id].r.z = to.z;
        }
        std::unordered_map<int, std::vector<int>> copies;
        for (const auto& [id, made] : split) copies[(int)(id >> 32)].push_back(made);
        for (auto& [id, n] : line) {
            const float dx = n.r.x - n.first.x, dz = n.r.z - n.first.z;
            if (std::fabs(dx) + std::fabs(dz) < 1e-3f) continue;
            const float up = clampf(L.bil(L.z, n.r.x, n.r.z) - L.bil(L.z, n.first.x, n.first.z), -.12f, .12f);
            n.r.y += up, n.g = {n.r.x, n.g.y + up, n.r.z};
            auto put = [](Mesh& m, int v, const V3& p) { m.v[(size_t)v * 3] = p.x, m.v[(size_t)v * 3 + 1] = p.y, m.v[(size_t)v * 3 + 2] = p.z; };
            if (const int v = b.rc[id]; v >= 0) {
                put(c.road, v, n.r);
                if (const auto o = copies.find(v); o != copies.end())
                    for (int w : o->second) put(c.road, w, n.r);
            }
            if (const int v = b.gc[id]; v >= 0) put(c.ground, v, n.g);
        }
        for (Kerb& k : kerbs) k.r0 = line[k.x].r, k.g0 = line[k.x].g, k.r1 = line[k.y].r, k.g1 = line[k.y].g;
    }
    { // kerbs and gutters: strips of one width along the border, round every bend
        std::unordered_map<int, int> from, to;
        for (int i = 0; i < (int)kerbs.size(); i++) from[kerbs[i].x] = i, to[kerbs[i].y] = i;
        auto inwards = [](const Kerb& k) { // to the road
            const float dx = k.r1.x - k.r0.x, dz = k.r1.z - k.r0.z, l = std::hypot(dx, dz);
            return l < 1e-4f ? V3{0, 0, 0} : V3{-dz / l, 0, dx / l};
        };
        auto corner = [&](int id) { // half way between the two pieces that meet there
            const auto a = to.find(id), b = from.find(id);
            V3 n{0, 0, 0};
            if (a != to.end()) n = n + inwards(kerbs[a->second]);
            if (b != from.end()) n = n + inwards(kerbs[b->second]);
            const float l = std::hypot(n.x, n.z);
            if (l < 1e-3f) return n;
            n = n * (1 / l);
            const V3 one = inwards(kerbs[b != from.end() ? b->second : a->second]);
            return n * std::min(1 / std::max(n.x * one.x + n.z * one.z, .5f), 1.5f);
        };
        std::vector<float> start(kerbs.size(), -1); // metres from the start of the kerb
        for (int pass = 0; pass < 2; pass++) // the second one: kerbs without an end, round an island
            for (int i = 0; i < (int)kerbs.size(); i++) {
                if (start[i] >= 0 || (!pass && to.count(kerbs[i].x))) continue;
                float s = 0;
                for (int k = i; start[k] < 0;) {
                    start[k] = s;
                    s += std::hypot(kerbs[k].r1.x - kerbs[k].r0.x, kerbs[k].r1.z - kerbs[k].r0.z);
                    const auto next = from.find(kerbs[k].y);
                    if (next == from.end()) break;
                    k = next->second;
                }
            }
        static const uint8_t GUTTER[4] = {150, 148, 142, 255};
        for (int i = 0; i < (int)kerbs.size(); i++) {
            const Kerb& k = kerbs[i];
            const V3 nx = corner(k.x), ny = corner(k.y);
            const float l = std::hypot(k.r1.x - k.r0.x, k.r1.z - k.r0.z), s0 = start[i], s1 = s0 + l, u0 = k.striped ? k.u0 : s0, u1 = k.striped ? k.u1 : s1;
            if (l < 1e-3f) continue;
            lay(c.mark, L, k.r0, k.r0 + nx * .33f, k.r1 + ny * .33f, k.r1, GUTTER, 0, s0, 1, s1, .005f, 1);
            auto top = [&](V3 g, V3 n, float out) {
                V3 q = g - n * out;
                q.y = g.y + (L.bil(L.z, q.x, q.z) + L.bil(c.raise, q.x, q.z)) - (L.bil(L.z, g.x, g.z) + L.bil(c.raise, g.x, g.z)) + .010f;
                return q;
            };
            const V3 up{0, 1, 0}, a = k.g0 - up * .012f, b = k.g1 - up * .012f, a1 = k.g0 - nx * .022f + up * .010f, b1 = k.g1 - ny * .022f + up * .010f;
            const float high = std::max(k.g0.y - k.r0.y, .02f);
            qd(c.detail, k.r0, k.r1, b, a, k.colour, u0, 0, u1, high, 2, k.kind);
            qd(c.detail, a, b, b1, a1, k.colour, u0, high, u1, high + .03f, 2, k.kind);
            qd(c.detail, a1, b1, top(k.g1, ny, .17f), top(k.g0, nx, .17f), k.colour, u0, high + .03f, u1, high + .18f, 2, k.kind);
        }
    }
    c.h.resize(K * K);
    for (int j = 0; j < K; j++)
        for (int i = 0; i < K; i++) {
            int k = (j + m) * N + i + m;
            float h = L.z[k];
            c.h[j * K + i] = (L.hole[k] & 5) ? NAN : h; // the mouths of tunnels are triangles
            c.ymin = std::min(c.ymin, h);
            c.ymax = std::max(c.ymax, h);
        }
    // inland water: a sheet at the measured surface height
    int ws = lod ? 4 : 4;
    bool any = false;
    for (int k = 0; k < N * N && !any; k++)
        if (L.wsd[k] < 0 && L.lvl[k] > .01f) any = true;
    if (any) {
        static const uint8_t WC[4] = {60, 90, 80, 255};
        std::vector<int> ix(N * N, -1);
        auto wv = [&](int i, int j) {
            int k = j * N + i;
            if (ix[k] < 0) {
                ix[k] = (int)c.water.nv();
                vert(c.water, {(i - m) * st, L.lvl[k] - .05f, (j - m) * st}, {0, 1, 0}, 0, 0, WC, L.wsd[k], 0);
            }
            return ix[k];
        };
        for (int j = m; j + ws < m + K; j += ws)
            for (int i = m; i + ws < m + K; i += ws) {
                float w = 1e9, h = 0;
                for (int q = 0; q <= ws; q += 2)
                    for (int p = 0; p <= ws; p += 2) {
                        int k = (j + q) * N + i + p;
                        w = std::min(w, L.wsd[k]);
                        h = std::max(h, L.lvl[k]);
                    }
                if (w < 3 && h > .01f) {
                    int A = wv(i, j), B = wv(i + ws, j), C = wv(i + ws, j + ws), D = wv(i, j + ws);
                    c.water.i.insert(c.water.i.end(), {A, B, C, A, C, D});
                }
            }
    }
}

void furniture(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) { // lines, rails, lamps
    std::vector<V2> stations; // toll stations near the square
    for (int b = (int)std::floor((c.oz - 40.) / T) - J0; b <= (int)std::floor((c.oz + c.size + 40.) / T) - J0; b++)
        for (int a = (int)std::floor((c.ox - 40.) / T) - I0; a <= (int)std::floor((c.ox + c.size + 40.) / T) - I0; a++) {
            TileP t = core->tile(a, b, 8);
            if (!t || !t->pts) continue;
            for (uint32_t k = 0; k < t->pts->n; k++)
                if (t->pts->kind[k] == 33) stations.push_back({(float)((a + I0) * T - c.ox) + t->pts->x[k] * .05f, (float)((b + J0) * T - c.oz) + t->pts->z[k] * .05f});
        }
    for (int ei = 0; ei < (int)E.size(); ei++) {
        const Edge& e = E[ei];
        if (e.x1 < -20 || e.z1 < -20 || e.x0 > c.size + 20 || e.z0 > c.size + 20) continue;
        if (!ground_edge(e)) {
            if (e.cls != RUNWAY) deck(c, core, L, E, ei, lod);
            continue;
        }
        if (lod && e.cls > SECONDARY && !(e.cls == RUNWAY && e.hw > 12)) continue;
        Line l = resample(e, lod ? 6.f : 2.f);
        markings(c, L, E, ei, l, false, lod);
        bool urb = e.fl & F_URBAN;
        size_t n = l.p.size();
        int stp = lod ? 1 : 2;
        bool mw = e.cls <= TRUNK && !(e.fl & F_LINK);
        if ((!urb || mw) && e.cls <= TERTIARY && !(e.fl & F_UNPAVED))
            for (int s = -1; s <= 1; s += 2) {
                std::vector<V3> P, Q;
                auto flush = [&]() {
                    if (P.size() > 3) rail_run(c, P, Q, (float)s, lod);
                    P.clear();
                    Q.clear();
                };
                bool inner = mw && (e.fl & F_ONEWAY) && ((s < 0) != bool(e.fl & F_REVERSE));
                if (urb && !inner && e.cls != MOTORWAY) continue;
                if (inner) { // a narrow strip between both directions: one concrete wall in its middle
                    size_t last = n;
                    V3 from{};
                    for (size_t q = 0; q < n; q += stp) {
                        const float border = e.half(l.s[q]);
                        float gap = 0;
                        int over = -1;
                        for (float w = .3f; w < 5.5f; w += .3f) {
                            V3 v = l.p[q] + l.n[q] * (s * (border + w));
                            if (v.x < -14 || v.z < -14 || v.x > c.size + 14 || v.z > c.size + 14) break;
                            if (L.bil(L.sd, v.x, v.z) >= 0) continue;
                            int k = ((int)(v.z / L.st + .5f) + L.m) * L.N + (int)(v.x / L.st + .5f) + L.m;
                            gap = w;
                            over = L.ne[k];
                            break;
                        }
                        bool wall = over >= 0 && over != ei && gap > .85f && E[over].cls <= TRUNK && !(E[over].fl & F_LINK) && E[over].id > e.id;
                        V3 p = l.p[q] + l.n[q] * (s * (border + gap * .5f));
                        if (wall) wall = L.bil(L.jn, p.x, p.z) < .03f && L.bil(L.side, p.x, p.z) > .9f && !(L.hole[((int)(p.z / L.st + .5f) + L.m) * L.N + (int)(p.x / L.st + .5f) + L.m] & 1);
                        if (wall)
                            for (V2 t : stations)
                                if (std::hypot(p.x - t.x, p.z - t.y) < 24) wall = false;
                        if (!wall) {
                            last = n;
                            continue;
                        }
                        p.y = L.bil(L.z, p.x, p.z) - .03f;
                        if (last < n) jersey(c, from, p, l.n[last], l.n[q], !lod);
                        last = q;
                        from = p;
                    }
                }
                for (size_t q = 0; q < n; q += stp) {
                    float o = s * (e.half(l.s[q]) + .75f);
                    V3 p = l.p[q] + l.n[q] * o;
                    bool in = p.x > -8 && p.z > -8 && p.x < c.size + 8 && p.z < c.size + 8;
                    bool ok = in && L.bil(L.sd, p.x, p.z) > .35f && L.bil(L.jn, p.x, p.z) < .03f && L.bil(L.side, p.x, p.z) > .9f;
                    if (ok) {
                        p.y = L.bil(L.z, p.x, p.z);
                        V3 f = l.p[q] + l.n[q] * (o + s * 5.5f);
                        float drop = p.y - L.bil(L.z, f.x, f.z);
                        float w = L.bil(L.wsd, f.x, f.z);
                        bool other = L.bil(L.sd, f.x, f.z) < 0;
                        if (!(mw || drop > (e.cls <= SECONDARY ? 1.7f : 2.3f) || w < 2) || other) ok = mw && inner && !other;
                    }
                    if (!ok) {
                        flush();
                        continue;
                    }
                    P.push_back(p);
                    Q.push_back(l.n[q]);
                }
                flush();
            }
        if (!lod && urb && e.cls >= TERTIARY && e.cls <= RESID && e.len_ > 95 &&
            hash(e.id * 7u) % 9 == 0) { // speed bump: raised asphalt with yellow stripes
            size_t q = n / 2;
            V3 p = l.p[q], nn = l.n[q], t{nn.z, 0, -nn.x};
            if (own(c, p) && L.bil(L.jn, p.x, p.z) < .01f) {
                float w = e.hw - .12f;
                const float ox_[5] = {-.75f, -.4f, 0, .4f, .75f}, oy[5] = {.004f, .055f, .08f, .055f, .004f};
                int m = std::max(4, (int)(w * 2 / .5f));
                for (int a = 0; a < m; a++)
                    for (int b = 0; b < 4; b++) {
                        auto P = [&](float u, int k) {
                            V3 v = p + nn * u + t * ox_[k];
                            v.y = L.bil(L.z, v.x, v.z) + oy[k];
                            return v;
                        };
                        float u0 = -w + 2 * w * a / m, u1 = -w + 2 * w * (a + 1) / m;
                        const uint8_t Y1[4] = {214, 168, 40, 255}, K1[4] = {70, 70, 72, 255};
                        V3 A = P(u0, b), B = P(u1, b), C2 = P(u1, b + 1), D2 = P(u0, b + 1);
                        V3 nr = norm(cross(D2 - A, B - A));
                        if (nr.y < 0)
                            qd(c.detail, B, A, D2, C2, (a & 1) ? Y1 : K1, 0, 0, 1, 1, 4);
                        else
                            qd(c.detail, A, B, C2, D2, (a & 1) ? Y1 : K1, 0, 0, 1, 1, 4);
                    }
                c.bumps.insert(c.bumps.end(), {p.x, p.z, t.x, t.z, w});
            }
        }
        if (!lod && !urb && e.cls <= TERTIARY && n > 24)
            for (size_t q = 6; q + 6 < n; q++) {
                float cr = l.n[q - 5].x * l.n[q + 5].z - l.n[q - 5].z * l.n[q + 5].x;
                if (std::fabs(cr) < .72f || (q % 4)) continue;
                float out = cr > 0 ? -1.f : 1.f;
                V3 p = l.p[q] + l.n[q] * (out * (e.hw + 1.15f));
                if (!own(c, p) || L.bil(L.sd, p.x, p.z) < .5f || L.bil(L.jn, p.x, p.z) > .05f || L.bil(L.side, p.x, p.z) < .9f) continue;
                p.y = L.bil(L.z, p.x, p.z);
                if (L.under(p.x, p.z, p.y, 2.6f)) continue;
                float sg = (q / 4) & 1 ? 1.f : -1.f;
                V3 t{l.n[q].z * sg, 0, -l.n[q].x * sg};
                inst(c, I_CURVE, p, std::atan2(t.x, t.z), 1, 1, 1, out * sg);
            }
        if (!lod && urb && e.cls <= RESID && e.len_ > 14 && !hanging_lamps(c, core, e)) {
            float gap = e.cls <= SECONDARY ? 27.f : 25.f;
            float ph = 7 + (hash(e.id) & 7);
            int k = 0;
            for (float s = ph; s < e.len_ - 5; s += gap, k++) {
                size_t q = std::min(n - 1, (size_t)(s / e.len_ * (n - 1)));
                float side = (k + (int)(e.id & 1)) % 2 ? 1.f : -1.f;
                if (e.cls <= SECONDARY && e.fl & F_ONEWAY) side = e.fl & F_REVERSE ? -1.f : 1.f;
                V3 p{};
                bool room = false; // on this side, else on the other one, else some metres further on
                for (int tries = 0; tries < 6 && !room; tries++) {
                    if (tries == 2 || tries == 4) q = std::min(n - 1, (size_t)((s + tries * 1.7f) / e.len_ * (n - 1)));
                    p = l.p[q] + l.n[q] * (side * (e.half(l.s[q]) + .45f));
                    room = L.bil(L.sd, p.x, p.z) >= .2f && L.bil(L.jn, p.x, p.z) <= .4f && L.bil(L.side, p.x, p.z) >= .9f && L.houses.distance(p.x, p.z, .2f) >= .12f;
                    if (!room) side = -side;
                }
                if (!room || !own(c, p)) continue;
                p.y = L.bil(L.z, p.x, p.z) + L.bil(c.raise, p.x, p.z);
                if (L.under(p.x, p.z, p.y, 9.5f)) continue; // a bridge is in the way
                float yaw = std::atan2(l.n[q].x * side, l.n[q].z * side); // the arm (-z) reaches over the road
                int kind = e.cls <= SECONDARY ? I_LAMP_BIG : I_LAMP;
                if (kind == I_LAMP && old_lamps(c, e)) kind = I_LANTERN;
                inst(c, kind, p, yaw, 1, 1, 1);
                float H = kind == I_LAMP_BIG ? 8.6f : (kind == I_LANTERN ? 4.0f : 6.2f), A = kind == I_LAMP_BIG ? 1.9f : (kind == I_LANTERN ? 0.f : 1.1f);
                c.lights.insert(c.lights.end(), {p.x - l.n[q].x * side * A, p.y + H, p.z - l.n[q].z * side * A, kind == I_LAMP_BIG ? 1.5f : 1.f});
            }
        }
    }
}

std::shared_ptr<Cell> Core::build(int lod, int ci, int cj, int flags) const {
    auto C = std::make_shared<Cell2>();
    Cell2& c = *C;
    if (lod <= 1) {
        c.size = lod ? 512 : 256;
        float st = lod ? 4.f : 2.f;
        int m = 8;
        c.ox = ci * c.size;
        c.oz = cj * c.size;
        c.step = (int)st;
        std::vector<Edge> E;
        float mg = m * st + 78;
        edges_in(c.ox, c.oz, -mg, -mg, c.size + mg, c.size + mg, E);
        ease_nodes(E);
        if (lod)
            E.erase(std::remove_if(E.begin(), E.end(), [](const Edge& e) { return (e.cls >= SERVICE && e.hw < 1.8f) || (e.fl & F_DRIVE); }), E.end());
        std::unordered_map<uint32_t, std::vector<std::pair<int, int>>> ends; // where a road goes on with another width, the borders meet
        for (int i = 0; i < (int)E.size(); i++) {
            ends[E[i].a].push_back({i, 0});
            ends[E[i].b].push_back({i, 1});
        }
        for (auto& q : ends) {
            if (q.second.size() != 2 || q.second[0].first == q.second[1].first) continue;
            Edge &a = E[q.second[0].first], &b = E[q.second[1].first];
            if (a.cls == RUNWAY || b.cls == RUNWAY || std::fabs(a.hw - b.hw) < .02f) continue;
            float w = !ground_edge(a) ? a.hw : (!ground_edge(b) ? b.hw : (a.hw + b.hw) * .5f);
            (q.second[0].second ? a.wb : a.wa) = w;
            (q.second[1].second ? b.wb : b.wa) = w;
        }
        Lat L;
        L.lots = lots_near(this, c.ox, c.oz, -mg, c.size + mg, E);
        if (!lod) {
            Edge e{};
            e.a = 0xD0000000u;
            e.b = e.a + 1;
            e.cls = SERVICE;
            e.fl = F_PAVED;
            e.hw = e.wa = e.wb = 3;
            e.x0 = e.z0 = 1e9f;
            e.x1 = e.z1 = -1e9f;
            L.apron = (int)E.size();
            E.push_back(e);
        }
        L.fill(this, c.ox, c.oz, c.size, st, m, E, lod == 0);
        c.n = c.size / (int)st + 1;
        if (!lod && !L.cover.empty()) { // the slabs of a square reach the kerb of the street
            const int N = L.N;
            std::vector<uint8_t> wide = L.cover;
            for (int k = 0; k < N * N; k++) {
                if (L.cover[k] || L.sd[k] <= -2 || L.sd[k] > 9 || L.ne[k] < 0 || L.hole[k]) continue;
                const Edge& g = E[L.ne[k]];
                if (g.fl & (F_UNPAVED | F_BRIDGE | F_TUNNEL) || g.cls == MOTORWAY || g.cls >= TRACK) continue;
                float near = 9;
                for (int b = -4; b <= 4; b++)
                    for (int a = -4; a <= 4; a++) {
                        const int i = k % N + a, j = k / N + b;
                        if (i < 0 || j < 0 || i >= N || j >= N) continue;
                        const uint8_t v = L.cover[(size_t)(j * N + i)];
                        const float d = std::hypot((float)a, (float)b) * L.st;
                        if (v >= 14 && v <= 16 && d < near) near = d, wide[k] = v;
                        else if ((v == 17 || v == 19) && g.fl & F_URBAN && near == 9) wide[k] = 14; // the pavement along a park
                    }
            }
            L.cover = wide;
        }
        if (!lod) {
            const int ti = (int)std::floor((double)c.ox / T), tj = (int)std::floor((double)c.oz / T);
            for (int b = tj - 1; b <= tj + 1; b++)
                for (int a = ti - 1; a <= ti + 1; a++) {
                    if ((a + 1) * (double)T < c.ox - 20. || a * (double)T > c.ox + c.size + 20. || (b + 1) * (double)T < c.oz - 20. || b * (double)T > c.oz + c.size + 20.) continue;
                    const TileP t = tile(a - I0, b - J0, 8);
                    if (!t || !t->pts) continue;
                    for (uint32_t k = 0; k < t->pts->n; k++) {
                        if (t->pts->kind[k] != 4) continue; // P_CROSS
                        const float x = (float)((double)a * T - c.ox) + t->pts->x[k] * .05f, z = (float)((double)b * T - c.oz) + t->pts->z[k] * .05f;
                        if (x < -20 || z < -20 || x > c.size + 20 || z > c.size + 20) continue;
                        float d, lat;
                        V3 dir;
                        const int e = near_edge(E, x, z, d, dir, lat, SERVICE);
                        if (e < 0 || d > 6 || E[e].cls >= SERVICE || E[e].hw < 2.2f || E[e].fl & (F_BRIDGE | F_TUNNEL)) continue;
                        c.zebras.push_back({x + dir.z * lat, z - dir.x * lat, dir.x, dir.z});
                    }
                }
        }
        surface(c, this, L, E, lod);
        furniture(c, this, L, E, lod);
        if (!lod) parking_areas(c, L, E), sports(c, L), median_kerbs(c, L, E), athens(c, this, L, E), tidy_walls(c, L, E), retaining_walls(c, L, E);
        if (flags & 1) buildings(c, this, L, E, lod);
        if (flags & 2) scatter(c, this, L, E, lod);
        if (flags & 4) points(c, this, L, E, lod);
        if (flags & 4) lines(c, this, L, E, lod);
        if (!lod && (flags & 4)) street_life(c, this, L, E);
        if (!lod && (flags & 4)) country_roads(c, this, L, E);
        if (!lod && (flags & 4)) tidy_things(c, L, E);
        landmarks(c);
        if (lod <= 1) clear_venues(c, L);
        clear_sites(c, this);
        if (lod) {
            c.raise.clear();
            c.sd.clear();
        }
        return C;
    }
    distant(c, this, lod, ci, cj, flags);
    landmarks(c);
    if (lod == 2) clear_sites(c, this);
    return C;
}
} // namespace gr

#include <zstd.h>
#include "world/map/MapCore.h"
#include <queue>

namespace gr {
struct Rd {
    const uint8_t *p, *e;

    Rd(const uint8_t* a, size_t n) : p(a), e(a + n) {}

    template <class X> X g() {
        X v;
        if (p + sizeof(X) > e) {
            memset(&v, 0, sizeof v);
            p = e;
            return v;
        }
        memcpy(&v, p, sizeof v);
        p += sizeof v;
        return v;
    }

    uint32_t vu() {
        uint32_t r = 0;
        int s = 0;
        while (p < e) {
            uint8_t b = *p++;
            r |= (uint32_t)(b & 127) << s;
            if (!(b & 128)) break;
            s += 7;
            if (s > 28) break;
        }
        return r;
    }

    int32_t vi() {
        uint32_t u = vu();
        return (int32_t)(u >> 1) ^ -(int32_t)(u & 1);
    }
};

static const uint32_t NOFF = 0xffffffffu;

bool Core::open_index(const Bytes& b) { // u32 ntiles; per tile: u32 id, u8 style, u8 pad*3, u32 first edge, 7 x (u64 off, u32 cl, u32 ul)
    Rd r(b.data(), b.size());
    uint32_t n = r.g<uint32_t>();
    if (b.size() < 4 + (size_t)n * 124) return false;
    idx.assign(NI * NJ, TileRef());
    first.assign(NI * NJ, 0);
    style.assign(NI * NJ, 0);
    for (uint32_t k = 0; k < n; k++) {
        uint32_t id = r.g<uint32_t>(), st = r.g<uint32_t>(), f = r.g<uint32_t>();
        TileRef t;
        for (int q = 0; q < 7; q++) {
            t.off[q] = r.g<uint64_t>();
            t.cl[q] = r.g<uint32_t>();
            t.ul[q] = r.g<uint32_t>();
        }
        t.have = true;
        if (id >= (uint32_t)(NI * NJ)) return false;
        idx[id] = t;
        first[id] = f;
        style[id] = (uint8_t)st;
    }
    return true;
}

void Core::graph(const Bytes& b) { // structure of arrays
    Rd r(b.data(), b.size());
    NN = r.g<uint32_t>();
    NE = r.g<uint32_t>();
    auto rd = [&](auto& v, size_t n) {
        v.resize(n);
        size_t s = n * sizeof(v[0]);
        if (r.p + s <= r.e) memcpy(v.data(), r.p, s);
        r.p += s;
    };
    rd(nx, NN);
    rd(nz, NN);
    rd(nflag, NN);
    rd(ea, NE);
    rd(eb, NE);
    rd(elen, NE);
    rd(ename, NE);
    rd(eref, NE);
    rd(efl, NE);
    rd(ecl, NE);
    rd(espd, NE);
    rd(elev, NE);
    rd(etile, NE);
    adj0.assign(NN + 1, 0);
    for (uint32_t e = 0; e < NE; e++) {
        adj0[ea[e] + 1]++;
        adj0[eb[e] + 1]++;
    }
    for (uint32_t i = 0; i < NN; i++) adj0[i + 1] += adj0[i];
    adj.resize(NE * 2ull);
    std::vector<uint32_t> w(adj0.begin(), adj0.end() - 1);
    for (uint32_t e = 0; e < NE; e++) {
        adj[w[ea[e]]++] = e;
        adj[w[eb[e]]++] = e;
    }
    find_garages();
}

void Core::find_garages() { // service tunnels that lead nowhere, or that form a net of one-way aisles
    garage.assign(NE, 0);
    auto inside = [&](uint32_t e) { return ecl[e] == SERVICE && efl[e] & F_TUNNEL; };
    std::vector<uint32_t> part, exits;
    for (uint32_t s = 0; s < NE; s++) {
        if (garage[s] || !inside(s)) continue;
        part.assign(1, s), exits.clear();
        garage[s] = 3;
        bool aisles = false;
        for (size_t k = 0; k < part.size(); k++) {
            const uint32_t e = part[k];
            aisles |= bool(efl[e] & F_ONEWAY);
            for (uint32_t n : {ea[e], eb[e]})
                for (uint32_t q = adj0[n]; q < adj0[n + 1]; q++) {
                    if (!inside(adj[q])) exits.push_back(n);
                    else if (!garage[adj[q]]) garage[adj[q]] = 3, part.push_back(adj[q]);
                }
        }
        std::sort(exits.begin(), exits.end());
        exits.erase(std::unique(exits.begin(), exits.end()), exits.end());
        if (exits.size() > 1 && !aisles) continue; // a way through for both directions: it stays 3
        for (uint32_t e : part) garage[e] = 1;
        for (uint32_t n : exits)
            for (uint32_t q = adj0[n]; q < adj0[n + 1]; q++)
                if (const uint32_t e = adj[q]; ecl[e] >= SERVICE && !(efl[e] & (F_TUNNEL | F_BRIDGE))) garage[e] = 2;
    }
    for (uint8_t& g : garage)
        if (g == 3) g = 0;
}

void Core::clear_roads(BldTile& b, int ox, int oz) const {
    if (!b.n) return;
    std::vector<Edge> E;
    edges_in(ox, oz, -8, -8, T + 8.f, T + 8.f, E);
    const int G = T / 32 + 2;
    std::vector<std::vector<std::pair<int, int>>> grid((size_t)G * G); // pieces of the roads in squares of 32 m
    auto cell = [&](float v) { return std::min(std::max((int)std::floor(v / 32) + 1, 0), G - 1); };
    for (int e = 0; e < (int)E.size(); e++) {
        const Edge& g = E[e];
        if (g.cls > SERVICE || g.fl & (F_BRIDGE | F_TUNNEL)) continue;
        const float R = std::max(g.hw, std::max(g.wa, g.wb)) + .3f;
        for (int s = 0; s + 1 < (int)g.p.size(); s++) {
            const V3 &p = g.p[s], &q = g.p[s + 1];
            for (int v = cell(std::min(p.z, q.z) - R); v <= cell(std::max(p.z, q.z) + R); v++)
                for (int u = cell(std::min(p.x, q.x) - R); u <= cell(std::max(p.x, q.x) + R); u++) grid[(size_t)v * G + u].push_back({e, s});
        }
    }
    for (size_t k = 0; k + 1 < b.xz.size(); k += 2) {
        float x = b.xz[k] * .2f, z = b.xz[k + 1] * .2f;
        bool moved = false;
        for (int turn = 0; turn < 3; turn++) { // a second road may stand beside the first one
            float deepest = .02f, nx = 0, nz = 0;
            for (auto [e, s] : grid[(size_t)cell(z) * G + cell(x)]) {
                const Edge& g = E[e];
                const V3 &p = g.p[s], &q = g.p[s + 1];
                const float dx = q.x - p.x, dz = q.z - p.z, l2 = dx * dx + dz * dz;
                if (l2 < 1e-6f) continue;
                const float t = ((x - p.x) * dx + (z - p.z) * dz) / l2;
                if ((s == 0 && t < 0) || (s + 2 == (int)g.p.size() && t > 1)) continue; // beyond its end
                const float c = clampf(t, 0, 1), rx = x - p.x - dx * c, rz = z - p.z - dz * c, d = std::hypot(rx, rz), in = g.half(g.s[s] + (g.s[s + 1] - g.s[s]) * c) + .15f - d;
                if (in > deepest && in < 3 && d > .4f) deepest = in, nx = rx / d, nz = rz / d;
            }
            if (deepest < .05f) break;
            x += nx * deepest, z += nz * deepest, moved = true;
        }
        if (moved) b.xz[k] = (int16_t)std::lround(x * 5), b.xz[k + 1] = (int16_t)std::lround(z * 5);
    }
}

TileP Core::tile(int i, int j, int need) const {
    if (i < 0 || j < 0 || i >= NI || j >= NJ) return nullptr;
    int id = j * NI + i;
    const TileRef& r = idx[id];
    if (!r.have) return nullptr;
    TileP t;
    {
        std::lock_guard<std::mutex> g(mu);
        auto it = cache.find(id);
        if (it != cache.end()) {
            t = it->second;
            t->used = ++tick;
        }
    }
    if (!t || (need & 1 && t->dem.empty()) || (need & 2 && !t->roads) || (need & 4 && !t->blds) ||
        (need & 8 && !t->pts)) { // copy on write: published tiles are never modified
        TileP n = std::make_shared<Tile>();
        n->i = i;
        n->j = j;
        n->style = style[id];
        if (t) {
            n->dem = t->dem;
            n->sdf = t->sdf;
            n->cls = t->cls;
            n->roads = t->roads;
            n->blds = t->blds;
            n->pts = t->pts;
        }
        Bytes b;
        if (need & 1 && n->dem.empty()) {
            n->dem.assign(64 * 64, 0);
            n->sdf.assign(129 * 129, -127);
            n->cls.assign(128 * 128, 0);
            if (r.ul[0] && read(r.off[0], r.cl[0], r.ul[0], b) && b.size() >= 8192) {
                int16_t pr = 0;
                for (int y = 0; y < 64; y++)
                    for (int x = 0; x < 64; x++) {
                        int k = y * 64 + x;
                        int16_t d = (int16_t)(b[k] | (b[4096 + k] << 8));
                        int16_t p = x ? (y ? n->dem[k - 1] + n->dem[k - 64] - n->dem[k - 65] : n->dem[k - 1]) : (y ? n->dem[k - 64] : 0);
                        n->dem[k] = (int16_t)(p + d);
                    }
                (void)pr;
            }
            if (r.ul[1] && read(r.off[1], r.cl[1], r.ul[1], b) && b.size() >= 129 * 129)
                for (int y = 0; y < 129; y++)
                    for (int x = 0; x < 129; x++) {
                        int k = y * 129 + x;
                        int p = x ? n->sdf[k - 1] : (y ? n->sdf[k - 129] : 0);
                        n->sdf[k] = (int8_t)(p + (int8_t)b[k]);
                    }
            else if (r.ul[1] == 0)
                std::fill(n->sdf.begin(), n->sdf.end(), (int8_t)(r.cl[1] ? 127 : -127));
            if (r.ul[2] && read(r.off[2], r.cl[2], r.ul[2], b) && b.size() >= 16384) memcpy(n->cls.data(), b.data(), 16384);
        }
        if (need & 2 && !n->roads) {
            auto R = std::make_shared<RoadTile>();
            R->first = first[id];
            if (r.ul[4] && read(r.off[4], r.cl[4], r.ul[4], b)) {
                Rd q(b.data(), b.size());
                R->n = q.g<uint32_t>();
                if (R->n > b.size()) R->n = 0;
                R->off.resize(R->n + 1);
                R->w.resize(R->n);
                uint32_t tot = 0;
                for (uint32_t k = 0; k < R->n; k++) {
                    R->off[k] = tot;
                    tot += q.vu();
                }
                if (tot > b.size()) {
                    R->n = 0;
                    tot = 0;
                }
                R->off[R->n] = tot;
                for (uint32_t k = 0; k < R->n; k++) R->w[k] = q.g<uint8_t>();
                R->xz.resize(tot * 2);
                R->y.resize(tot);
                int32_t lx = 0, lz = 0;
                for (uint32_t k = 0; k < tot; k++) {
                    lx += q.vi();
                    R->xz[k * 2] = lx;
                }
                for (uint32_t k = 0; k < tot; k++) {
                    lz += q.vi();
                    R->xz[k * 2 + 1] = lz;
                }
                int32_t ly = 0;
                for (uint32_t k = 0; k < tot; k++) {
                    ly += q.vi();
                    R->y[k] = ly;
                }
                if (q.e - q.p >= (ptrdiff_t)R->n * 4 + 2) {
                    for (std::vector<uint8_t>* v : {&R->lanes, &R->walk, &R->state, &R->surf}) {
                        v->assign(q.p, q.p + R->n);
                        q.p += R->n;
                    }
                    for (uint32_t k = q.g<uint16_t>() * 2u; k > 0; k--) {
                        RoadTile::Turn t{};
                        t.road = q.g<uint16_t>();
                        const uint8_t b = q.g<uint8_t>();
                        t.back = b >> 7;
                        t.n = std::min<uint8_t>(b & 127, 8);
                        for (int i = 0; i < t.n; i++) t.way[i] = q.g<uint8_t>();
                        if (t.n) R->turns.push_back(t);
                    }
                }
            }
            n->roads = R;
        }
        if (need & 4 && !n->blds) {
            auto B = std::make_shared<BldTile>();
            if (r.ul[5] && read(r.off[5], r.cl[5], r.ul[5], b)) {
                Rd q(b.data(), b.size());
                B->n = q.g<uint32_t>();
                if (B->n > b.size()) B->n = 0;
                auto g = [&](std::vector<uint8_t>& v) {
                    v.resize(B->n);
                    for (auto& x : v) x = q.g<uint8_t>();
                };
                std::vector<uint8_t> nv;
                g(nv);
                g(B->fl);
                g(B->use);
                g(B->roof);
                g(B->tint);
                B->off.resize(B->n + 1);
                uint32_t t0 = 0;
                for (uint32_t k = 0; k < B->n; k++) {
                    B->off[k] = t0;
                    t0 += nv[k];
                }
                B->off[B->n] = t0;
                B->xz.resize(t0 * 2);
                int lx = 0, lz = 0;
                for (uint32_t k = 0; k < B->n; k++) {
                    int x = lx + q.vi(), z = lz + q.vi();
                    lx = x;
                    lz = z;
                    for (uint32_t v = B->off[k]; v < B->off[k + 1]; v++) {
                        if (v > B->off[k]) {
                            x += q.vi();
                            z += q.vi();
                        }
                        B->xz[v * 2] = (int16_t)x;
                        B->xz[v * 2 + 1] = (int16_t)z;
                    }
                }
                B->hm.assign(B->n, 0);
                uint32_t m = q.vu();
                for (uint32_t k = 0; k < m; k++) {
                    uint32_t w = q.vu(), h = q.vu();
                    if (w < B->n) B->hm[w] = h * .1f;
                }
                std::vector<int> painted(B->n, -1);
                for (uint32_t k = q.g<uint16_t>(); k > 0 && q.p < q.e; k--) {
                    BldTile::Paint c{};
                    c.house = q.g<uint16_t>();
                    for (uint8_t& v : c.wall) v = q.g<uint8_t>();
                    for (uint8_t& v : c.roof) v = q.g<uint8_t>();
                    if (c.house < B->n) painted[c.house] = (int)B->paint.size(), B->paint.push_back(c);
                }
                uint32_t houses = 0; // parking areas are kept apart from the houses
                std::vector<int16_t> xz;
                for (uint32_t k = 0; k < B->n; k++) {
                    uint32_t from = B->off[k], to = B->off[k + 1];
                    if (B->use[k] >= 12 && B->use[k] < 32) {
                        BldTile::Area area{{}, B->use[k] == 13, B->fl[k], B->use[k]};
                        for (uint32_t v = from; v < to; v++) area.p.push_back({B->xz[v * 2] * .2f, B->xz[v * 2 + 1] * .2f});
                        if (area.p.size() > 2) B->areas.push_back(std::move(area));
                        continue;
                    }
                    B->fl[houses] = B->fl[k];
                    B->use[houses] = B->use[k];
                    B->roof[houses] = B->roof[k];
                    B->tint[houses] = B->tint[k];
                    B->hm[houses] = B->hm[k];
                    if (painted[k] >= 0) B->paint[(size_t)painted[k]].house = houses;
                    B->off[houses] = uint32_t(xz.size() / 2);
                    xz.insert(xz.end(), B->xz.begin() + from * 2, B->xz.begin() + to * 2);
                    houses++;
                }
                if (houses < B->n) {
                    B->xz.swap(xz);
                    B->n = houses;
                    B->off.resize(houses + 1);
                    B->off[houses] = uint32_t(B->xz.size() / 2);
                }
                clear_roads(*B, (i + I0) * T, (j + J0) * T);
            }
            n->blds = B;
        }
        if (need & 8 && !n->pts) {
            auto P = std::make_shared<PtTile>();
            if (r.ul[6] && read(r.off[6], r.cl[6], r.ul[6], b)) {
                Rd q(b.data(), b.size());
                P->n = q.g<uint32_t>();
                if (P->n > b.size() / 10 + 1) P->n = 0;
                for (uint32_t k = 0; k < P->n; k++) {
                    P->kind.push_back(q.g<uint8_t>());
                    P->par.push_back(q.g<uint8_t>());
                    P->x.push_back(q.g<uint16_t>());
                    P->z.push_back(q.g<uint16_t>());
                    P->name.push_back(q.g<uint32_t>());
                }
                uint32_t nl = q.e - q.p >= 4 ? q.g<uint32_t>() : 0;
                if (nl > b.size() / 5) nl = 0;
                P->lines.resize(nl);
                for (auto& l : P->lines) l.kind = q.g<uint8_t>();
                for (auto& l : P->lines) l.h = q.g<uint8_t>() * .1f;
                for (auto& l : P->lines) l.w = q.g<uint8_t>() * .1f;
                size_t corners = 0;
                for (auto& l : P->lines) l.p.resize(std::min<uint32_t>(q.vu(), 400)), corners += l.p.size();
                if (corners > b.size()) P->lines.clear();
                int32_t v = 0;
                for (auto& l : P->lines)
                    for (V2& o : l.p) v += q.vi(), o.x = v * .05f;
                v = 0;
                for (auto& l : P->lines)
                    for (V2& o : l.p) v += q.vi(), o.y = v * .05f;
            }
            n->pts = P;
        }
        std::lock_guard<std::mutex> g(mu);
        auto it = cache.find(id);
        if (it != cache.end()) {
            Tile& o = *it->second;
            if (n->dem.empty() && !o.dem.empty()) {
                n->dem = o.dem;
                n->sdf = o.sdf;
                n->cls = o.cls;
            }
            if (!n->roads) n->roads = o.roads;
            if (!n->blds) n->blds = o.blds;
            if (!n->pts) n->pts = o.pts;
        }
        n->used = ++tick;
        cache[id] = n;
        t = n;
        if (cache.size() > 700) {
            std::vector<std::pair<uint64_t, int>> a;
            for (auto& c : cache) a.push_back({c.second->used.load(), c.first});
            std::nth_element(a.begin(), a.begin() + 200, a.end());
            for (int k = 0; k < 200; k++)
                if (a[k].second != id) cache.erase(a[k].second);
        }
    }
    return t;
}

float vnoise(double x, double z, uint32_t seed) {
    double fx = std::floor(x), fz = std::floor(z);
    int a = (int)fx, b = (int)fz;
    float u = (float)(x - fx), v = (float)(z - fz);
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    auto h = [&](int i, int j) { return (hash2(i + (int)seed * 7919, j) >> 8) * (1.f / 8388608.f) - 1.f; };
    return mixf(mixf(h(a, b), h(a + 1, b), u), mixf(h(a, b + 1), h(a + 1, b + 1), u), v);
}

static inline int fdiv(int a, int b) {
    int q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

Terrain::Terrain(const Core* c_, int x0, int z0, int x1, int z1) : c(c_) {
    i0 = fdiv(x0, T) - I0;
    j0 = fdiv(z0, T) - J0;
    ni = fdiv(x1, T) - I0 - i0 + 1;
    nj = fdiv(z1, T) - J0 - j0 + 1;
    t.resize(ni * nj);
    for (int j = 0; j < nj; j++)
        for (int i = 0; i < ni; i++) t[j * ni + i] = c->tile(i0 + i, j0 + j, 1);
}

static inline float farh(const Core* c, double gx, double gz) { // metres from the grid corner
    if (c->farHeights.empty()) return 0;
    double u = gx / 128, v = gz / 128;
    int a = (int)clampf((float)std::floor(u), 0, c->FW - 2.f), b = (int)clampf((float)std::floor(v), 0, c->FH - 2.f);
    float fu = clampf((float)(u - a), 0, 1), fv = clampf((float)(v - b), 0, 1);
    const int16_t* p = &c->farHeights[(size_t)b * c->FW + a];
    return (mixf(mixf(p[0], p[1], fu), mixf(p[c->FW], p[c->FW + 1], fu), fv)) * .25f;
}

void Core::set_rocks(const Bytes& b) {
    rocks = Rocks();
    if (b.size() < 28 || std::memcmp(b.data(), "GCRK", 4)) return;
    Rocks r;
    uint32_t size;
    std::memcpy(&r.x0, &b[4], 4), std::memcpy(&r.z0, &b[8], 4), std::memcpy(&r.nx, &b[12], 4), std::memcpy(&r.nz, &b[16], 4), std::memcpy(&r.step, &b[20], 4), std::memcpy(&size, &b[24], 4);
    if (r.nx < 2 || r.nz < 2 || r.nx > 8192 || r.nz > 8192 || !(r.step > .5f) || size != (uint32_t)r.nx * (uint32_t)r.nz * 2) return;
    Bytes raw(size);
    if (ZSTD_decompress(raw.data(), size, &b[28], b.size() - 28) != size) return;
    const size_t n = (size_t)r.nx * r.nz;
    r.v.resize(n);
    for (int j = 0; j < r.nz; j++) {
        uint16_t last = 0;
        for (int i = 0; i < r.nx; i++) {
            const size_t k = (size_t)j * r.nx + i;
            r.v[k] = last = (uint16_t)(last + (raw[k] | raw[n + k] << 8));
        }
    }
    rocks = std::move(r);
}

float Core::Rocks::height(double x, double z) const {
    const double u = (x - x0) / step, w = (z - z0) / step;
    const int a = std::min(std::max((int)u, 0), nx - 2), b = std::min(std::max((int)w, 0), nz - 2);
    const float fu = (float)(u - a), fv = (float)(w - b);
    const uint16_t* p = &v[(size_t)b * nx + a];
    return mixf(mixf(p[0], p[1], fu), mixf(p[nx], p[nx + 1], fu), fv) * (1 / 32.f);
}

float Terrain::dem(double x, double z) const { // uniform cubic B-spline over 32 m nodes: smooth slopes everywhere
    if (c->rocks.in(x, z)) return c->rocks.height(x, z);
    double gx = x - (double)I0 * T, gz = z - (double)J0 * T;
    double u = gx / 32, v = gz / 32;
    int a = (int)std::floor(u), b = (int)std::floor(v);
    float fu = (float)(u - a), fv = (float)(v - b);
    auto W = [](float t, float* w) {
        float t2 = t * t, t3 = t2 * t;
        w[0] = (1 - 3 * t + 3 * t2 - t3) / 6;
        w[1] = (4 - 6 * t2 + 3 * t3) / 6;
        w[2] = (1 + 3 * t + 3 * t2 - 3 * t3) / 6;
        w[3] = t3 / 6;
    };
    float wx[4], wz[4];
    W(fu, wx);
    W(fv, wz);
    float s = 0;
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
            int p = a - 1 + i, q = b - 1 + j;
            int ti = fdiv(p, 64), tj = fdiv(q, 64);
            int li = ti - i0, lj = tj - j0;
            float h;
            const Tile* k = (li >= 0 && lj >= 0 && li < ni && lj < nj) ? t[lj * ni + li].get() : nullptr;
            if (k)
                h = k->dem[(q - tj * 64) * 64 + (p - ti * 64)] * .25f;
            else {
                TileP o = c->tile(ti, tj, 1);
                h = o ? o->dem[(q - tj * 64) * 64 + (p - ti * 64)] * .25f : farh(c, p * 32.0, q * 32.0);
            }
            s += h * wx[i] * wz[j];
        }
    return s;
}

float Terrain::sdf(double x, double z) const {
    double gx = x - (double)I0 * T, gz = z - (double)J0 * T;
    int ti = (int)std::floor(gx / T), tj = (int)std::floor(gz / T);
    int li = ti - i0, lj = tj - j0;
    const Tile* k = (li >= 0 && lj >= 0 && li < ni && lj < nj) ? t[lj * ni + li].get() : nullptr;
    if (!k) return farh(c, gx, gz) > .6f ? 127.f : -127.f;
    double u = (gx - ti * (double)T) / 16, v = (gz - tj * (double)T) / 16;
    int a = std::min((int)u, 127), b = std::min((int)v, 127);
    float fu = (float)(u - a), fv = (float)(v - b);
    const int8_t* p = &k->sdf[b * 129 + a];
    return mixf(mixf(p[0], p[1], fu), mixf(p[129], p[130], fu), fv);
}

int Terrain::cls(double x, double z) const {
    double gx = x - (double)I0 * T, gz = z - (double)J0 * T;
    int ti = (int)std::floor(gx / T), tj = (int)std::floor(gz / T);
    int li = ti - i0, lj = tj - j0;
    const Tile* k = (li >= 0 && lj >= 0 && li < ni && lj < nj) ? t[lj * ni + li].get() : nullptr;
    if (!k) return 0;
    int a = (int)((gx - ti * (double)T) / 16), b = (int)((gz - tj * (double)T) / 16);
    return k->cls[std::min(b, 127) * 128 + std::min(a, 127)];
}

int Terrain::style(double x, double z) const {
    int ti = (int)std::floor((x - (double)I0 * T) / T), tj = (int)std::floor((z - (double)J0 * T) / T);
    if (ti < 0 || tj < 0 || ti >= NI || tj >= NJ) return 0;
    return c->style[tj * NI + ti];
}

// The Corinth Canal: 24.6 m wide with walls up to 79 m, far too narrow for elevation data with a 30 m grid, so it is cut along its real centre line
static const double CN[4][2] = {{-91371.1, 49025.0}, {-89172.3, 51054.6}, {-88031.3, 52106.2}, {-87067.6, 52983.0}};

static void canal(const Terrain& t, double x, double z, float& h, float& w, bool rim_only) {
    if (x < -91500 || x > -86950 || z < 48900 || z > 53100) return;
    double bd = 1e9, bs = 0, S = 0, tot = 0, nx = 0, nz = 0, cx = 0, cz = 0;
    for (int i = 0; i < 3; i++) {
        double ax = CN[i][0], az = CN[i][1], dx = CN[i + 1][0] - ax, dz = CN[i + 1][1] - az, l = std::hypot(dx, dz),
               u = std::min(1.0, std::max(0.0, ((x - ax) * dx + (z - az) * dz) / (l * l))), px = ax + dx * u, pz = az + dz * u,
               d = std::hypot(x - px, z - pz);
        if (d < bd) {
            bd = d;
            bs = S + u * l;
            cx = px;
            cz = pz;
            double sg = (x - px) * -dz + (z - pz) * dx < 0 ? -1 : 1;
            nx = -dz / l * sg;
            nz = dx / l * sg;
        }
        S += l;
    }
    tot = S;
    if (bd > 120) return;
    float k = sstep(250, 700, (float)bs) * sstep(200, 600, (float)(tot - bs));
    if (k <= 0) return;
    float d = (float)bd;
    float rim = std::max(h, std::max(t.dem(cx + nx * 104, cz + nz * 104), t.dem(cx + nx * 122, cz + nz * 122)));
    float top = mixf(rim, h, sstep(45, 118, d));
    if (rim_only) {
        h = mixf(h, top, k);
        return;
    } // level of the land beside the cut
    float wall = 1.2f + (d - 12.6f) * 4.6f + (vnoise(x * .11, z * .11, 77) - .5f) * 6.f * sstep(13, 17, d);
    float hn = std::min(top, std::max(wall, .9f));
    float wn = d < 12.3f ? (d - 12.3f) * 7.f : mixf(d - 12.3f, w, sstep(50, 110, d)); // counts as deep water straight from the wall: no surf
    h = mixf(h, hn, k);
    w = mixf(w, wn, k);
}

bool in_harbour(double x, double z, double more) {
    static const double all[][3] = {{-30750, 51090, 400}, {-29590, 50930, 220}, {-27490, 51490, 480}, {-25860, 53590, 560}, {-23370, 58000, 360}, {-19680, 64930, 280}}; // Zea, Mikrolimano, Flisvos, Alimos, Glyfada, Vouliagmeni
    static const double mykonos[][3] = {{117505, 104305, 78}, {117560, 104385, 55}, {117255, 104715, 80}}; // the old port and Little Venice; the beaches stay open
    if (x > 117100 - more && x < 117700 + more && z > 104100 - more && z < 104900 + more)
        for (const auto& h : mykonos)
            if (std::hypot(x - h[0], z - h[1]) < h[2] + more) return true;
    if (x < -31800 - more || x > -19000 + more || z < 50300 - more || z > 65600 + more) return false;
    for (const auto& h : all)
        if (std::hypot(x - h[0], z - h[1]) < h[2] + more) return true;
    return false;
}

float Terrain::shore(double x, double z, float& w, float& level) const { // ground with sea bed, lake beds and beaches
    float h = dem(x, z);
    w = sdf(x, z);
    if (in_harbour(x, z, 0)) { // the measured heights are those of the houses around it, also on the water
        level = 0;
        return w <= 0 ? std::max(-.9f + w * .2f, -5.f) : (w < kQuay ? 1.12f : std::max(h, 1.2f));
    }
    canal(*this, x, z, h, w, false);
    bool sea = h < 1.6f;
    // Beside a steep coast the measured heights, 32 m apart, are still high on the first metres of water. That is no lake: further out they fall to zero
    if (!sea && w < 40 && h < 90)
        for (int k = 0; k < 24 && !sea; k++) {
            static const float far[3] = {45, 95, 170};
            const double a = (k % 8) * .7853981634, u = x + std::cos(a) * far[k / 8], v = z + std::sin(a) * far[k / 8];
            if (sdf(u, v) < std::min(w, 0.f) - 12 && dem(u, v) < 1.f) sea = true;
        }
    level = sea ? 0.f : h;
    float t = sstep(0, 26, w);
    if (w >= 127) return std::max(h, sea ? 1.25f : h);
    float bed = w < 0 ? level - .12f + w * .075f : level + .02f + std::min(w * .085f, 1.3f); // the land rises at once, waves do not lie on it
    return w <= 0 ? std::max(bed, level - 9.f) : mixf(bed, std::max(h, level + 1.25f), t);
}

// ---------------------------------------------------------------- roads
void Core::roundc(const std::vector<V3>& q, Edge& e) const { // corners become tangent-continuous curves
    size_t n = q.size();
    e.p.clear();
    e.p.push_back(q[0]);
    for (size_t i = 1; i + 1 < n; i++) {
        V3 a = q[i - 1], b = q[i], c = q[i + 1];
        float dx0 = b.x - a.x, dz0 = b.z - a.z, dx1 = c.x - b.x, dz1 = c.z - b.z;
        float l0 = std::hypot(dx0, dz0), l1 = std::hypot(dx1, dz1);
        if (l0 < .05f || l1 < .05f) continue;
        float cs = clampf((dx0 * dx1 + dz0 * dz1) / (l0 * l1), -1, 1), th = std::acos(cs), tn = std::tan(th * .5f);
        float t = std::min(std::min(l0, l1) * .5f, tn > 1e-4f ? 1.5f / tn : 1e9f);
        float ds = std::fabs((c.y - b.y) / l1 - (b.y - a.y) / l0);
        int k = std::min(9, std::max((int)std::ceil(th / .10f), (int)std::ceil(ds / .012f)));
        if (k < 2) {
            e.p.push_back(b);
            continue;
        }
        V3 A = b + (a - b) * (t / l0), C = b + (c - b) * (t / l1);
        for (int s = 0; s <= k; s++) {
            float u = (float)s / k;
            V3 r = A * ((1 - u) * (1 - u)) + b * (2 * u * (1 - u)) + C * (u * u);
            V3& L = e.p.back();
            if (std::hypot(r.x - L.x, r.z - L.z) > .08f) e.p.push_back(r);
        }
    }
    V3 z = q[n - 1];
    if (e.p.size() > 1 && std::hypot(z.x - e.p.back().x, z.z - e.p.back().z) < .08f)
        e.p.back() = z;
    else
        e.p.push_back(z);
    e.s.resize(e.p.size());
    e.s[0] = 0;
    e.x0 = e.z0 = 1e9;
    e.x1 = e.z1 = -1e9;
    for (size_t i = 0; i < e.p.size(); i++) {
        if (i) e.s[i] = e.s[i - 1] + std::hypot(e.p[i].x - e.p[i - 1].x, e.p[i].z - e.p[i - 1].z);
        e.x0 = std::min(e.x0, e.p[i].x);
        e.x1 = std::max(e.x1, e.p[i].x);
        e.z0 = std::min(e.z0, e.p[i].z);
        e.z1 = std::max(e.z1, e.p[i].z);
    }
    e.len_ = e.s.back();
}

static void decode(const Core* c, const RoadTile& R, uint32_t k, int tox, int toz, int ox, int oz, Edge& e) {
    std::vector<V3> q;
    q.reserve(R.off[k + 1] - R.off[k]);
    for (uint32_t v = R.off[k]; v < R.off[k + 1]; v++)
        q.push_back(
            {(float)(((int64_t)(tox - ox)) * 10 + R.xz[v * 2]) * .1f, R.y[v] * .02f, (float)(((int64_t)(toz - oz)) * 10 + R.xz[v * 2 + 1]) * .1f});
    uint32_t id = R.first + k;
    e.id = id;
    e.a = c->ea[id];
    e.b = c->eb[id];
    e.cls = c->ecl[id];
    e.fl = c->efl[id];
    e.lev = c->elev[id];
    e.hw = e.wa = e.wb = R.w[k] * .05f;
    if (k < R.lanes.size()) {
        const uint8_t w = R.walk[k], t = R.state[k];
        e.lf = R.lanes[k] >> 4;
        e.lb = R.lanes[k] & 15;
        e.pave = (w & 63) * .1f;
        e.sides = w >> 6;
        e.park = t & 3;
        e.median = t >> 2 & 3;
        e.lit = t & 16;
        e.unlit = t & 32;
        e.bare = t & 64;
        e.bus = t & 128;
        e.surf = R.surf[k] & 15;
        e.smooth = R.surf[k] >> 4;
        for (auto i = std::lower_bound(R.turns.begin(), R.turns.end(), k, [](const RoadTile::Turn& a, uint32_t b) { return a.road < b; }); i != R.turns.end() && i->road == k; ++i) {
            e.turnLanes[i->back] = i->n;
            memcpy(e.turns[i->back], i->way, 8);
        }
    } else { // an old map: what class and width tell
        const bool one = e.fl & F_ONEWAY;
        const int n = one ? std::max(1, (int)((2 * e.hw - .4f) / 3.1f)) : (e.hw > 6.2f ? 2 : (e.cls <= TERTIARY || e.hw > 2.4f ? 1 : 0));
        e.lf = one && (e.fl & F_REVERSE) ? 0 : (uint8_t)n;
        e.lb = one && !(e.fl & F_REVERSE) ? 0 : (uint8_t)n;
        e.pave = !(e.fl & F_URBAN) || e.fl & (F_UNPAVED | F_DRIVE) || e.cls == MOTORWAY || e.cls >= LIVING ? 0 : (e.cls <= SECONDARY ? 2.6f : (e.cls == TERTIARY ? 2.f : (e.hw < 2.2f ? .7f : 1.5f)));
    }
    if (q.size() < 2) q.push_back(q.empty() ? V3{0, 0, 0} : q[0] + V3{.2f, 0, 0});
    c->roundc(q, e);
}

bool Core::edge(uint32_t id, int ox, int oz, Edge& e) const {
    if (id >= NE) return false;
    int t = etile[id];
    TileP p = tile(t % NI, t / NI, 2);
    if (!p || !p->roads || id < p->roads->first || id - p->roads->first >= p->roads->n) return false;
    decode(this, *p->roads, id - p->roads->first, (p->i + I0) * T, (p->j + J0) * T, ox, oz, e);
    return true;
}

void Core::airports(const Bytes& b) {
    Rd r(b.data(), b.size());
    uint32_t n = r.g<uint32_t>();
    if (n > b.size() / 12) return;
    air.resize(n);
    for (uint32_t k = 0; k < n; k++) {
        Air& q = air[k];
        q.hw = r.g<float>();
        q.kind = r.g<uint32_t>();
        uint32_t m = r.g<uint32_t>();
        if (m > 100000) {
            air.clear();
            return;
        }
        q.x0 = q.z0 = 1e18;
        q.x1 = q.z1 = -1e18;
        for (uint32_t i = 0; i < m; i++) {
            q.x.push_back(r.g<double>());
            q.x0 = std::min(q.x0, q.x.back());
            q.x1 = std::max(q.x1, q.x.back());
        }
        for (uint32_t i = 0; i < m; i++) {
            q.z.push_back(r.g<double>());
            q.z0 = std::min(q.z0, q.z.back());
            q.z1 = std::max(q.z1, q.z.back());
        }
        for (uint32_t i = 0; i < m; i++) q.y.push_back(r.g<float>());
        q.a = (q.kind & 16) || k == 0 ? 0xE0000000u + k * 2 : air[k - 1].b;
        q.b = 0xE0000001u + k * 2;
    }
}

void Core::edges_in(int ox, int oz, float x0, float z0, float x1, float z1, std::vector<Edge>& out) const { // rectangle relative to the origin
    const int R = 470;
    int a = fdiv(ox + (int)std::floor(x0) - R, T) - I0, b = fdiv(ox + (int)std::ceil(x1) + R, T) - I0, p = fdiv(oz + (int)std::floor(z0) - R, T) - J0,
        q = fdiv(oz + (int)std::ceil(z1) + R, T) - J0;
    for (int j = p; j <= q; j++)
        for (int i = a; i <= b; i++) {
            TileP t = tile(i, j, 2);
            if (!t || !t->roads) continue;
            const RoadTile& r = *t->roads;
            int tx = (i + I0) * T, tz = (j + J0) * T;
            float X0 = (ox - tx + x0) * 10, X1 = (ox - tx + x1) * 10, Z0 = (oz - tz + z0) * 10, Z1 = (oz - tz + z1) * 10;
            for (uint32_t k = 0; k < r.n; k++) {
                int32_t mx = INT32_MAX, Mx = INT32_MIN, mz = INT32_MAX, Mz = INT32_MIN;
                for (uint32_t v = r.off[k]; v < r.off[k + 1]; v++) {
                    int32_t x = r.xz[v * 2], z = r.xz[v * 2 + 1];
                    mx = std::min(mx, x);
                    Mx = std::max(Mx, x);
                    mz = std::min(mz, z);
                    Mz = std::max(Mz, z);
                }
                if (Mx < X0 || mx > X1 || Mz < Z0 || mz > Z1) continue;
                const uint8_t park = r.first + k < garage.size() ? garage[r.first + k] : 0;
                if (park == 1) continue;
                out.emplace_back();
                decode(this, r, k, tx, tz, ox, oz, out.back());
                if (park == 2) { // it does not go down any more
                    Edge& e = out.back();
                    const Terrain t(this, ox + (int)std::floor(e.x0) - 2, oz + (int)std::floor(e.z0) - 2, ox + (int)std::ceil(e.x1) + 2, oz + (int)std::ceil(e.z1) + 2);
                    for (V3& p : e.p) p.y = std::max(p.y, t.dem(ox + (double)p.x, oz + (double)p.z));
                }
            }
        }
    for (size_t k = 0; k < air.size(); k++) {
        const Air& q = air[k];
        if (q.x1 + q.hw < ox + (double)x0 || q.x0 - q.hw > ox + (double)x1 || q.z1 + q.hw < oz + (double)z0 || q.z0 - q.hw > oz + (double)z1)
            continue;
        out.emplace_back();
        Edge& e = out.back();
        std::vector<V3> v;
        for (size_t i = 0; i < q.x.size(); i++) v.push_back({(float)(q.x[i] - ox), q.y[i], (float)(q.z[i] - oz)});
        e.id = 0xF0000000u + (uint32_t)k;
        e.a = q.a;
        e.b = q.b;
        e.cls = RUNWAY;
        e.fl = F_PAVED;
        e.lev = (int8_t)(q.kind >> 4 & 3);
        e.hw = e.wa = e.wb = q.hw;
        roundc(v, e);
    }
    if (ox + (double)x1 > -91500 && ox + (double)x0 < -86950 && oz + (double)z1 > 48900 &&
        oz + (double)z0 < 53100) { // service tracks along the rim of the Corinth Canal follow the corrected ground
        std::unique_ptr<Terrain> t;
        for (auto& e : out)
            if (e.cls >= SERVICE && e.cls <= PEDES && !(e.fl & (F_BRIDGE | F_TUNNEL)))
                for (auto& p : e.p) {
                    double X = ox + (double)p.x, Z = oz + (double)p.z;
                    if (X < -91500 || X > -86950 || Z < 48900 || Z > 53100) continue;
                    if (!t) t.reset(new Terrain(this, (int)std::floor(X), (int)std::floor(Z), (int)std::floor(X) + 1, (int)std::floor(Z) + 1));
                    float h0 = t->dem(X, Z), h = h0, w = 0;
                    canal(*t, X, Z, h, w, true);
                    p.y += h - h0;
                }
    }
    std::sort(out.begin(), out.end(), [](const Edge& l, const Edge& r) { return l.id < r.id; });
}

int Core::nearest(double x, double z, float rad, float& best, float& along, int skip) const {
    std::vector<Edge> E;
    int ox = (int)std::floor(x), oz = (int)std::floor(z);
    float px = (float)(x - ox), pz = (float)(z - oz);
    edges_in(ox, oz, px - rad, pz - rad, px + rad, pz + rad, E);
    int r = -1;
    best = rad;
    float score = 1e9;
    for (auto& e : E) {
        if (skip >> e.cls & 1) continue;
        if ((skip >> 16 & 1) && (e.fl & (F_BRIDGE | F_TUNNEL))) continue;
        if (e.x0 > px + rad || e.x1 < px - rad || e.z0 > pz + rad || e.z1 < pz - rad) continue;
        float bd = 1e9, ba = 0;
        for (size_t i = 0; i + 1 < e.p.size(); i++) {
            float dx = e.p[i + 1].x - e.p[i].x, dz = e.p[i + 1].z - e.p[i].z, L = dx * dx + dz * dz;
            float t = L > 0 ? clampf(((px - e.p[i].x) * dx + (pz - e.p[i].z) * dz) / L, 0, 1) : 0;
            float d = std::hypot(px - e.p[i].x - dx * t, pz - e.p[i].z - dz * t);
            if (d < bd) {
                bd = d;
                ba = e.s[i] + (e.s[i + 1] - e.s[i]) * t;
            }
        }
        if (bd < rad) {
            float sc = bd - e.hw * .5f;
            if (sc < score) {
                score = sc;
                best = bd;
                along = ba;
                r = (int)e.id;
            }
        }
    }
    return r;
}

// ---------------------------------------------------------------- routing: A* on travel time; small roads only near both ends
bool Core::route(uint32_t e0, float s0, uint32_t e1, float s1, std::vector<int32_t>& path, float& length, float& time,
                 const std::vector<uint32_t>*) const {
    if (e0 >= NE || e1 >= NE) return false;
    static const float V[12] = {31, 25, 21, 18.5f, 15.5f, 11.5f, 8, 4, 4, 5, 2.5f, 5};
    auto spd = [&](uint32_t e) {
        float v = V[std::min<int>(ecl[e], 11)];
        if (efl[e] & F_LINK) v = std::min(v, 14.f);
        if (espd[e] && ecl[e] < SERVICE) v = std::min(v, espd[e] / 3.6f * .95f);
        if (efl[e] & F_UNPAVED && ecl[e] != TRACK) v = std::min(v, 7.f);
        if (efl[e] & F_PRIVATE) v *= .5f;
        return v;
    };
    auto can = [&](uint32_t e, bool fwd) {
        if (efl[e] & F_ONEWAY) {
            bool rev = efl[e] & F_REVERSE;
            return fwd != rev;
        }
        return true;
    };
    double tx = (nx[ea[e1]] + (double)nx[eb[e1]]) * .05, tz = (nz[ea[e1]] + (double)nz[eb[e1]]) * .05, sx = (nx[ea[e0]] + (double)nx[eb[e0]]) * .05,
           sz = (nz[ea[e0]] + (double)nz[eb[e0]]) * .05;
    float dir = (float)std::hypot(tx - sx, tz - sz);
    const float FERRY = 9.f, WAIT = 900.f;
    bool sea = !fa.empty();
    auto hh = [&](uint32_t n) {
        float d = (float)std::hypot(nx[n] * .1 - tx, nz[n] * .1 - tz);
        return d / 31.f;
    };
    for (int pass = 0; pass < 3; pass++) { // wider each time nothing is found
        float r0 = pass == 0 ? 6000.f : (pass == 1 ? 26000.f : 1e9f);
        std::unordered_map<uint32_t, std::pair<float, int32_t>> G;
        G.reserve(200000);
        typedef std::pair<float, uint32_t> Q;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq;
        auto push = [&](uint32_t n, float g, int32_t via) {
            auto it = G.find(n);
            if (it != G.end() && it->second.first <= g) return;
            G[n] = {g, via};
            pq.push({g + hh(n) * (pass < 2 ? 1.f : 1.f), n});
        };
        const int32_t START = INT32_MIN;
        float L0 = elen[e0], L1 = elen[e1];
        if (e0 == e1 && ((s1 >= s0 && can(e0, true)) || (s1 < s0 && can(e0, false)))) {
            path = {s1 >= s0 ? (int32_t)e0 + 1 : -(int32_t)e0 - 1};
            length = std::fabs(s1 - s0);
            time = length / spd(e0);
            return true;
        }
        if (can(e0, true)) push(eb[e0], (L0 - s0) / spd(e0), START);
        if (can(e0, false))
            push(ea[e0], s0 / spd(e0), START + 1);
        else
            push(ea[e0], s0 / spd(e0) + 240, START + 1);
        float bestT = 1e18f;
        uint32_t bestN = 0;
        bool bf = true;
        size_t pops = 0;
        std::unordered_map<uint32_t, char> done;
        done.reserve(200000);
        while (!pq.empty()) {
            Q q = pq.top();
            pq.pop();
            uint32_t n = q.second;
            if (q.first >= bestT) break;
            if (done.count(n)) continue;
            done[n] = 1;
            float g = G[n].first;
            if (++pops > 6000000) break;
            if (n == ea[e1] && can(e1, true)) {
                float t = g + s1 / spd(e1);
                if (t < bestT) {
                    bestT = t;
                    bestN = n;
                    bf = true;
                }
            }
            if (n == eb[e1]) {
                float t = g + (L1 - s1) / spd(e1) + (can(e1, false) ? 0 : 240);
                if (t < bestT) {
                    bestT = t;
                    bestN = n;
                    bf = false;
                }
            }
            double x = nx[n] * .1, z = nz[n] * .1;
            float dn = std::min((float)std::hypot(x - sx, z - sz), (float)std::hypot(x - tx, z - tz));
            int maxc = dn < r0 * .35f ? PEDES : (dn < r0 ? RESID : (dn < r0 * 4 ? TERTIARY : SECONDARY));
            if (pass == 2) maxc = PEDES;
            bool port = sea && fat.count(n);
            if (sea && pass < 2 && maxc < SERVICE && (nflag[n] & 12)) maxc = SERVICE;
            for (uint32_t k = adj0[n]; k < adj0[n + 1]; k++) {
                uint32_t e = adj[k];
                if (ecl[e] > maxc && ecl[e] != RUNWAY) continue;
                if (ecl[e] >= RUNWAY) continue;
                bool f = ea[e] == n;
                if (!can(e, f)) continue;
                uint32_t m = f ? eb[e] : ea[e];
                float turn = ecl[e] >= RESID ? 2.5f : 1.2f;
                push(m, g + elen[e] / spd(e) + turn, f ? (int32_t)e + 1 : -(int32_t)e - 1);
            }
            if (port)
                for (uint32_t f : fat.at(n)) {
                    uint32_t m = fa[f] == n ? fb[f] : fa[f];
                    push(m, g + WAIT + flen[f] / FERRY, 0x40000000 + (int32_t)f * 2 + (fa[f] == n ? 0 : 1));
                }
        }
        if (bestT < 1e17f) {
            path.clear();
            path.push_back(bf ? (int32_t)e1 + 1 : -(int32_t)e1 - 1);
            length = bf ? s1 : L1 - s1;
            time = bestT;
            uint32_t n = bestN;
            size_t guard = 0;
            while (guard++ < 5000000) {
                int32_t v = G[n].second;
                if (v == START || v == START + 1) {
                    path.push_back(v == START ? (int32_t)e0 + 1 : -(int32_t)e0 - 1);
                    length += v == START ? L0 - s0 : s0;
                    break;
                }
                path.push_back(v);
                if (v >= 0x40000000) {
                    uint32_t f = (v - 0x40000000) / 2;
                    n = (v & 1) ? fb[f] : fa[f];
                    length += flen[f];
                } else {
                    uint32_t e = std::abs(v) - 1;
                    n = v > 0 ? ea[e] : eb[e];
                    length += elen[e];
                }
            }
            std::reverse(path.begin(), path.end());
            return true;
        }
        (void)dir;
    }
    return false;
}

// ---------------------------------------------------------------- ferry berths: shoreline close to a real road, with room to sail in
bool Core::berth(double ax, double az, double lx, double lz, float rx, float rz, double* out) const {
    int ox = (int)std::floor(lx), oz = (int)std::floor(lz);
    std::vector<Edge> E;
    const float R = 520;
    edges_in(ox, oz, -R, -R, R, R, E);
    E.erase(std::remove_if(E.begin(), E.end(), [](const Edge& e) { return e.cls > SERVICE || (e.fl & (F_BRIDGE | F_TUNNEL)); }), E.end());
    Terrain t(this, ox - 640, oz - 640, ox + 640, oz + 640);
    float best = 1e18f;
    bool any = false;
    // where houses stand: a slip must not end in somebody's living room
    const int GN = 640;
    const float GS = 2.f; // cells of 2 m around the centre
    std::vector<uint8_t> occ((size_t)GN * GN, 0);
    auto put = [&](double wx, double wz) {
        int i = (int)std::floor((wx - ox) / GS) + GN / 2, j = (int)std::floor((wz - oz) / GS) + GN / 2;
        if (i >= 0 && j >= 0 && i < GN && j < GN) occ[(size_t)j * GN + i] = 1;
    };
    for (int tj = (int)std::floor((oz - 640.0) / T); tj <= (int)std::floor((oz + 640.0) / T); tj++)
        for (int ti = (int)std::floor((ox - 640.0) / T); ti <= (int)std::floor((ox + 640.0) / T); ti++) {
            TileP q = tile(ti - I0, tj - J0, 4);
            if (!q || !q->blds) continue;
            const BldTile& B = *q->blds;
            for (uint32_t k = 0; k < B.n; k++) {
                uint32_t o0 = B.off[k], n = B.off[k + 1] - o0;
                if (n < 3) continue;
                double x0 = 1e18, x1 = -1e18, z0 = 1e18, z1 = -1e18;
                std::vector<std::pair<double, double>> p;
                for (uint32_t v = 0; v < n; v++) {
                    double px = (double)ti * T + B.xz[(o0 + v) * 2] * .2, pz = (double)tj * T + B.xz[(o0 + v) * 2 + 1] * .2;
                    p.push_back({px, pz});
                    x0 = std::min(x0, px);
                    x1 = std::max(x1, px);
                    z0 = std::min(z0, pz);
                    z1 = std::max(z1, pz);
                }
                if (x1 < ox - 640 || x0 > ox + 640 || z1 < oz - 640 || z0 > oz + 640) continue;
                for (uint32_t v = 0; v < n; v++) {
                    auto& e = p[v];
                    auto& f = p[(v + 1) % n];
                    double L = std::hypot(f.first - e.first, f.second - e.second);
                    for (double d = 0; d <= L; d += 1.)
                        put(e.first + (f.first - e.first) * d / std::max(L, 1e-6), e.second + (f.second - e.second) * d / std::max(L, 1e-6));
                }
                for (double wz = z0; wz <= z1; wz += GS)
                    for (double wx = x0; wx <= x1; wx += GS) {
                        bool in = false;
                        for (uint32_t v = 0, u = n - 1; v < n; u = v++)
                            if ((p[v].second > wz) != (p[u].second > wz) &&
                                wx < (p[u].first - p[v].first) * (wz - p[v].second) / (p[u].second - p[v].second) + p[v].first)
                                in = !in;
                        if (in) put(wx, wz);
                    }
            }
        }
    auto taken = [&](double wx, double wz) {
        int i = (int)std::floor((wx - ox) / GS) + GN / 2, j = (int)std::floor((wz - oz) / GS) + GN / 2;
        return i >= 0 && j >= 0 && i < GN && j < GN && occ[(size_t)j * GN + i];
    };
    for (int pass = 0; pass < 3 && !any; pass++) {
        float len_ = pass == 0 ? 105.f : (pass == 1 ? 70.f : 45.f), half = pass == 0 ? 11.f : 8.5f, dep = pass == 0 ? -4.f : -1.5f;
        for (float z = -R; z <= R; z += 6)
            for (float x = -R; x <= R; x += 6) {
                double X = lx + x, Z = lz + z;
                float s = t.sdf(X, Z);
                if (s < 1 || s > 8) continue;
                float gx = t.sdf(X + 9, Z) - t.sdf(X - 9, Z), gz = t.sdf(X, Z + 9) - t.sdf(X, Z - 9), gl = std::hypot(gx, gz);
                if (gl < 4) continue;
                float dx = -gx / gl, dz = -gz / gl;
                float q = 0;
                while (q < 14 && t.sdf(X + dx * q, Z + dz * q) > .3f) q += .5f;
                double sx = X + dx * q, sz = Z + dz * q;
                bool ok = true;
                for (float r = 9; r <= len_ && ok; r += 12)
                    for (float l = -half; l <= half; l += half)
                        if (t.sdf(sx + dx * r - dz * l, sz + dz * r + dx * l) > dep * std::min(1.f, r / 25.f)) {
                            ok = false;
                            break;
                        }
                if (!ok) continue;
                if (t.sdf(sx - dx * 9, sz - dz * 9) < 3) continue;
                float rd = 1e9f, ry = 0;
                float px = (float)(sx - dx * 9 - ox), pz = (float)(sz - dz * 9 - oz);
                for (auto& e : E) {
                    if (px < e.x0 - 90 || px > e.x1 + 90 || pz < e.z0 - 90 || pz > e.z1 + 90) continue;
                    for (size_t i = 0; i + 1 < e.p.size(); i++) {
                        const V3 &a = e.p[i], &b = e.p[i + 1];
                        float ex = b.x - a.x, ez = b.z - a.z, L = std::max(ex * ex + ez * ez, 1e-6f),
                              u = clampf(((px - a.x) * ex + (pz - a.z) * ez) / L, 0, 1);
                        float d = std::max(0.f, std::hypot(px - a.x - ex * u, pz - a.z - ez * u) - e.hw);
                        if (d < rd) {
                            rd = d;
                            ry = a.y + (b.y - a.y) * u;
                        }
                    }
                }
                if (rd > 70) continue;
                float sc = rd * 3.f + (float)std::hypot(sx - ax, sz - az) * .30f + (float)std::hypot(sx - lx, sz - lz) * .22f -
                           45.f * (dx * rx + dz * rz) + std::max(0.f, ry - 3.5f) * 40.f;
                if (sc >= best) continue;
                int walls = 0;
                for (float v = 0; v <= std::min(rd + 21.f, 62.f); v += 2)
                    for (float l = -10; l <= 10; l += 2) walls += taken(sx - dx * v - dz * l, sz - dz * v + dx * l);
                if (walls) sc += 220.f + walls * 4.f; // only when the whole harbour is built up
                if (sc < best) {
                    best = sc;
                    any = true;
                    out[0] = sx;
                    out[1] = sz;
                    out[2] = dx;
                    out[3] = dz;
                    out[4] = std::max(ry, .6f);
                    out[5] = pass;
                    out[6] = rd;
                }
            }
    }
    return any;
}
} // namespace gr

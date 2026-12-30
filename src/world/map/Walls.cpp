// Walls, fences, hedges, steps and footpaths where they really are, and the dry stone walls of the islands
#include "world/map/CellBuilder.h"

namespace gr {
namespace {
enum { kSteel = 0, kConcrete = 1, kPainted = 4, kBars = 6, kDryStone = 11, kStone = 12, kMesh = 13, kPath = 14, kEarthPath = 15 }; // must match shaders/structure.hlsl
constexpr uint8_t WHITE[4] = {248, 247, 244, 255}, CREAM[4] = {226, 216, 194, 255}, GREY[4] = {190, 186, 178, 255}, STONE[4] = {204, 192, 168, 255}, GRANITE[4] = {188, 172, 150, 255}, IRON[4] = {58, 60, 62, 255}, GREEN[4] = {44, 84, 58, 255},
                  WOOD[4] = {134, 98, 66, 255};

struct Builder {
    Cell2& c;
    const Lat& L;
    int lod;

    bool own(float x, float z) const { return x >= 0 && z >= 0 && x < c.size && z < c.size; }
    bool near(float x, float z) const { return x > -14 && z > -14 && x < c.size + 14 && z < c.size + 14; }
    float ground(float x, float z) const {
        const float a = clampf(x, -14, c.size + 14.f), b = clampf(z, -14, c.size + 14.f);
        return L.bil(L.z, a, b) + (c.raise.empty() ? 0.f : L.bil(c.raise, a, b));
    }
    bool open(float x, float z, float road) const { // neither on a road nor under a bridge nor in a tunnel
        if (!near(x, z) || L.bil(L.sd, x, z) < road) return false;
        const int i = (int)std::floor(x / L.st + L.m + .5f), j = (int)std::floor(z / L.st + L.m + .5f), k = j * L.N + i;
        return !(L.hole[(size_t)k] & 5) && L.deck[(size_t)k] > 1e8f;
    }
    void solid(V3 a, V3 b, V3 d, V3 e) const {
        if (lod) return;
        for (V3 p : {a, b, d, a, d, e}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
    }
    // An upright wall: feet and tops at both ends, half its thickness
    void slab(Mesh& m, V3 a, V3 b, float la, float lb, float ta, float tb, float half, const uint8_t* col, float mat, float along, bool collide, bool ends, float wide = 0) const { // wide: for materials that want to know the width
        const float dx = b.x - a.x, dz = b.z - a.z, l = std::max(std::hypot(dx, dz), 1e-4f);
        const V3 n{-dz / l * half, 0, dx / l * half};
        const V3 A0{a.x - n.x, la, a.z - n.z}, A1{a.x + n.x, la, a.z + n.z}, B0{b.x - n.x, lb, b.z - n.z}, B1{b.x + n.x, lb, b.z + n.z};
        const V3 C0{A0.x, ta, A0.z}, C1{A1.x, ta, A1.z}, D0{B0.x, tb, B0.z}, D1{B1.x, tb, B1.z};
        qd(m, A0, B0, D0, C0, col, along, 0, along + l, ta - la, mat, wide);
        qd(m, B1, A1, C1, D1, col, along + l, 0, along, tb - lb, mat, wide);
        qd(m, C0, D0, D1, C1, col, along, 0, along + l, 2 * half, mat, wide);
        if (ends) qd(m, A1, A0, C0, C1, col, 0, 0, 2 * half, ta - la, mat, wide), qd(m, B0, B1, D1, D0, col, 0, 0, 2 * half, tb - lb, mat, wide);
        if (collide) solid(A0, B0, D0, C0), solid(B1, A1, C1, D1), solid(C0, D0, D1, C1);
    }
    std::vector<V3> pieces(const std::vector<V2>& p, float step) const { // points along a line, y: distance from its start
        std::vector<V3> r;
        float s = 0;
        for (size_t i = 0; i + 1 < p.size(); i++) {
            const float dx = p[i + 1].x - p[i].x, dz = p[i + 1].y - p[i].y, l = std::hypot(dx, dz);
            const int n = std::max(1, (int)std::ceil(l / step));
            for (int k = 0; k < n; k++) r.push_back({p[i].x + dx * k / n, s + l * k / n, p[i].y + dz * k / n});
            s += l;
        }
        r.push_back({p.back().x, s, p.back().y});
        return r;
    }

    void drystone(const std::vector<V3>& q, float high, float half, const uint8_t* col, uint32_t seed) const {
        bool before = false;
        float tb = 0;
        for (size_t i = 0; i + 1 < q.size(); i++) {
            const V3 a = q[i], b = q[i + 1], m = (a + b) * .5f;
            const bool ok = own(m.x, m.z) && open(a.x, a.z, .55f) && open(b.x, b.z, .55f) && open(m.x, m.z, .55f) && !c.built({m.x, 0, m.z});
            if (!ok) {
                before = false;
                continue;
            }
            const float ga = ground(a.x, a.z), gb = ground(b.x, b.z);
            auto top = [&](size_t k, float g) { return g + high * (.86f + .28f * ((hash(seed + (uint32_t)k * 31u) & 255) / 255.f)); }; // no two stones are alike
            const float ta = before ? tb : top(i, ga);
            tb = top(i + 1, gb);
            const bool last = i + 2 >= q.size();
            slab(c.detail, a, b, ga - .35f, gb - .35f, ta, tb, half, col, kDryStone, a.y, true, !before || last);
            before = true;
        }
    }
};
} // namespace

void median_kerbs(Cell2& c, const Lat& L, const std::vector<Edge>& E) { // the grid of the ground is too coarse for islands of one to three metres: slabs with a kerb
    static const uint8_t SLABS[4] = {206, 201, 190, 255};
    const Builder q{c, L, 0};
    auto divided = [](const Edge& e) { return e.fl & F_ONEWAY && e.cls != MOTORWAY && e.median && !(e.fl & (F_BRIDGE | F_TUNNEL)) && e.p.size() >= 2; };
    auto between = [&](V3 p, V3 way, const Edge& own) { // metres from here to the border of the carriageway for the other direction
        float gap = 99;
        for (const Edge& o : E) {
            if (&o == &own || !divided(o)) continue;
            for (size_t i = 0; i + 1 < o.p.size(); i++) {
                const V3 &a = o.p[i], &b = o.p[i + 1];
                const float R = o.hw + 4.f, dx = b.x - a.x, dz = b.z - a.z, l2 = dx * dx + dz * dz;
                if (l2 < 1e-4f || p.x < std::min(a.x, b.x) - R || p.x > std::max(a.x, b.x) + R || p.z < std::min(a.z, b.z) - R || p.z > std::max(a.z, b.z) + R) continue;
                if ((dx * way.x + dz * way.z) * (o.fl & F_REVERSE ? -1.f : 1.f) > -.9f * std::sqrt(l2)) continue; // crosses, or goes the same way
                const float t = clampf(((p.x - a.x) * dx + (p.z - a.z) * dz) / l2, 0, 1);
                gap = std::min(gap, std::hypot(p.x - a.x - dx * t, p.z - a.z - dz * t) - o.hw);
            }
        }
        return gap;
    };
    for (const Edge& e : E) {
        if (!divided(e)) continue;
        const float side = e.fl & F_REVERSE ? 1.f : -1.f; // where the other carriageway is
        struct Point {
            V3 p;
            float half, s;
        };
        std::vector<Point> run;
        auto flush = [&] {
            for (size_t k = 1; k < run.size(); k++) {
                const Point &u = run[k - 1], &v = run[k];
                const V3 mid = (u.p + v.p) * .5f;
                if (q.own(mid.x, mid.z)) q.slab(c.detail, u.p, v.p, u.p.y - .15f, v.p.y - .15f, u.p.y + .14f, v.p.y + .14f, (u.half + v.half) * .5f + .015f, SLABS, c.region == 1 && e.fl & F_URBAN ? 17.f : (float)kPath, v.s, false, k == 1 || k + 1 == run.size(), side * (u.half + v.half + .03f)); // 17: kIsland, its sign tells which side is the kerb
            }
            run.clear();
        };
        auto crossed = [&](V3 p, V3 way) { // an opening of the island: another road goes through
            for (const Edge& o : E) {
                if (&o == &e || o.cls >= RUNWAY || o.fl & (F_BRIDGE | F_TUNNEL) || !covers(o, p.x, p.z, .4f)) continue;
                const V3 u = o.p.back() - o.p.front();
                if (!divided(o) || std::fabs(u.x * way.x + u.z * way.z) < .8f * std::hypot(u.x, u.z)) return true;
            }
            return false;
        };
        size_t i = 0;
        const int pieces = std::max(1, (int)std::ceil(e.len_ / 2.2f)); // from one end to the other: the next road goes on with it
        for (int k = 0; k <= pieces; k++) {
            const float s = e.len_ * k / pieces;
            while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
            const V3 a = e.p[i], b = e.p[i + 1];
            const float l = std::max(e.s[i + 1] - e.s[i], 1e-3f), t = (s - e.s[i]) / l;
            const V3 d{(b.x - a.x) / l, 0, (b.z - a.z) / l}, right{-d.z, 0, d.x}, m = a + (b - a) * t, edge = m + right * (side * (e.half(s) + .02f));
            bool ok = q.near(edge.x, edge.z);
            float gap = 0;
            V3 p = edge;
            if (ok) gap = between(edge, d * (e.fl & F_REVERSE ? -1.f : 1.f), e), ok = gap > .45f && gap < (e.median == 3 ? kIsland : 4.2f);
            if (ok) {
                p = edge + right * (side * gap * .25f); // every carriageway makes its half of the island
                ok = !crossed(p, d) && !(L.hole[(size_t)((int)std::floor(p.z / L.st + L.m + .5f) * L.N + (int)std::floor(p.x / L.st + L.m + .5f))] & 5);
                p.y = L.bil(L.z, p.x, p.z);
            }
            if (ok) run.push_back({p, gap * .25f, s});
            else flush();
        }
        flush();
    }
}

void lines(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) {
    const int a = (int)std::floor((double)c.ox / T) - I0, b = (int)std::floor((double)c.oz / T) - J0;
    TileP t = core->tile(a, b, 8);
    Builder q{c, L, lod};
    const int region = t ? t->style : 0;
    const bool islands = region == 2 || region == 3;
    const float tx = (float)((a + I0) * T - c.ox), tz = (float)((b + J0) * T - c.oz);
    auto town = [&](float x, float z) { // the owner of this place is a street of a town
        const int i = (int)std::floor(x / L.st + L.m + .5f), j = (int)std::floor(z / L.st + L.m + .5f), e = i < 0 || j < 0 || i >= L.N || j >= L.N ? -1 : L.ne[(size_t)(j * L.N + i)];
        return e >= 0 && (E[(size_t)e].fl & F_URBAN);
    };
    if (t && t->pts)
        for (const PtTile::Line& l : t->pts->lines) {
            float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
            std::vector<V2> p;
            for (V2 v : l.p) {
                p.push_back({tx + v.x, tz + v.y});
                x0 = std::min(x0, p.back().x), x1 = std::max(x1, p.back().x), z0 = std::min(z0, p.back().y), z1 = std::max(z1, p.back().y);
            }
            if (x1 < -4 || z1 < -4 || x0 > c.size + 4 || z0 > c.size + 4) continue;
            if (lod && l.kind != 2 && l.kind != 9 && l.kind != 3) continue;
            const uint32_t seed = hash2((int)std::floor(c.ox + p[0].x), (int)std::floor(c.oz + p[0].y));
            if (l.kind == 2) {
                q.drystone(q.pieces(p, lod ? 6.f : 2.2f), l.h > 0 ? l.h : .95f, l.w > 0 ? l.w * .5f : .28f, islands ? GRANITE : STONE, seed);
                continue;
            }
            if (l.kind == 1 || l.kind == 3 || l.kind == 9) {
                const std::vector<V3> s = q.pieces(p, 3.f);
                const float half = l.w > 0 ? l.w * .5f : (l.kind == 9 ? .9f : (l.kind == 3 ? .2f : .13f));
                const bool rough = l.kind == 9 || (l.kind == 3 && (seed & 3) < 2) || (l.kind == 1 && !islands && (seed & 7) == 0);
                const uint8_t* col = l.kind == 9 || rough ? STONE : (islands ? WHITE : (seed >> 3 & 3 ? CREAM : GREY));
                bool before = false;
                for (size_t i = 0; i + 1 < s.size(); i++) {
                    const V3 u = s[i], v = s[i + 1], m = (u + v) * .5f;
                    const float edge = l.kind == 9 ? .1f : .22f;
                    if (!q.own(m.x, m.z) || !q.open(u.x, u.z, edge) || !q.open(v.x, v.z, edge) || (l.kind != 9 && core->on_site(c.ox + (double)m.x, c.oz + (double)m.z, -1.f))) {
                        before = false;
                        continue;
                    }
                    const float dl = std::max(std::hypot(v.x - u.x, v.z - u.z), 1e-3f), nx = -(v.z - u.z) / dl, nz = (v.x - u.x) / dl, off = l.kind == 1 ? .3f : (l.kind == 9 ? 3.f : 1.6f);
                    auto both = [&](V3 w, float& low, float& high) {
                        const float g0 = q.ground(w.x, w.z), g1 = q.ground(w.x + nx * off, w.z + nz * off), g2 = q.ground(w.x - nx * off, w.z - nz * off);
                        low = std::min(g0, std::min(g1, g2)) - .4f;
                        high = l.kind == 1 ? g0 : std::max(g0, std::max(g1, g2));
                    };
                    float la, ha, lb, hb;
                    both(u, la, ha), both(v, lb, hb);
                    const float h = l.kind == 3 ? .28f : (l.kind == 9 ? (l.h > 0 ? l.h : 3.2f) : (l.h > 0 ? l.h : 1.05f + .5f * ((seed >> 6 & 3) == 0)));
                    q.slab(c.detail, u, v, la, lb, ha + h, hb + h, half, col, rough ? (float)kStone : (islands ? (float)kPainted : (seed >> 3 & 3 ? (float)kPainted : (float)kConcrete)), u.y, true, !before || i + 2 >= s.size());
                    if (!lod && !rough) q.slab(c.detail, u, v, ha + h, hb + h, ha + h + .05f, hb + h + .05f, half + .035f, islands ? WHITE : GREY, islands ? (float)kPainted : (float)kConcrete, u.y, false, !before || i + 2 >= s.size());
                    if (!lod && l.kind == 9) // battlements
                        for (float w = .6f; w < dl; w += 1.8f) {
                            const float f = w / dl;
                            boxm(c.detail, {u.x + (v.x - u.x) * f, ha + (hb - ha) * f + h + .4f, u.z + (v.z - u.z) * f}, V3{(v.x - u.x) / dl, 0, (v.z - u.z) / dl} * .5f, {0, .45f, 0}, V3{nx, 0, nz} * std::min(half, .35f), col, kStone, 8);
                        }
                    before = true;
                }
                continue;
            }
            if (l.kind == 4 || l.kind == 5 || l.kind == 12) {
                const std::vector<V3> s = q.pieces(p, 2.5f);
                const float h = l.h > 0 ? std::min(l.h, 4.f) : (l.kind == 5 ? 1.9f : (l.kind == 12 ? 1.f : 1.15f));
                const uint8_t* col = l.kind == 12 ? WOOD : (l.kind == 5 ? GREY : (seed & 4 ? IRON : GREEN));
                for (size_t i = 0; i + 1 < s.size(); i++) {
                    const V3 u = s[i], v = s[i + 1], m = (u + v) * .5f;
                    if (!q.own(m.x, m.z) || !q.open(u.x, u.z, .2f) || !q.open(v.x, v.z, .2f)) continue;
                    const V3 A{u.x, q.ground(u.x, u.z) + .02f, u.z}, B{v.x, q.ground(v.x, v.z) + .02f, v.z}, H{0, h, 0};
                    const float len_ = std::hypot(v.x - u.x, v.z - u.z);
                    if (len_ < .05f) continue;
                    const float mat = l.kind == 5 ? (float)kMesh : (float)kBars, top = l.kind == 5 ? h : 1.f;
                    qd(c.rail, A, B, B + H, A + H, col, u.y, 0, u.y + len_, top, mat);
                    qd(c.rail, B, A, A + H, B + H, col, u.y + len_, 0, u.y, top, mat);
                    const V3 d{(v.x - u.x) / len_, 0, (v.z - u.z) / len_};
                    boxm(c.rail, A + V3{0, h * .5f, 0}, d * .025f, {0, h * .5f + .02f, 0}, V3{-d.z, 0, d.x} * .025f, col, kPainted, 8);
                    q.solid(A, B, B + H, A + H), q.solid(B, A, A + H, B + H);
                }
                continue;
            }
            if (l.kind == 6) {
                const float h = l.h > 0 ? l.h : 1.3f;
                for (const V3& v : q.pieces(p, .85f)) {
                    if (!q.own(v.x, v.z) || !q.open(v.x, v.z, .7f)) continue;
                    const uint32_t r = hash(seed + (uint32_t)(v.y * 8));
                    const float sc = h * .82f * (.9f + .2f * ((r & 15) / 15.f));
                    add_inst(c, I_SHRUB, {v.x, q.ground(v.x, v.z) - .08f, v.z}, r * .001f, sc * 1.05f, sc, sc * 1.05f, (r >> 4 & 255) / 255.f, .55f);
                }
                continue;
            }
            // Footpaths and steps lie on the ground
            const bool steps = l.kind == 7, earth = l.h > 0;
            const float half = (l.w > 0 ? std::min(l.w, 12.f) : (steps ? 2.f : 1.8f)) * .5f;
            const std::vector<V3> s = q.pieces(p, steps ? .36f : 1.5f);
            const uint8_t* col = steps ? (islands ? WHITE : STONE) : (islands ? GRANITE : GREY);
            float height = 0;
            bool before = false;
            for (size_t i = 0; i + 1 < s.size(); i++) {
                const V3 u = s[i], v = s[i + 1], m = (u + v) * .5f;
                if (!q.own(m.x, m.z) || !q.open(m.x, m.z, .3f) || c.built({m.x, 0, m.z}) || core->on_site(c.ox + (double)m.x, c.oz + (double)m.z, -.5f)) {
                    before = false;
                    continue;
                }
                const float dl = std::max(std::hypot(v.x - u.x, v.z - u.z), 1e-3f), nx = -(v.z - u.z) / dl, nz = (v.x - u.x) / dl;
                if (steps) { // every step is one block, a little above the slope
                    const float g = q.ground(m.x, m.z), side = std::max(q.ground(m.x + nx * half, m.z + nz * half), q.ground(m.x - nx * half, m.z - nz * half));
                    const float y = std::max(g, std::min(side, g + .25f)) + .10f;
                    const V3 d{(v.x - u.x) / dl, 0, (v.z - u.z) / dl};
                    boxm(c.detail, {m.x, y - .24f, m.z}, d * (dl * .5f + .015f), {0, .24f, 0}, V3{nx, 0, nz} * half, col, islands ? kPainted : kConcrete, 8);
                    height = y;
                    before = true;
                    continue;
                }
                auto at = [&](V3 w, float o) { return V3{w.x + nx * o, q.ground(w.x + nx * o, w.z + nz * o) + .02f, w.z + nz * o}; };
                for (int k = 0; k < 2; k++) { // two strips: the ground is not flat across
                    const float o0 = k ? 0 : -half, o1 = k ? half : 0;
                    V3 A = at(u, o0), B = at(u, o1), C = at(v, o1), D = at(v, o0);
                    if (cross(D - A, B - A).y < 0) std::swap(B, D);
                    qd(c.detail, A, B, C, D, col, u.y, o0, v.y, o1, earth ? kEarthPath : kPath);
                }
                before = true;
            }
            (void)height, (void)before;
        }

    if (region != 2 && region != 3 && region != 5 && region != 9) return;
    // Dry stone walls: along the lanes, and around the old fields. Fewer on the large islands and in the Mani
    const float share = region == 2 ? 1.f : (region == 3 ? .45f : .18f);
    const uint8_t* col = region == 2 ? GRANITE : STONE;
    if (!lod)
        for (const Edge& e : E) {
            if (e.cls < SECONDARY || e.cls > TRACK || e.fl & (F_BRIDGE | F_TUNNEL | F_DRIVE | F_ROUND) || e.len_ < 14 || e.p.size() < 2) continue;
            for (int side = -1; side <= 1; side += 2) {
                const uint32_t seed = hash(e.id * 3u + (uint32_t)(side + 1));
                std::vector<V3> run;
                size_t i = 0;
                for (float s = 3; s <= e.len_ - 3; s += 2.2f) {
                    while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
                    const V3 u = e.p[i], v = e.p[i + 1];
                    const float l = std::max(e.s[i + 1] - e.s[i], 1e-3f), f = (s - e.s[i]) / l;
                    const V3 n{-(v.z - u.z) / l, 0, (v.x - u.x) / l};
                    const float o = e.half(s) + (e.cls <= TERTIARY ? 1.7f : 1.05f);
                    const V3 w = u + (v - u) * f + n * (side * o);
                    const bool here = (hash(seed + (uint32_t)(s / 46)) & 255) < 170 * share && q.near(w.x, w.z) && !town(w.x, w.z) && L.bil(L.jn, w.x, w.z) < .02f && L.houses.distance(w.x, w.z, 3) > 1.6f;
                    if (here) {
                        run.push_back({w.x, s, w.z});
                        continue;
                    }
                    if (run.size() > 2) q.drystone(run, .85f + .35f * ((seed >> 8 & 15) / 15.f), .26f, col, seed);
                    run.clear();
                }
                if (run.size() > 2) q.drystone(run, .85f + .35f * ((seed >> 8 & 15) / 15.f), .26f, col, seed);
            }
        }
    Terrain land(core, c.ox - 80, c.oz - 80, c.ox + c.size + 80, c.oz + c.size + 80);
    const double G = 58; // metres from corner to corner of the fields
    auto corner = [&](int i, int j) {
        const uint32_t h = hash2(i * 7 + 3, j * 5 - 11);
        return V2{(float)((i + .5 + .62 * ((h & 255) / 255. - .5)) * G - c.ox), (float)((j + .5 + .62 * ((h >> 8 & 255) / 255. - .5)) * G - c.oz)};
    };
    auto farmed = [&](V2 p) {
        const double x = c.ox + (double)p.x, z = c.oz + (double)p.y;
        const int k = land.cls(x, z);
        if (k == 11 || k == 12 || k == 13 || k == 14 || k == 0 || k == 1 || k == 18 || land.sdf(x, z) < 14) return false;
        const float gx = land.dem(x + 16, z) - land.dem(x - 16, z), gz = land.dem(x, z + 16) - land.dem(x, z - 16);
        return std::hypot(gx, gz) < 15.f; // not on cliffs
    };
    for (int j = (int)std::floor(c.oz / G) - 1; j <= (int)std::floor((c.oz + c.size) / G) + 1; j++)
        for (int i = (int)std::floor(c.ox / G) - 1; i <= (int)std::floor((c.ox + c.size) / G) + 1; i++)
            for (int k = 0; k < 2; k++) {
                const uint32_t h = hash2(i * 3 + k, j * 3 - k);
                const float old = vnoise((i + .5) * .13, (j + .5) * .13, 21); // whole hillsides without walls
                if ((h & 255) / 255.f > (.30f + .55f * old) * share) continue;
                const V2 p0 = corner(i, j), p1 = k ? corner(i, j + 1) : corner(i + 1, j);
                if (std::max(p0.x, p1.x) < 0 || std::max(p0.y, p1.y) < 0 || std::min(p0.x, p1.x) > c.size || std::min(p0.y, p1.y) > c.size) continue;
                if (!farmed(p0) || !farmed(p1)) continue;
                std::vector<V3> s = q.pieces({p0, p1}, lod ? 7.f : 2.2f), run;
                const float bend = ((h >> 8 & 255) / 255.f - .5f) * 9, l = std::max(std::hypot(p1.x - p0.x, p1.y - p0.y), 1.f), nx = -(p1.y - p0.y) / l, nz = (p1.x - p0.x) / l;
                for (V3& v : s) {
                    const float f = v.y / l, o = bend * std::sin(f * 3.14159f) + 1.6f * (vnoise((c.ox + (double)v.x) * .12, (c.oz + (double)v.z) * .12, 5) - .5f) * std::sin(f * 3.14159f);
                    v.x += nx * o, v.z += nz * o;
                }
                for (const V3& v : s) {
                    if (q.near(v.x, v.z) && L.bil(L.sd, v.x, v.z) > 1.3f && !town(v.x, v.z) && L.houses.distance(v.x, v.z, 4) > 3) {
                        run.push_back(v);
                        continue;
                    }
                    if (run.size() > 1) q.drystone(run, .82f, .27f, col, h);
                    run.clear();
                }
                if (run.size() > 1) q.drystone(run, .82f, .27f, col, h);
            }
}
} // namespace gr

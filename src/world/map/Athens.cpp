// What makes the streets of Athens look like Athens: green railings before the junctions, the poles and wires of the trolley buses, old lamps in the middle of the city,
// and harbours with a quay of stone, a promenade and boats. Drawn after films of the real places
#include "world/map/CellBuilder.h"
#include <functional>
#include <set>
#include <unordered_map>

namespace gr {
namespace {
enum { kSteel = 0, kConcrete = 1, kStone = 12, kPath = 14, kRailing = 16, kCable = 18, kTag = 19 }; // must match shaders/structure.hlsl
constexpr uint32_t kNoName = 0xffffffffu;
constexpr double kSyntagmaX = -23211, kSyntagmaZ = 46867, kPiraeusX = -31011, kPiraeusZ = 50433;

void cable(Cell2& c, V3 a, V3 b, const uint8_t* col) { // upright and lying ribbon: it is seen from everywhere
    const V3 m = (a + b) * .5f, d = b - a;
    if (m.x < 0 || m.z < 0 || m.x >= c.size || m.z >= c.size) return;
    const float l = std::max(std::hypot(d.x, d.z), 1e-3f);
    const V3 u{0, .05f, 0}, n{-d.z / l * .05f, 0, d.x / l * .05f};
    qd(c.rail, a - u, b - u, b + u, a + u, col, 0, 0, l, 1, (float)kCable);
    qd(c.rail, a - n, b - n, b + n, a + n, col, 0, 0, l, 1, (float)kCable);
}

double from(double x, double z, double a, double b) { return std::hypot(x - a, z - b); }
} // namespace

bool old_lamps(const Cell2& c, const Edge& e) { // whole streets have them
    if (c.region != 1 || e.p.empty() || e.cls < TERTIARY) return false;
    const double d = from(c.ox + (double)e.p.front().x, c.oz + (double)e.p.front().z, kSyntagmaX, kSyntagmaZ);
    return d < 2600 && hash(e.id >> 6) % 3 != 0;
}

bool hanging_lamps(const Cell2& c, const Core* core, const Edge& e) { // narrow streets between blocks of flats
    if (c.region != 1 || e.p.empty() || e.cls != RESID || e.hw > 4.6f || e.len_ < 20 || e.fl & (F_BRIDGE | F_TUNNEL | F_UNPAVED)) return false;
    const double x = c.ox + (double)e.p.front().x, z = c.oz + (double)e.p.front().z;
    if (from(x, z, kSyntagmaX, kSyntagmaZ) > 7000 && from(x, z, kPiraeusX, kPiraeusZ) > 4500) return false;
    const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : kNoName;
    return hash((name != kNoName ? name : e.id >> 5) * 13u + 1u) % 10 < 5;
}

void athens(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E) {
    const bool white = c.region == 2; // only the harbour of Mykonos
    if (c.region != 1 && !white) return;
    if (white && !in_harbour(c.ox + c.size * .5, c.oz + c.size * .5, c.size * .75)) return;
    auto own = [&](V3 p) { return p.x >= 0 && p.z >= 0 && p.x < c.size && p.z < c.size; };
    auto near = [&](V3 p) { return p.x > -14 && p.z > -14 && p.x < c.size + 14 && p.z < c.size + 14; };
    auto ground = [&](V3 p) { return L.bil(L.z, p.x, p.z) + (c.raise.empty() ? 0.f : L.bil(c.raise, p.x, p.z)); };
    auto solid = [&](V3 a, V3 b, float high) {
        const V3 u{0, high, 0};
        for (V3 p : {a, b, b + u, a, b + u, a + u}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
    };

    auto deck = [&](V3 p, float more) { // a bridge or a tunnel is here
        for (const Edge& e : E)
            if (e.fl & (F_BRIDGE | F_TUNNEL) && covers(e, p.x, p.z, more)) return true;
        return false;
    };
    std::vector<V2> crossings; // no railing there
    const int ti = (int)std::floor((double)c.ox / T), tj = (int)std::floor((double)c.oz / T);
    for (int b = tj - 1; b <= tj + 1; b++)
        for (int a = ti - 1; a <= ti + 1; a++) {
            const TileP t = core->tile(a - I0, b - J0, 8);
            if (!t || !t->pts) continue;
            for (uint32_t k = 0; k < t->pts->n; k++) {
                if (t->pts->kind[k] != 4) continue; // P_CROSS
                const V2 q{(float)((double)a * T - c.ox) + t->pts->x[k] * .05f, (float)((double)b * T - c.oz) + t->pts->z[k] * .05f};
                if (q.x > -30 && q.y > -30 && q.x < c.size + 30 && q.y < c.size + 30) crossings.push_back(q);
            }
        }

    static const uint8_t GREEN[4] = {48, 78, 62, 255}, BLACK[4] = {26, 26, 28, 255}, STEEL[4] = {150, 152, 155, 255};
    const double cx = c.ox + c.size * .5, cz = c.oz + c.size * .5;
    const bool centre = from(cx, cz, kSyntagmaX, kSyntagmaZ) < 6500, port = from(cx, cz, kPiraeusX, kPiraeusZ) < 2200;
    for (const Edge& e : E) {
        if (white || e.fl & (F_BRIDGE | F_TUNNEL | F_UNPAVED | F_LINK | F_ROUND) || !(e.fl & F_URBAN) || e.cls == MOTORWAY || e.cls > TERTIARY || e.p.size() < 2) continue;
        if (e.x1 < -20 || e.z1 < -20 || e.x0 > c.size + 20 || e.z0 > c.size + 20) continue;
        size_t at = 0;
        auto place = [&](float s, V3& d) { // the middle of the road, s metres from its start
            while (at > 0 && e.s[at] > s) at--;
            while (at + 2 < e.p.size() && e.s[at + 1] < s) at++;
            const V3 a = e.p[at], b = e.p[at + 1];
            const float l = std::max(e.s[at + 1] - e.s[at], 1e-3f);
            d = {(b.x - a.x) / l, 0, (b.z - a.z) / l};
            return a + (b - a) * clampf((s - e.s[at]) / l, 0, 1);
        };
        const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : kNoName;

        // ---- railings at the kerb, on the last metres before a junction
        if (e.pave >= 1.6f && e.len_ > 24)
            for (int side = -1; side <= 1; side += 2) {
                if (!(e.sides & (side > 0 ? 1 : 2))) continue;
                for (int end = 0; end < 2; end++) {
                    if (hash(e.id * 4 + end * 2 + (side > 0)) % 10 > 5) continue;
                    const float length = std::min(26.f, e.len_ * .42f);
                    V3 last{};
                    bool before = false;
                    for (float s = 5; s <= length; s += 2) {
                        V3 d;
                        const float along = end ? e.len_ - s : s;
                        const V3 m = place(along, d), n{-d.z, 0, d.x};
                        V3 p = m + n * (side * (e.half(along) + .32f));
                        bool ok = near(p) && L.bil(L.sd, p.x, p.z) > .18f && L.bil(L.sd, p.x, p.z) < .6f && L.bil(L.side, p.x, p.z) > .9f && L.houses.distance(p.x, p.z, 2.f) > 1.1f;
                        for (const V2& q : crossings) ok &= std::hypot(q.x - p.x, q.y - p.z) > e.hw + 3.2f || std::fabs((q.x - p.x) * d.x + (q.y - p.z) * d.z) > 2.6f;
                        if (ok) {
                            p.y = ground(p);
                            if (before && own((p + last) * .5f)) {
                                const V3 u{0, 1.0f, 0};
                                qd(c.rail, last, p, p + u, last + u, GREEN, 0, 0, 2, 1, (float)kRailing);
                                solid(last, p, .95f);
                            }
                            last = p;
                        }
                        before = ok;
                    }
                }
            }

        // ---- trolley buses: poles at the kerb, cables across the street, two wires above every direction
        if (!(centre || port) || e.cls > SECONDARY || hash(name * 31u + 5u) % 10 > 6 || e.len_ < 6) continue;
        const bool one = e.fl & F_ONEWAY, rev = e.fl & F_REVERSE;
        const float high = 5.75f, step = 28;
        auto wire = [&](V3 a, V3 b, const uint8_t* col) { cable(c, a, b, col); };
        for (int way = 0; way < 2; way++) {
            if (one && way != (rev ? 1 : 0)) continue;
            const float right = way ? -1.f : 1.f;
            for (float off : {2.5f, 3.1f}) {
                V3 last{};
                bool before = false;
                const int pieces = std::max(1, (int)std::ceil(e.len_ / 9));
                for (int k = 0; k <= pieces; k++) {
                    const float s = e.len_ * k / pieces;
                    V3 d, m = place(s, d), n{-d.z, 0, d.x}, p = m + n * (right * std::max(e.half(s) - off, .4f));
                    p.y = m.y + high;
                    const bool ok = near(p) && !L.under(p.x, p.z, m.y, 7);
                    if (ok && before) wire(last, p, BLACK);
                    last = p, before = ok;
                }
            }
        }
        const int poles = std::max(1, (int)std::lround(e.len_ / step));
        for (int k = 0; k < poles; k++) {
            const float s = e.len_ * (k + .5f) / poles;
            V3 d;
            const V3 m = place(s, d), n{-d.z, 0, d.x};
            if (!near(m) || L.under(m.x, m.z, m.y, 9)) continue;
            V3 foot[2];
            bool stands[2];
            for (int w = 0; w < 2; w++) { // left and right
                foot[w] = m + n * ((w ? 1.f : -1.f) * (e.half(s) + .55f));
                const float sd = near(foot[w]) ? L.bil(L.sd, foot[w].x, foot[w].z) : 0;
                stands[w] = sd > .25f && L.houses.distance(foot[w].x, foot[w].z, 1.f) > .3f && L.bil(L.jn, foot[w].x, foot[w].z) < .6f;
                for (const V2& q : crossings) stands[w] &= std::hypot(q.x - foot[w].x, q.y - foot[w].z) > 3;
                const bool inner = one && e.median && (w == 0) != rev; // the other carriageway has its own poles
                if (inner || (stands[w] && deck(foot[w], .4f))) stands[w] = false;
                foot[w].y = near(foot[w]) ? ground(foot[w]) : m.y;
                if (stands[w] && own(foot[w])) add_inst(c, I_TROLLEY, foot[w], std::atan2(d.x, d.z), 1, 1, 1, 0, 0, 0, 0);
            }
            const float top = 6.6f;
            if (stands[0] && stands[1]) {
                const V3 a = foot[0] + V3{0, top, 0}, b = foot[1] + V3{0, top, 0}, q0{m.x - n.x * e.hw * .5f, m.y + high + .18f, m.z - n.z * e.hw * .5f}, q1{m.x + n.x * e.hw * .5f, m.y + high + .18f, m.z + n.z * e.hw * .5f};
                wire(a, q0, STEEL), wire(q0, q1, STEEL), wire(q1, b, STEEL);
            } else
                for (int w = 0; w < 2; w++) { // an arm of steel
                    if (!stands[w] || !own(foot[w])) continue;
                    const V3 in = n * (w ? -1.f : 1.f), a = foot[w] + V3{0, 6.45f, 0}, b = foot[w] + in * 4.1f + V3{0, 6.75f, 0};
                    const V3 t = norm(b - a), side = norm(cross(t, {0, 1, 0}));
                    boxm(c.rail, (a + b) * .5f, t * (len(b - a) * .5f), cross(side, t) * .035f, side * .035f, GREEN, 4, 0);
                    wire(foot[w] + V3{0, 7.3f, 0}, a + (b - a) * .8f, STEEL);
                    wire(b, {b.x, m.y + high, b.z}, STEEL);
                }
        }
    }

    // ---- harbours
    if (!in_harbour(cx, cz, c.size * .75)) return;
    static const uint8_t DECK[4] = {186, 182, 174, 255}, SLABS[4] = {232, 228, 218, 255}, BROWN[4] = {196, 164, 120, 255}, GRANITE[4] = {172, 168, 160, 255}, *MARBLE = white ? GRANITE : SLABS, EDGE[4] = {214, 176, 44, 255};
    auto contour = [&](const std::vector<float>& f, const std::function<void(V3, V3, V3, V3)>& each) { // where this field changes its sign; it is positive on land
        auto slope = [&](V3 p) { // away from the sea
            const float h = 1.5f;
            return norm({L.bil(f, p.x + h, p.z) - L.bil(f, p.x - h, p.z), 0, L.bil(f, p.x, p.z + h) - L.bil(f, p.x, p.z - h) + 1e-6f});
        };
        for (int j = L.m - 1; j < L.N - L.m; j++)
            for (int i = L.m - 1; i < L.N - L.m; i++) {
                const float x = (i - L.m) * L.st, z = (j - L.m) * L.st;
                const V3 q[4] = {{x, 0, z}, {x + L.st, 0, z}, {x + L.st, 0, z + L.st}, {x, 0, z + L.st}};
                float v[4];
                for (int k = 0; k < 4; k++) v[k] = L.bil(f, q[k].x, q[k].z);
                V3 cut[4];
                int n = 0;
                for (int k = 0; k < 4; k++) {
                    const int w = (k + 1) & 3;
                    if ((v[k] < 0) != (v[w] < 0)) cut[n++] = q[k] + (q[w] - q[k]) * (v[k] / (v[k] - v[w]));
                }
                if (n != 2 || !own((cut[0] + cut[1]) * .5f) || !in_harbour(c.ox + (double)cut[0].x, c.oz + (double)cut[0].z, 0)) continue;
                each(cut[0], cut[1], slope(cut[0]), slope(cut[1]));
            }
    };
    std::vector<float> above(L.wsd.size()); // of the wall between the quay and the promenade
    for (size_t k = 0; k < above.size(); k++) above[k] = behind_quay(L.wsd[k], L.sd[k]);
    const float quay = 1.25f;
    std::vector<V3> moored;
    // A boat with its stern at this place of a quay, its bow in the direction of n
    auto moor = [&](V3 at, V3 n, float gap, uint32_t h, bool careful) {
        if (white && c.ox + (double)at.x < 117345 && c.oz + (double)at.z > 104625) return; // open sea before Little Venice
        const float which = (h & 1023) / 1024.f;
        const int kind = which < (white ? .80f : .50f) ? I_FISHBOAT : (which < (white ? .93f : .78f) ? I_SAILBOAT : I_YACHT);
        const float length = kind == I_YACHT ? 19.f : (kind == I_SAILBOAT ? 12.f : 7.4f), wide = kind == I_YACHT ? 5.f : (kind == I_SAILBOAT ? 3.7f : 2.6f);
        const V3 p = at + n * (gap + length * .5f), tip = at + n * (gap + length + 4);
        if (!near(tip) || L.bil(L.wsd, tip.x, tip.z) > -4 || L.bil(L.wsd, p.x, p.z) > -2.5f) return;
        for (const V3& q : moored) // y: half of the width
            if (std::hypot(q.x - at.x, q.z - at.z) < q.y + wide * .5f + .9f) return;
        const float edge = wide * .5f + .5f; // the next square does not know of it
        if (careful && (at.x < edge || at.z < edge || at.x > c.size - edge || at.z > c.size - edge)) return;
        moored.push_back({at.x, wide * .5f, at.z});
        add_inst(c, kind, {p.x, .02f, p.z}, std::atan2(-n.x, -n.z) + ((h >> 10 & 15) - 7.5f) * .006f, 1, 1, 1, 0, 0, 0, 0);
    };
    for (const Edge& e : E) { // jetties
        if (e.cls < SERVICE || e.cls == RUNWAY || e.p.size() < 2) continue;
        for (size_t k = 0; k + 1 < e.p.size(); k++) {
            const V3 a = e.p[k], b = e.p[k + 1];
            const float l = std::hypot(b.x - a.x, b.z - a.z);
            if (l < 1) continue;
            const V3 d{(b.x - a.x) / l, 0, (b.z - a.z) / l}, n{-d.z, 0, d.x};
            for (float s = 2; s < l - 1; s += 1.5f)
                for (float side : {-1.f, 1.f}) {
                    const V3 q = a + d * s + n * (side * (e.hw + .3f));
                    if (own(q) && L.bil(L.wsd, q.x, q.z) < -5) moor({q.x, 0, q.z}, n * side, .8f, hash(e.id * 131u + (uint32_t)(k * 977 + (size_t)(s * 2)) * 2 + (side > 0)), true);
                }
        }
    }
    if (const TileP t = core->tile(ti - I0, tj - J0, 8); t && t->pts) // piers and pontoons
        for (const PtTile::Line& l : t->pts->lines)
            for (size_t k = 0; k + 1 < l.p.size(); k++) {
                const float tx = (float)((double)ti * T - c.ox), tz = (float)((double)tj * T - c.oz);
                const V3 a{tx + l.p[k].x, 0, tz + l.p[k].y}, b{tx + l.p[k + 1].x, 0, tz + l.p[k + 1].y};
                const float len_ = std::hypot(b.x - a.x, b.z - a.z);
                if (len_ < 2) continue;
                const V3 d{(b.x - a.x) / len_, 0, (b.z - a.z) / len_}, n{-d.z, 0, d.x};
                for (float s = 1; s < len_ - 1; s += 1.5f)
                    for (float side : {-1.f, 1.f}) {
                        const V3 q = a + d * s + n * (side * (std::max(l.w, 1.2f) * .5f + .1f));
                        if (own(q) && L.bil(L.wsd, q.x, q.z) < -5) moor(q, n * side, .7f, hash((uint32_t)(c.ox + q.x) * 7919u + (uint32_t)(c.oz + q.z) * 31u + (side > 0)), true);
                    }
            }
    contour(L.wsd, [&](V3 a, V3 b, V3 na, V3 nb) {
        const V3 mid = (a + b) * .5f;
        if (L.bil(L.sd, mid.x, mid.z) < .9f || L.deck[(size_t)(((int)(mid.z / L.st + .5f) + L.m) * L.N + (int)(mid.x / L.st + .5f) + L.m)] < 1e8f) return;
        auto at = [&](V3 p, V3 n, float in, float y) { return V3{p.x + n.x * in, y, p.z + n.z * in}; };
        const V3 sea = at(mid, norm(na + nb), -2.4f, 0);
        if (deck(mid, 1.5f) || deck(sea, 1.5f) || L.bil(L.sd, sea.x, sea.z) < .6f) return;
        const float out = -2.4f, ia = clampf(L.bil(L.sd, a.x, a.z) - .3f, .3f, 5.2f), ib = clampf(L.bil(L.sd, b.x, b.z) - .3f, .3f, 5.2f); // not over the street
        V3 A = at(a, na, out, quay), B = at(b, nb, out, quay), C = at(b, nb, ib, quay), D = at(a, na, ia, quay);
        auto up = [&](V3 p, V3 q, V3 r, V3 s, const uint8_t* col, float mat) {
            if (cross(s - p, q - p).y < 0) std::swap(q, s);
            qd(c.detail, p, q, r, s, col, 0, 0, 1, 1, mat);
        };
        up(A, B, C, D, white ? GRANITE : DECK, white ? (float)kPath : (float)kConcrete);
        if (!white) up(at(a, na, out, quay + .012f), at(b, nb, out, quay + .012f), at(b, nb, out + .22f, quay + .012f), at(a, na, out + .22f, quay + .012f), EDGE, 4);
        const V3 low{0, -4.2f, 0};
        const V3 face = cross(B - A, V3{0, -1, 0});
        if (face.x * na.x + face.z * na.z < 0) qd(c.detail, A + low, B + low, B, A, white ? GRANITE : DECK, 0, 0, white ? len(B - A) : 1.f, 4, white ? (float)kStone : (float)kConcrete);
        else qd(c.detail, B + low, A + low, A, B, white ? GRANITE : DECK, 0, 0, white ? len(B - A) : 1.f, 4, white ? (float)kStone : (float)kConcrete);
        for (V3 p : {A, B, C, A, C, D, A + low, B + low, B, A + low, B, A}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
        moor(mid, norm(na + nb) * -1.f, -out + .9f, hash2((int)std::floor(c.ox + mid.x), (int)std::floor(c.oz + mid.z)), true);
    });
    // The promenade above it: a wall of brown stone with a cap of marble, slabs, lamps, benches
    contour(above, [&](V3 a, V3 b, V3 na, V3 nb) {
        const V3 mid = (a + b) * .5f, n = norm(na + nb);
        if (L.bil(L.wsd, mid.x, mid.z) < .3f || deck(mid, 1.5f) || L.bil(L.sd, mid.x, mid.z) < .8f || L.houses.distance(mid.x, mid.z, 1.f) < .5f) return;
        auto at = [&](V3 p, V3 m, float in, float y) { return V3{p.x + m.x * in, y, p.z + m.z * in}; };
        const float wa = clampf(L.bil(L.sd, a.x, a.z) + .03f, .8f, 4.9f), wb = clampf(L.bil(L.sd, b.x, b.z) + .03f, .8f, 4.9f);
        auto level = [&](V3 p, V3 m) { // of the street or the ground behind the wall
            float y = quay + .02f;
            for (float in = 2.5f; in < 5.3f; in += .7f) y = std::max(y, L.bil(L.z, p.x + m.x * in, p.z + m.z * in) + .10f);
            return y;
        };
        const float ya = level(a, na), yb = level(b, nb);
        auto face = [&](V3 p, V3 q, V3 u, V3 v, V3 want, const uint8_t* col, float mat) { // corners in order, seen from the side of want
            if (dot(cross(v - p, q - p), want) < 0) std::swap(q, v);
            qd(c.detail, p, q, u, v, col, 0, 0, 1, 1, mat);
        };
        face(at(a, na, 0, ya), at(b, nb, 0, yb), at(b, nb, wb, yb), at(a, na, wa, ya), {0, 1, 0}, MARBLE, (float)kPath);
        const V3 A = at(a, na, 0, ya), B = at(b, nb, 0, yb), C = at(b, nb, wb, yb), D = at(a, na, wa, ya);
        for (V3 p : {A, B, C, A, C, D}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
        const float high = white ? .10f : .62f; // of the wall; in Mykonos only a step
        face(at(a, na, 0, quay - .3f), at(b, nb, 0, quay - .3f), at(b, nb, 0, yb + high), at(a, na, 0, ya + high), n * -1.f, BROWN, (float)kStone);
        face(at(a, na, .4f, ya - .1f), at(b, nb, .4f, yb - .1f), at(b, nb, .4f, yb + high), at(a, na, .4f, ya + high), n, BROWN, (float)kStone);
        face(at(a, na, -.07f, ya + high), at(b, nb, -.07f, yb + high), at(b, nb, -.07f, yb + high + .09f), at(a, na, -.07f, ya + high + .09f), n * -1.f, MARBLE, (float)kPath);
        face(at(a, na, .47f, ya + high), at(b, nb, .47f, yb + high), at(b, nb, .47f, yb + high + .09f), at(a, na, .47f, ya + high + .09f), n, MARBLE, (float)kPath);
        face(at(a, na, -.07f, ya + high + .09f), at(b, nb, -.07f, yb + high + .09f), at(b, nb, .47f, yb + high + .09f), at(a, na, .47f, ya + high + .09f), {0, 1, 0}, MARBLE, (float)kPath);
        solid(at(a, na, 0, quay - .3f), at(b, nb, 0, quay - .3f), (ya + yb) * .5f + high - quay + .3f);
        const uint32_t h = hash2((int)std::floor((c.ox + mid.x) / 2), (int)std::floor((c.oz + mid.z) / 2));
        const V3 p = mid + n * (h >> 8 & 1 ? 1.2f : 2.3f);
        if (h % 7 != 0 || !own(p) || wa < 3 || wb < 3) return;
        const V3 foot{p.x, (ya + yb) * .5f, p.z};
        if (h >> 8 & 1) {
            add_inst(c, I_LANTERN, foot, 0, 1, 1, 1, 0, 0, 0, 0);
            c.lights.insert(c.lights.end(), {foot.x, foot.y + 4.0f, foot.z, 1.f});
        } else
            add_inst(c, I_BENCH, foot, std::atan2(-n.x, -n.z), 1, 1, 1, 0, 0, 0, 0);
    });
}
// The small things of the streets: lamps on cables, plates with names, tables of cafes, bollards, cabinets, bins, oleanders, benches and names on the walls.
// After houses, trees and parked cars: nothing stands inside of something else
void street_life(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E) {
    const bool white = c.region == 2;
    if (c.region != 1 && !white) return;
    const double cx = c.ox + c.size * .5, cz = c.oz + c.size * .5;
    const bool city = from(cx, cz, kSyntagmaX, kSyntagmaZ) < 9000 || from(cx, cz, kPiraeusX, kPiraeusZ) < 5000;
    auto own = [&](V3 p) { return p.x >= 0 && p.z >= 0 && p.x < c.size && p.z < c.size; };
    auto ground = [&](V3 p) { return L.bil(L.z, p.x, p.z) + (c.raise.empty() ? 0.f : L.bil(c.raise, p.x, p.z)); };

    constexpr float kGrid = 4; // what stands here already: middle and radius
    std::unordered_map<int, std::vector<V3>> taken;
    auto key = [&](float x, float z) { return ((int)std::floor(x / kGrid) + 8) * 4096 + (int)std::floor(z / kGrid) + 8; };
    auto take = [&](V3 p, float r) { taken[key(p.x, p.z)].push_back({p.x, r, p.z}); };
    for (const auto& [kind, group] : c.inst) {
        const float r = kind == I_PARKED || kind == 30 || kind == 31 ? 2.3f : kind == I_BUS || kind == I_KIOSK ? 2.2f : kind == I_BIN ? 1.f : kind == I_BENCH ? .9f : .35f;
        for (size_t i = 0; i + 15 < group.t.size(); i += 16) take({group.t[i + 3], 0, group.t[i + 11]}, r);
    }
    for (const Cell::Lab& l : c.labs) take(l.p, .3f);
    auto vacant = [&](V3 p, float r) {
        for (int a = -1; a <= 1; a++)
            for (int b = -1; b <= 1; b++) {
                auto i = taken.find(key(p.x + a * kGrid, p.z + b * kGrid));
                if (i == taken.end()) continue;
                for (const V3& q : i->second)
                    if (std::hypot(q.x - p.x, q.z - p.z) < q.y + r) return false;
            }
        return true;
    };
    auto put = [&](int kind, V3 p, float yaw, float r, float size = 1) {
        p.y = ground(p);
        add_inst(c, kind, p, yaw, size, size, size, 0, 0, 0, 0);
        take(p, r);
    };
    auto traffic = [&](V3 p, float more) { // is this on a road for cars, or so near to it?
        for (const Edge& e : E)
            if (e.cls <= SERVICE && covers(e, p.x, p.z, more)) return true;
        return false;
    };
    // `wall` metres to the next house, `road` metres to the next road for cars
    auto room = [&](V3 p, float r, float wall, float road) { return own(p) && vacant(p, r) && L.houses.distance(p.x, p.z, wall + .1f) > wall && !L.under(p.x, p.z, ground(p), 3) && !traffic(p, road); };

    std::unordered_map<uint32_t, int> degree;
    for (const Edge& e : E)
        if (!e.p.empty()) degree[e.a]++, degree[e.b]++;
    std::set<std::pair<uint32_t, uint32_t>> named;

    static const uint8_t BLACK[4] = {30, 30, 32, 255};
    for (const Edge& e : E) {
        if (e.p.size() < 2 || e.fl & (F_BRIDGE | F_TUNNEL | F_UNPAVED) || !(e.fl & F_URBAN || e.cls == PEDES)) continue;
        if (e.x1 < -20 || e.z1 < -20 || e.x0 > c.size + 20 || e.z0 > c.size + 20) continue;
        size_t at = 0;
        auto place = [&](float s, V3& d) { // the middle of the street, s metres from its start
            while (at > 0 && e.s[at] > s) at--;
            while (at + 2 < e.p.size() && e.s[at + 1] < s) at++;
            const V3 a = e.p[at], b = e.p[at + 1];
            const float l = std::max(e.s[at + 1] - e.s[at], 1e-3f);
            d = {(b.x - a.x) / l, 0, (b.z - a.z) / l};
            return a + (b - a) * clampf((s - e.s[at]) / l, 0, 1);
        };
        const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : kNoName;

        if (hanging_lamps(c, core, e)) {
            const int lamps = std::max(1, (int)std::lround(e.len_ / 32));
            for (int k = 0; k < lamps; k++) {
                const float s = e.len_ * (k + .5f) / lamps;
                V3 d;
                const V3 m = place(s, d), n{-d.z, 0, d.x};
                if (!own(m) || L.under(m.x, m.z, m.y, 9)) continue;
                float away[2] = {0, 0}; // to the houses on both sides
                for (int w = 0; w < 2; w++)
                    for (float o = e.hw; o < e.hw + 6.5f && !away[w]; o += .25f) {
                        const V3 q = m + n * ((w ? 1.f : -1.f) * o);
                        if (L.houses.distance(q.x, q.z, .3f) < .13f) away[w] = o;
                    }
                if (away[0] > 0 && away[1] > 0) {
                    const float high = 6.9f;
                    const V3 lamp = m + V3{0, high - .28f, 0};
                    cable(c, m - n * away[0] + V3{0, high, 0}, lamp, BLACK), cable(c, lamp, m + n * away[1] + V3{0, high, 0}, BLACK);
                    add_inst(c, I_HANGLAMP, lamp, 0, 1, 1, 1, 0, 0, 0, 0);
                    c.lights.insert(c.lights.end(), {lamp.x, lamp.y - .5f, lamp.z, 1.f});
                } else { // no house to hold the cable: a post
                    const float side = k % 2 ? 1.f : -1.f;
                    V3 p = m + n * (side * (e.half(s) + .45f));
                    if (!own(p) || L.bil(L.sd, p.x, p.z) < .2f || L.houses.distance(p.x, p.z, .2f) < .12f || !vacant(p, .1f)) continue;
                    put(I_LAMP, p, std::atan2(n.x * side, n.z * side), .3f);
                    c.lights.insert(c.lights.end(), {p.x - n.x * side * 1.1f, ground(p) + 6.2f, p.z - n.z * side * 1.1f, 1.f});
                }
            }
        }

        // ---- plates with the name, at the corners
        if (name != kNoName && e.cls >= SECONDARY && e.cls <= LIVING && e.pave >= 1.2f && e.len_ > 22)
            for (int end = 0; end < 2; end++) {
                const uint32_t node = end ? e.b : e.a;
                if (degree[node] < 3 || hash(node * 7 + name) % 10 > 6 || !named.insert({node, name}).second) continue;
                const float side = hash(node + name) & 1 ? 1.f : -1.f;
                for (float s = 5; s < std::min(16.f, e.len_ * .45f); s += .8f) {
                    V3 d;
                    const V3 m = place(end ? e.len_ - s : s, d), n{-d.z, 0, d.x}, p = m + n * (side * (e.half(end ? e.len_ - s : s) + .5f));
                    if (!own(p)) break;
                    if (L.bil(L.sd, p.x, p.z) < .3f || L.bil(L.side, p.x, p.z) < .9f || !room(p, .5f, .35f, .3f)) continue;
                    c.labs.push_back({{p.x, ground(p), p.z}, std::atan2(n.x, n.z), name, 31});
                    take(p, .3f);
                    break;
                }
            }

        // ---- avenues: oleanders in rows at the kerb and bins
        if (city && e.cls <= TERTIARY && e.pave >= 1.9f && e.len_ > 40)
            for (int w = 0; w < 2; w++) {
                const float side = w ? 1.f : -1.f;
                if (!(e.sides & (w ? 1 : 2))) continue;
                const bool green = e.pave >= 2.4f && hash((name != kNoName ? name : e.id) * 5u + (uint32_t)w) % 10 < 4;
                for (float s = 15; s < e.len_ - 15; s += 1.15f) {
                    const uint32_t h = hash(e.id * 977u + (uint32_t)(s * 8) + (uint32_t)w * 13u);
                    const bool bin = (int)(s / 1.15f) % 44 == 20, bush = green && std::fmod(s, 24.f) < 7.5f;
                    if (!bin && !bush) continue;
                    V3 d;
                    const V3 m = place(s, d), n{-d.z, 0, d.x}, p = m + n * (side * (e.half(s) + (bin ? .62f : .78f)));
                    if (!own(p) || L.bil(L.sd, p.x, p.z) < .4f || L.bil(L.side, p.x, p.z) < .9f || L.bil(L.jn, p.x, p.z) > .2f || !room(p, bin ? .5f : .25f, bin ? .8f : 1.5f, .35f)) continue;
                    if (bin)
                        put(I_LITTER, p, 0, .3f);
                    else
                        put(I_OLEANDER, p, h * .001f, .12f, .40f + .12f * ((h >> 8 & 255) / 255.f));
                }
            }

        if (e.cls != PEDES || e.len_ < 8) continue;
        // ---- streets for people on foot: bollards where the cars must stop, benches in the green
        for (int end = 0; end < 2; end++) {
            if (hash(e.id * 2 + (uint32_t)end) % 10 > 7) continue;
            V3 d, there;
            const V3 mouth = end ? e.p.back() : e.p.front();
            float away, lat;
            if (const int r = near_edge(E, mouth.x, mouth.z, away, there, lat, SERVICE); r < 0 || away > E[r].hw + 1.5f) continue;
            for (float s = .5f; s < std::min(14.f, e.len_ * .5f); s += .5f) {
                const V3 m = place(end ? e.len_ - s : s, d), n{-d.z, 0, d.x};
                if (traffic(m, .8f)) continue;
                for (float o = -4.4f; o <= 4.41f; o += 1.1f) {
                    const V3 p = m + n * o;
                    if (own(p) && L.houses.distance(p.x, p.z, .4f) > .3f && vacant(p, .1f) && !traffic(p, .5f)) put(I_BOLLARD, p, 0, .1f);
                }
                break;
            }
        }
        for (float s = 6; s < e.len_ - 4; s += 7) {
            const float side = hash(e.id + (uint32_t)s) & 1 ? 1.f : -1.f;
            V3 d;
            const V3 m = place(s, d), n{-d.z, 0, d.x}, p = m + n * (side * (e.hw + .55f));
            const int kind = L.covered(p.x + n.x * side, p.z + n.z * side);
            if (kind != 17 && kind != 19) continue;
            if ((int)(s / 7) % 3 == 1) {
                if (room(p, .5f, .8f, .8f)) put(I_LITTER, p, 0, .3f);
            } else if (room(p, 1.1f, 1.2f, 1.2f))
                put(I_BENCH, p, std::atan2(-n.x * side, -n.z * side), .9f);
        }
    }

    // ---- squares: a statue in the middle, benches and bins
    for (const Lat::Ground& g : L.grounds) {
        if (g.kind < 14 || g.kind > 19 || g.kind == 17 || g.kind == 18 || g.area < 350 || g.area > 40000 || g.p.size() < 3 || g.x1 < 0 || g.z1 < 0 || g.x0 > c.size || g.z0 > c.size) continue;
        const uint32_t seed = hash2((int)std::floor(c.ox + g.x0 + .5f), (int)std::floor(c.oz + g.z0 + .5f));
        const V3 mid{(g.x0 + g.x1) * .5f, 0, (g.z0 + g.z1) * .5f};
        if (g.area > 900 && seed % 10 < 6)
            for (int k = 0; k < 9; k++) { // the middle or a place beside it
                const V3 p = mid + V3{(float)(k % 3 ? (k % 3 * 2 - 3) * 4 : 0), 0, (float)(k / 3 ? (k / 3 * 2 - 3) * 4 : 0)};
                if (L.covered(p.x, p.z) != g.kind) continue;
                if (own(p) && room(p, 1.6f, 4, 4)) put(I_STATUE, p, (seed >> 4 & 3) * 1.5707963f, 2.f);
                break;
            }
        if (g.kind == 19) continue; // the benches of parks stand along the paths
        const float step = 8.5f;
        for (int j = 0; j * step < g.z1 - g.z0; j++)
            for (int i = 0; i * step < g.x1 - g.x0; i++) {
                const uint32_t h = hash(seed + (uint32_t)(i * 733 + j * 7717));
                const V3 p{g.x0 + (i + .2f + .6f * (h & 15) / 15.f) * step, 0, g.z0 + (j + .2f + .6f * (h >> 4 & 15) / 15.f) * step};
                if ((h >> 8 & 15) > 5 || L.covered(p.x, p.z) != g.kind || !room(p, 1.2f, 2.2f, 2.5f)) continue;
                const float yaw = (h >> 12 & 3) * 1.5707963f;
                put(I_BENCH, p, yaw, .9f);
                const V3 q = p + V3{std::cos(yaw) * 1.5f, 0, -std::sin(yaw) * 1.5f};
                if ((h >> 14 & 3) == 0 && room(q, .3f, .8f, 1)) put(I_LITTER, q, 0, .3f);
            }
    }

    // ---- the organised beaches of Mykonos: rows of parasols
    if (white && cx > 115000 && cx < 127500 && cz > 101000 && cz < 109500) {
        static const double beaches[][3] = {{118372, 108179, 110}, {118974, 108357, 150}, {119406, 109045, 110}, {119311, 108879, 70}, {120050, 108762, 150}, {121127, 108222, 150}, {122367, 107505, 150}, {122971, 107339, 230}, {124379, 106100, 210},
                                            {125698, 105313, 210}, {125644, 105906, 80}, {117088, 107427, 110}, {115982, 107524, 90}, {116585, 102263, 110}, {120353, 101530, 120}, {117330, 105626, 90}};
        for (const auto& b : beaches) {
            if (from(cx, cz, b[0], b[1]) > b[2] + c.size) continue;
            const Terrain land(core, (int)b[0] - 40, (int)b[1] - 40, (int)b[0] + 40, (int)b[1] + 40);
            const float gx = land.sdf(b[0] + 12, b[1]) - land.sdf(b[0] - 12, b[1]), gz = land.sdf(b[0], b[1] + 12) - land.sdf(b[0], b[1] - 12), l = std::max(std::hypot(gx, gz), 1e-3f);
            const V3 up{gx / l, 0, gz / l}, along{-up.z, 0, up.x}; // away from the sea
            const float wide = 4.1f, deep = 4.6f;
            const int n = (int)(b[2] / wide) + 1;
            for (int j = -20; j <= 20; j++)
                for (int i = -n; i <= n; i++) {
                    if (((i % 9) + 9) % 9 == 8) continue; // ways to the water
                    const V3 q = up * (j * deep) + along * (i * wide);
                    const V3 p{(float)(b[0] - c.ox) + q.x, 0, (float)(b[1] - c.oz) + q.z};
                    if (!own(p) || std::hypot(q.x, q.z) > b[2]) continue;
                    const float sea = L.bil(L.wsd, p.x, p.z);
                    if (sea < 7.5f || sea > 26 || L.bil(L.sd, p.x, p.z) < 2.5f || L.covered(p.x, p.z) >= 14) continue;
                    const float g0 = L.bil(L.z, p.x + 2, p.z), g1 = L.bil(L.z, p.x - 2, p.z), g2 = L.bil(L.z, p.x, p.z + 2), g3 = L.bil(L.z, p.x, p.z - 2);
                    if (std::fabs(g0 - g1) > 1.0f || std::fabs(g2 - g3) > 1.0f || !room(p, 1.3f, 2.2f, 2)) continue;
                    put(I_UMBRELLA, p, std::atan2(-up.x, -up.z), 1.2f);
                }
        }
    }

    // ---- along the walls: cafes, cabinets, names
    for (const Cell2::Front& f : c.fronts) {
        const float sx = f.b.x - f.a.x, sz = f.b.y - f.a.y, l = std::hypot(sx, sz);
        if (l < 3 || f.style == 10 || f.style == 11) continue;
        const V3 t{sx / l, 0, sz / l}, n{sz / l, 0, -sx / l}, foot{f.a.x, 0, f.a.y};
        const uint32_t h = hash((uint32_t)f.number * 31u + (uint32_t)(l * 16));
        const V3 before = foot + t * (l * .5f) + n * 2.f;
        if (!own(before)) continue;
        float d, lat;
        V3 dir;
        const int e = near_edge(E, before.x, before.z, d, dir, lat, PEDES);
        const int kind = L.covered(before.x, before.z);
        const bool walk_ = (e >= 0 && E[e].cls == PEDES && d < 9) || (kind >= 14 && kind <= 16);
        if (walk_ && l > 4.5f && h % 10 < 5) { // tables in one or two rows, green boxes at both ends
            const int n_ = (int)((l - 1.2f) / 3.1f);
            bool any = false;
            for (int k = 0; k < n_; k++) {
                const float u = l * .5f + (k - (n_ - 1) * .5f) * 3.1f;
                for (int row = 0; row < 2; row++) {
                    const V3 p = foot + t * u + n * (2.3f + row * 3.f);
                    if (const int below = L.covered(p.x, p.z); row && (below < 14 || below > 16)) continue;
                    const V3 q = p + n * 2.6f; // people must be able to pass
                    if (!room(p, 1.25f, 1.45f, 2.6f) || L.houses.distance(q.x, q.z, .5f) < .4f) continue;
                    put(white ? I_TAVERNA : I_CAFE, p, std::atan2(n.x, n.z), 1.25f);
                    any = true;
                }
            }
            if (any)
                for (float u : {.35f, l - .35f})
                    if (const V3 p = foot + t * u + n * 2.3f; room(p, .5f, .6f, 1.2f)) put(white ? I_POTS : I_PLANTER, p, std::atan2(t.x, t.z), .5f);
        } else if (!white && !f.shop && (h >> 5) % 11 == 0) {
            const V3 p = foot + t * (l * .5f) + n * .36f;
            if (own(p) && vacant(p, .5f) && L.houses.distance(p.x, p.z, .4f) > .28f && !traffic(p, .75f) && L.bil(L.sd, p.x, p.z) > .9f && L.bil(L.sd, p.x, p.z) < 5) put(I_CABINET, p, std::atan2(n.x, n.z), .6f);
        }
        if (!city || f.shop || (h >> 9) % 10 > 3) continue;
        const int bays = std::max(1, (int)std::floor(l / 4.6f + .5f));
        for (int b = 0; b <= bays; b++) { // between the windows
            const uint32_t k = hash(h + (uint32_t)b * 57u);
            if (k % 10 > 4) continue;
            const float wide = 1.05f + .75f * ((k >> 4 & 15) / 15.f), high = wide * .5f, u = clampf(l * b / bays, wide * .5f + .1f, l - wide * .5f - .1f);
            const V3 m = foot + t * u + n * .02f, probe = m + n * .4f;
            if (!own(m) || L.houses.distance(probe.x, probe.z, .3f) < .2f) continue;
            const float y = ground(probe) + .35f + .7f * ((k >> 8 & 15) / 15.f);
            const V3 a = m - t * (wide * .5f) + V3{0, y, 0}, r = m + t * (wide * .5f) + V3{0, y, 0}, up{0, high, 0};
            const int number = (int)(k >> 12 & 31), column = number % 4, row = number / 4; // see tools/build_tags.py
            static const uint8_t WHITE[4] = {255, 255, 255, 255};
            qd(c.rail, a, r, r + up, a + up, WHITE, (column + 1) * .25f, (row + 1) * .125f, column * .25f, row * .125f, (float)kTag); // the wall goes from right to left for who stands before it
        }
    }
}
// Outside of the towns: the wooden poles of the electricity company with three wires, on one side of the road.
// Their places follow from the roads alone, so that the wires go on from square to square
void country_roads(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E) {
    static const uint8_t WIRE[4] = {58, 58, 60, 255};
    auto wired = [&](const Edge& e) {
        if (e.p.size() < 2 || e.cls < SECONDARY || e.cls > RESID || e.fl & (F_URBAN | F_BRIDGE | F_TUNNEL | F_LINK | F_ROUND | F_PRIVATE | F_DRIVE) || e.len_ < 8) return false;
        const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : kNoName;
        return hash((name != kNoName ? name : e.id >> 7) * 17u + 9u) % 10 < (e.cls <= TERTIARY ? 6u : 4u);
    };
    auto side = [&](const Edge& e) { // always the same side of the country, whichever way the road is drawn
        const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : kNoName, h = hash((name != kNoName ? name : e.id >> 7) * 29u);
        const V3 v = e.p.back() - e.p.front();
        const float a = (h & 1023) * .006135923f;
        return -v.z * std::cos(a) + v.x * std::sin(a) >= 0 ? 1.f : -1.f;
    };
    auto off = [](const Edge& e) { return e.hw + 2.9f; };
    const float high = 8.2f, span = 44;
    for (const Edge& e : E) {
        if (e.x1 < -60 || e.z1 < -60 || e.x0 > c.size + 60 || e.z0 > c.size + 60 || !wired(e)) continue;
        if (core->rocks.in(c.ox + c.size * .5, c.oz + c.size * .5, 200)) return; // none between the rocks of Meteora
        const float sg = side(e);
        size_t at = 0;
        auto place = [&](float s, V3& d) {
            while (at > 0 && e.s[at] > s) at--;
            while (at + 2 < e.p.size() && e.s[at + 1] < s) at++;
            const V3 a = e.p[at], b = e.p[at + 1];
            const float l = std::max(e.s[at + 1] - e.s[at], 1e-3f);
            d = {(b.x - a.x) / l, 0, (b.z - a.z) / l};
            return a + (b - a) * clampf((s - e.s[at]) / l, 0, 1);
        };
        struct Stand {
            V3 p, n; // foot at the height of the road, direction of the arm
        };
        std::vector<Stand> stands;
        auto end = [&](bool last) { // half way to the next road: only where it goes on with poles on the same side
            const uint32_t node = last ? e.b : e.a;
            const Edge* next = nullptr;
            int count = 0;
            for (const Edge& o : E)
                if (&o != &e && !o.p.empty() && (o.a == node || o.b == node)) count++, next = &o;
            if (count != 1 || !wired(*next)) return;
            auto way = [&](const Edge& g) { // away from the node
                const bool from = g.a == node;
                const V3 a = from ? g.p[0] : g.p.back(), b = from ? g.p[1] : g.p[g.p.size() - 2];
                return norm(V3{b.x - a.x, 0, b.z - a.z});
            };
            const V3 u = way(e), v = way(*next);
            const V3 nu = V3{-u.z, 0, u.x} * (sg * (last ? -1.f : 1.f)), nv = V3{-v.z, 0, v.x} * (side(*next) * (next->a == node ? 1.f : -1.f));
            if (nu.x * nv.x + nu.z * nv.z < .3f) return;
            const V3 n = norm(nu + nv);
            stands.push_back({(last ? e.p.back() : e.p.front()) + n * ((off(e) + off(*next)) * .5f), n});
        };
        end(false);
        const size_t first = stands.size();
        const int poles = std::max(1, (int)std::lround(e.len_ / span));
        for (int k = 0; k < poles; k++) {
            V3 d;
            const V3 m = place(e.len_ * (k + .5f) / poles, d), n = V3{-d.z, 0, d.x} * sg;
            stands.push_back({m + n * off(e), n});
        }
        const size_t beyond = stands.size();
        end(true);
        for (size_t k = first; k < beyond; k++) {
            V3 p = stands[k].p;
            if (p.x < 0 || p.z < 0 || p.x >= c.size || p.z >= c.size || L.houses.distance(p.x, p.z, .6f) < .5f || L.bil(L.sd, p.x, p.z) < .7f || L.under(p.x, p.z, p.y, 11)) continue;
            if (const float ground = L.bil(L.z, p.x, p.z); ground < p.y - 1.5f || ground > p.y + 4) continue; // over a slope: the wires go on without it
            const V3 n = stands[k].n;
            add_inst(c, I_WOODPOLE, {p.x, p.y, p.z}, std::atan2(-n.z, n.x), 1, 1, 1, 0, 0, 0, 0);
        }
        for (size_t k = 0; k + 1 < stands.size(); k++) {
            const Stand &a = stands[k], &b = stands[k + 1];
            const float l = std::hypot(b.p.x - a.p.x, b.p.z - a.p.z), sag = l * l * .00042f;
            if (std::min(a.p.x, b.p.x) > c.size || std::min(a.p.z, b.p.z) > c.size || std::max(a.p.x, b.p.x) < 0 || std::max(a.p.z, b.p.z) < 0) continue;
            const bool half = k < first || k + 1 >= beyond; // the wire hangs lowest in the middle between two poles, which is at the end of the road here
            for (float x : {-.74f, 0.f, .74f}) {
                V3 last{};
                for (int q = 0; q <= 6; q++) {
                    const float t = q / 6.f;
                    V3 p = a.p + (b.p - a.p) * t + (a.n + (b.n - a.n) * t) * x;
                    const float u = !half ? 2 * t - 1 : (k < first ? t : 1 - t);
                    p.y += high - (half ? 4 * sag : sag) * (1 - u * u);
                    if (q) cable(c, last, p, WIRE);
                    last = p;
                }
            }
        }
    }
}
} // namespace gr

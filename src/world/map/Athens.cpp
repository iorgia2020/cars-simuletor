// What makes the streets of Athens look like Athens: green railings before the junctions, the poles and wires of the trolley buses, old lamps in the middle of the city,
// and harbours with a quay of stone, a promenade and boats. Drawn after films of the real places
#include "world/map/CellBuilder.h"
#include <functional>

namespace gr {
namespace {
enum { kSteel = 0, kConcrete = 1, kStone = 12, kPath = 14, kRailing = 16, kCable = 18 }; // must match shaders/structure.hlsl
constexpr double kSyntagmaX = -23211, kSyntagmaZ = 46867, kPiraeusX = -31011, kPiraeusZ = 50433;

double from(double x, double z, double a, double b) { return std::hypot(x - a, z - b); }
} // namespace

bool old_lamps(const Cell2& c, const Edge& e) { // whole streets have them
    if (c.region != 1 || e.p.empty() || e.cls < TERTIARY) return false;
    const double d = from(c.ox + (double)e.p.front().x, c.oz + (double)e.p.front().z, kSyntagmaX, kSyntagmaZ);
    return d < 2600 && hash(e.id >> 6) % 3 != 0;
}

void athens(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E) {
    if (c.region != 1) return;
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
        if (e.fl & (F_BRIDGE | F_TUNNEL | F_UNPAVED | F_LINK | F_ROUND) || !(e.fl & F_URBAN) || e.cls == MOTORWAY || e.cls > TERTIARY || e.p.size() < 2) continue;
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
        const uint32_t name = core->ename.size() > e.id ? core->ename[e.id] : 0;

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
        auto wire = [&](V3 a, V3 b, const uint8_t* col) { // upright and lying ribbon: it is seen from everywhere
            if (!own((a + b) * .5f)) return;
            V3 d = b - a;
            const float l = std::max(std::hypot(d.x, d.z), 1e-3f);
            const V3 u{0, .05f, 0}, n{-d.z / l * .05f, 0, d.x / l * .05f};
            qd(c.rail, a - u, b - u, b + u, a + u, col, 0, 0, l, 1, (float)kCable);
            qd(c.rail, a - n, b - n, b + n, a + n, col, 0, 0, l, 1, (float)kCable);
        };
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
    static const uint8_t DECK[4] = {186, 182, 174, 255}, MARBLE[4] = {232, 228, 218, 255}, BROWN[4] = {196, 164, 120, 255}, EDGE[4] = {214, 176, 44, 255};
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
        const float which = (h & 1023) / 1024.f;
        const int kind = which < .50f ? I_FISHBOAT : (which < .78f ? I_SAILBOAT : I_YACHT);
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
        up(A, B, C, D, DECK, (float)kConcrete);
        up(at(a, na, out, quay + .012f), at(b, nb, out, quay + .012f), at(b, nb, out + .22f, quay + .012f), at(a, na, out + .22f, quay + .012f), EDGE, 4);
        const V3 low{0, -4.2f, 0};
        const V3 face = cross(B - A, V3{0, -1, 0});
        if (face.x * na.x + face.z * na.z < 0) qd(c.detail, A + low, B + low, B, A, DECK, 0, 0, 1, 4, (float)kConcrete);
        else qd(c.detail, B + low, A + low, A, B, DECK, 0, 0, 1, 4, (float)kConcrete);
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
        const float high = .62f;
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
} // namespace gr

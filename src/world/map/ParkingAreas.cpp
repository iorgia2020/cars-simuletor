// Parking areas and the ground of petrol stations: both are drawn like a piece of road. Bays with lines, and the cars that stand there
#include "world/map/CellBuilder.h"

namespace gr {
float Lot::distance(float x, float z) const {
    float best = 1e9f;
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        const V2 &a = p[j], &b = p[i];
        float dx = b.x - a.x, dz = b.y - a.y, l = dx * dx + dz * dz, t = l > 0 ? clampf(((x - a.x) * dx + (z - a.y) * dz) / l, 0, 1) : 0;
        best = std::min(best, std::hypot(x - a.x - dx * t, z - a.y - dz * t));
        if ((a.y > z) != (b.y > z) && x < (b.x - a.x) * (z - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in ? -best : best;
}

float Station::distance(float x, float z) const {
    float s = std::sin(yaw), c = std::cos(yaw), wx = x - q.x, wz = z - q.z, lx = std::fabs(wx * c - wz * s) - 9.5f, lz = std::fabs(wx * s + wz * c - .85f) - 4.85f; // a rectangle with round corners, from behind the roof to the road
    return std::hypot(std::max(lx, 0.f), std::max(lz, 0.f)) + std::min(std::max(lx, lz), 0.f) - 1.5f;
}

std::vector<Lot> lots_near(const Core* core, int ox, int oz, float from, float to, std::vector<Edge>& E) {
    std::vector<Lot> out;
    auto place = [](double v, int first) { return (int)std::floor(v / T) - first; };
    for (int b = place(oz + (double)from, J0); b <= place(oz + (double)to, J0); b++)
        for (int a = place(ox + (double)from, I0); a <= place(ox + (double)to, I0); a++) {
            TileP t = core->tile(a, b, 4);
            if (!t || !t->blds) continue;
            float tx = (float)((a + I0) * T - ox), tz = (float)((b + J0) * T - oz);
            uint32_t number = 0;
            for (const BldTile::Area& q : t->blds->areas) {
                if (q.kind > 13) continue;
                Lot l{{}, 1e9f, 1e9f, -1e9f, -1e9f, q.loose, q.bays, 0, hash2(a * 512 + (int)number++, b)};
                for (V2 v : q.p) {
                    V2 w{tx + v.x, tz + v.y};
                    l.p.push_back(w);
                    l.x0 = std::min(l.x0, w.x);
                    l.x1 = std::max(l.x1, w.x);
                    l.z0 = std::min(l.z0, w.y);
                    l.z1 = std::max(l.z1, w.y);
                }
                if (l.x1 < from || l.z1 < from || l.x0 > to || l.z0 > to) continue;
                Edge e{};
                e.id = l.seed;
                e.a = 0xC0000000u + (uint32_t)out.size() * 2;
                e.b = e.a + 1;
                e.cls = SERVICE;
                e.fl = l.loose ? F_UNPAVED : F_PAVED;
                e.hw = e.wa = e.wb = 3;
                e.x0 = e.z0 = 1e9f;
                e.x1 = e.z1 = -1e9f;
                l.edge = (int)E.size();
                E.push_back(e);
                out.push_back(std::move(l));
            }
        }
    return out;
}

void parked_car(Cell2& c, const Lat& L, V3 q, V3 forward, uint32_t h) {
    static const int KIND[3] = {I_PARKED, 30, 31};
    static const float PAINT[10][3] = {{.72f, .72f, .70f}, {.72f, .72f, .70f}, {.42f, .43f, .44f}, {.42f, .43f, .44f}, {.13f, .135f, .14f}, {.02f, .02f, .022f}, {.03f, .07f, .20f}, {.32f, .02f, .02f}, {.30f, .26f, .20f}, {.10f, .16f, .17f}};
    q.y = L.bil(L.z, q.x, q.z);
    V3 f = q + forward * 1.4f, g = q - forward * 1.4f, r{-forward.z, 0, forward.x}, a = q + r * .75f, b = q - r * .75f;
    V3 F{forward.x, (L.bil(L.z, f.x, f.z) - L.bil(L.z, g.x, g.z)) / 2.8f, forward.z}, R{r.x, (L.bil(L.z, a.x, a.z) - L.bil(L.z, b.x, b.z)) / 1.5f, r.z};
    V3 Z = norm(F * -1.f), Y = norm(cross(Z, R)), X = cross(Y, Z);
    const float* paint = PAINT[(h >> 16) % 10];
    auto& t = c.inst[KIND[(h >> 5) % 3]].t;
    float m[16] = {X.x, Y.x, Z.x, q.x, X.y, Y.y, Z.y, q.y, X.z, Y.z, Z.z, q.z, paint[0], paint[1], paint[2], 0};
    t.insert(t.end(), m, m + 16);
    c.cbox.insert(c.cbox.end(), {q.x, q.y, q.z, std::atan2(-forward.x, -forward.z)});
}

namespace {
struct Bay {
    V3 middle, in, along; // directions into the bay and along the row
    float deep, wide;
    int row, number;
};

float to_line(const Edge& e, float x, float z) {
    float best = 1e9f;
    for (size_t i = 0; i + 1 < e.p.size(); i++) {
        const V3 &a = e.p[i], &b = e.p[i + 1];
        float dx = b.x - a.x, dz = b.z - a.z, l = dx * dx + dz * dz, t = l > 0 ? clampf(((x - a.x) * dx + (z - a.z) * dz) / l, 0, 1) : 0;
        best = std::min(best, std::hypot(x - a.x - dx * t, z - a.z - dz * t));
    }
    return best;
}
} // namespace

void parking_areas(Cell2& c, const Lat& L, const std::vector<Edge>& E) {
    static const uint8_t WHITE[4] = {235, 235, 230, 255};
    for (const Lot& lot : L.lots) {
        if (lot.x1 < 0 || lot.z1 < 0 || lot.x0 > c.size || lot.z0 > c.size) continue;
        std::vector<int> roads, lanes;
        for (int i = 0; i < (int)E.size(); i++) {
            const Edge& e = E[i];
            if (e.p.size() < 2 || e.x1 + e.hw < lot.x0 || e.x0 - e.hw > lot.x1 || e.z1 + e.hw < lot.z0 || e.z0 - e.hw > lot.z1) continue;
            roads.push_back(i);
            float inside = 0;
            for (size_t k = 0; k + 1 < e.p.size(); k++) {
                V3 m = (e.p[k] + e.p[k + 1]) * .5f;
                if (lot.distance(m.x, m.z) < -1) inside += e.s[k + 1] - e.s[k];
            }
            if (e.cls >= SERVICE && e.cls != RUNWAY && !(e.fl & (F_BRIDGE | F_TUNNEL)) && inside > 9) lanes.push_back(i);
        }
        std::vector<Bay> bays;
        std::vector<std::vector<int>> cells(256); // which bays are near: a small table of places of 8 m
        auto slot = [](float x, float z) { return (size_t)(hash2((int)std::floor(x / 8), (int)std::floor(z / 8)) & 255); };
        auto fits = [&](const Bay& b) {
            for (int k = 0; k < 9; k++) {
                V3 q = b.middle + b.in * ((k % 3 - 1) * (b.deep * .5f - .12f)) + b.along * ((k / 3 - 1) * (b.wide * .5f - .12f));
                if (q.x < -14 || q.z < -14 || q.x > c.size + 14 || q.z > c.size + 14) return false;
                if (lot.distance(q.x, q.z) > -.12f || L.houses.distance(q.x, q.z, .3f) < .25f || L.bil(L.sd, q.x, q.z) > -.1f) return false;
                for (int r : roads)
                    if (to_line(E[r], q.x, q.z) < E[r].hw + .1f) return false;
            }
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++)
                    for (int o : cells[slot(b.middle.x + i * 8, b.middle.z + j * 8)]) { // do the two rectangles meet?
                        const Bay& a = bays[(size_t)o];
                        V3 d = a.middle - b.middle;
                        bool apart = false;
                        for (V3 axis : {a.in, a.along, b.in, b.along}) {
                            auto reach = [&](const Bay& q) { return std::fabs(axis.x * q.in.x + axis.z * q.in.z) * q.deep * .5f + std::fabs(axis.x * q.along.x + axis.z * q.along.z) * q.wide * .5f; };
                            apart |= std::fabs(axis.x * d.x + axis.z * d.z) > reach(a) + reach(b) - .12f;
                        }
                        if (!apart) return false;
                    }
            return true;
        };
        auto add = [&](const Bay& b) {
            if (!fits(b)) return;
            cells[slot(b.middle.x, b.middle.z)].push_back((int)bays.size());
            bays.push_back(b);
        };
        int row = 0;
        if (!lanes.empty()) { // the lanes are on the map: bays on both sides of them
            for (int i : lanes) {
                const Edge& e = E[i];
                for (float side : {-1.f, 1.f}) {
                    row++;
                    size_t k = 0;
                    int number = 0;
                    float w = lot.bays == 2 ? 6.f : 2.5f, deep = lot.bays == 2 ? 2.3f : 5.f;
                    for (float s = 1; s + w < e.len_; s += w, number++) {
                        float at = s + w * .5f;
                        while (k + 2 < e.p.size() && e.s[k + 1] < at) k++;
                        V3 a = e.p[k], b = e.p[k + 1], d = norm({b.x - a.x, 0, b.z - a.z}), n = V3{-d.z, 0, d.x} * side;
                        V3 m = a + d * (at - e.s[k]) + n * (e.hw + .2f + deep * .5f);
                        if (lot.distance(m.x, m.z) < 0) add({m, n, d, deep, w, row, number});
                    }
                }
            }
        } else { // rows along the longest side
            V3 u{1, 0, 0}, o{0, 0, 0};
            float longest = 0;
            for (size_t i = 0, j = lot.p.size() - 1; i < lot.p.size(); j = i++) {
                float dx = lot.p[i].x - lot.p[j].x, dz = lot.p[i].y - lot.p[j].y, l = std::hypot(dx, dz);
                if (l <= longest) continue;
                longest = l;
                u = {dx / l, 0, dz / l};
                o = {lot.p[j].x, 0, lot.p[j].y};
            }
            V3 v{-u.z, 0, u.x};
            float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
            for (V2 p : lot.p) {
                float a = (p.x - o.x) * u.x + (p.y - o.z) * u.z, b = (p.x - o.x) * v.x + (p.y - o.z) * v.z;
                u0 = std::min(u0, a);
                u1 = std::max(u1, a);
                v0 = std::min(v0, b);
                v1 = std::max(v1, b);
            }
            bool along = v1 - v0 < 4.9f || lot.bays == 2;
            float w = along ? 6.f : 2.5f, deep = along ? std::min(2.3f, v1 - v0 - .3f) : std::min(5.f, v1 - v0 - .3f), lane = 6;
            if (deep < 1.8f) continue;
            float at = v0 + .15f;
            for (int k = 0; at + deep <= v1 - .1f && k < 200; k++) {
                row++;
                for (int i = 0; u0 + .3f + (i + 1) * w < u1; i++) {
                    V3 m = o + u * (u0 + .3f + (i + .5f) * w) + v * (at + deep * .5f);
                    if (lot.distance(m.x, m.z) < 0) add({m, v * (k & 1 ? 1.f : -1.f), u, deep, w, row, i});
                }
                at += deep + (k & 1 ? 0.f : lane); // two rows stand back to back, then comes a lane
            }
        }
        const float busy = .25f + .5f * ((lot.seed >> 9 & 255) / 255.f); // how many of the bays are taken
        for (size_t i = 0; i < bays.size(); i++) {
            const Bay& b = bays[i];
            if (b.middle.x < 0 || b.middle.z < 0 || b.middle.x >= c.size || b.middle.z >= c.size) continue;
            if (!lot.loose) {
                auto line = [&](float side) {
                    V3 o = b.middle + b.along * (side * b.wide * .5f), q[2];
                    for (int k = 0; k < 2; k++) {
                        float x0 = -b.deep * .5f + k * b.deep * .5f, x1 = x0 + b.deep * .5f;
                        V3 p[4] = {o + b.in * x0 - b.along * .05f, o + b.in * x0 + b.along * .05f, o + b.in * x1 + b.along * .05f, o + b.in * x1 - b.along * .05f};
                        for (V3& v : p) v.y = L.bil(L.z, v.x, v.z) + .009f;
                        V3 up = cross(p[3] - p[0], p[1] - p[0]);
                        if (up.y < 0)
                            qd(c.mark, p[1], p[0], p[3], p[2], WHITE, 0, 0, 1, b.deep * .5f, 0, 0);
                        else
                            qd(c.mark, p[0], p[1], p[2], p[3], WHITE, 0, 0, 1, b.deep * .5f, 0, 0);
                    }
                    (void)q;
                };
                line(-1);
                if (i + 1 >= bays.size() || bays[i + 1].row != b.row || bays[i + 1].number != b.number + 1) line(1);
            }
            uint32_t h = hash2((int)lot.seed ^ b.row * 7919, b.number);
            if ((h >> 8 & 255) / 255.f > busy) continue;
            float jitter = ((h & 7) - 3.5f) * .05f;
            V3 forward = b.deep < 3 ? b.along : b.in * ((h >> 3 & 3) == 0 ? -1.f : 1.f); // some have parked backwards
            parked_car(c, L, b.middle + b.along * (jitter * .5f) + b.in * jitter, forward, hash(h ^ 0x51ed));
        }
    }
}
// Squares, lawns, parks and sports grounds of the map
void Lat::lay_grounds(const Core* core, int size) {
    grounds.clear();
    cover.assign((size_t)N * N, 0);
    const float from = -m * st, to = from + (N - 1) * st;
    auto place = [](double v, int first) { return (int)std::floor(v / T) - first; };
    for (int b = place(oz + (double)from, J0); b <= place(oz + (double)to, J0); b++)
        for (int a = place(ox + (double)from, I0); a <= place(ox + (double)to, I0); a++) {
            TileP t = core->tile(a, b, 4);
            if (!t || !t->blds) continue;
            const float tx = (float)((a + I0) * T - ox), tz = (float)((b + J0) * T - oz);
            for (const BldTile::Area& q : t->blds->areas) {
                if (q.kind < 14) continue;
                Ground g{{}, 1e9f, 1e9f, -1e9f, -1e9f, 0, 0, q.kind};
                for (V2 v : q.p) {
                    const V2 w{tx + v.x, tz + v.y};
                    g.p.push_back(w);
                    g.x0 = std::min(g.x0, w.x), g.x1 = std::max(g.x1, w.x), g.z0 = std::min(g.z0, w.y), g.z1 = std::max(g.z1, w.y);
                }
                if (g.x1 < from || g.z1 < from || g.x0 > to || g.z0 > to) continue;
                for (size_t i = 0, j = g.p.size() - 1; i < g.p.size(); j = i++) g.area += (g.p[j].x * g.p[i].y - g.p[i].x * g.p[j].y) * .5f;
                g.area = std::fabs(g.area);
                if (g.kind >= 21) { // level, at the same height in every square of the map
                    Terrain land(core, (int)std::floor(ox + g.x0) - 2, (int)std::floor(oz + g.z0) - 2, (int)std::ceil(ox + g.x1) + 2, (int)std::ceil(oz + g.z1) + 2);
                    for (V2 v : g.p) g.y += land.dem(ox + (double)v.x, oz + (double)v.y) / (float)g.p.size();
                }
                grounds.push_back(std::move(g));
            }
        }
    (void)size;
    std::sort(grounds.begin(), grounds.end(), [](const Ground& a, const Ground& b) { return a.area != b.area ? a.area > b.area : a.x0 + ((a.z0 + 7.f) * 3.f) < b.x0 + ((b.z0 + 7.f) * 3.f); });
    std::vector<float> cuts;
    for (const Ground& g : grounds)
        for (int j = std::max(0, (int)std::ceil((g.z0 - from) / st)); j <= std::min(N - 1, (int)std::floor((g.z1 - from) / st)); j++) {
            const float z = from + j * st;
            cuts.clear();
            for (size_t i = 0, k = g.p.size() - 1; i < g.p.size(); k = i++) {
                const V2 &u = g.p[k], &v = g.p[i];
                if ((u.y > z) != (v.y > z)) cuts.push_back(u.x + (v.x - u.x) * (z - u.y) / (v.y - u.y));
            }
            std::sort(cuts.begin(), cuts.end());
            for (size_t i = 0; i + 1 < cuts.size(); i += 2)
                for (int k = std::max(0, (int)std::ceil((cuts[i] - from) / st)); k <= std::min(N - 1, (int)std::floor((cuts[i + 1] - from) / st)); k++) cover[(size_t)(j * N + k)] = (uint8_t)g.kind;
        }
}

namespace {
struct Field { // a sports ground: middle, direction of its long side, half sizes
    V3 o, u, v;
    float a, b;
};
Field field_of(const Lat::Ground& g) {
    Field f{};
    float best = 1e18f;
    for (size_t i = 0; i < g.p.size(); i++) {
        const V2 p = g.p[i], q = g.p[(i + 1) % g.p.size()];
        const float l = std::hypot(q.x - p.x, q.y - p.y);
        if (l < 1) continue;
        const float dx = (q.x - p.x) / l, dz = (q.y - p.y) / l;
        float a0 = 1e9f, a1 = -1e9f, b0 = 1e9f, b1 = -1e9f;
        for (V2 w : g.p) {
            const float a = w.x * dx + w.y * dz, b = -w.x * dz + w.y * dx;
            a0 = std::min(a0, a), a1 = std::max(a1, a), b0 = std::min(b0, b), b1 = std::max(b1, b);
        }
        if ((a1 - a0) * (b1 - b0) >= best) continue;
        best = (a1 - a0) * (b1 - b0);
        const float a = (a0 + a1) * .5f, b = (b0 + b1) * .5f;
        f = {{a * dx - b * dz, g.y, a * dz + b * dx}, {dx, 0, dz}, {-dz, 0, dx}, (a1 - a0) * .5f, (b1 - b0) * .5f};
    }
    if (f.b > f.a) {
        std::swap(f.a, f.b);
        const V3 u = f.u;
        f.u = f.v, f.v = u * -1.f;
    }
    return f;
}
} // namespace

void sports(Cell2& c, const Lat& L) {
    static const uint8_t WHITE[4] = {235, 235, 230, 255}, POLE[4] = {196, 200, 204, 255}, BOARD[4] = {232, 232, 228, 255}, RING[4] = {206, 84, 30, 255};
    for (const Lat::Ground& g : L.grounds) {
        if (g.kind < 21 || g.x1 < 0 || g.z1 < 0 || g.x0 > c.size || g.z0 > c.size) continue;
        const Field f = field_of(g);
        if (4 * f.a * f.b > g.area * 1.35f || f.b < 3) continue; // several grounds side by side, or a round one
        auto at = [&](float x, float y, float h = .012f) {
            V3 p = f.o + f.u * x + f.v * y;
            p.y += .13f + h;
            return p;
        };
        auto here = [&](V3 p) { return p.x >= 0 && p.z >= 0 && p.x < c.size && p.z < c.size; };
        auto line = [&](float x0, float y0, float x1, float y1, float w = .05f) {
            const float l = std::hypot(x1 - x0, y1 - y0);
            const int n = std::max(1, (int)(l / 12));
            const float dx = (x1 - x0) / l * w, dy = (y1 - y0) / l * w;
            for (int i = 0; i < n; i++) {
                const float a = (float)i / n, b = (float)(i + 1) / n;
                const float ax = x0 + (x1 - x0) * a, ay = y0 + (y1 - y0) * a, bx = x0 + (x1 - x0) * b, by = y0 + (y1 - y0) * b;
                if (!here(at((ax + bx) * .5f, (ay + by) * .5f))) continue;
                V3 q[4] = {at(ax - dy, ay + dx), at(ax + dy, ay - dx), at(bx + dy, by - dx), at(bx - dy, by + dx)};
                if (cross(q[3] - q[0], q[1] - q[0]).y < 0) std::swap(q[1], q[3]);
                qd(c.mark, q[0], q[1], q[2], q[3], WHITE, .2f, 0, .8f, 1, 0, 0);
            }
        };
        auto arc = [&](float x, float y, float r, float from, float to, float w = .05f) {
            const int n = std::max(6, (int)((to - from) * 8));
            for (int i = 0; i < n; i++) {
                const float a = from + (to - from) * i / n, b = from + (to - from) * (i + 1) / n;
                line(x + r * std::cos(a), y + r * std::sin(a), x + r * std::cos(b), y + r * std::sin(b), w);
            }
        };
        auto box = [&](float x, float y, float h, float hx, float hy, float hh, const uint8_t* col) {
            const V3 p = at(x, y, h);
            if (here(p)) boxm(c.detail, p, f.u * hx, {0, hh, 0}, f.v * hy, col, 4, 0);
        };
        const float pi = 3.14159265f;
        if (g.kind == 21 && f.a > 14) {
            const float a = f.a - 1.2f, b = f.b - 1.2f, k = std::min(a / 52.5f, b / 34.f);
            for (float s : {-1.f, 1.f}) {
                line(-a, s * b, a, s * b), line(s * a, -b, s * a, b);
                line(s * a, -20.2f * k, s * (a - 16.5f * k), -20.2f * k), line(s * a, 20.2f * k, s * (a - 16.5f * k), 20.2f * k), line(s * (a - 16.5f * k), -20.2f * k, s * (a - 16.5f * k), 20.2f * k);
                if (k > .6f) line(s * a, -9.2f * k, s * (a - 5.5f * k), -9.2f * k), line(s * a, 9.2f * k, s * (a - 5.5f * k), 9.2f * k), line(s * (a - 5.5f * k), -9.2f * k, s * (a - 5.5f * k), 9.2f * k);
                const float w = k > .6f ? 3.66f : 1.5f, h = k > .6f ? 2.44f : 2.f; // goal
                for (float t : {-1.f, 1.f}) box(s * a, t * w, h * .5f, .06f, .06f, h * .5f, BOARD), box(s * (a + 1.2f), t * w, .04f, .6f, .03f, .03f, POLE);
                box(s * a, 0, h, .06f, w, .06f, BOARD);
            }
            line(0, -b, 0, b);
            arc(0, 0, 9.15f * k, 0, 2 * pi);
        } else if (g.kind == 22 && f.a > 7) {
            const int across = std::max(1, (int)(f.a / std::max(f.b, 1.f) / 1.0f + .15f) > 2 ? 2 : 1); // two courts side by side when it is long
            for (int q = 0; q < across; q++) {
                const float mx = across == 1 ? 0.f : (q ? .5f : -.5f) * f.a;
                const bool turn = across == 2; // then each lies across
                const float a = std::min((turn ? f.b : f.a) - 1.f, 14.f), b = std::min((turn ? f.a * .5f : f.b) - 1.f, 7.5f);
                auto L2 = [&](float x0, float y0, float x1, float y1) { turn ? line(mx + y0, x0, mx + y1, x1) : line(x0, y0, x1, y1); };
                auto A2 = [&](float x, float y, float r, float t0, float t1) { turn ? arc(mx + y, x, r, pi * .5f - t1, pi * .5f - t0) : arc(x, y, r, t0, t1); };
                if (a < 6 || b < 3) continue;
                for (float s : {-1.f, 1.f}) {
                    L2(-a, s * b, a, s * b), L2(s * a, -b, s * a, b);
                    L2(s * a, -2.45f, s * (a - 5.8f), -2.45f), L2(s * a, 2.45f, s * (a - 5.8f), 2.45f), L2(s * (a - 5.8f), -2.45f, s * (a - 5.8f), 2.45f);
                    A2(s * (a - 5.8f), 0, 1.8f, 0, 2 * pi);
                    A2(s * (a - 1.6f), 0, std::min(6.75f, b - .3f), s > 0 ? pi * .5f : -pi * .5f, s > 0 ? pi * 1.5f : pi * .5f);
                    auto B2 = [&](float x, float y, float h, float hx, float hy, float hh, const uint8_t* col) { turn ? box(mx + y, x, h, hy, hx, hh, col) : box(x, y, h, hx, hy, hh, col); };
                    B2(s * (a + .8f), 0, 1.6f, .07f, .07f, 1.6f, POLE);
                    B2(s * (a + .1f), 0, 3.1f, .75f, .05f, .06f, POLE);
                    B2(s * (a - 1.2f), 0, 3.42f, .02f, .9f, .53f, BOARD);
                    B2(s * (a - 1.62f), 0, 3.05f, .23f, .23f, .012f, RING);
                }
                L2(0, -b, 0, b);
                A2(0, 0, 1.8f, 0, 2 * pi);
            }
        } else if (g.kind == 23 && f.a > 10) {
            const float a = 11.88f, b = 5.48f, s1 = 4.11f;
            const int n = std::max(1, (int)(2 * f.a / 36.f > 1.7f ? 1 : (int)(2 * f.b / 15.f)));
            for (int q = 0; q < n; q++) {
                const float y = n == 1 ? 0 : -f.b + 2 * f.b * (q + .5f) / n;
                if (f.a < a + .5f) continue;
                for (float s : {-1.f, 1.f}) line(-a, y + s * b, a, y + s * b), line(-a, y + s * s1, a, y + s * s1), line(s * a, y - b, s * a, y + b), line(s * 6.4f, y - s1, s * 6.4f, y + s1), box(0, y + s * (b + .9f), .55f, .04f, .04f, .55f, POLE);
                line(-6.4f, y, 6.4f, y);
                box(0, y, .93f, .02f, b + .9f, .03f, BOARD);
                for (float h : {.15f, .35f, .55f, .75f}) box(0, y, h, .008f, b + .9f, .008f, POLE);
            }
        }
    }
}
} // namespace gr

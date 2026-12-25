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
} // namespace gr

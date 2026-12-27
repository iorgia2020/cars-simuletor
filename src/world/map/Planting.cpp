#include "world/map/CellBuilder.h"
#include <set>

namespace gr {
enum {
    P_SIGNAL = 1,
    P_STOP,
    P_YIELD,
    P_CROSS,
    P_BUS,
    P_LAMP,
    P_TREE,
    P_TOWER,
    P_POLE,
    P_FUEL,
    P_PARK,
    P_HOTEL,
    P_FOOD,
    P_MARKET,
    P_PHARM,
    P_DEALER,
    P_WORK,
    P_TOWN,
    P_DIR,
    P_SPEED,
    P_PORT,
    P_BEACH,
    P_HIST,
    P_VIEW,
    P_BENCH,
    P_KIOSK,
    P_WIND,
    P_AIR,
    P_LIGHTH,
    P_SHRINE,
    P_KM,
    P_CURVE,
    P_TOLL
};

using Choice = std::initializer_list<std::pair<float, int>>; // share and kind; the shares add up to 1
static int one_of(float u, const Choice& list) {
    int last = I_SHRUB;
    for (auto& [share, kind] : list) {
        last = kind;
        if ((u -= share) < 0) break;
    }
    return last;
}

// What grows on a kind of land (see fixland.py: 1 rock 2 bare 3 grass 4 bushes 5 high forest 6 pines 7 field 8 olives 9 vines 10 fruit 11 town 12 industry 13 beach 14 marsh 15 park 16 oaks),
// different in every part of the country: 0 mainland 1 Attica 2 Cyclades 3 Dodecanese 4 Ionian 5 Crete 6 Epirus 7 north Aegean 8 Macedonia 9 Peloponnese
static int pick(int cls, float h, int sty, uint32_t s, float& sc) {
    const float u = (hash(s ^ 0x55) >> 8) / 16777216.f, v = (hash(s ^ 0x99) >> 8) / 16777216.f;
    sc = .8f + .45f * v;
    const bool dry = sty == 2 || (sty == 3 && h < 500);
    if (dry) { // bare islands: dry grass, cushions of thyme, granite; hardly a tree
        switch (cls) {
        case 1: return u < .82f ? I_ROCK : I_SHRUB;
        case 2: sc *= .62f + .5f * v; return u < .60f ? I_SHRUB : I_ROCK;
        case 3: sc *= .60f + .4f * v; return u < .78f ? I_SHRUB : I_ROCK;
        case 4: sc *= .75f; return u < .74f ? I_SHRUB : (u < .84f ? I_MAQUIS : I_ROCK);
        case 5:
        case 6:
        case 16: sc *= .72f; return one_of(u, {{.34f, I_PINE}, {.30f, I_MAQUIS}, {.12f, I_CYPRESS}, {.12f, I_TAMARISK}, {.12f, I_SHRUB}});
        case 11: sc *= .62f; return one_of(u, {{.22f, I_TAMARISK}, {.09f, I_PALM}, {.33f, I_OLEANDER}, {.06f, I_CITRUS}, {.05f, I_CYPRESS}, {.05f, I_OLIVE}, {.20f, I_SHRUB}});
        case 13: return u < .40f ? I_TAMARISK : (u < .7f ? I_SHRUB : I_ROCK);
        case 14: return I_REED;
        case 15: sc *= .75f; return one_of(u, {{.30f, I_TAMARISK}, {.22f, I_PINE}, {.14f, I_PALM}, {.24f, I_OLEANDER}, {.10f, I_CYPRESS}});
        default: sc *= .6f; return u < .55f ? I_SHRUB : I_ROCK;
        }
    }
    switch (cls) {
    case 5: return h > 1250 ? (u < .75f ? I_FIR : I_OAK) : (u < .62f ? I_OAK : (u < .85f ? I_FIR : I_MAQUIS));
    case 6:
        if (h > 850) return u < .93f ? I_FIR : I_ROCK;
        return u < .80f ? I_PINE : (u < .93f ? I_MAQUIS : I_CYPRESS);
    case 16: return u < .55f ? I_OAK : (u < .72f ? I_PLANE : (u < .95f ? I_MAQUIS : I_CYPRESS));
    case 4: sc *= .9f; return u < .58f ? I_MAQUIS : (u < .86f ? I_SHRUB : (u < .94f ? I_OAK : I_ROCK));
    case 2: return u < .74f ? I_SHRUB : (u < .84f ? I_MAQUIS : I_ROCK);
    case 1: return u < .8f ? I_ROCK : I_SHRUB;
    case 3: return u < .5f ? I_SHRUB : (u < .75f ? I_MAQUIS : I_OAK);
    case 7: return u < .4f ? I_OAK : (u < .7f ? I_POPLAR : I_CYPRESS);
    case 11:
        if (sty == 1) { // courts and gardens of Athens
            sc *= .74f;
            return one_of(u, {{.26f, I_CITRUS}, {.18f, I_PLANE}, {.14f, I_PINE}, {.10f, I_CYPRESS}, {.07f, I_OLIVE}, {.05f, I_PALM}, {.12f, I_OLEANDER}, {.08f, I_SHRUB}});
        }
        if (sty == 6 || sty == 8) return one_of(u, {{.24f, I_PLANE}, {.18f, I_OAK}, {.12f, I_POPLAR}, {.12f, I_CYPRESS}, {.12f, I_PINE}, {.12f, I_SHRUB}, {.10f, I_OLEANDER}});
        sc *= .85f;
        return one_of(u, {{.22f, I_CITRUS}, {.17f, I_OLIVE}, {.12f, I_CYPRESS}, {.08f, I_PINE}, {.06f, I_PALM}, {.15f, I_OLEANDER}, {.08f, I_PLANE}, {.12f, I_SHRUB}});
    case 15:
        if (sty == 1) return one_of(u, {{.44f, I_PINE}, {.16f, I_CYPRESS}, {.08f, I_OLIVE}, {.12f, I_PLANE}, {.05f, I_PALM}, {.09f, I_OLEANDER}, {.06f, I_CITRUS}});
        return u < .38f ? I_PINE : (u < .52f ? I_CYPRESS : (u < .64f ? I_OLIVE : (u < .80f ? I_PLANE : (u < .87f ? I_PALM : I_OLEANDER))));
    case 14: return I_REED;
    case 13: return u < .16f ? I_TAMARISK : (u < .55f ? I_SHRUB : I_ROCK);
    default: return u < .4f ? I_POPLAR : (u < .6f ? I_PINE : (u < .75f ? I_CYPRESS : I_SHRUB));
    }
}

// The trees of a street are all of one kind, as the town planted them
static int street_tree(uint32_t street, int sty, float height, float& sc) {
    const float u = (hash(street ^ 0x3b1) >> 8) / 16777216.f;
    int k;
    if (sty == 2 || sty == 3) k = one_of(u, {{.5f, I_TAMARISK}, {.2f, I_PALM}, {.3f, I_OLEANDER}});
    else if (sty == 1) k = one_of(u, {{.40f, I_CITRUS}, {.28f, I_PLANE}, {.12f, I_PALM}, {.07f, I_OLIVE}, {.07f, I_OAK}, {.06f, I_OLEANDER}});
    else k = one_of(u, {{.42f, I_CITRUS}, {.32f, I_PLANE}, {.12f, I_OLEANDER}, {.14f, I_OAK}});
    if (k == I_CITRUS && (height > 420 || sty == 6)) k = I_PLANE;
    if (k == I_OLEANDER && height > 700) k = I_OAK;
    sc = k == I_PLANE ? .46f : (k == I_OLIVE ? .55f : (k == I_OAK ? .5f : (k == I_PALM ? .8f : .78f)));
    return k;
}

bool on_other_road(const std::vector<Edge>& E, int own, V3 q, V3 d, float margin) {
    for (size_t k = 0; k < E.size(); k++) {
        const Edge& o = E[k];
        if (int(k) == own) continue;
        const float wide = o.hw + margin, near = wide + 2.4f;
        for (size_t i = 0; i + 1 < o.p.size(); i++) {
            V3 a = o.p[i], b = o.p[i + 1];
            if (std::min(a.x, b.x) - near > q.x || std::max(a.x, b.x) + near < q.x || std::min(a.z, b.z) - near > q.z || std::max(a.z, b.z) + near < q.z) continue;
            float dx = b.x - a.x, dz = b.z - a.z, l = std::max(dx * dx + dz * dz, 1e-6f);
            for (float s : {-2.2f, 0.f, 2.2f}) {
                float x = q.x + d.x * s - a.x, z = q.z + d.z * s - a.z, t = clampf((x * dx + z * dz) / l, 0, 1);
                if (std::fabs(a.y + (b.y - a.y) * t - q.y) > 3.f) continue; // above or below
                x -= dx * t, z -= dz * t;
                if (x * x + z * z < wide * wide) return true;
            }
        }
    }
    return false;
}

void scatter(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) {
    bool strip = false;
    for (auto& q : core->air)
        if ((q.kind & 15) == 0 && c.ox + (double)c.size > q.x0 - 200 && c.ox < q.x1 + 200 && c.oz + (double)c.size > q.z0 - 200 && c.oz < q.z1 + 200)
            strip = true;
    Terrain T_(core, c.ox - 40, c.oz - 40, c.ox + c.size + 40, c.oz + c.size + 40);
    int sty = T_.style(c.ox + 1.0, c.oz + 1.0);
    auto put = [&](int kind, float x, float z, float yaw, float sc, uint32_t s, float clear) {
        if (x < 0 || z < 0 || x >= c.size || z >= c.size) return;
        float sd = L.bil(L.sd, x, z);
        if (sd < clear) return;
        if (L.bil(L.wsd, x, z) < 1.5f) return;
        if (!lod) {
            int i = (int)(x / L.st + L.m + .5f), j = (int)(z / L.st + L.m + .5f);
            int r = kind == I_SHRUB || kind == I_ROCK || kind == I_REED || kind == I_VINE ? 0 : 1;
            for (int b = -r; b <= r; b++)
                for (int a = -r; a <= r; a++)
                    if (c.solid.size() && c.solid[(j + b) * L.N + i + a]) return;
        }
        int gi = (int)(x / L.st) + L.m, gj = (int)(z / L.st) + L.m;
        if (L.hole[gj * L.N + gi]) return;
        {
            float dk = L.deck[gj * L.N + gi];
            if (dk < 1e8f && L.bil(L.z, x, z) + (kind == I_SHRUB || kind == I_ROCK || kind == I_REED || kind == I_VINE ? 2.5f : 13.f) > dk) return;
        }
        if (strip && core->by_runway(c.ox + (double)x, c.oz + (double)z, kind == I_SHRUB || kind == I_ROCK ? 45 : 110)) return;
        V3 n = L.normal(gi, gj);
        if (n.y < .55f && kind != I_ROCK && kind != I_SHRUB && kind != I_FIR) return;
        V3 p{x, L.bil(L.z, x, z) - .06f * sc, z};
        const bool cushion = kind == I_SHRUB && (sty == 2 || sty == 3 || (sty == 5 && p.y < 500)); // thyme and thorny burnet: low, round, brown in summer (the 2 tells the shader)
        const float wide = sc * (cushion ? .84f : 1.f), high = sc * (.92f + .16f * ((s >> 9 & 15) / 15.f)) * (cushion ? .44f : 1.f);
        add_inst(c, kind, p, yaw, wide, high, wide, ((s >> 4) & 255) / 255.f, ((s >> 12) & 255) / 255.f + (cushion ? 2.f : 0.f), 0, 0);
    };
    // natural cover: one jittered lattice, thinned by class
    const float sp = 5.f;
    int g0 = (int)std::floor(c.ox / (double)sp), g1 = (int)std::floor((c.ox + c.size) / (double)sp), h0 = (int)std::floor(c.oz / (double)sp),
        h1 = (int)std::floor((c.oz + c.size) / (double)sp);
    for (int j = h0; j <= h1; j++)
        for (int i = g0; i <= g1; i++) {
            uint32_t s = hash2(i, j);
            double wx = (i + .12 + .76 * ((s & 1023) / 1023.)) * sp, wz = (j + .12 + .76 * ((s >> 10 & 1023) / 1023.)) * sp;
            float x = (float)(wx - c.ox), z = (float)(wz - c.oz);
            if (x < 0 || z < 0 || x >= c.size || z >= c.size) continue;
            int cl = T_.cls(wx + ((s >> 3 & 15) - 7.5), wz + ((s >> 7 & 15) - 7.5));
            if (cl == 18) cl = (s & 31) == 0 ? 15 : 0;
            static const float D[17] = {0, .22f, .42f, .10f, .82f, .80f, .80f, .012f, 0, 0, 0, .30f, .06f, .012f, .75f, .42f, .74f};
            float d = D[std::min(cl, 16)];
            if (sty == 1 && cl == 11) d = .17f;
            if (sty == 2 || sty == 3) d = cl == 11 ? .045f : (cl == 15 ? .16f : (cl == 7 ? .02f : (cl == 5 || cl == 6 || cl == 16 ? .45f : (cl == 3 ? .46f : (cl == 2 ? .60f : (cl == 4 ? .85f : d))))));
            if (const int on = L.covered(x, z); on >= 14) {
                if (on != 17 && on != 19) continue; // squares and sports grounds
                if (on == 17 && cl != 15) d *= .5f;
            }
            float cl2 = vnoise(wx * .021, wz * .021, 7);
            if (cl != 11 && cl != 15) d *= clampf(1 + .55f * cl2, .3f, 1.25f);
            d *= core->veg;
            uint32_t q = hash(s ^ 0x1234567);
            float u = (q >> 8) / 16777216.f;
            if (core->rocks.in(wx, wz)) { // the roads of Meteora are open to the view
                const float sd = L.bil(L.sd, x, z);
                if (sd < 45) d *= .06f + .5f * std::max(sd, 0.f) / 45;
            }
            if (core->rocks.bare(wx, wz)) d *= .12f; // on the rocks of Meteora only here and there a bush
            if (u > d) continue;
            if (lod && (hash(s ^ 77) & 255) > 170) continue;
            float h = L.bil(L.dem, x, z), sc;
            int kind = pick(cl, h, sty, s, sc);
            if (kind == I_PALM && (h > 250 || sty == 6 || sty == 8)) kind = I_PLANE;
            if (cl == 11 && sty != 2 && sty != 3 && c.solid.size() && L.houses.distance(x, z, 2.2f) < 2.f) continue; // no crowns inside of houses
            if (h > 620 && (kind == I_CITRUS || kind == I_OLIVE || kind == I_OLEANDER)) kind = h > 950 && (s & 64) ? I_FIR : I_OAK;
            if (lod && (kind == I_SHRUB || kind == I_ROCK || kind == I_REED || kind == I_OLEANDER)) continue;
            bool low = kind == I_SHRUB || kind == I_ROCK || kind == I_REED || kind == I_OLEANDER;
            put(kind, x, z, (s >> 20) * .0015f, lod ? sc * 1.12f : sc, s, low ? 1.6f : (cl == 11 ? 2.0f : 3.6f));
        }
    // planted rows: olives, fruit, vines
    auto rows = [&](int cls, int kind, float a, float b, float keep) {
        const int B = 128;
        for (int bj = (int)std::floor(c.oz / (double)B) - 1; bj <= (c.oz + c.size) / B + 1; bj++)
            for (int bi = (int)std::floor(c.ox / (double)B) - 1; bi <= (c.ox + c.size) / B + 1; bi++) {
                double bx = (bi + .5) * B, bz = (bj + .5) * B;
                bool any = false;
                for (int k = 0; k < 25 && !any; k++)
                    if (T_.cls(bx + (k % 5 - 2) * 26, bz + (k / 5 - 2) * 26) == cls) any = true;
                if (!any) continue;
                uint32_t bs = hash2(bi * 3 + cls, bj);
                float ang;
                {
                    double e = 24;
                    float gx = T_.dem(bx + e, bz) - T_.dem(bx - e, bz), gz = T_.dem(bx, bz + e) - T_.dem(bx, bz - e);
                    ang = std::hypot(gx, gz) > 2.f ? std::atan2(gx, -gz) : (bs & 255) / 255.f * 3.14f;
                }
                float cs = std::cos(ang), sn = std::sin(ang);
                int na = (int)(B * .75f / a), nb = (int)(B * .75f / b);
                for (int q = -nb; q <= nb; q++)
                    for (int p = -na; p <= na; p++) {
                        uint32_t s = hash2(p * 131 + bi * 7177, q * 137 + bj * 9176);
                        float ja = ((s & 255) / 255.f - .5f), jb = ((s >> 8 & 255) / 255.f - .5f);
                        float jt = kind == I_VINE ? .05f : .22f;
                        float u = (p + ja * jt) * a, v = (q + jb * jt) * b;
                        double wx = bx + cs * u - sn * v, wz = bz + sn * u + cs * v;
                        if (std::floor(wx / B) != bi || std::floor(wz / B) != bj) continue;
                        if (T_.cls(wx, wz) != cls) continue;
                        if ((hash(s) & 255) > keep * 255 * std::min(1.f, .35f + .65f * core->veg)) continue;
                        float sc = .82f + .4f * ((s >> 16 & 255) / 255.f);
                        put(kind, (float)(wx - c.ox), (float)(wz - c.oz), kind == I_VINE ? -ang : (s >> 18) * .001f, kind == I_VINE ? 1.f : sc, s,
                            kind == I_VINE ? 1.5f : 3.f);
                    }
            }
    };
    if (sty == 2 || sty == 3) { // a few fields with olives, the wind keeps them low
        rows(8, I_OLIVE, 8.5f, 8.5f, sty == 3 ? .5f : .16f);
        rows(10, I_CITRUS, 4.8f, 5.6f, .5f);
    } else {
        rows(8, I_OLIVE, 7.2f, 7.2f, lod ? .8f : .93f);
        rows(10, I_CITRUS, 4.8f, 5.6f, lod ? .6f : .96f);
    }
    if (!lod) rows(9, I_VINE, 4.f, 2.5f, .97f);
    if (lod) return;
    // street trees, parked cars, shrines
    for (auto& e : E) {
        if (e.fl & (F_BRIDGE | F_TUNNEL)) continue;
        float w = e.sides ? e.pave : 0;
        size_t n = e.p.size();
        (void)n;
        uint32_t es = hash(e.id ^ 0xabc);
        if (w >= 1.4f && e.len_ > 20) {
            const uint32_t street = core->ename.size() > e.id && core->ename[e.id] != 0xffffffffu ? core->ename[e.id] * 2654435761u : es; // all pieces of a street alike
            bool tr = (hash(street) & 15) < (sty == 2 || sty == 3 ? 1u : (sty == 1 ? (e.cls <= TERTIARY ? 13u : 9u) : (e.cls <= TERTIARY ? 10u : 4u)));
            float grown = 1;
            int kd0 = street_tree(street, sty, e.p.front().y, grown);
            if (sty == 1 && e.cls == RESID && kd0 != I_CITRUS && (hash(street ^ 0x51) & 3) < (kd0 == I_PLANE ? 4u : 2u)) kd0 = I_CITRUS, grown = .78f; // the bitter oranges of Athens
            for (int side = -1; side <= 1; side += 2) {
                size_t i = 0;
                bool pk = parking(e) & (side > 0 ? 1 : 2);
                for (float s = 9; s < e.len_ - 9; s += 5.4f) {
                    while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
                    V3 a = e.p[i], b = e.p[i + 1];
                    float l = std::max(e.s[i + 1] - e.s[i], 1e-3f), t = (s - e.s[i]) / l;
                    V3 d{(b.x - a.x) / l, 0, (b.z - a.z) / l}, nn{-d.z, 0, d.x};
                    V3 p = a + (b - a) * t;
                    uint32_t h = hash(es + (uint32_t)(s * 3) + side + 9);
                    if (tr && (h & 1)) {
                        V3 q = p + nn * (side * (e.hw + .75f));
                        if ((e.sides & (side > 0 ? 1 : 2)) && e.pave > 1.15f && q.x >= 0 && q.z >= 0 && q.x < c.size && q.z < c.size && L.bil(L.sd, q.x, q.z) > .55f && L.bil(L.jn, q.x, q.z) < .2f && L.bil(L.side, q.x, q.z) > .9f && !L.under(q.x, q.z, L.bil(L.z, q.x, q.z), 7) && L.houses.distance(q.x, q.z, 2.f) > (e.pave > 2.2f ? 1.5f : .8f)) {
                            const float sc = grown * (.85f + .35f * ((h >> 8 & 15) / 15.f));
                            q.y = L.bil(L.z, q.x, q.z) + .1f;
                            // cut by the town: slender, the crown begins above the roofs of the cars
                            const float wide = sc * (kd0 == I_PLANE ? 1.08f : (kd0 == I_OAK ? 1.15f : (kd0 == I_CITRUS ? .95f : 1.f))), tall = sc * (kd0 == I_PLANE ? 1.75f : (kd0 == I_OAK ? 1.65f : (kd0 == I_CITRUS ? 1.45f : (kd0 == I_OLIVE ? 1.35f : 1.f))));
                            add_inst(c, kd0, q, h * .001f, wide, tall, wide, kd0 == I_PLANE ? ((h >> 4 & 255) * 2 + .5f) / 997.f : ((h >> 4) & 255) / 255.f, .5f); // the plane with the high crown, see VegetationSystem::variant
                        }
                    }
                    // into a narrow street one has to turn first
                    float room = e.hw * 2 - ((parking(e) == 3) ? 3.9f : 1.95f), away = room < 3.4f ? 18.f : 15.f;
                    if (pk && room > 2.55f && (h >> 12 & 7) == 6 && (h >> 20 & 3) == 0) { // rubbish: green for everything, blue for paper and glass
                        for (int k = 0; k < 2; k++) {
                            V3 q = p + nn * (side * (e.hw - .68f)) + d * (k * 1.62f - .8f);
                            if (q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size || L.bil(L.jn, q.x, q.z) > .02f || std::fabs(L.bil(L.sd, q.x, q.z) + .7f) > .5f) continue;
                            q.y = L.bil(L.z, q.x, q.z);
                            bool blue = k == 1 && (h >> 22 & 1);
                            float turn = ((h >> (24 + k * 3) & 7) - 3.5f) * .03f;
                            add_inst(c, I_BIN, q, std::atan2(-nn.x * side, -nn.z * side) + turn, 1, 1, 1, blue ? .012f : .016f, blue ? .060f : .105f, blue ? .230f : .040f);
                        }
                    }
                    if (pk && room > 2.55f && (h >> 12 & 7) < (sty == 1 ? 7u : 5u) && s > away && s < e.len_ - away) {
                        V3 q = p + nn * (side * (e.hw - .98f));
                        if (q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size || L.bil(L.jn, q.x, q.z) > .02f) continue;
                        if (std::fabs(L.bil(L.sd, q.x, q.z) + 1.f) > .5f) continue;
                        if (on_other_road(E, int(&e - E.data()), {q.x, p.y, q.z}, d, .9f)) continue;
                        bool back = (e.fl & F_ONEWAY) ? bool(e.fl & F_REVERSE) : side < 0;
                        parked_car(c, L, q, d * (back ? -1.f : 1.f), h);
                    }
                }
            }
            const V3 way = e.p.back() - e.p.front();
            if (e.median >= 2 && (way.x > 0 || (way.x == 0 && way.z > 0)) == !(e.fl & F_REVERSE)) { // plants in the median, from one of the two carriageways
                const float inner = e.fl & F_REVERSE ? 1.f : -1.f;
                const uint32_t kinds = hash(street ^ 0x77);
                const bool trees = e.median == 3 || (kinds & 3) == 0, bushes = (kinds >> 2 & 3) != 0;
                size_t i = 0;
                int number = 0;
                for (float s = 6; s < e.len_ - 6; s += 3.2f, number++) {
                    while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
                    const V3 a = e.p[i], b = e.p[i + 1];
                    const float l = std::max(e.s[i + 1] - e.s[i], 1e-3f), t = (s - e.s[i]) / l;
                    const V3 nn{-(b.z - a.z) / l, 0, (b.x - a.x) / l}, p = a + (b - a) * t;
                    float gap = 0;
                    for (float w = .4f; w < 13; w += .4f) {
                        const V3 q = p + nn * (inner * (e.hw + w));
                        if (q.x < -14 || q.z < -14 || q.x > c.size + 14 || q.z > c.size + 14) break;
                        if (L.bil(L.sd, q.x, q.z) >= 0) continue;
                        gap = w;
                        break;
                    }
                    if (gap < 1.5f) continue;
                    V3 q = p + nn * (inner * (e.hw + gap * .5f));
                    const uint32_t h = hash(es + (uint32_t)number * 977u);
                    if (q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size || L.bil(L.jn, q.x, q.z) > .15f || L.bil(L.side, q.x, q.z) < .9f) continue;
                    q.y = L.bil(L.z, q.x, q.z) + .06f;
                    const bool tall = trees && number % 3 == 0 && !L.under(q.x, q.z, q.y, 9);
                    if (!tall && (!bushes || (h & 7) == 0 || L.under(q.x, q.z, q.y, 3))) continue;
                    static const int TREES[4] = {I_PLANE, I_PINE, I_PALM, I_CYPRESS};
                    int kd = tall ? (sty == 2 || sty == 3 || (sty == 1 && (kinds >> 5 & 7) < 5) ? I_PALM : TREES[kinds >> 5 & 3]) : I_OLEANDER;
                    if (kd == I_PALM && (q.y > 250 || sty == 6 || sty == 8)) kd = I_PLANE;
                    const float sc = (tall ? (kd == I_PLANE ? .5f : .62f) : .62f) * (.85f + .3f * (h >> 8 & 15) / 15.f);
                    add_inst(c, kd, q, h * .001f, sc, sc, sc, (h >> 4 & 255) / 255.f, .5f);
                }
            }
        } else if (!(e.fl & F_URBAN) && e.cls >= PRIMARY && e.cls <= TERTIARY && e.len_ > 300 && (es & 3) == 0) {
            float s = e.len_ * .5f;
            size_t i = 0;
            while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
            V3 a = e.p[i], b = e.p[i + 1];
            float l = std::max(e.s[i + 1] - e.s[i], 1e-3f);
            V3 nn{-(b.z - a.z) / l, 0, (b.x - a.x) / l};
            V3 q = a + nn * (e.hw + 2.4f);
            if (q.x >= 0 && q.z >= 0 && q.x < c.size && q.z < c.size && L.bil(L.sd, q.x, q.z) > 1.8f) {
                q.y = L.bil(L.z, q.x, q.z);
                add_inst(c, I_CROSS, q, std::atan2(-nn.x, -nn.z), 1, 1, 1);
            }
        }
    }
}

int near_edge(const std::vector<Edge>& E, float x, float z, float& d, V3& dir, float& lat, int maxc) {
    int r = -1;
    d = 1e9;
    for (int k = 0; k < (int)E.size(); k++) {
        const Edge& e = E[k];
        if (e.cls > maxc || x < e.x0 - 30 || x > e.x1 + 30 || z < e.z0 - 30 || z > e.z1 + 30) continue;
        for (size_t i = 0; i + 1 < e.p.size(); i++) {
            V3 a = e.p[i], b = e.p[i + 1];
            float dx = b.x - a.x, dz = b.z - a.z, l = dx * dx + dz * dz;
            if (l < 1e-6f) continue;
            float t = clampf(((x - a.x) * dx + (z - a.z) * dz) / l, 0, 1);
            float w = std::hypot(x - a.x - dx * t, z - a.z - dz * t);
            if (w < d) {
                d = w;
                r = k;
                l = std::sqrt(l);
                dir = {dx / l, 0, dz / l};
                lat = dx * (z - a.z) - dz * (x - a.x) >= 0 ? w : -w;
            }
        }
    }
    return r;
}

void points(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) {
    int a = (int)std::floor((double)c.ox / T) - I0, b = (int)std::floor((double)c.oz / T) - J0;
    TileP t = core->tile(a, b, 8);
    if (!t || !t->pts) return;
    const PtTile& P = *t->pts;
    float tx = (float)((a + I0) * T - c.ox), tz = (float)((b + J0) * T - c.oz);
    if (!lod) // squares whose trees nobody has mapped: some in the shade of rows, as in every village
        for (const Lat::Ground& g : L.grounds) {
            if (g.kind < 14 || g.kind > 16 || g.area < 250 || g.area > 30000 || g.x1 < 0 || g.z1 < 0 || g.x0 > c.size || g.z0 > c.size) continue;
            int mapped = 0;
            for (uint32_t k = 0; k < P.n && mapped < 3; k++) {
                const float x = tx + P.x[k] * .05f, z = tz + P.z[k] * .05f;
                if (P.kind[k] == P_TREE && x > g.x0 - 4 && x < g.x1 + 4 && z > g.z0 - 4 && z < g.z1 + 4) mapped++;
            }
            if (mapped >= 3) continue;
            const uint32_t seed = hash2((int)std::floor(c.ox + g.x0 + .5f), (int)std::floor(c.oz + g.z0 + .5f));
            const float share = .12f + .3f * ((seed >> 4 & 15) / 15.f), step = 7.5f;
            float grown = 1;
            const int kind = street_tree(seed, t->style, L.bil(L.z, clampf((g.x0 + g.x1) * .5f, 0, (float)c.size), clampf((g.z0 + g.z1) * .5f, 0, (float)c.size)), grown);
            for (int j = 0; j * step < g.z1 - g.z0; j++)
                for (int i = 0; i * step < g.x1 - g.x0; i++) {
                    const V3 q{g.x0 + (i + .5f) * step, 0, g.z0 + (j + .5f) * step};
                    const uint32_t h = hash(seed + (uint32_t)(i * 131 + j * 7919));
                    if ((h & 255) / 255.f > share || q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size) continue;
                    bool in = true;
                    for (int o = 0; o < 4; o++) in = in && L.covered(q.x + (o & 1 ? 2.4f : -2.4f), q.z + (o & 2 ? 2.4f : -2.4f)) == g.kind;
                    if (!in || L.bil(L.sd, q.x, q.z) < 1.5f || L.houses.distance(q.x, q.z, 3) < 2.6f || core->on_site(c.ox + (double)q.x, c.oz + (double)q.z, 3)) continue;
                    const float sc = grown * (kind == I_PLANE ? 1.35f : 1.f) * (.85f + .35f * (h >> 8 & 15) / 15.f);
                    add_inst(c, kind, {q.x, L.bil(L.z, q.x, q.z) + .1f, q.z}, h * .001f, sc, sc, sc, (h >> 12 & 255) / 255.f, .5f);
                }
        }
    std::set<std::pair<int, int>> used; // wall and place on it: every sign has its own
    // Is there room for a post of this height? Not on a road, in a house or through a bridge
    auto room = [&](V3 q, float away, float height) {
        if (q.x < -14 || q.z < -14 || q.x > c.size + 14 || q.z > c.size + 14) return false;
        return L.bil(L.sd, q.x, q.z) >= away && L.bil(L.side, q.x, q.z) > .9f && L.houses.distance(q.x, q.z, .3f) > .16f && !L.under(q.x, q.z, L.bil(L.z, q.x, q.z), height);
    };
    // The next free place beside the one where it should stand: first away from the road, then along it
    auto settle = [&](V3& q, V3 out, V3 along, float away, float height) {
        static const float O[8] = {0, .5f, -.25f, 1.1f, 1.8f, 2.6f, 3.4f, 4.4f}, S[9] = {0, 1.5f, 3, 4.5f, 6, 8, 10, 12, -1.5f};
        for (float s : S)
            for (float o : O) {
                V3 v = q + out * o + along * s;
                if (!room(v, away, height)) continue;
                q = v;
                return true;
            }
        return false;
    };
    for (uint32_t k = 0; k < P.n; k++) {
        float x = tx + P.x[k] * .05f, z = tz + P.z[k] * .05f;
        if (x < 0 || z < 0 || x >= c.size || z >= c.size) continue;
        int kd = P.kind[k];
        if (lod && kd != P_TOWER && kd != P_WIND && kd != P_LIGHTH) continue;
        float y = L.bil(L.z, x, z);
        V3 p{x, y, z};
        uint32_t s = hash2((int)(x * 7), (int)(z * 7));
        float d, lat;
        V3 dir;
        float hd = P.par[k] * (6.2831853f / 256);
        if (kd == P_TREE) {
            if (!room(p, .4f, 9)) continue;
            float sc = .75f + .5f * (s & 255) / 255.f, grown = 1;
            static const int KIND[14] = {0, I_PINE, I_PLANE, I_PALM, I_OLIVE, I_CYPRESS, I_CITRUS, I_PLANE, I_POPLAR, I_POPLAR, I_OLEANDER, I_TAMARISK, I_OAK, I_FIR};
            int q = P.par[k] < 14 ? KIND[P.par[k]] : 0;
            if (!q) q = street_tree(hash2((int)std::floor((c.ox + (double)x) / 90), (int)std::floor((c.oz + (double)z) / 90)), t->style, y, grown), sc *= grown; // unknown: neighbours are of one kind
            else if (P.par[k] == 7) sc *= .62f;
            else if (P.par[k] == 2) sc *= .8f;
            else if (P.par[k] == 4) sc *= t->style == 1 ? .62f : .85f;
            add_inst(c, q, p, s * .001f, sc, sc, sc, (s >> 8 & 255) / 255.f, .5f);
            continue;
        }
        if (kd == P_WIND) {
            add_inst(c, I_WIND, p, .6f, 1, 1, 1);
            continue;
        }
        if (kd == P_LIGHTH) {
            add_inst(c, I_LIGHTHOUSE, p, hd, 1, 1, 1);
            continue;
        }
        if (kd == P_SHRINE) {
            int e = near_edge(E, x, z, d, dir, lat, TRACK);
            if (!room(p, .8f, 2.5f)) continue;
            float sg = lat >= 0 ? 1.f : -1.f;
            add_inst(c, I_CROSS, p, e >= 0 ? std::atan2(dir.z * sg, -dir.x * sg) : hd, 1, 1, 1);
            continue;
        }
        if (kd == P_VIEW || kd == P_AIR) continue;
        if (kd == P_TOLL) {
            int e = -1;
            float best = 3;
            for (int i = 0; i < (int)E.size(); i++) {
                if (!(E[i].fl & F_TOLL)) continue;
                std::vector<Edge> one{E[i]};
                if (near_edge(one, x, z, d, dir, lat, RUNWAY) >= 0 && d < best) best = d, e = i;
            }
            if (e >= 0 && !(E[e].fl & (F_BRIDGE | F_TUNNEL))) toll_station(c, L, E, e, p, {std::sin(hd), 0, std::cos(hd)});
            continue;
        }
        if (kd == P_PARK && !room(p, .5f, 3)) { // the sign stands at the border of the area
            V3 best = p;
            float reach = 1e9f;
            for (int i = 0; i < 24; i++)
                for (float o = 3; o < std::min(reach, 60.f); o += 1.5f) {
                    V3 v{x + std::cos(i * .2618f) * o, 0, z + std::sin(i * .2618f) * o};
                    if (!room(v, .5f, 3)) continue;
                    best = v;
                    reach = o;
                }
            if (reach > 60 || best.x < 0 || best.z < 0 || best.x >= c.size || best.z >= c.size) continue;
            best.y = L.bil(L.z, best.x, best.z);
            p = best;
            x = p.x;
            z = p.z;
        }
        if (kd == P_TOWER) {
            int e = near_edge(E, x, z, d, dir, lat, TRACK);
            if (e >= 0 && d < E[e].hw + 3) continue;
            add_inst(c, I_PYLON, p, hd, 1, 1, 1);
            continue;
        }
        if (kd == P_SIGNAL || kd == P_STOP || kd == P_YIELD || kd == P_CROSS) {
            int e = near_edge(E, x, z, d, dir, lat, SERVICE);
            if (e < 0 || d > 6) continue;
            const Edge& g = E[e];
            if (g.fl & (F_BRIDGE | F_TUNNEL)) continue;
            bool one = g.fl & F_ONEWAY, rev = g.fl & F_REVERSE;
            V3 n{-dir.z, 0, dir.x};
            V3 ctr = p - n * lat;
            auto line = [&](V3 o, V3 u, V3 w, float hl, float hw2) {
                V3 q[4] = {o - u * hl - w * hw2, o - u * hl + w * hw2, o + u * hl + w * hw2, o + u * hl - w * hw2};
                static const uint8_t W[4] = {235, 235, 230, 255};
                lay(c.mark, L, q[0], q[1], q[2], q[3], W, 0, 0, 1, 1);
            };
            if (kd == P_CROSS) {
                if (g.cls >= SERVICE || g.hw < 2.2f) continue;
                float w = g.hw - .25f;
                int m = (int)(w * 2 / .95f);
                for (int i = 0; i < m; i++) {
                    float o = -w + (i + .5f) * 2 * w / m;
                    line(ctr + n * o, dir, n, 1.5f, .24f);
                }
                continue;
            }
            // find the junction ahead to orient the control
            for (int sg = -1; sg <= 1; sg += 2) {
                if (one && (sg > 0) == rev) continue;
                V3 f = dir * (float)sg, r = n * (float)sg;
                float jn = 0;
                for (float q = 0; q < 26; q += 2) {
                    V3 v = ctr + f * q;
                    if (v.x > -14 && v.z > -14 && v.x < c.size + 14 && v.z < c.size + 14) jn = std::max(jn, L.bil(L.jn, v.x, v.z));
                }
                if (jn < .3f && !(kd == P_SIGNAL && !one)) continue;
                if (jn < .3f) continue;
                float back = 0;
                V3 o = ctr;
                while (back < 24 && o.x > -14 && o.z > -14 && o.x < c.size + 14 && o.z < c.size + 14 && L.bil(L.jn, o.x, o.z) > .05f) {
                    back += 1;
                    o = o - f;
                }
                const LanePlan plan = lane_plan(g);
                const float left = plan.n[0] + plan.n[1] ? (sg > 0 ? plan.middle : -plan.middle) : 0, right = sg > 0 ? g.hw - (parking(g) & 1 ? 1.95f : 0) : g.hw - (parking(g) & 2 ? 1.95f : 0), from = one ? -(sg > 0 ? g.hw - (parking(g) & 2 ? 1.95f : 0) : g.hw - (parking(g) & 1 ? 1.95f : 0)) : left;
                V3 mid = o + r * ((from + right) * .5f);
                if (kd != P_YIELD && right - from > 1) line(mid, f, r, .2f, (right - from) * .5f - .15f);
                V3 pole = o + r * (g.hw + .55f);
                bool stands = settle(pole, r, f * -1.f, .25f, kd == P_SIGNAL ? 4.2f : 2.8f);
                if (!stands && one) { // on the left side of a one-way street
                    pole = o - r * (g.hw + .55f);
                    stands = settle(pole, r * -1.f, f * -1.f, .25f, kd == P_SIGNAL ? 4.2f : 2.8f);
                }
                pole.y = L.bil(L.z, pole.x, pole.z) + L.bil(c.raise, clampf(pole.x, -14, c.size + 14.f), clampf(pole.z, -14, c.size + 14.f));
                float yaw = std::atan2(f.x, f.z);
                if (stands) add_inst(c, kd == P_SIGNAL ? I_SIGNAL : (kd == P_STOP ? I_STOP : I_YIELD), pole, yaw, 1, 1, 1, std::fabs(f.z) > std::fabs(f.x) ? 1.f : 0.f, 0, 0, 0);
                if (kd == P_SIGNAL) {
                    bool ns = std::fabs(f.z) > std::fabs(f.x);
                    c.sig.insert(c.sig.end(), {o.x, o.y, o.z, f.x, f.z, ns ? 1.f : 0.f, pole.x, pole.z});
                }
            }
            continue;
        }
        if (kd == P_BUS) {
            int e = near_edge(E, x, z, d, dir, lat, SERVICE);
            if (e < 0 || d > 14) continue;
            float sg = lat >= 0 ? 1.f : -1.f;
            V3 n{-dir.z, 0, dir.x};
            V3 q = p + n * (sg * (E[e].hw + 1.5f) - lat), at = q;
            bool stands = false;
            for (float s : {0.f, 4.f, -4.f, 8.f, -8.f, 13.f, -13.f}) { // the shelter is 3.4 m long
                for (float o : {0.f, .6f, 1.3f, 2.2f}) {
                    at = q + dir * s + n * (sg * o);
                    stands = true;
                    for (float l : {-1.7f, 0.f, 1.7f}) stands = stands && room(at + dir * l, .75f, 3) && room(at + dir * l + n * (sg * .8f), .75f, 3);
                    if (stands) break;
                }
                if (stands) break;
            }
            q = at;
            if (!stands || q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size) continue;
            q.y = L.bil(L.z, q.x, q.z) + L.bil(c.raise, q.x, q.z);
            add_inst(c, I_BUS, q, std::atan2(n.x * sg, n.z * sg), 1, 1, 1);
            continue;
        }
        if (kd == P_TOWN || kd == P_DIR || kd == P_SPEED || kd == P_CURVE || kd == P_KM) {
            V3 f{std::sin(hd), 0, std::cos(hd)};
            V3 r{-f.z, 0, f.x};
            int e = near_edge(E, x, z, d, dir, lat, SERVICE);
            float hw = e >= 0 && d < 5 ? E[e].hw : 3;
            V3 q = p + r * (hw + (kd == P_DIR ? 2.4f : 1.3f));
            if (!settle(q, r, f * -1.f, kd == P_DIR ? 1.3f : .4f, 3) || q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size) continue;
            q.y = L.bil(L.z, q.x, q.z);
            float yaw = std::atan2(f.x, f.z);
            if (kd == P_SPEED)
                add_inst(c, I_LIMIT, q, yaw, 1, 1, 1, (float)P.name[k]);
            else if (kd == P_CURVE)
                add_inst(c, I_CURVE, q, yaw, 1, 1, 1, (float)P.name[k]);
            else if (kd == P_KM)
                add_inst(c, I_KMPOST, q, yaw, 1, 1, 1);
            else
                c.labs.push_back({q, yaw, P.name[k], kd});
            continue;
        }
        if (kd == P_BENCH) {
            if (!room(p, .9f, 1)) {
                int e = near_edge(E, x, z, d, dir, lat, SERVICE);
                if (e < 0) continue;
                float sg = lat >= 0 ? 1.f : -1.f;
                V3 n{-dir.z, 0, dir.x};
                p = p + n * (sg * (E[e].hw + 1.35f) - lat);
                if (p.x < 0 || p.z < 0 || p.x >= c.size || p.z >= c.size || !room(p, .9f, 1)) continue;
                p.y = L.bil(L.z, p.x, p.z);
                hd = std::atan2(n.x * sg, n.z * sg) + 3.14159f;
                x = p.x;
                z = p.z;
            }
            add_inst(c, I_BENCH, p + V3{0, L.bil(c.raise, x, z), 0}, hd, 1, 1, 1);
            continue;
        }
        if (kd == P_KIOSK) { // the "periptero" stands on the pavement or on a square
            auto free = [&](V3 q) {
                if (q.x < 3 || q.z < 3 || q.x >= c.size - 3 || q.z >= c.size - 3) return false;
                for (int k = 0; k < 9; k++) {
                    if (!room(q + V3{(k % 3 - 1) * 1.4f, 0, (k / 3 - 1) * 1.4f}, .35f, 3.5f)) return false;
                }
                return true;
            };
            int e = near_edge(E, x, z, d, dir, lat, SERVICE);
            if (e < 0 || d > 60) continue;
            float sg = lat >= 0 ? 1.f : -1.f;
            V3 n{-dir.z, 0, dir.x}, q = p;
            if (!free(q)) q = p + n * (sg * (E[e].hw + 2.3f) - lat);
            if (!free(q)) continue;
            q.y = L.bil(L.z, q.x, q.z) + L.bil(c.raise, q.x, q.z);
            add_inst(c, I_KIOSK, q, std::atan2(-n.x * sg, -n.z * sg), 1, 1, 1);
            continue;
        }
        if (kd == P_LAMP || kd == P_POLE) continue;
        int e = near_edge(E, x, z, d, dir, lat, SERVICE);
        float yaw = 0;
        if (e >= 0) {
            float sg = lat >= 0 ? 1.f : -1.f;
            V3 n{-dir.z * sg, 0, dir.x * sg};
            yaw = std::atan2(-n.x, -n.z);
            if (kd >= P_HOTEL && kd <= P_WORK && d < 45) { // name goes on the wall that faces the street
                V3 a0 = p - n * (d - E[e].hw * .5f), b0 = p + n * 14.f;
                float best = 1e9f, along = 0, near = 14;
                const Cell2::Front* found = nullptr;
                for (const Cell2::Front& f : c.fronts) {
                    float sx = f.b.x - f.a.x, sz = f.b.y - f.a.y, l = std::hypot(sx, sz);
                    if (l < 2.2f || f.style == 10 || f.style == 11 || (sz * n.x - sx * n.z) / l > -.3f) continue; // must look to the road
                    float rx = b0.x - a0.x, rz = b0.z - a0.z, D = rx * sz - rz * sx;
                    if (std::fabs(D) > 1e-5f) {
                        float t2 = ((f.a.x - a0.x) * sz - (f.a.y - a0.z) * sx) / D, u = ((f.a.x - a0.x) * rz - (f.a.y - a0.z) * rx) / D;
                        if (t2 >= 0 && t2 <= 1 && u > 0 && u < 1 && t2 < best) {
                            best = t2;
                            along = u;
                            found = &f;
                        }
                    }
                    if (best > 1) { // else the nearest one
                        float u = clampf(((x - f.a.x) * sx + (z - f.a.y) * sz) / (l * l), 0, 1), w = std::hypot(x - f.a.x - sx * u, z - f.a.y - sz * u);
                        if (w < near) {
                            near = w;
                            along = u;
                            found = &f;
                        }
                    }
                }
                if (!found) continue;
                const Cell2::Front& f = *found;
                float sx = f.b.x - f.a.x, sz = f.b.y - f.a.y, l = std::hypot(sx, sz);
                int bays = std::max(1, (int)std::floor(l / (f.shop ? 3.9f : 4.6f) + .5f)), bay = std::min((int)(along * bays), bays - 1), entrance = f.shop && bays > 1 && (f.style == 1 || f.style == 5) ? f.number % bays : -1;
                for (int k2 = 0, t2 = bay; k2 < 7; k2++, t2 = bay + (k2 & 1 ? (k2 + 1) / 2 : -(k2 / 2))) { // the next free place
                    if (t2 < 0 || t2 >= bays || t2 == entrance || !used.insert({(int)(found - c.fronts.data()), t2}).second) continue;
                    float u = (t2 + .5f) / bays;
                    V3 wn{sz / l, 0, -sx / l}, q{f.a.x + sx * u + wn.x * (f.shop ? .15f : .11f), f.ground + (f.shop ? 2.995f : 2.50f), f.a.y + sz * u + wn.z * (f.shop ? .15f : .11f)};
                    c.labs.push_back({q, std::atan2(wn.x, wn.z), P.name[k], kd, f.shop ? l / bays - .06f : 0.f});
                    break;
                }
                continue;
            }
            if (kd == P_FUEL) { // is there room for the roof between the road and the houses? if not, only the prices stand at the road
                const Station* place = nullptr;
                for (const Station& o : L.stations)
                    if (o.point == k && o.tile == b * NI + a) place = &o;
                V3 q = p;
                float s0 = std::sin(yaw), c0 = std::cos(yaw), away = 0;
                if (place) {
                    q = place->q;
                    away = place->away;
                }
                if (!place) { // beside the road
                    q = p - n * (d - E[e].hw - 1.7f);
                    V3 n2 = n * -1.f;
                    if (!settle(q, n, V3{-n2.z, 0, n2.x}, .9f, 6) || q.x < 0 || q.z < 0 || q.x >= c.size || q.z >= c.size) continue;
                    kd = 90; // only the sign
                }
                q.y = L.bil(L.z, q.x, q.z);
                if (kd == P_FUEL) // no trees and parked cars before the pumps
                    for (auto& [kind, group] : c.inst) {
                        if (kind != I_PARKED && kind != 30 && kind != 31 && kind != I_BIN && kind != I_BENCH && kind != I_BUS && kind != I_KIOSK && (kind < I_OLIVE || kind >= I_BOX)) continue;
                        std::vector<float> keep;
                        for (size_t i = 0; i + 15 < group.t.size(); i += 16) {
                            float wx = group.t[i + 3] - q.x, wz = group.t[i + 11] - q.z, lx = wx * c0 - wz * s0, lz = wx * s0 + wz * c0;
                            if (std::fabs(lx) > 10 || lz < -6 || lz > away + 1.5f) keep.insert(keep.end(), group.t.begin() + (std::ptrdiff_t)i, group.t.begin() + (std::ptrdiff_t)i + 16);
                        }
                        group.t.swap(keep);
                    }
                c.labs.push_back({q, yaw, P.name[k], kd});
                continue;
            }
        } else if (kd >= P_HOTEL && kd <= P_WORK)
            continue;
        c.labs.push_back({p, yaw, P.name[k], kd});
    }
}

void find_stations(const Core* core, Lat& L, const std::vector<Edge>& E, int size) { // before the heights of the ground are known
    L.stations.clear();
    int margin = 24, a0 = (int)std::floor((L.ox - margin) / (double)T) - I0, a1 = (int)std::floor((L.ox + size + margin) / (double)T) - I0, b0 = (int)std::floor((L.oz - margin) / (double)T) - J0, b1 = (int)std::floor((L.oz + size + margin) / (double)T) - J0;
    for (int b = b0; b <= b1; b++)
        for (int a = a0; a <= a1; a++) {
            TileP t = core->tile(a, b, 8);
            if (!t || !t->pts) continue;
            const PtTile& P = *t->pts;
            float tx = (float)((a + I0) * T - L.ox), tz = (float)((b + J0) * T - L.oz);
            for (uint32_t k = 0; k < P.n; k++) {
                if (P.kind[k] != P_FUEL) continue;
                float x = tx + P.x[k] * .05f, z = tz + P.z[k] * .05f, d, lat;
                if (x < -margin || z < -margin || x > size + margin || z > size + margin) continue;
                V3 dir, p{x, 0, z};
                int e = near_edge(E, x, z, d, dir, lat, SERVICE);
                if (e < 0 || d < E[e].hw + 4.5f) continue;
                float sg = lat >= 0 ? 1.f : -1.f, away = E[e].hw + 6.2f;
                V3 n{-dir.z * sg, 0, dir.x * sg}, q = p - n * (d - away);
                if (d < away || d > away + 45) q = p;
                float cx = std::floor(x / 256) * 256, cz = std::floor(z / 256) * 256; // it belongs to one square
                if (q.x < cx + 8 || q.z < cz + 8 || q.x > cx + 248 || q.z > cz + 248) continue;
                Station s{k, b * NI + a, e, q, n, std::atan2(-n.x, -n.z), away};
                float c0 = std::cos(s.yaw), s0 = std::sin(s.yaw), lo = 1e9f, hi = -1e9f;
                bool free = true;
                for (int i = 0; i <= 8 && free; i++)
                    for (int j = 0; j <= 6 && free; j++) {
                        float lx = -6.4f + i * 1.6f, lz = -4.4f + j * 1.467f, gx = q.x + lx * c0 + lz * s0, gz = q.z - lx * s0 + lz * c0, h = L.bil(L.dem, gx, gz);
                        lo = std::min(lo, h);
                        hi = std::max(hi, h);
                        if (L.houses.distance(gx, gz, .8f) < .75f || L.bil(L.sd, gx, gz) < .6f) free = false;
                    }
                if (free && hi - lo < 1.3f) L.stations.push_back(s);
            }
        }
}

void distant(Cell2& c, const Core* core, int lod, int ci, int cj, int flags) {
    static const int S[5] = {0, 0, 1024, 4096, 16384}, G[5] = {0, 0, 16, 64, 256};
    int sz = S[lod], st = G[lod], n = sz / st + 1;
    c.size = sz;
    c.ox = ci * sz;
    c.oz = cj * sz;
    c.step = st;
    c.n = n;
    c.st = (float)st;
    Terrain t(core, c.ox - 64, c.oz - 64, c.ox + sz + 64, c.oz + sz + 64);
    std::vector<float> h((n + 2) * (n + 2)), w(h.size()), lv(h.size());
    auto H = [&](int i, int j) -> float& { return h[(j + 1) * (n + 2) + i + 1]; };
    bool land = false;
    for (int j = -1; j <= n; j++)
        for (int i = -1; i <= n; i++) {
            int k = (j + 1) * (n + 2) + i + 1;
            double x = c.ox + i * (double)st, z = c.oz + j * (double)st;
            h[k] = t.shore(x, z, w[k], lv[k]);
            if (w[k] > -40) land = true;
        }
    if (!land) return;
    if (st <= 64) {
        const std::vector<float> was = h;
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                const int k = (j + 1) * (n + 2) + i + 1;
                if (w[k] < 4) continue;
                const float steep = std::hypot(was[k + 1] - was[k - 1], was[k + n + 2] - was[k - n - 2]) / (2.f * st);
                if (steep > .22f && !core->rocks.in(c.ox + i * (double)st, c.oz + j * (double)st, 1)) h[k] += sstep(2, 20, w[k]) * crag(c.ox + i * (double)st, c.oz + j * (double)st, was[k], steep, (float)st);
            }
    }
    std::vector<Edge> E;
    if (lod == 2) {
        core->edges_in(c.ox, c.oz, 0, 0, sz, sz, E);
    }
    const uint8_t Z[4] = {0, 0, 0, 255}, BARE[4] = {0, 0, 0, 10};
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            int k = (j + 1) * (n + 2) + i + 1;
            V3 nn = norm({(H(i - 1, j) - H(i + 1, j)) / (2.f * st), 1, (H(i, j - 1) - H(i, j + 1)) / (2.f * st)});
            Mesh& m = c.ground;
            float y = H(i, j);
            m.v.insert(m.v.end(), {(float)i * st, y, (float)j * st});
            m.n.insert(m.n.end(), {nn.x, nn.y, nn.z});
            m.uv.insert(m.uv.end(), {60, 0});
            m.uv2.insert(m.uv2.end(), {w[k], 0});
            const uint8_t* of = st <= 64 && core->rocks.bare(c.ox + i * (double)st, c.oz + j * (double)st) ? BARE : Z;
            m.c.insert(m.c.end(), of, of + 4);
            c.ymin = std::min(c.ymin, y);
            c.ymax = std::max(c.ymax, y);
        }
    for (int j = 0; j < n - 1; j++)
        for (int i = 0; i < n - 1; i++) {
            int a = j * n + i;
            c.ground.i.insert(c.ground.i.end(), {a, a + n + 1, a + n, a, a + 1, a + n + 1});
        }
    auto hb = [&](float x, float z) {
        float u = clampf(x / st, 0, n - 1.001f), v = clampf(z / st, 0, n - 1.001f);
        int a = (int)u, b = (int)v;
        float fu = u - a, fv = v - b;
        if (fu >= fv) return H(a, b) + (H(a + 1, b) - H(a, b)) * fu + (H(a + 1, b + 1) - H(a + 1, b)) * fv;
        return H(a, b) + (H(a, b + 1) - H(a, b)) * fv + (H(a + 1, b + 1) - H(a, b + 1)) * fu;
    };
    auto skirt = [&]() {
        Mesh& m = c.ground;
        float d = st * .8f;
        auto edge = [&](int a0, int da) {
            int p = -1;
            for (int k = 0; k < n; k++) {
                int a = a0 + da * k;
                int q = (int)m.nv();
                m.v.insert(m.v.end(), {m.v[a * 3], m.v[a * 3 + 1] - d, m.v[a * 3 + 2]});
                m.n.insert(m.n.end(), {m.n[a * 3], m.n[a * 3 + 1], m.n[a * 3 + 2]});
                m.uv.insert(m.uv.end(), {60, 0});
                m.uv2.insert(m.uv2.end(), {m.uv2[a * 2], 0});
                m.c.insert(m.c.end(), Z, Z + 4);
                if (p >= 0) {
                    int b = a - da;
                    m.i.insert(m.i.end(), {b, a, q, b, q, p, a, b, q, b, p, q});
                }
                p = q;
            }
        };
        edge(0, 1);
        edge((n - 1) * n, 1);
        edge(0, n);
        edge(n - 1, n);
    };
    skirt();
    if (lod <= 3) // what one sees from the next mountain
        for (int b = (int)std::floor((double)c.oz / T); b <= (int)std::floor((c.oz + sz - 1.) / T); b++)
            for (int a = (int)std::floor((double)c.ox / T); a <= (int)std::floor((c.ox + sz - 1.) / T); a++) {
                TileP tl = core->tile(a - I0, b - J0, 8);
                if (!tl || !tl->pts) continue;
                const PtTile& P = *tl->pts;
                for (uint32_t k = 0; k < P.n; k++) {
                    if (P.kind[k] != P_WIND && P.kind[k] != P_LIGHTH) continue;
                    float x = (float)(a * (double)T - c.ox) + P.x[k] * .05f, z = (float)(b * (double)T - c.oz) + P.z[k] * .05f;
                    if (x < 0 || z < 0 || x >= sz || z >= sz) continue;
                    add_inst(c, P.kind[k] == P_WIND ? I_WIND : I_LIGHTHOUSE, {x, hb(x, z), z}, P.kind[k] == P_WIND ? .6f : P.par[k] * (6.2831853f / 256), 1, 1, 1);
                }
            }
    if (lod != 2) return;
    for (auto& e : E) {
        bool big = e.cls <= TERTIARY || (e.fl & F_URBAN && e.cls <= RESID && e.hw > 2.4f);
        if (!big || e.fl & F_TUNNEL) continue;
        uint8_t col[4] = {(uint8_t)(e.fl & F_UNPAVED ? 170 : 0), (uint8_t)(e.cls <= TRUNK ? 30 : 140), 255, 255};
        int k = std::max(1, (int)(e.len_ / 14));
        size_t i = 0;
        V3 pa, pb;
        bool have = false;
        float hw = std::max(e.hw, 2.8f);
        for (int q = 0; q <= k; q++) {
            float s = e.len_ * q / k;
            while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
            float u = clampf((s - e.s[i]) / std::max(e.s[i + 1] - e.s[i], 1e-4f), 0, 1);
            V3 p = e.p[i] + (e.p[i + 1] - e.p[i]) * u, d = e.p[i + 1] - e.p[i];
            float l = std::max(std::hypot(d.x, d.z), 1e-4f);
            V3 nn{-d.z / l, 0, d.x / l};
            V3 A = p - nn * hw, B = p + nn * hw;
            if (!(e.fl & F_BRIDGE)) {
                A.y = std::max(p.y, hb(A.x, A.z)) + .25f;
                B.y = std::max(p.y, hb(B.x, B.z)) + .25f;
            } else
                A.y = B.y = p.y + .25f;
            if (have) {
                V3 mid = (pa + B) * .5f;
                if (mid.x >= 0 && mid.z >= 0 && mid.x < sz && mid.z < sz) qd(c.road, pa, pb, B, A, col, 0, 0, 1, 1, -2.f, -1.f);
            }
            pa = A;
            pb = B;
            have = true;
        }
    }
    if (flags & 1) {
        int a = (int)std::floor((double)c.ox / T) - I0, b = (int)std::floor((double)c.oz / T) - J0;
        TileP tl = core->tile(a, b, 4);
        if (tl && tl->blds) {
            const BldTile& B = *tl->blds;
            float tx = (float)((a + I0) * T - c.ox), tz = (float)((b + J0) * T - c.oz);
            static const uint8_t WC[10][3] = {{228, 212, 186}, {220, 212, 196}, {250, 250, 248}, {238, 222, 194}, {228, 192, 146},
                                              {230, 214, 188}, {180, 172, 158}, {220, 200, 172}, {230, 210, 180}, {222, 206, 178}};
            for (uint32_t k = 0; k < B.n; k++) {
                if (B.use[k] == 11 || B.use[k] == 9) continue;
                float x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9, ax = 0, L2 = 0, dx = 1, dz = 0;
                uint32_t o0 = B.off[k], o1 = B.off[k + 1];
                for (uint32_t v = o0; v < o1; v++) {
                    uint32_t w2 = v + 1 < o1 ? v + 1 : o0;
                    float ex = (B.xz[w2 * 2] - B.xz[v * 2]) * .2f, ez = (B.xz[w2 * 2 + 1] - B.xz[v * 2 + 1]) * .2f, l = ex * ex + ez * ez;
                    if (l > L2) {
                        L2 = l;
                        l = std::sqrt(l);
                        dx = ex / l;
                        dz = ez / l;
                    }
                }
                (void)ax;
                for (uint32_t v = o0; v < o1; v++) {
                    float x = tx + B.xz[v * 2] * .2f, z = tz + B.xz[v * 2 + 1] * .2f;
                    float p = x * dx + z * dz, q = -x * dz + z * dx;
                    x0 = std::min(x0, p);
                    x1 = std::max(x1, p);
                    z0 = std::min(z0, q);
                    z1 = std::max(z1, q);
                }
                float cu = (x0 + x1) * .5f, cv = (z0 + z1) * .5f;
                float x = cu * dx - cv * dz, z = cu * dz + cv * dx;
                if (x < 0 || z < 0 || x >= sz || z >= sz) continue;
                float A = (x1 - x0) * (z1 - z0);
                if (A < 45 || core->cleared(c.ox + (double)x, c.oz + (double)z)) continue;
                float H2 = B.hm[k] > 2 ? B.hm[k] : B.fl[k] * (B.use[k] == 3 ? 4.2f : 3.05f);
                const uint8_t* q = WC[std::min<int>(tl->style, 9)];
                uint32_t s = hash2((int)(x * 5), (int)(z * 5));
                float v = (.88f + .14f * (s & 15) / 15.f) / 255.f;
                bool tile = B.roof[k] >= 2 && B.use[k] != 3;
                float y = hb(x, z);
                add_inst(c, I_BOX, {x, y - 2, z}, std::atan2(-dz, dx), x1 - x0, H2 + 2 + (tile ? 1.f : .5f), z1 - z0, q[0] * v, q[1] * v, q[2] * v,
                         tile ? 1.f : (B.use[k] == 3 ? 2.f : 0.f));
            }
        }
    }
    if (flags & 2) {
        const float sp = 13;
        int g0 = (int)std::floor(c.ox / sp), g1 = (int)std::floor((c.ox + sz) / sp), h0 = (int)std::floor(c.oz / sp),
            h1 = (int)std::floor((c.oz + sz) / sp);
        for (int j = h0; j <= h1; j++)
            for (int i = g0; i <= g1; i++) {
                uint32_t s = hash2(i + 5, j - 9);
                float x = (float)((i + (s & 255) / 255.) * sp - c.ox), z = (float)((j + (s >> 8 & 255) / 255.) * sp - c.oz);
                if (x < 0 || z < 0 || x >= sz || z >= sz) continue;
                int cl = t.cls(c.ox + (double)x, c.oz + (double)z);
                float d = cl == 5 || cl == 6 || cl == 16 ? .85f : (cl == 4 ? .35f : (cl == 8 ? .6f : (cl == 15 ? .4f : (cl == 11 ? .12f : 0))));
                if ((s >> 16 & 1023) / 1023.f > d * core->veg) continue;
                bool ok = true;
                for (auto& e : E)
                    if (e.cls <= SECONDARY && x > e.x0 - 8 && x < e.x1 + 8 && z > e.z0 - 8 && z < e.z1 + 8) {
                        for (size_t q = 0; q + 1 < e.p.size() && ok; q++) {
                            V3 a = e.p[q], b = e.p[q + 1];
                            float dx = b.x - a.x, dz = b.z - a.z, l = std::max(dx * dx + dz * dz, 1e-6f),
                                  u = clampf(((x - a.x) * dx + (z - a.z) * dz) / l, 0, 1);
                            if (std::hypot(x - a.x - dx * u, z - a.z - dz * u) < e.hw + 4) ok = false;
                        }
                    }
                if (!ok) continue;
                float y = hb(x, z);
                int kd = cl == 6 || (cl == 5 && y > 1100) ? I_FORESTC : (cl == 8 ? I_OLIVEFAR : I_FORESTB);
                float sc = (cl == 4 ? .45f : 1.f) * (.85f + .4f * (s >> 24) / 255.f);
                add_inst(c, kd, {x, y - .3f, z}, s * .001f, sc, sc, sc, (s >> 3 & 255) / 255.f, .5f);
            }
    }
}
} // namespace gr

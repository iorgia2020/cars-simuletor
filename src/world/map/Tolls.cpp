// Large bridges with their own models. Toll stations: islands with booths between the lanes, bars, and the roof above them
#include "world/map/CellBuilder.h"

namespace gr {
void landmarks(Cell2& c) { // the Charilaos Trikoupis bridge: its north end, its direction and the places of the pylons as in tools/build_props.py
    const double x0 = -195165.0, z0 = 5015.7, dx = 0.37360789, dz = 0.92758673, AT[4] = {450, 1010, 1570, 2130};
    for (int k = 0; k < 4; k++) {
        double x = x0 + dx * AT[k], z = z0 + dz * AT[k];
        if (x < c.ox || z < c.oz || x >= c.ox + (double)c.size || z >= c.oz + (double)c.size) continue;
        add_inst(c, I_RIO + k, {(float)(x - c.ox), 0, (float)(z - c.oz)}, (float)std::atan2(dx, dz), 1, 1, 1);
    }
}

void toll_station(Cell2& c, const Lat& L, const std::vector<Edge>& E, int ei, V3 p, V3 f) { // f: the way the traffic goes
    static const uint8_t CONCRETE[4] = {186, 182, 174, 255}, WHITE[4] = {232, 234, 236, 255}, BLUE[4] = {30, 78, 150, 255}, UNDER[4] = {214, 216, 218, 255}, POST[4] = {150, 156, 162, 255}, LIGHT[4] = {255, 246, 226, 255},
                         YELLOW[4] = {226, 172, 32, 255};
    const Edge& e = E[ei];
    const V3 r{-f.z, 0, f.x}, up{0, 1, 0};
    const bool main = !(e.fl & F_LINK), both = !(e.fl & F_ONEWAY);
    const float hw = e.hw, island = 1.6f;
    const int lanes = std::max(1, (int)std::floor((2 * hw - .4f + island) / (3.1f + island)));
    const float lane = (2 * hw - (lanes - 1) * island) / lanes;
    auto ground = [&](V3 q) { return L.bil(L.z, clampf(q.x, -14, c.size + 14.f), clampf(q.z, -14, c.size + 14.f)); };
    auto at = [&](float side, float along) {
        V3 q = p + r * side + f * along;
        q.y = ground(q);
        return q;
    };
    auto box = [&](Mesh& m, float side, float along, float y0, float y1, float w, float l, const uint8_t* colour, float material, int skip, float base) { // w across, l along the road
        V3 q = p + r * side + f * along;
        q.y = base + (y0 + y1) * .5f;
        boxm(m, q, r * (w * .5f), up * ((y1 - y0) * .5f), f * (l * -.5f), colour, material, skip);
    };
    auto solid = [&](float side, float along, float y0, float y1, float w, float l) {
        V3 o = p + r * side + f * along, a = r * (w * .5f), b = f * (l * .5f);
        V3 q[4] = {o - a - b, o + a - b, o + a + b, o - a + b};
        float base = ground(o);
        for (int k = 0; k < 4; k++) {
            V3 s = q[k], t = q[(k + 1) % 4];
            for (V3 v : {V3{s.x, base + y0, s.z}, V3{t.x, base + y0, t.z}, V3{t.x, base + y1, t.z}, V3{s.x, base + y0, s.z}, V3{t.x, base + y1, t.z}, V3{s.x, base + y1, s.z}}) c.col.insert(c.col.end(), {v.x, v.y, v.z});
        }
        for (V3 v : {q[0], q[1], q[2], q[0], q[2], q[3]}) c.col.insert(c.col.end(), {v.x, base + y1, v.z});
    };
    float roof = 0; // height of the highest road below it
    for (int k = 0; k <= 8; k++) roof = k ? std::max(roof, at(-hw + hw * k * .25f, 0).y) : at(-hw, 0).y;
    const float under = roof + 5.35f;
    const float yaw = std::atan2(-f.x, -f.z); // -z of the models looks along the traffic
    // Every lane pays on its left side, where the driver sits
    for (int i = 0; i <= lanes; i++) {
        bool outer = i == lanes;
        float x = -hw - island * .5f + i * (lane + island), back = both && i * 2 >= lanes ? -1.f : 1.f; // the other direction
        if (i == 0) x = -hw - (main ? .85f : .95f);
        if (outer) x = hw + .75f;
        float w = outer ? .7f : 1.5f, y = at(x, 0).y;
        if (outer) { // only columns
            for (float s : {-3.f, 3.f}) {
                float g = at(x, s).y;
                box(c.detail, x, s, -.3f, under - g, .34f, .34f, WHITE, 4, 12, g);
                solid(x, s, -.3f, 2.5f, .34f, .34f);
            }
            continue;
        }
        float shift = i == 0 && main ? -4.5f : 0.f; // beside the booth of the other carriageway
        for (int k = 0; k < 4; k++) { // the island follows the road
            float a0 = -8.f + k * 4 + shift;
            box(c.detail, x, a0 + 2, -.35f, .18f, w, 4, CONCRETE, 1, 8, at(x, a0 + 2).y);
            box(c.detail, x, a0 + 2, .176f, .186f, w - .1f, 3.98f, k == 0 ? YELLOW : CONCRETE, k == 0 ? 4.f : 1.f, 8, at(x, a0 + 2).y);
            solid(x, a0 + 2, -.3f, .18f, w, 4);
        }
        V3 q = at(x, shift);
        q.y += .18f;
        add_inst(c, I_TOLL_BOOTH, q, back > 0 ? yaw : yaw + 3.14159265f, 1, 1, 1, (float)i);
        solid(x, shift, .1f, 2.6f, 1.2f, 2.5f);
        q = at(x, -7.2f * back + shift);
        q.y += .18f;
        add_inst(c, I_TOLL_CUSHION, q, back > 0 ? yaw : yaw + 3.14159265f, 1, 1, 1);
        solid(x, -7.2f * back + shift, .1f, 1.1f, .9f, 1.1f);
        q = at(x + back * (w * .5f - .22f), 3.4f * back + shift);
        q.y += .18f;
        add_inst(c, I_TOLL_ARM, q, back > 0 ? yaw : yaw + 3.14159265f, 1, 1, 1, lane - .35f, lane * .5f);
        for (float s : {-3.f, 3.f}) {
            float g = y;
            box(c.detail, x, s, -.3f, under - g, .34f, .34f, WHITE, 4, 12, g);
            solid(x, s, .1f, 3, .34f, .34f);
        }
        // light above the lane, looking to the cars that come, and one that lights the lane
        float middle = x + back * (w * .5f + lane * .5f);
        q = p + r * middle + f * (-4.7f * back);
        q.y = under + .32f;
        add_inst(c, I_TOLL_LIGHT, q, back > 0 ? yaw : yaw + 3.14159265f, 1, 1, 1, (hash2((int)(q.x * 3) + c.ox, i) & 7) == 0 ? 1.f : 0.f);
        for (float s : {-2.2f, 2.2f}) {
            box(c.detail, middle, s, -.08f, .0f, .28f, 1.3f, LIGHT, 5, 0, under);
            V3 l = p + r * middle + f * s;
            c.lights.insert(c.lights.end(), {l.x, under - .2f, l.z, 1.1f});
        }
        c.tolls.insert(c.tolls.end(), {at(middle, 0).x, at(middle, 0).y, at(middle, 0).z, f.x * back, f.z * back, lane * .5f, main ? 1.f : 0.f});
    }
    float left = -hw - (main ? .9f : 1.9f), right = hw + 1.5f, wide = right - left, middle = (left + right) * .5f;
    box(c.detail, middle, 0, 0, .10f, wide, 9.2f, UNDER, 4, 0, under);
    box(c.detail, middle, 0, .10f, .78f, wide + .1f, 9.3f, WHITE, 4, 0, under);
    for (float s : {-1.f, 1.f}) box(c.detail, middle, s * 4.67f, .10f, .24f, wide + .12f, .03f, BLUE, 4, 0, under);
    (void)POST;
}
} // namespace gr

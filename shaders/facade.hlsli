// The fronts of Greek houses. A wall of the map is only one flat piece: every pixel follows its ray past the shutters and signs that
// stick out of it, into the depth of windows and doors, and through the glass into the rooms.
#ifndef FACADE_HLSLI
#define FACADE_HLSLI
#include "materials.hlsli"
#include "shops.hlsli"

// Styles of houses, chosen in src/world/map/Town.cpp
static const int kHouse = 0, kFlats = 1, kOffice = 2, kIsland = 3, kStoneHouse = 4, kHotel = 5, kSchool = 6, kIndustry = 10, kGarage = 11, kPlain = 12;
static const int kChurch = 20, kIslandChurch = 21, kParapet = 30, kGreenhouse = 31;
static const float kShopFloor = 3.35;

float pick(int x, int y, int z) { // the same numbers as hi() in Town.cpp
    uint q = uint(x) * 374761393u + uint(y) * 668265263u + uint(z) * 2246822519u;
    q ^= q >> 16;
    q *= 0x7feb352du;
    q ^= q >> 15;
    q *= 0x846ca68bu;
    q ^= q >> 16;
    return float(q & 0xffffffu) / 16777216.0;
}

struct House {
    int style, number; // number: chooses everything that differs from house to house
    bool shop;         // shops on the ground floor
    float width, storeys, height; // height: from the floor of the house to the top of the wall, 0 for gables
    float3 paint;
    float a, b;        // two random numbers of the house
};
House houseFrom(float4 look, float2 code) {
    House h;
    float w = floor(code.x + 0.5), tall = floor(w / 64);
    w -= tall * 64;
    h.height = tall * 0.1;
    h.shop = w > 39.5;
    h.style = int(w) - (h.shop ? 40 : 0);
    float q = floor(code.y + 0.5);
    h.width = floor(q / 2048) * 0.1;
    h.number = int(fmod(q, 1024));
    h.storeys = look.a * 255;
    h.paint = min(look.rgb * look.rgb, h.style == kIsland || h.style == kIslandChurch ? float3(0.86, 0.857, 0.845) : float3(0.80, 0.795, 0.78));
    h.a = pick(0, 0, h.number + 8192);
    h.b = pick(0, 0, h.number + 15360);
    return h;
}
// f: a choice between plain numbers would be done in double precision, which many graphics cards do not have
float bayWidth(int k) { return k == kFlats || k == kHotel ? 3.1f : (k == kOffice ? 2.2f : (k == kIndustry ? 6.0f : (k == kSchool ? 2.6f : (k == kGarage ? 4.5f : 3.3f)))); }
float storeyHeight(int k) { return k == kIndustry ? 4.2f : (k == kGarage ? 2.6f : 3.05f); }

struct Bay { // one part of the wall with its window
    float2 size, p; // metres; p: the point inside of it
    int2 id;
    bool there, shop, entrance, door; // entrance: the common door of a block of flats
    float2 lo, hi;  // the opening
    float depth;    // of the window behind the wall
    float chance;
};
bool within(float2 p, float2 lo, float2 hi) { return all(p > lo) && all(p < hi); }

Bay bayAt(House h, float2 at) {
    Bay b;
    int k = h.style;
    float lift = h.shop ? 0.9 : 0;
    b.shop = h.shop && at.y < kShopFloor;
    float wide = b.shop ? 3.9 : bayWidth(k), n = h.width < wide * 0.5 ? 0 : max(1, floor(h.width / wide + 0.5));
    b.size = float2(h.width / max(n, 1), b.shop ? kShopFloor : storeyHeight(k));
    float2 q = float2(at.x, b.shop ? at.y : at.y - lift) / b.size;
    b.id = int2(floor(q));
    b.p = (q - floor(q)) * b.size;
    float rr = pick(b.id.x, b.id.y, h.number);
    b.chance = rr;
    int most = max(int(n), 1), at0 = int(uint(h.number) % uint(most));
    b.entrance = b.id.y == 0 && (k == kFlats || k == kHotel || k == kSchool) && (b.shop ? n > 1.5 && b.id.x == at0 : !h.shop && (b.id.x == at0 || rr < 0.10));
    b.door = false;
    b.depth = b.shop ? 0.30f : (k == kIsland ? 0.22f : (k == kStoneHouse ? 0.30f : (k == kOffice || k == kIndustry ? 0.07f : 0.16f)));
    float4 o = float4(0.30, 0.30, 0.70, 0.80); // left, bottom, right, top as parts of the bay; as hole() in Town.cpp
    if (b.shop) o = float4(0.045, 0.06, 0.955, 0.78);
    else if (k == kFlats || k == kHotel) {
        b.door = b.id.y >= 1;
        o = b.door ? float4(0.14, 0.01, rr < 0.35 ? 0.60 : 0.86, 0.76) : float4(0.24, 0.33, 0.76, 0.78);
    } else if (k == kIsland) {
        b.door = b.id.y == 0 && rr < 0.30;
        o = rr > 0.82 ? 0 : (b.door ? float4(0.34, 0, 0.64, 0.70) : float4(0.36, 0.34, 0.62, 0.72));
    } else if (k == kHouse) {
        b.door = b.id.y == 0 && rr < 0.22;
        o = rr > 0.86 ? 0 : (b.door ? float4(0.30, 0, 0.64, 0.72) : float4(0.32, 0.30, 0.66, 0.76));
    } else if (k == kStoneHouse) {
        b.door = b.id.y == 0 && rr < 0.20;
        o = rr > 0.84 ? 0 : (b.door ? float4(0.34, 0, 0.66, 0.74) : float4(0.38, 0.32, 0.62, 0.74));
    } else if (k == kOffice) o = float4(0.03, 0.27, 0.97, 0.96);
    else if (k == kSchool) o = float4(0.12, 0.32, 0.88, 0.86);
    else if (k == kIndustry) {
        b.door = rr < 0.28;
        o = b.id.y > 0 ? 0 : (b.door ? float4(0.12, 0, 0.88, 0.92) : float4(0.10, 0.72, 0.90, 0.90));
    } else if (k == kGarage) {
        b.door = true;
        o = rr < 0.5 ? float4(0.2, 0, 0.8, 0.82) : 0;
    }
    if (b.entrance) {
        b.door = true;
        o = b.shop ? float4(0.5 - 0.75 / b.size.x, 0.0, 0.5 + 0.75 / b.size.x, 0.72) : float4(0.5 - 0.7 / b.size.x, 0.0, 0.5 + 0.7 / b.size.x, 0.77);
        b.depth = 0.45;
    }
    b.lo = o.xy * b.size;
    b.hi = o.zw * b.size;
    float above = (b.shop ? 0 : lift + float(b.id.y) * b.size.y) + b.hi.y; // upper edge of the opening
    b.there = o.z > o.x && at.y > (b.shop ? 0 : lift) && above < h.height - 0.05 && n > 0.5 && !(h.shop && !b.shop && b.id.y == 0);
    return b;
}

float3 woodPaint(int k, float a) { // doors and shutters
    if (k == kIsland) return a < 0.46 ? float3(0.035, 0.13, 0.34) : (a < 0.60 ? float3(0.05, 0.20, 0.17) : (a < 0.74 ? float3(0.30, 0.045, 0.035) : (a < 0.88 ? float3(0.20, 0.32, 0.40) : float3(0.22, 0.13, 0.07)))); // the same as WOODS in Town.cpp
    if (k == kHouse || k == kStoneHouse || k == kGarage) return a < 0.4 ? float3(0.10, 0.055, 0.03) : (a < 0.7 ? float3(0.05, 0.13, 0.08) : float3(0.18, 0.25, 0.30));
    return a < 0.5 ? float3(0.62, 0.60, 0.55) : (a < 0.8 ? float3(0.30, 0.25, 0.20) : float3(0.10, 0.12, 0.10));
}
float3 framePaint(int k, bool shop, float a, float b) {
    if (k == kIsland || k == kStoneHouse) return woodPaint(k, a);
    return shop || k == kOffice ? 0.09 : (b < 0.6 ? 0.68 : float3(0.18, 0.11, 0.07));
}
float3 signPaint(int2 id, int number, float chance) {
    static const float3 kPaints[12] = {float3(0.70, 0.70, 0.68), float3(0.66, 0.60, 0.47), float3(0.025, 0.026, 0.028), float3(0.030, 0.115, 0.060), float3(0.026, 0.055, 0.160), float3(0.150, 0.022, 0.030),
                                       float3(0.400, 0.036, 0.030), float3(0.520, 0.210, 0.040), float3(0.095, 0.270, 0.430), float3(0.140, 0.075, 0.040), float3(0.230, 0.235, 0.240), float3(0.560, 0.430, 0.060)};
    float u = pick(id.x, id.y, number + 31744);
    return kPaints[chance > 0.70 ? 0 : (chance > 0.62 ? 2 : uint(u * 11.99))];
}
float3 signInk(float3 paint, float chance) { return dot(paint, 0.333) > 0.30 ? (frac(chance * 37) < 0.5 ? 0.035 : float3(0.45, 0.03, 0.03)) : (frac(chance * 37) < 0.7 ? 0.80 : float3(0.80, 0.55, 0.12)); }

// ---------------------------------------------------------------- what is behind the glass
float cellNoise(float2 p, int s) { return pick(int(floor(p.x)) + 512, int(floor(p.y)) + 512, s); }
float3 packaging(float u) { // colours of boxes, tins and books
    static const float3 kColours[12] = {float3(0.62, 0.60, 0.55), float3(0.50, 0.42, 0.29), float3(0.30, 0.20, 0.12), float3(0.36, 0.055, 0.045), float3(0.050, 0.095, 0.210), float3(0.085, 0.180, 0.080),
                                        float3(0.54, 0.38, 0.09), float3(0.045, 0.045, 0.050), float3(0.42, 0.43, 0.43), float3(0.21, 0.31, 0.38), float3(0.46, 0.20, 0.09), float3(0.56, 0.52, 0.42)};
    return kColours[uint(saturate(u) * 11.99)];
}
struct Room {
    float3 colour;
    float lamp;     // a burning lamp is seen
    float distance; // from the window
};
// p: on the glass, x from the middle, y from the floor. d: direction, z < 0. size: width, height, depth
Room roomBehind(float3 p, float3 d, float3 size, bool shop, uint sells, int number, int2 id) {
    Room r;
    r.lamp = 0;
    float3 lo = float3(-size.x * 0.5, 0, -size.z), hi = float3(size.x * 0.5, size.y, 0), t = (lerp(lo, hi, step(0, d)) - p) / d;
    float m = min(t.x, min(t.y, t.z)), u = pick(id.x, id.y, number + 51200), v = pick(id.x, id.y, number + 52224);
    float3 q = p + d * m, paper = shop ? float3(0.62, 0.60, 0.56) : lerp(float3(0.62, 0.56, 0.46), lerp(float3(0.60, 0.62, 0.60), float3(0.55, 0.42, 0.34), v), u), c = paper;
    if (m == t.y) {
        if (d.y < 0) {
            float2 tile = abs(frac(q.xz / 0.6) - 0.5);
            c = shop || u < 0.5 ? lerp(float3(0.40, 0.38, 0.35), float3(0.55, 0.52, 0.47), v) * (max(tile.x, tile.y) > 0.485 ? 0.75 : 1) : float3(0.30, 0.19, 0.11) * (0.8 + 0.3 * cellNoise(float2(q.x * 7, q.z * 0.8), 5));
        } else {
            c = 0.72;
            if (shop) r.lamp = abs(frac(q.z / 1.6) - 0.5) < 0.14 && abs(frac(q.x / 1.5 + 0.5) - 0.5) < 0.33 ? 1 : 0;
        }
    } else {
        float s = m == t.x ? q.z : q.x;
        if (shop && sells == 1) { // food and drink: wooden wainscot and pictures
            c = lerp(float3(0.58, 0.46, 0.32), float3(0.64, 0.60, 0.52), v);
            if (q.y < 1.1) c = float3(0.24, 0.14, 0.08) * (frac(s * 6) < 0.06 ? 0.85 : 1);
            float2 a = abs(float2(frac((s + u) / 1.5) * 1.5 - 0.75, q.y - 1.75));
            if (a.x < 0.33 && a.y < 0.24) c = a.x > 0.29 || a.y > 0.20 ? float3(0.10, 0.07, 0.04) : float3(0.35 + 0.3 * cellNoise(float2(s / 1.5, 1), number), 0.38, 0.34);
        } else if (shop && sells == 2) { // clothes on rails, folded ones above
            float x = s / 0.075, one = cellNoise(float2(x, 3), number + 7);
            float3 cloth = lerp(float3(0.10, 0.11, 0.14), lerp(float3(0.60, 0.56, 0.50), float3(0.42, 0.16, 0.15), step(0.8, one)), step(0.45, frac(one * 7.3)));
            c = float3(0.68, 0.66, 0.62);
            if (q.y < 1.72 && q.y > 0.75 - 0.15 * frac(one * 3)) c = cloth * (0.55 + 0.5 * sin(frac(x) * PI));
            if (abs(q.y - 1.76) < 0.015) c = 0.4;
            if (q.y > 1.95 && q.y < 2.3) c = lerp(0.6, cloth, step(0.1, frac(s / 0.4))) * (0.8 + 0.2 * step(0.15, frac(q.y * 14)));
        } else if (shop && sells == 4) { // office
            c = lerp(float3(0.66, 0.66, 0.63), float3(0.40, 0.50, 0.56), step(0.7, v));
            float2 a = abs(float2(frac((s + v) / 1.9) * 1.9 - 0.95, q.y - 1.55));
            if (a.x < 0.5 && a.y < 0.36) c = a.x > 0.47 || a.y > 0.33 ? 0.8 : lerp(float3(0.16, 0.34, 0.48), float3(0.62, 0.55, 0.38), smoothstep(-0.3, 0.3, q.y - 1.55 + 0.1 * sin(s * 5)));
        } else if (shop && sells == 5) c = float3(0.60, 0.58, 0.54) * (0.85 + 0.15 * cellNoise(float2(s, q.y), 3));
        else if (shop) { // shelves full of goods or books
            bool books = sells == 3;
            float y = q.y / 0.42;
            float2 g = float2(s / (books ? 0.05 : 0.15), y), f = frac(g), lot = float2(s / 0.75, y);
            float item = cellNoise(g, number + 7), many = cellNoise(lot, number + 23);
            float3 thing = packaging(cellNoise(books ? g : lot, number + 11)) * (0.75 + 0.4 * item);
            if (!books && f.x > 0.2 && f.x < 0.8 && abs(f.y - 0.25) < 0.10) thing = lerp(thing, float3(0.70, 0.68, 0.62), 0.55); // label
            bool on = f.y < (books ? 0.52 + 0.2 * item : 0.30 + 0.45 * many) && f.x > 0.07 && f.x < 0.93 && item > 0.08 && q.y > 0.35 && q.y < 2.35;
            c = on ? thing * (0.7 + 0.3 * f.x) : paper * 0.5;
            if (f.y > 0.93 && q.y > 0.3 && q.y < 2.4) c = float3(0.34, 0.29, 0.23);
        } else if (m == t.z) { // a living room: a picture, a door
            float2 a = abs(float2(s - (u - 0.5) * 1.2, q.y - 1.65));
            if (a.x < 0.42 && a.y < 0.30) c = a.x > 0.38 || a.y > 0.26 ? float3(0.12, 0.08, 0.05) : float3(v, 0.4 + 0.3 * u, 0.5 - 0.3 * v) * 0.7;
            if (abs(s - (0.5 - v) * 2.2) < 0.45 && q.y < 2.05 && u > 0.4) c = float3(0.34, 0.22, 0.13);
        }
        c *= 0.75 + 0.25 * smoothstep(0, 0.35, min(q.y, size.y - q.y)); // corners are darker
    }
    r.distance = m * -d.z;

    // Something in the middle of the room
    float half_ = (-size.z * 0.5 - p.z) / d.z, x = (v - 0.5) * 1.4;
    float3 e = p + d * half_;
    if (half_ < m) {
        bool hit = false;
        if (shop) {
            hit = sells != 1 && sells != 5 && e.y < 1.02 && abs(e.x - x) < 1.1; // counter
            if (hit) c = e.y > 0.95 ? float3(0.55, 0.50, 0.44) : float3(0.20, 0.13, 0.08);
        } else {
            hit = e.y < 0.82 && abs(e.x - x) < 0.95; // sofa
            if (hit) c = lerp(float3(0.42, 0.38, 0.34), float3(0.20, 0.24, 0.30), u) * (e.y > 0.45 && abs(e.x - x) < 0.8 ? 0.8 : 1);
            float2 l = (e.xy - float2(0, 2.12)) * float2(1, 1.3);
            if (dot(l, l) < 0.036) {
                hit = true;
                c = float3(0.85, 0.80, 0.68);
                r.lamp = 1;
            } else if (abs(e.x) < 0.008 && e.y > 2.2) {
                hit = true;
                c = 0.1;
            }
        }
        if (hit) r.distance = half_ * -d.z;
    }
    if (shop && sells == 1) { // three rows of tables and chairs
        [unroll] for (int i = 2; i >= 0; i--) {
            float far = (-0.9 - 1.4 * i - p.z) / d.z;
            float3 w = p + d * far;
            float a = abs(frac((w.x + 0.4 * i + u) / 1.75) * 1.75 - 0.875);
            bool top = abs(w.y - 0.75) < 0.022 && a < 0.34, cup = w.y > 0.77 && w.y < 0.87 && abs(a - 0.16) < 0.035;
            bool wood = (w.y < 0.75 && a < 0.03) || (w.y < 0.03 && a < 0.2) || (w.y > 0.43 && w.y < 0.47 && a > 0.42 && a < 0.80) || (w.y > 0.47 && w.y < 0.90 && a > 0.74 && a < 0.80) ||
                        (w.y < 0.45 && (abs(a - 0.45) < 0.014 || abs(a - 0.77) < 0.014));
            if (far < m && abs(w.x) < size.x * 0.5 && (top || cup || wood)) {
                c = cup ? 0.75 : (top ? float3(0.42, 0.27, 0.15) : float3(0.10, 0.08, 0.07));
                r.distance = far * -d.z;
            }
        }
    }
    r.colour = c;
    return r;
}

#endif

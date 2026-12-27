// Walls of houses, churches, halls and garden walls
#include "facade.hlsli"
#include "envlight.hlsli"
#include "world.hlsli"

struct WallVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float2 at : PLACE; // metres along the wall and above the floor of the house
    nointerpolation float3 normal : NORMAL;
    nointerpolation float4 look : LOOK; // paint, storeys
    nointerpolation float2 code : CODE; // style, number and width
};
WallVertex vs(VertexIn i) {
    WallVertex o;
    o.world = i.position + draw.offset;
    o.at = i.uv0;
    o.normal = octDecode(i.normal);
    o.look = i.colour;
    o.code = i.uv1;
    o.position = mul(vViewProj, float4(o.world, 1));
    return o;
}

struct Skin { // what is seen at one point. Directions: along the wall, up, out of the wall
    float3 colour, normal;
    float roughness, metal, specular, occlusion;
    float3 emission;
    float shade; // 1: the sun does not reach it
    bool glass;
};
Skin skin(float3 colour, float roughness) {
    Skin s;
    s.colour = colour;
    s.normal = float3(0, 0, 1);
    s.roughness = roughness;
    s.metal = 0;
    s.specular = 0.5;
    s.occlusion = 1;
    s.emission = 0;
    s.shade = 0;
    s.glass = false;
    return s;
}

Skin fromLayer(Layer l, float strength) {
    Skin s = skin(l.colour, l.roughness);
    s.normal = normalize(float3(l.normal.xy * strength, l.normal.z));
    s.specular = 0.35;
    return s;
}
Skin over(Skin a, Skin b, float t) {
    a.colour = lerp(a.colour, b.colour, t);
    a.normal = normalize(lerp(a.normal, b.normal, t));
    a.roughness = lerp(a.roughness, b.roughness, t);
    a.metal = lerp(a.metal, b.metal, t);
    a.specular = lerp(a.specular, b.specular, t);
    return a;
}
// Slabs of marble or stone. size: of one slab
Skin slabs(Spot q, float2 size, float3 colour, float polish) {
    float2 g = q.at / size, f = abs(frac(g) - 0.5) * size, w = max(q.pixel, 0.003);
    float joint = max(smoothstep(size.x * 0.5 - 0.002 - w.x, size.x * 0.5 - 0.002, f.x), smoothstep(size.y * 0.5 - 0.002 - w.x, size.y * 0.5 - 0.002, f.y)) * saturate(0.006 / w.x);
    float one = hash21(floor(g) + q.seed);
    float4 vein = pattern(q, 1.9);
    Skin s = skin(colour * (0.88 + 0.16 * one) * (0.86 + 0.28 * vein.r * vein.g * 2), polish);
    s.colour *= 1 - 0.55 * joint;
    s.roughness = lerp(s.roughness, 0.8, joint);
    s.normal = normalize(float3((float2(hash21(floor(g) + 3.1), hash21(floor(g) + 7.7)) - 0.5) * 0.012, 1)); // no two slabs lie exactly alike
    return s;
}

// The wall itself: plaster, stone or sheet metal, with the traces of the weather
Skin plainWall(House h, Spot q, float top, bool foundation) {
    int k = h.style;
    bool bumps = q.pixel < 0.02;
    float4 wide = pattern(q, 23), middle = pattern(q, 5.3);
    if (foundation && (k == kFlats || k == kOffice || k == kHotel || k == kSchool)) { // the base of a block in the town: slabs, cement or paint
        if (h.a < 0.42) return slabs(q, float2(0.62, 0.42), h.b < 0.5 ? float3(0.42, 0.40, 0.36) : float3(0.30, 0.29, 0.28), 0.42);
        Layer c = lay(T_CONCRETE, T_CONCRETE_N, q, 3, bumps);
        Skin s = fromLayer(c, 0.8);
        s.colour = lerp(lum(c.colour) / lum(mean_concrete_a), 1, 0.3) * lerp(float3(0.30, 0.29, 0.27), h.paint * 0.72, h.b) * (0.75 + 0.35 * wide.g);
        return s;
    }
    if (foundation && k != kIsland && k != kIslandChurch) {
        Skin s = fromLayer(lay(T_STONE, T_STONE_N, q, 2.4, bumps), 1.2);
        s.colour *= float3(0.92, 0.95, 1.0) * (0.75 + 0.4 * wide.g);
        return s;
    }
    if (k == kStoneHouse || k == kPlain) {
        Skin s;
        if (h.a < 0.5) s = fromLayer(lay(T_DRYSTONE, T_DRYSTONE_N, q, 2.6, bumps), 1.2);
        else s = fromLayer(lay(T_STONE, T_STONE_N, q, 2.4, bumps), 1.2);
        float3 mean = h.a < 0.5 ? mean_drystone_a : mean_stone_a;
        s.colour = lerp(s.colour, s.colour / mean * h.paint * 0.62, 0.55) * (0.8 + 0.35 * wide.g);
        return s;
    }
    if (k == kIndustry) { // sheet metal on a concrete base
        if (q.at.y < 1.05) {
            Skin c = fromLayer(lay(T_CONCRETE, T_CONCRETE_N, q, 3, bumps), 1);
            c.colour *= float3(1.0, 1.02, 1.08) * (0.7 + 0.45 * middle.r);
            return c;
        }
        float4 t = gTex[tex(T_SHEET)].SampleGrad(sWrap, q.at * float2(1, -1) / 2.1, q.dx / 2.1, q.dy / 2.1);
        Skin s = skin(h.paint * lerp(1, lum(t.rgb) / lum(mean_sheet_a), 0.6) * (0.85 + 0.2 * wide.g), 0.42);
        if (bumps || q.pixel < 0.06) s.normal = unpackNormal(gTex[tex(T_SHEET_N)].SampleGrad(sWrap, q.at * float2(1, -1) / 2.1, q.dx / 2.1, q.dy / 2.1));
        s.colour = lerp(s.colour, float3(0.20, 0.09, 0.04), smoothstep(0.80, 0.95, middle.g * 0.6 + pattern(q, 0.9).r * 0.4) * 0.6 * h.b);
        return s;
    }
    if (k == kGreenhouse) {
        float2 g = float2(frac(q.at.x / 2) * 2, frac(q.at.y / 1.3) * 1.3);
        bool bar = g.x < 0.06 || g.y < 0.05;
        Skin s = skin(bar ? 0.62 : float3(0.42, 0.48, 0.46), bar ? 0.45 : 0.18);
        s.metal = bar ? 0.6 : 0;
        return s;
    }

    // Painted plaster
    bool white = k == kIsland || k == kIslandChurch;
    float age = white ? 0.05 : (k == kParapet ? 0.6 : h.b * h.b * 0.9 + 0.08);
    Layer fine = lay(T_PLASTER, T_PLASTER_N, q, white ? 2.6 : 2.0, bumps);
    Skin s = fromLayer(fine, white ? 0.7 : 1.1);
    if (white && bumps) { // many coats of whitewash, put on with a brush: soft and uneven
        float4 a = pattern(q, 1.7), c = pattern(q, 0.6);
        s.normal = normalize(s.normal + float3((a.r - a.g) * 0.035 + (c.r - c.b) * 0.03, (a.b - a.a) * 0.035 + (c.g - c.a) * 0.03, 0));
    }
    s.colour = h.paint * lerp(1, fine.colour / mean_plaster_a, white ? 0.25 : 0.75) * (white ? 0.97 + 0.06 * wide.r : 0.93 + 0.14 * wide.r * (0.4 + age));
    s.roughness = 0.88;
    Layer old = lay(T_OLD_PLASTER, T_OLD_PLASTER_N, q, 2.9, bumps);
    float3 stain = old.colour / mean_plaster_old_a;
    s.colour *= lerp(1, lerp(lum(stain), stain, 0.5), age * 0.9);
    s.normal = normalize(s.normal + float3(old.normal.xy * age, 0));
    // Rain runs down from the edge of the roof and washes dust along
    float2 run = float2(q.at.x + q.seed, q.at.y * 0.055);
    float streaks = gTex[tex(T_PATTERNS)].SampleGrad(sLinearWrap, run / 1.7, float2(q.dx.x, q.dx.y * 0.055) / 1.7, float2(q.dy.x, q.dy.y * 0.055) / 1.7).r;
    float below = top - q.at.y, somewhere = smoothstep(0.35, 0.75, pattern(q, 41).b), wet = exp(-max(below, 0) / lerp(0.25, 1.6, streaks)) * smoothstep(0.30, 0.90, streaks) * (0.35 + 0.65 * somewhere);
    s.colour *= 1 - wet * (white ? 0.10 : 0.42) * (0.25 + 0.75 * age);
    s.colour *= 1 - 0.16 * age * smoothstep(0.5, 1.0, streaks) * somewhere * (white ? 0.3 : 1);
    // Dirt splashes up from the ground
    float low = 1 - smoothstep(0.05, 0.75 + 0.5 * middle.r, q.at.y);
    if (k != kParapet) s.colour = lerp(s.colour, s.colour * float3(0.60, 0.56, 0.50), low * (white ? 0.25 : 0.7) * (0.5 + 0.5 * middle.g));
    if (age > 0.55 && !white) { // very old: black lichen
        float3 moss = lay(T_MOSSY_PLASTER, T_MOSSY_PLASTER_N, q, 3.1, false).colour / mean_plaster_mossy_a;
        s.colour *= lerp(1, clamp(moss, 0.2, 1.4), (age - 0.55) * 1.4 * smoothstep(0.35, 0.7, wide.b));
    }
    // The foot of the wall
    if (q.at.y > 0 && q.at.y < 0.75 && (k == kHouse || k == kFlats || k == kHotel || k == kSchool)) {
        if (h.a < 0.28) {
            Skin f = fromLayer(lay(T_CLADDING, T_CLADDING_N, q, 2.2, bumps), 1);
            f.colour *= lerp(float3(0.72, 0.82, 1.05), 0.78, h.b) * (1 - 0.4 * low);
            f.occlusion = 0.9;
            s = f;
        } else if (h.a < 0.50) s.colour = lerp(s.colour * 0.66, float3(0.25, 0.22, 0.195), step(0.6, h.b)) * (0.85 + 0.15 * fine.colour.g / mean_plaster_a.g);
        if (h.a < 0.50 && q.at.y > 0.72) s.colour *= 1.18; // upper edge catches the light
    }
    if ((k == kFlats || k == kHotel) && q.at.y > 1) { // the concrete floors show as fine lines
        float y = frac((q.at.y - (h.shop ? 0.9 : 0)) / 3.05) * 3.05;
        s.colour *= 1 - 0.10 * saturate(0.02 / max(q.pixel, 0.004)) * smoothstep(0.03 + q.pixel, 0.0, abs(y - 0.02));
    }
    return s;
}

// ---------------------------------------------------------------- parts of the windows
// Slats of a shutter or a rolling blind. y: metres, step: from slat to slat
Skin slatted(float3 paint, float y, float step_, float pixel, bool tilted, float roughness) {
    Skin s = skin(paint, roughness);
    float f = frac(y / step_), sharp = saturate(1.6 - pixel / step_ * 3);
    if (tilted) {
        s.normal = normalize(float3(0, lerp(0, lerp(0.95, 0.15, f), sharp), 1));
        s.colour *= lerp(0.72, f < 0.16 ? 0.12 : (0.62 + 0.38 * f), sharp);
    } else {
        s.normal = normalize(float3(0, sharp * (f * 2 - 1) * 0.55, 1));
        s.colour *= lerp(0.92, f < 0.10 ? 0.35 : 1, sharp);
    }
    return s;
}
Skin wooden(float3 paint, float2 p, Spot q) { // painted wood, its grain shows a little
    float4 g = gTex[tex(T_WOOD)].SampleGrad(sWrap, p.yx / 0.9, q.dx.yx / 0.9, q.dy.yx / 0.9);
    Skin s = skin(paint * lerp(1, lum(g.rgb) / lum(mean_wood_a), 0.35), 0.55);
    return s;
}
bool frameAt(float2 q, float2 size, float leaves, float rows, float wide) { // q: from the lower corner of the opening
    float leaf = size.x / leaves, x = leaf * 0.5 - abs(frac(q.x / leaf) - 0.5) * leaf, row = size.y / rows, y = row * 0.5 - abs(frac(q.y / row) - 0.5) * row;
    return min(x, min(q.y, size.y - q.y)) < wide || (rows > 1.5 && y < 0.016);
}
Skin doorOfWood(float3 paint, float2 q, float2 size, Spot spot) {
    Skin s = wooden(paint, q, spot);
    float2 half_ = float2(size.x > 1.15 ? size.x * 0.5 : size.x, size.y); // two leaves when it is wide
    float2 c = float2(frac(q.x / half_.x) * half_.x, q.y);
    float2 panel = float2(half_.x - 0.22, c.y < 0.95 ? 0.70 : half_.y - 1.24), from = float2(0.11, c.y < 0.95 ? 0.12 : 1.05), d = min(c - from, from + panel - c);
    float edge = min(d.x, d.y);
    if (edge > 0 && edge < 0.03) s.normal = normalize(float3(d.x < d.y ? (c.x < half_.x * 0.5 ? 0.8f : -0.8f) : 0.0f, d.x < d.y ? 0.0f : (c.y < from.y + panel.y * 0.5 ? 0.8f : -0.8f), 1));
    if (edge > -0.004 && edge < 0.004) s.colour *= 0.55;
    if (min(c.x, half_.x - c.x) < 0.004) s.colour *= 0.3;
    float2 handle = (c - float2(half_.x - 0.055, 1.02)) / float2(0.014, 0.075);
    if (dot(handle, handle) < 1) {
        s = skin(float3(0.60, 0.52, 0.36), 0.28);
        s.metal = 1;
    }
    return s;
}

struct Pane { // the glass of a window
    float2 q, size; // place on it, from the lower corner
    float3 ray;
    float floor_;   // height of its lower edge above the floor of the room
};
Skin glassAt(House h, Bay b, Pane g, float pixel) {
    Skin s = skin(0.02, 0.025);
    s.glass = true;
    s.specular = 0.75; // two panes
    int k = h.style;
    float chance = pick(b.id.x, b.id.y, h.number + 3072), start = 0.15 + 0.7 * pick(b.id.x, b.id.y, h.number + 9216), on = saturate((fNight - start) * 12);
    bool home = !b.shop && !b.entrance && k != kOffice && k != kSchool && k != kIndustry;
    float3 warm = lerp(float3(1.0, 0.68, 0.38), float3(0.90, 0.95, 1.0), step(0.75, frac(chance * 41)));
    float2 tilt = float2(pick(b.id.x, b.id.y, h.number + 60), pick(b.id.x, b.id.y, h.number + 61)) - 0.5; // no pane is exactly straight, and none is exactly flat
    s.normal = normalize(float3(tilt * 0.014 + (float2(valueNoise(g.q * 1.7 + chance * 50), valueNoise(g.q * 1.7 + chance * 50 + 31)) - 0.5) * 0.010, 1));
    uint name = uint(pick(b.id.x, b.id.y, h.number + 5120) * (float(kSigns) - 0.01)), sells = kSells[name];
    float3 size = b.shop ? float3(g.size.x + 0.3, 3.05, 5.5) : float3(g.size.x + 1.1, storeyHeight(k) - 0.3, 4.2);
    float light = 0.10; // of the daylight outside
    if (pixel < 0.045) {
        float3 p = float3(clamp(g.q.x - g.size.x * 0.5, -size.x * 0.49, size.x * 0.49), clamp(g.q.y + g.floor_, 0.01, size.y - 0.01), 0);
        Room r = roomBehind(p, g.ray, size, b.shop, sells, h.number, b.id);
        light = 0.022 + 0.15 / (1 + 0.55 * r.distance * r.distance);
        s.colour = r.colour * light;
        s.shade = 1;
        float curtains = pick(b.id.x, b.id.y, h.number + 19456);
        float power = b.shop ? (chance > 0.18 ? 0.45f : 0.02f) : (b.entrance ? 0.10f : (chance > 0.62 ? 0.12f : 0.0f)) * on; // thousand lux
        s.emission = (r.colour / PI + r.lamp * 6) * warm * power;
        if (home && curtains > 0.30) { // curtains hang behind the glass
            float2 e = g.q - g.size * 0.5 + g.ray.xy / -g.ray.z * 0.12;
            float x = abs(e.x) / (g.size.x * 0.5), open = curtains > 0.78 ? 0 : 0.35 + 0.5 * frac(curtains * 7), fold = sin(e.x * 46 + 2 * sin(e.x * 11));
            if (x > open) {
                float3 cloth = lerp(float3(0.72, 0.70, 0.64), float3(0.55, 0.45, 0.34), step(0.7, pick(b.id.x, b.id.y, h.number + 7168)));
                s.colour = cloth * (0.26 + 0.07 * fold);
                s.shade = 0.35;
                s.emission = cloth / PI * warm * power * (1.0 + 0.25 * fold) * 0.8;
            }
        }
        if (b.entrance) s.colour *= 1.5;
    } else {
        s.colour = lerp(float3(0.014, 0.017, 0.019), float3(0.045, 0.048, 0.046), b.chance);
        s.shade = 0.7;
        s.emission = (b.shop ? 0.05 * step(0.18, chance) : 0.018 * step(0.62, chance) * on) * warm;
    }
    return s;
}

// ---------------------------------------------------------------- rays against things on the wall. z = 0 is the wall, the eye is at z > 0
float hitBox(float3 p, float3 d, float3 lo, float3 hi, out float3 n) { // way along the ray, always < 0; 1 when it passes
    float3 a = (lo - p) / d, b = (hi - p) / d, first = min(a, b), last = max(a, b);
    float t = max(first.x, max(first.y, first.z)), u = min(last.x, min(last.y, last.z));
    n = t == first.z ? float3(0, 0, 1) : (t == first.x ? float3(-sign(d.x), 0, 0) : float3(0, -sign(d.y), 0));
    return t < u && t < 0 ? t : 1;
}
bool blocks(float3 p, float3 d, float3 lo, float3 hi) { // on the way to the sun
    float3 a = (lo - p) / d, b = (hi - p) / d, first = min(a, b), last = max(a, b);
    float t = max(first.x, max(first.y, first.z)), u = min(last.x, min(last.y, last.z));
    return max(t, 0.0015) < u;
}
static const int kNothing = 0, kShutter = 1, kSill = 2, kBoard = 3;

GBuffer ps(WallVertex i) {
    House h = houseFrom(i.look, i.code);
    float3 out_ = normalize(i.normal), up = float3(0, 1, 0), along = normalize(cross(out_, up));
    float3 to = i.world - vEye;
    float distance = length(to);
    to /= distance;
    float3 d = float3(dot(to, along), to.y, min(dot(to, out_), -0.015)), sun = float3(dot(fSunDir, along), fSunDir.y, dot(fSunDir, out_));
    d.xy += select(abs(d.xy) < 1e-4, 1e-4, 0.0);
    sun.xy += select(abs(sun.xy) < 1e-4, 1e-4, 0.0);
    Spot q = spotOn(i.at, float(h.number) * 0.173);
    int k = h.style;
    bool plain = k >= kPlain || i.at.y > 150, foundation = i.at.y < -0.12 && k != kIndustry && k != kGreenhouse && k != kParapet && k != kGarage && k < kChurch;
    float top = h.height > 0 ? h.height : 1000;

    Skin s = (Skin)0;
    float3 hit = 0; // along, up, out: from the point of the wall
    float sharp = q.pixel; // for the choice of details: size of a pixel
    bool done = false;
    if (!plain && !foundation && h.width > 0.05 && sharp < 1.2) {
        Bay b = bayAt(h, i.at);
        float3 p = float3(b.p, 0);
        float2 size = b.hi - b.lo;
        float closed = pick(b.id.x, b.id.y, h.number + 40960);
        bool wood = k == kHouse || k == kIsland || k == kStoneHouse, windows = b.there && !b.shop && !b.entrance;
        bool shutters = windows && wood && !b.door, open = shutters && closed < 0.75, sill = windows && !b.door && k != kOffice && k != kIndustry;
        bool blind = windows && (k == kFlats || k == kHotel), board = b.shop && !b.entrance && h.width > 2;
        float3 paint = woodPaint(k, h.a);

        // Things that stick out of the wall
        float leaf = size.x * 0.5, nearest = 0, t;
        int what = kNothing;
        float3 normal = float3(0, 0, 1), n;
        float3 l0 = float3(b.lo.x - leaf, b.lo.y, 0), l1 = float3(b.lo.x - 0.01, b.hi.y, 0.045), r0 = float3(b.hi.x + 0.01, b.lo.y, 0), r1 = float3(b.hi.x + leaf, b.hi.y, 0.045);
        float3 s0 = float3(b.lo.x - 0.05, b.lo.y - 0.045, 0), s1 = float3(b.hi.x + 0.05, b.lo.y, 0.05);
        float3 g0 = float3(0.03, 2.74, 0), g1 = float3(b.size.x - 0.03, 3.25, 0.14);
        if (sharp < 0.1) {
            if (open) {
                t = hitBox(p, d, l0, l1, n);
                if (t < nearest) nearest = t, what = kShutter, normal = n;
                t = hitBox(p, d, r0, r1, n);
                if (t < nearest) nearest = t, what = kShutter, normal = n;
            }
            if (sill) {
                t = hitBox(p, d, s0, s1, n);
                if (t < nearest) nearest = t, what = kSill, normal = n;
            }
        }
        if (board) {
            t = hitBox(p, d, g0, g1, n);
            if (t < nearest) nearest = t, what = kBoard, normal = n;
        }
        hit = d * nearest;
        float3 at = p + hit;
        if (what == kShutter) {
            float2 c = float2(at.x < b.lo.x ? at.x - l0.x : r1.x - at.x, at.y - b.lo.y);
            float border = min(min(c.x, leaf - c.x), min(c.y, size.y - c.y));
            if (border > 0.055 && normal.z > 0.5) s = slatted(paint, at.y, 0.045, sharp, true, 0.6);
            else s = wooden(paint, at.xy, q);
            if (normal.z < 0.5) s.normal = normal;
            if (border > 0.055 && border < 0.060) s.colour *= 0.5;
            done = true;
        } else if (what == kSill) {
            s = skin(float3(0.60, 0.59, 0.56) * (0.8 + 0.3 * pattern(q, 1.3).r), 0.42);
            s.normal = normal;
            done = true;
        } else if (what == kBoard) {
            float3 back = signPaint(b.id, h.number, b.chance), ink = signInk(back, b.chance);
            float4 dirt = pattern(q, 2.3);
            s = skin(back * (0.80 + 0.25 * dirt.g), 0.38);
            s.normal = normal;
            float on = saturate((fNight - 0.1 - 0.5 * b.chance) * 12) * step(0.30, frac(b.chance * 13));
            if (normal.z > 0.5) {
                float2 box = g1.xy - g0.xy, c = float2(g1.x - at.x, at.y - g0.y), wide = float2(box.y * 0.80 * 10.04, box.y * 0.80); // the picture is ten times as wide as high
                wide *= min(1, box.x * 0.94 / wide.x);
                float2 uv = (c - (box - wide) * 0.5) / wide;
                uint name = uint(pick(b.id.x, b.id.y, h.number + 5120) * (float(kSigns) - 0.01));
                float written = 0;
                if (all(uv > 0) && all(uv < 1)) {
                    float2 cell = float2(name % kSignColumns, name / kSignColumns), scale = kSignCell / wide;
                    written = gTex[tex(T_SHOP_SIGNS)].SampleGrad(sAnisoClamp, (cell + float2(clamp(uv.x, 0.003, 0.997), clamp(1 - uv.y, 0.02, 0.98))) * kSignCell, q.dx * scale, q.dy * scale).r;
                }
                s.colour = lerp(s.colour, ink, written);
                s.emission = lerp(back, ink * 1.4, written) * on * 0.09;
                float rim = min(min(c.x, box.x - c.x), min(c.y, box.y - c.y));
                if (rim < 0.02) {
                    s = skin(float3(0.55, 0.55, 0.54), 0.35);
                    s.metal = 0.8;
                }
            } else s.colour = float3(0.40, 0.40, 0.39);
            done = true;
        } else if (b.there && within(p.xy, b.lo, b.hi)) { // into the opening
            float3 way = float3(((d.x > 0 ? b.hi.x : b.lo.x) - p.x) / d.x, ((d.y > 0 ? b.hi.y : b.lo.y) - p.y) / d.y, -b.depth / d.z);
            // Blinds and closed shutters lie before the window
            float cover = blind ? (closed < 0.3 ? 1.0 : (closed < 0.62 ? closed * 0.9 : 0)) : 0, before = shutters && !open ? 0.03 : b.depth - 0.07;
            bool hides = false;
            if (cover > 0 || (shutters && !open)) {
                float t1 = -before / d.z;
                float3 e = p + d * t1;
                if (t1 < min(way.x, way.y) && (shutters || e.y > b.hi.y - cover * size.y)) {
                    hides = true;
                    hit = d * t1;
                    if (shutters) {
                        float2 c = float2(frac((e.x - b.lo.x) / leaf) * leaf, e.y - b.lo.y);
                        float border = min(min(c.x, leaf - c.x), min(c.y, size.y - c.y));
                        if (border > 0.055) s = slatted(paint, e.y, 0.045, sharp, true, 0.6);
                        else s = wooden(paint, e.xy, q);
                        if (min(c.x, leaf - c.x) < 0.004 || (border > 0.055 && border < 0.060)) s.colour *= 0.4;
                    } else {
                        s = slatted(paint, e.y, 0.05, sharp, false, 0.5);
                        s.colour *= 0.82 + 0.25 * pattern(q, 1.7).r;
                    }
                    s.occlusion = 0.85;
                }
            }
            if (!hides) {
                float far = min(way.x, min(way.y, way.z));
                hit = d * far;
                float3 e = p + hit;
                if (far < way.z) { // side of the opening
                    bool below = far == way.y && d.y < 0;
                    if (below) s = skin(float3(0.60, 0.59, 0.56), 0.45);
                    else s = skin(h.paint * (k == kOffice || k == kIndustry ? 0.5 : 0.92), 0.88);
                    if (b.entrance) s = skin(float3(0.55, 0.53, 0.49), 0.3);
                    s.normal = far == way.x ? float3(-sign(d.x), 0, 0) : float3(0, -sign(d.y), 0);
                    s.occlusion = lerp(0.85, 0.35, saturate(-e.z / b.depth)) * (far == way.y && d.y > 0 ? 0.7 : 1);
                } else {
                    float2 c = e.xy - b.lo;
                    float around = min(min(c.x, size.x - c.x), min(size.y - c.y, c.y + 0.2)), hidden = lerp(0.45, 1, saturate(around / (b.depth * 2.2)));
                    float3 frame = framePaint(k, b.shop || b.entrance, h.a, h.b);
                    bool leafDoor = b.door && wood && !b.entrance;
                    if (leafDoor || (b.door && k == kGarage)) {
                        if (k == kGarage && size.x > 1.5) s = slatted(h.paint * 0.6, c.y, 0.11, sharp, false, 0.5);
                        else s = doorOfWood(paint, c, size, q);
                    } else if (b.door && k == kIndustry) s = slatted(h.paint * 0.55, c.y, 0.11, sharp, false, 0.45);
                    else if (b.shop && !b.entrance && b.chance < 0.20) { // closed: the steel shutter is down
                        s = slatted(float3(0.34, 0.36, 0.37), c.y, 0.09, sharp, false, 0.42);
                        s.metal = 0.6;
                        float4 dirt = pattern(q, 1.9);
                        s.colour = lerp(s.colour, float3(0.22, 0.12, 0.06), smoothstep(0.62, 0.9, dirt.r * 0.7 + dirt.a * 0.3) * 0.5) * (0.75 + 0.3 * dirt.g);
                    } else {
                        float leaves = b.shop ? 3 : (b.entrance ? 2 : (size.x > 2.05 ? 3 : 2)), rows = wood ? 3 : (b.entrance ? 1 : (k == kIndustry ? 2 : 1)), wide = wood ? 0.042 : 0.052;
                        if (k == kIndustry) leaves = 6;
                        if (b.entrance && frac(b.chance * 19) < 0.5) rows = 5;
                        float2 inner = c + d.xy / -d.z * 0.035;
                        bool first = frameAt(c, size, leaves, rows, wide), second = frameAt(inner, size, leaves, rows, wide) || !within(inner, 0, size);
                        if (sharp < 0.09 && (first || second)) {
                            s = skin(frame, 0.36);
                            s.metal = wood || frame.r > 0.4 ? 0 : 0.35;
                            if (!first) s.colour *= 0.45; // the inner side of the frame
                        } else {
                            Pane g;
                            g.q = inner;
                            g.size = size;
                            g.ray = d;
                            g.floor_ = b.shop || b.door ? 0.05 : b.lo.y;
                            s = glassAt(h, b, g, sharp);
                            float part = saturate(leaves * wide * 2 / size.x + 0.08) * smoothstep(0.06, 0.09, sharp); // too small to be seen one by one
                            s.colour = lerp(s.colour, frame * 0.8, part);
                            s.roughness = lerp(s.roughness, 0.3, part);
                        }
                    }
                    s.occlusion *= hidden;
                }
            }
            done = true;
        } else {
            s = plainWall(h, q, top, false);
            if (b.shop && i.at.y > 0) { // slabs of marble between the shop windows
                float3 stone = h.a < 0.4 ? float3(0.52, 0.49, 0.44) : (h.a < 0.7 ? float3(0.13, 0.12, 0.115) : h.paint * 0.7);
                s = over(s, slabs(q, float2(0.45, 0.62), stone, h.a < 0.7 ? 0.28 : 0.7), 1);
            } else if (b.entrance && within(p.xy, b.lo - 0.35, b.hi + 0.35)) s = slabs(q, float2(0.35, 0.62), float3(0.56, 0.54, 0.50), 0.32);
            else if (windows && !b.door && k != kOffice && k != kIndustry) { // water runs down from the ends of the sill
                float2 c = float2(min(abs(p.x - s0.x), abs(p.x - s1.x)), s0.y - p.y);
                float line_ = exp(-sq(c.x / (0.05 + 0.03 * max(c.y, 0)))) * step(0, c.y) * exp(-max(c.y, 0) * 1.4);
                s.colour *= 1 - 0.35 * line_ * (k == kIsland ? 0.4 : 1);
            }
        }

        // The sun: edges of the opening and things on the wall throw shadows
        if (sun.z > 0.01) {
            float3 e = p + hit + s.normal * (done ? 0.002 : 0);
            bool dark = false;
            if (e.z < -0.001) {
                float2 leaves = e.xy + sun.xy * (-e.z / sun.z);
                dark = !within(leaves, b.lo, b.hi);
                e = float3(leaves, 0);
            }
            e.z = max(e.z, 0.0005);
            if (open && sharp < 0.1) dark = dark || (what != kShutter && (blocks(e, sun, l0, l1) || blocks(e, sun, r0, r1)));
            if (sill && sharp < 0.1) dark = dark || (what != kSill && blocks(e, sun, s0, s1));
            if (board) dark = dark || (what != kBoard && blocks(e, sun, g0, g1));
            if (dark) s.shade = 1;
        }
        if (board && what == kNothing) s.occlusion *= lerp(0.55, 1, saturate((2.74 - p.y - hit.y) / 0.5)) ;
        if (!done && sill) { // the shadow of the sky under and beside the things on the wall
            float2 c = float2(max(max(s0.x - p.x, p.x - s1.x), 0), s0.y - p.y);
            if (c.y > 0) s.occlusion *= 1 - 0.45 * exp(-c.y / 0.05 - c.x / 0.04);
        }
    } else s = plainWall(h, q, top, foundation);
    if (!plain && !foundation && h.width > 1.5 && i.at.y < top - 0.8) { // windows smaller than a pixel become a part of the colour
        float share = smoothstep(0.45, 1.15, sharp);
        Skin mean = skin(h.paint * (k == kOffice ? 0.30f : (k == kIndustry ? 0.85f : 0.72f)), 0.6);
        s = over(s, mean, share);
        s.glass = s.glass && share < 0.5;
        s.shade *= 1 - share;
        s.emission = lerp(s.emission, fNight * float3(1, 0.7, 0.42) * 0.003, share);
    }

    // What the rain does
    float wet = fWeather.x * (done ? 0.35 : 0.55);
    if (!s.glass) {
        s.colour *= lerp(1, 0.72, wet);
        s.roughness = lerp(s.roughness, s.roughness * 0.6, wet);
    }
    s.occlusion *= lerp(0.72, 1, saturate(i.at.y / 1.4 + (i.at.y < -0.1 ? 1 : 0)));

    Surface o = defaultSurface();
    o.albedo = s.colour;
    o.normal = normalize(along * s.normal.x + up * s.normal.y + out_ * s.normal.z);
    o.roughness = s.glass ? s.roughness : filteredRoughness(o.normal, s.roughness);
    o.metal = s.metal;
    o.specular = s.specular;
    o.occlusion = s.occlusion;
    o.emission = s.emission;
    o.shade = s.shade;
    o.glint = s.glass;
    float3 seen = i.world + along * hit.x + up * hit.y + out_ * hit.z;
    return pack(o, mul(fViewProjPlain, float4(seen, 1)), mul(vPrevViewProj, float4(seen, 1)));
}

// In reflections: colour of the wall with dark windows
float4 psLit(WallVertex i) : SV_Target {
    House h = houseFrom(i.look, i.code);
    SimpleLight daylight = simpleLight(normalize(i.normal), i.world); // before any branch: some drivers lose their way otherwise
    float3 c = h.paint * 0.92, light = 0;
    if (h.style == kStoneHouse || h.style == kPlain || (i.at.y < -0.12 && h.style < kIndustry)) c = float3(0.28, 0.24, 0.18);
    else if (h.style < kPlain && i.at.y < 150 && h.width > 0.05) {
        Bay b = bayAt(h, i.at);
        if (b.there && within(b.p, b.lo, b.hi)) {
            c = b.door && !b.shop ? 0.12 : 0.035;
            float chance = pick(b.id.x, b.id.y, h.number + 3072);
            light = (b.shop ? 0.06 * step(0.18, chance) : 0.02 * step(0.62, chance) * fNight) * float3(1, 0.72, 0.45);
        } else if (b.shop && b.p.y > 2.74 && b.p.y < 3.25) c = signPaint(b.id, h.number, b.chance);
    }
    return float4(lit(c, daylight) + light, 1);
}

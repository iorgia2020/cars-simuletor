// Real buildings and sights with a measured model: marble, limestone, plaster, panes, tiles ... Models: tools/build_landmarks.py
#include "envlight.hlsli"
#include "world.hlsli"

// must match MATERIALS in tools/landmark_parts.py
static const int kPlaster = 0, kMarble = 1, kAshlar = 2, kPane = 3, kTiles = 4, kLead = 5, kWood = 6, kConcrete = 7, kMetal = 8, kBrick = 9, kRubble = 10, kDark = 11, kGold = 12, kEarth = 13, kBronze = 14,
                 kThatch = 15, kPaving = 16, kWhitewash = 17, kRock = 18, kCloth = 19, kLight = 20, kWater = 21, kPattern = 22, kFluted = 23;

float gap(float at, float size, float width, float pixel) { // 1 on the line between two stones
    float d = abs(frac(at / size + 0.5) - 0.5) * size, w = max(width, pixel);
    return saturate((w - d) / w * 1.6) * min(width / w * 1.3, 1);
}
Layer plain(float3 c, float roughness) {
    Layer l;
    l.colour = c;
    l.roughness = roughness;
    l.normal = float3(0, 0, 1);
    return l;
}

GBuffer ps(WorldVertex i) {
    int kind = int(i.colour.a * 255 + 0.5);
    float3 paint = i.colour.rgb * i.colour.rgb * float3(1.02, 1, 0.98), n = normalize(i.normal);
    float2 at = i.uv.xy;
    bool upright = abs(n.y) < 0.6;
    float height = i.world.y - draw.offset.y; // above the foot of the building
    Spot q = spotOn(at, frac(draw.offset.x * 0.013) * 7 + kind);
    bool bumps = q.pixel < 0.03;
    float4 wide = pattern(q, 23), middle = pattern(q, 5.3), fine = pattern(q, 1.1);
    float streaks = pattern(spotOn(at * float2(1, 0.09), 3.1), 3.7).g; // rain runs down
    Surface o = defaultSurface();
    o.specular = 0.4;
    Layer l = plain(paint, 0.8);
    float strength = 1;
    float3 emission = 0;

    if (kind == kMarble || kind == kFluted || kind == kPattern) {
        l = lay(T_CONCRETE, T_CONCRETE_N, q, 3.7, bumps);
        float vein = smoothstep(0.42, 0.62, middle.r * 0.55 + fine.g * 0.45), old = saturate(lum(paint) * 1.6 - 0.35);
        float3 honey = float3(0.93, 0.80, 0.60), grey = float3(0.72, 0.74, 0.76);
        l.colour = paint * lerp(1, lum(l.colour) / lum(mean_concrete_a), 0.32);
        l.colour *= lerp(1, honey, covers(0.45, wide.g * 0.5 + streaks * 0.5, 0.6) * 0.75 * old) * lerp(1, grey, vein * 0.22);
        l.colour *= 1 - 0.30 * covers(0.24, streaks * 0.7 + wide.r * 0.3, 0.35);
        l.roughness = 0.52;
        strength = 0.35;
        if (kind != kFluted && upright) { // courses of blocks with fine joints
            float row = floor(at.y / 0.52), joint = max(gap(at.y, 0.52, 0.004, q.pixel), gap(at.x + 0.62 * fmod(abs(row), 2), 1.24, 0.004, q.pixel));
            l.colour *= (0.95 + 0.10 * hash21(float2(floor((at.x + 0.62 * fmod(abs(row), 2)) / 1.24), row))) * (1 - 0.34 * joint);
        }
    } else if (kind == kAshlar) {
        l = lay(T_ASHLAR, T_ASHLAR_N, q, 3.0, bumps);
        l.colour = lerp(lum(l.colour) / lum(mean_ashlar_a), l.colour / mean_ashlar_a, 0.6) * paint * (0.80 + 0.36 * wide.r) * (1 - 0.22 * covers(0.3, streaks, 0.4));
        l.roughness = 0.88;
    } else if (kind == kPlaster) {
        l = lay(T_PLASTER, T_PLASTER_N, q, 2.6, bumps);
        l.colour = paint * lerp(1, l.colour / mean_plaster_a, 0.45) * (0.88 + 0.22 * wide.g);
        l.colour *= 1 - 0.20 * covers(0.28, streaks * 0.6 + middle.b * 0.4, 0.4) - 0.16 * smoothstep(1.4, 0.1, height + middle.r) * (upright ? 1 : 0);
        l.roughness = 0.86;
        strength = 0.6;
    } else if (kind == kWhitewash) { // painted by hand every spring, never quite even
        l = lay(T_PLASTER, T_PLASTER_N, q, 3.4, bumps);
        l.colour = min(paint * 1.02, 0.80) * lerp(1, lum(l.colour) / lum(mean_plaster_a), 0.30) * (0.93 + 0.10 * middle.g);
        l.colour *= lerp(1, float3(0.86, 0.84, 0.79), covers(0.22, streaks * 0.5 + wide.b * 0.5, 0.4) * 0.6);
        l.roughness = 0.9;
        strength = 1.4;
    } else if (kind == kPane) { // a window with its wooden frame; uv.zw: 0..1 over it
        float2 t = i.uv.zw, dt = max(float2(length(float2(ddx(t.x), ddy(t.x))), length(float2(ddx(t.y), ddy(t.y)))), 1e-6), da = float2(length(float2(ddx(at.x), ddy(at.x))), length(float2(ddx(at.y), ddy(at.y))));
        float2 size = clamp(da / dt, 0.2, 40), p = t * size, edge = min(p, size - p);
        float bar = 0.045, w = max(q.pixel, 0.004), wood = 1 - smoothstep(bar + 0.03 - w, bar + 0.03 + w, min(edge.x, edge.y));
        float columns = max(round(size.x / 0.75), 1), rows = max(round(size.y / 0.85), 1);
        float2 cell = float2(size.x / columns, size.y / rows), d = abs(frac(p / cell + 0.5) - 0.5) * cell;
        float thick = saturate(0.05 / max(q.pixel, 0.05));
        wood = max(wood, (1 - smoothstep(bar * 0.6 - w, bar * 0.6 + w, min(d.x, d.y))) * thick);
        bool open = upright && size.x > 0.3;
        if (!open) wood = 0;
        float curtain = open ? step(0.55, hash21(floor(at / 4.1) + 5)) * smoothstep(0.1, 0.5, t.y) * (0.55 + 0.45 * sin(p.x * 40) * saturate(1 - q.pixel * 60)) : 0;
        float3 inside = lerp(float3(0.020, 0.024, 0.026), float3(0.20, 0.19, 0.17), curtain * 0.7);
        l = plain(lerp(inside, float3(0.60, 0.58, 0.53) * (0.8 + 0.3 * fine.g), wood), lerp(0.05, 0.55, wood));
        l.normal = float3((middle.rg - 0.5) * 0.02 * (1 - wood), 1);
        o.specular = lerp(0.6, 0.4, wood);
        emission = float3(1.0, 0.72, 0.42) * 0.9 * fNight * (1 - wood) * step(0.62, hash21(floor(at / float2(3.3, 2.9)) + 11)) * (0.5 + 0.5 * curtain);
    } else if (kind == kTiles) {
        l = lay(T_ROOFTILE, T_ROOFTILE_N, q, 3.0, bumps);
        l.colour = lerp(lum(l.colour / mean_rooftile_a), l.colour / mean_rooftile_a, 0.45) * lerp(paint, float3(0.36, 0.17, 0.10), 0.35) * 0.86 * (0.78 + 0.44 * wide.r);
        l.colour = lerp(l.colour, float3(0.135, 0.128, 0.100) * (0.6 + 0.8 * middle.a), covers(0.25, middle.g * 0.65 + wide.b * 0.35, 0.35) * 0.55);
        l.roughness = 0.88;
        l.normal = lerp(float3(0, 0, 1), l.normal, smoothstep(0.03, 0.008, q.pixel));
        strength = 1.5;
    } else if (kind == kLead || kind == kBronze) {
        float seam = gap(at.x, 0.62, 0.02, q.pixel);
        l = plain(paint * (0.75 + 0.5 * middle.r) * (1 - 0.35 * seam) * (1 - 0.3 * covers(0.3, streaks, 0.4)), kind == kLead ? 0.5 : 0.42);
        o.metal = kind == kLead ? 0.4 : 0.6;
    } else if (kind == kWood) {
        l = lay(T_WOOD, T_WOOD_N, spotOn(at.yx, 2), 1.6, bumps);
        l.colour = paint * lerp(1, lum(l.colour) / lum(mean_wood_a), 0.55) * (1 - 0.3 * gap(at.x, 0.14, 0.006, q.pixel));
        l.roughness = 0.6;
        strength = 0.6;
    } else if (kind == kConcrete || kind == kPaving) {
        bool slabs = kind == kPaving;
        l = lay(slabs ? T_PAVING : T_CONCRETE, slabs ? T_PAVING_N : T_CONCRETE_N, q, slabs ? 2.4 : 3.2, bumps);
        l.colour = paint * lerp(1, l.colour / (slabs ? mean_paving_a : mean_concrete_a), 0.7) * (0.82 + 0.30 * wide.g) * (1 - 0.2 * covers(0.3, streaks, 0.4));
        l.roughness = 0.82;
    } else if (kind == kMetal) {
        l = plain(paint * (0.9 + 0.15 * middle.g) * (1 - 0.4 * gap(at.x, 1.5, 0.008, q.pixel) * (upright ? 1 : 0)), 0.34);
        o.metal = 0.15;
        o.specular = 0.5;
    } else if (kind == kBrick) {
        float row = floor(at.y / 0.075), x = at.x + 0.125 * fmod(abs(row), 2), line_ = max(gap(at.y, 0.075, 0.010, q.pixel), gap(x, 0.25, 0.010, q.pixel));
        l = plain(lerp(paint * (0.70 + 0.55 * hash21(float2(floor(x / 0.25), row))) * (0.8 + 0.3 * wide.r), float3(0.40, 0.37, 0.32), line_ * 0.8), 0.9);
        l.normal = float3((fine.rg - 0.5) * 0.3, 1);
    } else if (kind == kRubble || kind == kRock) {
        if (kind == kRock) {
            l = lay(T_CLIFF, T_CLIFF_N, q, 6.5, bumps);
            float3 big = look(T_CLIFF, placeOn(at), 260).rgb / mean_cliff_a;
            l.colour = lerp(lum(l.colour) / lum(mean_cliff_a), l.colour / mean_cliff_a, 0.6) * paint * (0.55 + 0.45 * lum(big)) * (0.8 + 0.4 * wide.r);
        } else {
            l = lay(T_STONE, T_STONE_N, q, 2.8, bumps);
            l.colour = lerp(lum(l.colour) / lum(mean_stone_a), l.colour / mean_stone_a, 0.55) * paint * (0.8 + 0.36 * wide.g);
        }
        l.roughness = 0.92;
        strength = 1.6;
    } else if (kind == kThatch) { // reeds that hang down
        float reed = pattern(spotOn(at * float2(1, 0.06), 1.7), 0.35).r, row = frac(at.y / 0.55);
        l = plain(paint * (0.45 + 0.9 * reed) * (0.65 + 0.45 * row) * (0.8 + 0.4 * wide.g), 0.95);
        l.normal = float3((reed - 0.5) * 1.6, -0.3 * row, 1);
    } else if (kind == kEarth) {
        l = lay(T_SOIL, T_SOIL_N, q, 5, bumps);
        l.colour = l.colour / mean_soil_a * paint;
        l.roughness = 0.95;
    } else if (kind == kGold) {
        l = plain(paint * (0.85 + 0.3 * middle.g), 0.28);
        o.metal = 0.85;
    } else if (kind == kDark) {
        l = plain(paint, 0.45);
    } else if (kind == kLight) {
        l = plain(0.7, 0.3);
        emission = float3(1.0, 0.78, 0.50) * (0.2 + 9 * fNight);
    } else if (kind == kWater) {
        float2 a = at + fTime * 0.3;
        l = plain(float3(0.05, 0.17, 0.18), 0.05);
        l.normal = float3((pattern(spotOn(a, 1), 1.3).rg - 0.5) * 0.25, 1);
    } else if (kind == kCloth) {
        l = plain(paint, 0.95);
        o.translucency = 0.3;
    }

    float3 along = upright || n.y < 0.999 ? normalize(float3(-n.z, 0, n.x) + float3(1e-6, 0, 0)) : float3(1, 0, 0), rise = upright || n.y < 0.999 ? cross(along, n) : float3(0, 0, -1);
    if (rise.y < 0) rise = -rise;
    float occlusion = 1;
    if (kind == kFluted) { // hollows between sharp edges: 20 on a Doric shaft
        float phase = frac(i.uv.z), seen = smoothstep(0.55, 0.12, q.pixel / max(abs(length(float2(ddx(at.x), ddy(at.x))) / max(length(float2(ddx(i.uv.z), ddy(i.uv.z))), 1e-6)), 1e-3)) * saturate(i.uv.w);
        n = normalize(n + along * ((phase - 0.5) * 1.5 * seen) * (dot(cross(n, float3(0, 1, 0)), along) > 0 ? -1 : 1) * -1);
        occlusion = 1 - 0.38 * sin(phase * PI) * seen;
    }
    l.normal = normalize(float3(l.normal.xy * strength, l.normal.z));
    o.normal = normalize(along * l.normal.x + rise * l.normal.y + n * l.normal.z);
    float3 eye = vEye - i.world;
    if (dot(n, eye) < 0) o.normal = -o.normal;
    float wet = fWeather.x;
    if (kind != kPane && kind != kWater) {
        l.colour *= lerp(1, 0.70, wet);
        l.roughness = lerp(l.roughness, upright ? 0.5 : 0.25, wet * 0.8);
    }
    o.albedo = min(l.colour, 0.85);
    o.roughness = filteredRoughness(o.normal, clamp(l.roughness, 0.03, 1));
    o.occlusion = occlusion * saturate(0.45 + 0.55 * l.normal.z);
    // Floodlights from below, warm, as they burn every night on the monuments
    if (kind != kPane && kind != kWater && kind != kLight) emission += o.albedo * float3(1.0, 0.74, 0.44) * fNight * 1.15 * saturate(1.15 - height / 34) * (0.55 + 0.45 * saturate(1 - o.normal.y));
    o.emission = emission;
    return pack(o, i.now, i.before);
}

float4 psLit(WorldVertex i) : SV_Target {
    int kind = int(i.colour.a * 255 + 0.5);
    float3 c = i.colour.rgb * i.colour.rgb;
    if (kind == kPane) c = float3(0.05, 0.06, 0.065);
    return float4(litSurface(min(c, 0.78), normalize(i.normal), i.world), 1);
}

// Roofs: tiles, slate, sheet metal, flat roofs, domes, greenhouses, swimming pools
#include "envlight.hlsli"
#include "world.hlsli"

static const int kFlatRoof = 0, kTiles = 1, kSheet = 2, kPainted = 3, kDome = 4, kFilm = 5, kPool = 6, kLead = 7; // written in src/world/map/Town.cpp

float3 aged(float3 colour, float3 paint, float natural) { return lerp(lum(colour), colour, natural) * paint; } // natural: how much of the photographed hue stays

GBuffer ps(WorldVertex i) {
    int kind = int(i.uv.z + 0.5);
    float seed = i.uv.w * 0.1371;
    float3 n = normalize(i.normal), paint = i.colour.rgb * i.colour.rgb, place = i.world - draw.offset;
    bool upright = abs(n.y) < 0.6;
    float2 at = kind == kTiles || kind == kSheet || kind == kDome || kind == kLead ? i.uv.xy : (upright ? float2(place.x * -n.z + place.z * n.x, place.y) : place.xz * float2(1, -1));
    Spot q = spotOn(at, seed);
    bool bumps = q.pixel < 0.03;
    float4 wide = pattern(q, 19), middle = pattern(q, 4.7);
    float a = frac(seed * 5.31), b = frac(seed * 11.7);

    Surface o = defaultSurface();
    o.specular = 0.35;
    Layer l;
    l.normal = float3(0, 0, 1);
    float strength = 1;
    if (kind == kTiles) {
        bool grey = max(max(paint.r, paint.g), paint.b) - min(min(paint.r, paint.g), paint.b) < 0.06;
        float age = 0.25 + 0.75 * b;
        if (grey) { // the stone slabs of the mountain villages
            l = lay(T_SLATE, T_SLATE_N, q, 7.5, bumps);
            l.colour = aged(l.colour / mean_slate_a, float3(0.205, 0.200, 0.190), 0.35);
            strength = 1.5;
        } else if (a < 0.72) {
            l = lay(T_ROOFTILE, T_ROOFTILE_N, q, 3.0, bumps);
            l.colour = aged(l.colour / mean_rooftile_a, lerp(paint, float3(0.36, 0.17, 0.10), 0.45) * 0.78, 0.45);
            strength = 1.5;
        } else {
            l = lay(T_FLAT_TILE, T_FLAT_TILE_N, q, 2.6, bumps);
            l.colour = aged(l.colour / mean_roofflat_a, lerp(paint, float3(0.33, 0.15, 0.09), 0.5) * 0.80, 0.45);
            strength = 1.4;
        }
        l.colour *= 0.78 + 0.44 * wide.r;
        l.colour = lerp(l.colour, float3(0.135, 0.128, 0.100) * (0.6 + 0.8 * middle.a), covers(0.42 * age, middle.g * 0.65 + wide.b * 0.35, 0.35) * 0.62); // lichen
        l.roughness = 0.88;
        l.normal = lerp(float3(0, 0, 1), l.normal, smoothstep(0.03, 0.008, q.pixel));
    } else if (kind == kSheet) {
        float4 t = gTex[tex(T_SHEET)].SampleGrad(sWrap, at.yx / 2.1, q.dx.yx / 2.1, q.dy.yx / 2.1);
        l.colour = paint * lerp(1, lum(t.rgb) / lum(mean_sheet_a), 0.6) * (0.75 + 0.35 * wide.g);
        float2 ribs = at.x / 0.30;
        l.normal = float3(0.55 * cos(ribs.x * 2 * PI) * saturate(1.5 - q.pixel / 0.10), 0, 1);
        float rust = covers(0.30 * b, middle.r * 0.6 + wide.b * 0.4, 0.2);
        l.colour = lerp(l.colour, float3(0.17, 0.075, 0.035), rust * 0.75);
        l.roughness = lerp(0.42, 0.85, rust);
        o.metal = 0.45 * (1 - rust);
    } else if (kind == kFlatRoof) {
        float stain = covers(0.45, middle.g * 0.55 + wide.r * 0.45, 0.45);
        if (lum(paint) > 0.75) { // islands: white
            l = lay(T_PLASTER, T_PLASTER_N, q, 2.6, bumps);
            l.colour = float3(0.76, 0.755, 0.74) * lerp(1, l.colour / mean_plaster_a, 0.5) * (1 - 0.16 * stain);
        } else if (a < 0.42) { // grey screed with joints
            l = lay(T_CONCRETE, T_CONCRETE_N, q, 3.2, bumps);
            float2 g = abs(frac(at / 3.4) - 0.5) * 3.4;
            float joint = smoothstep(1.7 - 0.02 - q.pixel, 1.7 - 0.01, max(g.x, g.y)) * saturate(0.03 / q.pixel);
            l.colour = aged(l.colour / mean_concrete_a, float3(0.33, 0.32, 0.30), 0.6) * (1 - 0.45 * stain) * (1 - 0.4 * joint);
        } else if (a < 0.66) { // cement tiles
            l = lay(T_PAVER, T_PAVER_N, q, 3.2, bumps);
            l.colour = aged(l.colour / mean_paver_a, float3(0.38, 0.355, 0.315), 0.5) * (1 - 0.40 * stain);
        } else if (a < 0.86) { // sheets of bitumen with silver paint
            l = lay(T_CONCRETE, T_CONCRETE_N, q, 1.7, bumps);
            float x = abs(frac(at.x) - 0.5);
            float seam = smoothstep(0.5 - 0.03 - q.pixel, 0.5 - 0.02, x) * saturate(0.05 / q.pixel);
            l.colour = aged(l.colour / mean_concrete_a, float3(0.30, 0.31, 0.32), 0.2) * (1 - 0.35 * stain) * (1 - 0.45 * seam);
            l.roughness = 0.55;
            o.metal = 0.25;
        } else { // red or white coating
            l = lay(T_PLASTER, T_PLASTER_N, q, 2.0, bumps);
            l.colour = (b < 0.5 ? float3(0.30, 0.115, 0.075) : 0.62) * lerp(1, l.colour / mean_plaster_a, 0.6) * (1 - 0.35 * stain);
        }
        l.roughness = max(l.roughness, 0.55);
        l.colour *= 0.86 + 0.28 * wide.g;
    } else if (kind == kDome) {
        l = lay(T_PLASTER, T_PLASTER_N, q, 2.6, bumps);
        l.colour = paint * lerp(1, l.colour / mean_plaster_a, 0.35) * (0.9 + 0.2 * wide.r);
        l.roughness = 0.38;
        strength = 0.6;
    } else if (kind == kLead) {
        float x = abs(frac(at.x / 0.62) - 0.5) * 0.62;
        float seam = smoothstep(0.31 - 0.02 - q.pixel, 0.31 - 0.01, x) * saturate(0.04 / q.pixel);
        l.colour = float3(0.24, 0.27, 0.28) * (0.75 + 0.5 * middle.r) * (1 - 0.35 * seam);
        l.roughness = 0.5;
        o.metal = 0.5;
    } else if (kind == kFilm) {
        float x = abs(frac(at.x / 2.0) - 0.5) * 2;
        l.colour = lerp(float3(0.46, 0.50, 0.48), 0.30, smoothstep(0.96 - q.pixel, 0.97, x) * saturate(0.06 / q.pixel)) * (0.8 + 0.3 * wide.g);
        l.normal = float3(cos(at.x * PI) * 0.12, 0, 1);
        l.roughness = 0.2;
        o.specular = 0.5;
    } else if (kind == kPool) {
        float3 eye = normalize(vEye - i.world), down = refract(-eye, float3(0, 1, 0), 0.75);
        float deep = 1.5;
        float2 floor_ = at + down.xz * float2(1, -1) / max(-down.y, 0.3) * deep, tile = abs(frac(floor_ / 0.30) - 0.5);
        Spot w = q;
        w.at = floor_ + fTime * float2(0.21, 0.13);
        float c0 = pattern(w, 2.3).a;
        w.at = floor_ - fTime * float2(0.17, 0.19) + 5;
        float light = pow(saturate(1 - abs(c0 - pattern(w, 2.9).a) * 3), 6);
        l.colour = float3(0.16, 0.52, 0.60) * (max(tile.x, tile.y) > 0.47 ? 0.82 : 1) * (0.75 + 0.8 * light);
        w.at = at + fTime * float2(0.4, 0.3);
        float4 r = pattern(w, 1.9);
        l.normal = float3((r.ra - 0.5) * 0.10, 1);
        l.roughness = 0.03;
        o.specular = 0.5;
    } else {
        l = lay(T_PLASTER, T_PLASTER_N, q, 2.2, bumps);
        l.colour = min(paint, 0.78) * lerp(1, l.colour / mean_plaster_a, 0.7) * (0.82 + 0.30 * wide.g) * (1 - 0.25 * covers(0.4, middle.r, 0.4) * (upright ? 0.5 : 1));
    }

    float wet = fWeather.x;
    if (kind != kPool) {
        l.colour *= lerp(1, 0.66, wet);
        l.roughness = lerp(l.roughness, upright ? 0.5 : 0.28, wet * 0.8);
    }
    o.albedo = min(l.colour, 0.85);
    o.roughness = clamp(l.roughness, 0.03, 1);
    l.normal = normalize(float3(l.normal.xy * strength, l.normal.z));
    float3 along = upright || n.y < 0.999 ? normalize(float3(-n.z, 0, n.x) + float3(1e-6, 0, 0)) : float3(1, 0, 0), rise = upright || n.y < 0.999 ? cross(along, n) : float3(0, 0, -1);
    if (rise.y < 0) rise = -rise;
    o.normal = normalize(along * l.normal.x + rise * l.normal.y + n * l.normal.z);
    o.roughness = filteredRoughness(o.normal, o.roughness);
    o.occlusion = saturate(0.4 + 0.6 * l.normal.z);
    return pack(o, i.now, i.before);
}

float4 psLit(WorldVertex i) : SV_Target {
    int kind = int(i.uv.z + 0.5);
    float3 c = i.colour.rgb * i.colour.rgb * (kind == kFlatRoof ? 0.62 : 0.8);
    if (kind == kPool) c = float3(0.10, 0.36, 0.42);
    return float4(litSurface(min(c, 0.78), normalize(i.normal), i.world), 1);
}

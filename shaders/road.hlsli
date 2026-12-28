// Greek roads: photographed asphalt that gets older, wheel paths, cracks, repairs; paving stones; dirt tracks; water after rain
#ifndef ROAD_HLSLI
#define ROAD_HLSLI
#include "world.hlsli"

// Rings of falling drops; returns the slope of the water
float2 rainRipples(float2 q, float rain) {
    float2 slope = 0;
    for (int layer = 0; layer < 3; layer++) {
        float2 p = q * (5.0 + layer * 1.7) + layer * 7.3, i = floor(p);
        for (int n = 0; n < 4; n++) {
            float2 c = i + float2(n & 1, n >> 1), h = hash22(c + layer * 31);
            float t = frac(fTime * (1.1 + 0.4 * h.x) + h.y), on = step(hash21(c + floor(fTime * (1.1 + 0.4 * h.x) + h.y) * 17.1), rain);
            float2 d = p - (c + 0.2 + 0.6 * h);
            float r = length(d), w = (r - t * 0.75) * 26;
            slope += on * normalize(d + 1e-4) * sin(w) * exp(-w * w * 0.05) * (1 - t) * (1 - t);
        }
    }
    return slope * 0.35;
}
// Where water stays after rain; the same for the asphalt and the paint on it
float puddleAt(Place p) { return fWeather.z * smoothstep(0.60, 0.74, pattern(p, 547).g * 0.75 + pattern(p, 2731).r * 0.25); }

Surface roadSurface(WorldVertex i) {
    Surface o = defaultSurface();
    float3 wn = normalize(i.normal);
    Place p = placeOn(i.world.xz);
    float2 q = patternPlace(i.world);
    float distance = length(i.world - fCamera), close = 1 - smoothstep(30, 170, distance);
    float material = i.colour.r * 3, old = i.colour.g, away = i.colour.b; // away from a junction
    float side = i.uv.x, halfWidth = i.uv.y, toEdge = i.uv.z, along = i.uv.w;
    { // on the corners of junctions the distance to the border changes slowly inside of a triangle: real metres again, or the gutter gets points
        float2 px = ddx(i.world.xz), py = ddy(i.world.xz);
        float ex = ddx(toEdge), ey = ddy(toEdge), area = px.x * py.y - px.y * py.x;
        if (abs(area) > 1e-9) toEdge /= clamp(length(float2(ex * py.y - ey * px.y, ey * px.x - ex * py.x) / area), 0.25, 1);
    }
    float4 wide = pattern(p, 27), middle = pattern(p, 163), fine = pattern(p, 1171); // 300 m, 50 m, 7 m
    bool bumps = distance < 90;
    Layer l;
    float height = 1, strength = 1;

    if (material > 1.5) { // dirt track
        l = lay(T_GRAVEL, T_GRAVEL_N, p, 4096, bumps);
        Layer soil = lay(T_SOIL, T_SOIL_N, p, 1638, bumps);
        l.colour *= float3(0.78, 0.86, 1.02);
        soil.colour *= float3(1.35, 1.25, 1.10);
        l = blend(l, soil, covers(0.45, middle.g * 0.7 + fine.g * 0.3, 0.3));
        float rut = away * smoothstep(0.55, 0.15, abs(abs(side) - 0.72));
        l.colour *= lerp(1, 0.84, rut) * (0.85 + 0.3 * wide.r);
        float weeds = away * smoothstep(0.42, 0.12, abs(side) + fine.r * 0.25 - 0.1) * smoothstep(0.35, 0.65, middle.r);
        if (weeds > 0.01) {
            Layer x = lay(T_GRASS, T_GRASS_N, p, 5120, bumps);
            x.colour *= float3(0.78, 0.80, 0.70);
            l = blend(l, x, weeds);
        }
        height = 1 - rut * 0.6;
        strength = 1.3;
    } else if (material > 0.5) { // paving stones
        float4 a = look(T_COBBLE, p, 5851);
        float3 e = a.rgb / mean_cobble_a;
        l.colour = lerp(e, lum(e), 0.45) * float3(0.275, 0.255, 0.225) * (0.8 + 0.4 * middle.r);
        l.roughness = 0.74;
        l.normal = bumps ? unpackNormal(look(T_COBBLE_N, p, 5851)) : float3(0, 0, 1);
        strength = 1.25;
        height = saturate(lum(e) * 0.8);
        if (fSkyMove.w > 0.5) {
            float4 lane = whiteJoints(q, max(fwidth(q.x), fwidth(q.y)), middle.g * fine.r * 1.6);
            l.colour = lane.rgb * (0.86 + 0.28 * fine.g);
            l.roughness = lane.a;
            l.normal = float3(0, 0, 1);
        }
    } else {
        float worn = saturate(old * 0.95 + (wide.g - 0.5) * 0.35), age = smoothstep(0.30, 0.90, old);
        float broken = covers(age * 0.26, middle.b * 0.75 + wide.r * 0.25, 0.06);
        float3 aim = lerp(0.060, 0.128, worn) * float3(1.025, 1.0, 0.960) * (0.90 + 0.20 * middle.r);
        l = lay(T_ASPHALT, T_ASPHALT_N, p, 4096, bumps); // 2 m, even grain
        float3 e = lerp(1, l.colour / mean_asphalt_a, 0.80);
        if (broken > 0.01) { // the photograph of the old surface has wide cracks: only where the road is broken
            Layer x = lay(T_OLD_ASPHALT, T_OLD_ASPHALT_N, p, 3413, bumps); // 2.4 m
            e = lerp(e, x.colour / mean_asphalt_old_a, broken * close);
            l.normal = lerp(l.normal, x.normal, broken * close);
        }
        e *= 0.94 + 0.12 * fine.a;
        l.colour = lerp(e, lum(e), 0.65) * aim;
        height = saturate(lum(e) * 0.7);
        float pale = covers(worn * 0.55, middle.g * 0.6 + wide.b * 0.4, 0.45);
        if (pale > 0.01) { // the bitumen is gone, grey stone shows
            Layer x = lay(T_PALE_ASPHALT, T_PALE_ASPHALT_N, p, 2825, bumps);
            x.colour = lerp(x.colour / mean_asphalt_pale_a, lum(x.colour) / lum(mean_asphalt_pale_a), 0.6) * aim * 1.10;
            l = blend(l, x, pale * 0.8);
        }
        if (broken * close > 0.01) {
            Layer x = lay(T_CRACKED_ASPHALT, T_CRACKED_ASPHALT_N, p, 2341, bumps); // 3.5 m
            x.colour = lum(x.colour) / lum(mean_asphalt_cracked_a) * aim;
            l = blend(l, x, smoothstep(0.35, 0.9, broken) * close * 0.8);
        }
        // Repairs: long rectangles sawn out of a lane and filled again, trenches of pipes across the street, sealed with bitumen
        float metres = along >= 0 ? along : -1 - along;
        [loop] for (int kind = 0; kind < 2; kind++) {
            float cell = kind ? 61 : 27, number = floor(metres / cell);
            float4 h = float4(hash22(float2(number + kind * 517, floor(old * 255 + 0.5) + 3)), hash22(float2(number + kind * 91, floor(old * 255 + 0.5) + 71)));
            float2 middle_ = float2((number + 0.5) * cell, 0), half_ = float2(0.28 + 0.25 * h.z, 99);
            if (kind == 0) {
                half_ = float2(lerp(0.7, 11, h.y * h.y), lerp(0.35, max(halfWidth * 0.48, 0.6), h.z));
                middle_.y = (h.w < 0.5 ? -1 : 1) * (halfWidth - half_.y - 0.25 * h.w);
            }
            float2 d2 = abs(float2(metres, side) - middle_) - half_ + (fine.rg - 0.5) * 0.05;
            float d = max(d2.x, d2.y), here = step(h.x, kind ? (along >= 0 ? 0.30 : 0.04) : 0.05 + 0.30 * age) * smoothstep(0.905, 0.985, away);
            float inside = here * smoothstep(0.03, -0.03, d);
            if (inside > 0.01) {
                Layer x = lay(T_ASPHALT, T_ASPHALT_N, p, 4096, bumps);
                x.colour = lum(x.colour) / lum(mean_asphalt_a) * lerp(0.046, 0.082, h.w) * float3(1.01, 1, 0.98);
                l = blend(l, x, inside * 0.92);
            }
            l.colour = lerp(l.colour, 0.024, here * (1 - smoothstep(0.015, 0.055, abs(d) + (fine.a - 0.5) * 0.03)) * 0.85 * close);
        }
        // Tyres polish and darken two paths in every lane, oil drips between them
        if (away > 0.01) {
            uint code = uint(i.colour.a * 255 + 0.5); // see rcol in RoadSurface.cpp
            float laneWidth = 2.4 + 0.1 * (code >> 4), from = -halfWidth + 0.27 * (code & 15), to = halfWidth - 0.27 * fmod(floor(i.colour.r * 255 + 0.5), 85);
            float x = side - from, centre = (floor(x / laneWidth) + 0.5) * laneWidth, used = (code >> 4) < 15 && side > from && side < to ? 1 : 0;
            float path = used * smoothstep(0.46, 0.08, abs(abs(x - centre) - 0.78)), oil = used * smoothstep(0.45, 0.05, abs(x - centre));
            if (along >= 0 && halfWidth < 5.3) { // narrow streets of towns: the paths of the wheels are swept and pale, between them it is dark and rough
                l.colour *= 1 + 0.30 * path * away * (0.6 + 0.6 * middle.r) - 0.20 * oil * away * (0.6 + 0.7 * fine.r);
            } else l.colour *= 1 - 0.15 * path * away * (0.7 + 0.6 * middle.r);
            l.colour *= 1 - 0.10 * oil * away * (0.5 + 0.9 * fine.r);
            l.roughness -= 0.10 * path * away;
            if (halfWidth < 5 && halfWidth > 2.2) { // where the two strips of asphalt meet
                float seam = smoothstep(0.030, 0.004, abs(side + (fine.g - 0.5) * 0.05)) * step(0.35, old) * away * close * smoothstep(0.3, 0.5, middle.g);
                l.colour *= 1 - 0.55 * seam;
            }
        }
        // Dust and small stones at the edge
        if (along < 0) { // outside of the towns the asphalt ends in a ragged edge: pieces have broken off, gravel lies on it
            float4 tiny = pattern(p, 5851);
            float rough_ = smoothstep(0.20, 0.36, old); // not on motorways and national roads
            float ragged = toEdge - 0.12 * (1 - rough_) + rough_ * ((fine.r - 0.42) * 0.55 + (tiny.g - 0.5) * 0.16) + (tiny.a - 0.5) * lerp(0.03, 0.10, rough_), soft = max(fwidth(toEdge), 0.02);
            float gone = smoothstep(-0.10 - soft, -0.10 + soft, ragged), film = smoothstep(-0.95, -0.10, ragged) * smoothstep(0.40, 0.72, middle.g * 0.6 + fine.b * 0.5);
            Layer x = lay(T_GRAVEL, T_GRAVEL_N, p, 5461, bumps);
            x.colour *= float3(0.72, 0.80, 0.98);
            l.colour = lerp(l.colour, x.colour * 0.92, film * lerp(0.12, 0.45, rough_) * smoothstep(0.3, 0.6, lum(x.colour) / 0.21)); // single stones and sand on the asphalt
            l.colour *= 1 - 0.55 * smoothstep(-0.20, -0.11, ragged) * (1 - gone) * close; // the broken edge, seen from its side
            l = blend(l, x, gone);
        }
        float dust = along < 0 ? 0 : smoothstep(-0.65, 0.02, toEdge + (fine.r - 0.5) * 0.5);
        if (dust > 0.01) {
            float3 g = look(T_GRAVEL, p, 5461).rgb * float3(0.70, 0.78, 0.95);
            l.colour = lerp(l.colour, g, dust * 0.65 * smoothstep(0.35, 0.65, lum(g) / 0.21 * 0.5 + dust * 0.3));
        }
        if (along >= 0) { // town street: concrete gutter with drains, manhole covers
            float gutter = smoothstep(-0.34, -0.32, toEdge) * smoothstep(60, 110, distance); // near the eye there are strips, see kerbs in RoadSurface.cpp
            float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
            l.colour = lerp(l.colour, float3(0.31, 0.30, 0.275) * concrete * (1 - 0.35 * fine.g), gutter);
            l.colour *= 1 - 0.18 * smoothstep(-0.75, -0.33, toEdge) * (0.5 + fine.g); // water runs there and leaves its dirt
            float2 m = float2(fmod(along, 47) - 23.5, side - (hash21(float2(floor(along / 47), halfWidth * 7)) - 0.5) * halfWidth);
            float d = length(m);
            if (d < 0.36 && away > 0.93) {
                l.colour = lerp(float3(0.085, 0.08, 0.075), 0.05, step(0.5, frac(m.x * 9)) * step(0.5, frac(m.y * 9)) * close);
                l.colour *= 1 - 0.7 * smoothstep(0.31, 0.33, d) * (1 - smoothstep(0.34, 0.36, d));
                l.roughness = 0.45;
            }
        }
    }

    // Rain: first a film, then puddles where the road is low
    float3 bump = l.normal;
    float wet = fWeather.x, puddle = 0;
    if (wet > 0.001) {
        puddle = puddleAt(p);
        float film = wet * (0.85 + 0.15 * (1 - height));
        l.colour *= lerp(1, 0.46, film);
        l.roughness = lerp(l.roughness, lerp(0.14, 0.32, height), film);
        l.roughness = lerp(l.roughness, 0.03, puddle);
        bump.xy *= lerp(1, 0.08, puddle) * lerp(1, 0.55, film);
        if (fWeather.y > 0.01 && distance < 45) bump.xy += rainRipples(q, saturate(fWeather.y * 1.2)) * max(puddle, film * 0.35) * (1 - smoothstep(20, 45, distance));
    }

    o.albedo = l.colour;
    o.roughness = clamp(l.roughness, 0.03, 1);
    o.specular = lerp(0.35, 0.5, wet);
    o.normal = flatNormal(wn, normalize(float3(bump.xy * close, bump.z)), strength);
    o.occlusion = lerp(1, 0.6 + 0.4 * height, close * 0.7);
    return o;
}

#endif

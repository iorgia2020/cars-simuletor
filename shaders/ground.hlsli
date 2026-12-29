// Greek ground. The satellite picture gives every place its own colour, photographed materials give it stones, soil and grass.
#ifndef GROUND_HLSLI
#define GROUND_HLSLI
#include "world.hlsli"

// Kinds of land (Corine and OpenStreetMap)
// 1 rock 2 bare 3 grass 4 bushes 5 high forest 6 pines 7 field 8 olives 9 vines 10 fruit 11 town 12 industry 13 beach 14 marsh 15 park 16 oaks 18 square
// How much of the ground is covered by dry or green grass, loose stones, needles and leaves, concrete
static const float4 kCoverA[19] = {
    float4(0.35, 0.25, 0.05, 0), float4(0.12, 0.55, 0, 0),    float4(0.35, 0.25, 0.05, 0), float4(0.42, 0.34, 0.06, 0), float4(0.42, 0.30, 0.06, 0),
    float4(0.14, 0.08, 0.85, 0), float4(0.24, 0.10, 0.66, 0), float4(0.74, 0.05, 0, 0),    float4(0.42, 0.14, 0.05, 0), float4(0.22, 0.12, 0, 0),
    float4(0.52, 0.06, 0.05, 0), float4(0.40, 0.14, 0, 0.30), float4(0.20, 0.26, 0, 0.45), float4(0, 0.10, 0, 0),       float4(0.85, 0, 0.10, 0),
    float4(1, 0, 0, 0),          float4(0.22, 0.10, 0.70, 0), float4(0.35, 0.25, 0.05, 0), float4(0, 0, 0, 1)};
// bare rock, sand, watered green, marble slabs
static const float4 kCoverB[19] = {
    float4(0.05, 0, 0, 0), float4(0.62, 0, 0, 0),    float4(0.05, 0, 0, 0),    float4(0.16, 0, 0, 0), float4(0.10, 0, 0, 0), float4(0.04, 0, 0.05, 0), float4(0.05, 0, 0.08, 0),
    float4(0, 0, 0.05, 0), float4(0, 0, 0.12, 0),    float4(0, 0, 0, 0),       float4(0, 0, 0.40, 0), float4(0, 0, 0.15, 0), float4(0, 0, 0, 0),       float4(0, 1, 0, 0),
    float4(0, 0, 0.70, 0), float4(0, 0, 1, 0),       float4(0.03, 0, 0.12, 0), float4(0, 0, 0, 0),    float4(0, 0, 0, 1)};

int landAt(int2 c) { return min(int(gTexArrayUint[draw.texClass].Load(int4(clamp(c, 0, 127), draw.sliceClass, 0)).r), 18); }

float3 satelliteColour(float2 metres) {
    float2 uv = (metres / draw.tile.z * draw.tile.w + draw.border) / (draw.tile.w + 2 * draw.border);
    float3 s = gTexArray[draw.texColour].Sample(sAnisoClamp, float3(uv, draw.sliceColour)).rgb;
    return s * s * 0.58;
}
// Colours the plants of the summer pictures for the season
float3 seasonColour(float3 s, float height) {
    float hi = max(s.r, max(s.g, s.b)), lo = min(s.r, min(s.g, s.b));
    float plants = smoothstep(0.20, 0.45, (hi - lo) / max(hi, 0.01)) * smoothstep(1.5, 5, height), green = fSeason.w * 0.75 + fSeason.x * 0.6;
    return lerp(s, lum(s) * float3(0.86, 1.10, 0.48), plants * green);
}

// Lines between slabs; size in metres
float joints(float2 q, float2 size, float width, out float2 slab) {
    float2 t = q / size, f = frac(t), w = max(fwidth(t), 1e-5), half_ = width * 0.5 / size;
    slab = floor(t);
    float2 d = min(f, 1 - f), l = 1 - smoothstep(half_, half_ + w * 1.2, d);
    return max(l.x, l.y) * (1 - smoothstep(0.25, 0.7, max(w.x, w.y)));
}

// Athens: yellow and white in turn on the kerbs, 80 cm each; the same as in structure.hlsl
float4 stripes(float along, float wear) {
    float f = frac(along / 1.6), w = max(fwidth(along) / 1.6, 1e-4);
    float yellow = w > 0.5 ? 0.5 : smoothstep(0, w, f) * (1 - smoothstep(0.5, 0.5 + w, f));
    return float4(lerp(float3(0.62, 0.61, 0.57), float3(0.62, 0.36, 0.035), yellow), 1 - 0.75 * smoothstep(0.55, 0.80, wear));
}

Surface groundSurface(WorldVertex i) {
    Surface o = defaultSurface();
    float2 local = i.world.xz - draw.offset.xz;
    float3 wn = normalize(i.normal);
    float height = i.world.y, distance = length(i.world - fCamera), toRoad = i.uv.x, pavement = i.uv.y, town = i.colour.r, bigCity = i.colour.g, toWater = i.uv.z;
    Place p = placeOn(i.world.xz);
    Place g = onSlope(p, i.world, wn, ditherNoise(i.position.xy)); // for the textures; the large patterns stay
    float2 q = patternPlace(i.world);
    float4 wide = pattern(p, 21), middle = pattern(p, 137); // repeat after 390 m and 60 m
    float3 s = seasonColour(satelliteColour(draw.tile.xy + local + (middle.rg - 0.5) * 9), height);
    float slope = 1 - wn.y, steep = smoothstep(0.20, 0.36, slope), close = 1 - smoothstep(70, 420, distance);
    float3 colour, bump = float3(0, 0, 1);
    float pillar = smoothstep(0.020, 0.032, i.colour.a) * (1 - smoothstep(0.045, 0.060, i.colour.a)); // the bare rocks of Meteora, see Core::Rocks
    steep = max(steep, pillar);
    bool athens = bigCity > 0.97 && i.uv.w > 0.5; // tiles lie along the street: its direction comes in steps of 3 degrees
    float turn = (round(i.uv.w) - 1) * 3.14159265 / 60;
    bool bends = false;
    if (athens) { // on corners the distance to the road grows slowly inside of a triangle: real metres again, or the painted kerb becomes a patch
        float2 px = ddx(i.world.xz), py = ddy(i.world.xz);
        float ex = ddx(toRoad), ey = ddy(toRoad), area = px.x * py.y - px.y * py.x;
        if (abs(area) > 1e-9) {
            toRoad /= clamp(length(float2(ex * py.y - ey * px.y, ey * px.x - ex * py.x) / area), 0.12, 1);
            ex = ddx(i.uv.w), ey = ddy(i.uv.w);
            bends = length(float2(ex * py.y - ey * px.y, ey * px.x - ex * py.x) / area) > 1.2;
        }
        if (bends) turn = 0; // round a corner the direction changes inside of a triangle: tiles that lie straight instead of bent ones
    }
    float2 tiled = float2(local.x * cos(turn) + local.y * sin(turn), -local.x * sin(turn) + local.y * cos(turn));
    float roughness = 0.95, laid = 0, rocky = 0;
    float3 rockNormal = 0;

    if (draw.flags & 1) {
        float4 fine = pattern(p, 1171); // 7 m
        float grain = fine.a - 0.5;
        // Kinds of land around this place; their borders wander
        float2 c = (draw.tile.xy + local + (middle.rg - 0.5) * 26 + (fine.rg - 0.5) * 5) / 16 - 0.5;
        int2 ci = int2(floor(c));
        float2 cf = smoothstep(0.2, 0.8, c - ci);
        int k00 = landAt(ci), k10 = landAt(ci + int2(1, 0)), k01 = landAt(ci + int2(0, 1)), k11 = landAt(ci + int2(1, 1));
        float4 A = lerp(lerp(kCoverA[k00], kCoverA[k10], cf.x), lerp(kCoverA[k01], kCoverA[k11], cf.x), cf.y);
        float4 B = lerp(lerp(kCoverB[k00], kCoverB[k10], cf.x), lerp(kCoverB[k01], kCoverB[k11], cf.x), cf.y);
        float built = lerp(0.12, 1, saturate(max(town, bigCity))); // between the houses of a village there is soil and grass
        A.x += B.w * (1 - saturate(town * 2)) * 0.4, B.w *= saturate(town * 2); // no slabs in the fields
        A = float4(A.x + A.w * (1 - built) * 0.45, A.y + A.w * (1 - built) * 0.25, A.z, A.w * built);
        float island = smoothstep(0.27, 0.31, bigCity) * (1 - smoothstep(0.42, 0.48, bigCity)); // Cyclades and Dodecanese: thin dry grass, stones, granite
        A.xyz = lerp(A.xyz, float3(A.x * 0.70, saturate(A.y + 0.16 * (1 - A.w)), A.z * 0.6), island);
        B.xz = lerp(B.xz, float2(saturate(B.x + 0.10 * (1 - A.w)), B.z * 0.15), island);
        A.x = saturate(A.x + 0.30 * (1 - smoothstep(1, 9, toRoad)) * (1 - A.w)); // weeds along the road
        float beach = (1 - smoothstep(3, 9, toWater + middle.r * 4)) * step(height, 5) * (1 - A.w) * (1 - steep);
        B.y = max(B.y, beach);
        A.xyz *= 1 - B.y * 0.8;
        // Lawns, parks and beaten earth with their real outlines
        laid = i.colour.a;
        float earth = smoothstep(0.08, 0.20, laid) * (1 - smoothstep(0.30, 0.45, laid)), park = smoothstep(0.30, 0.45, laid) * (1 - smoothstep(0.65, 0.80, laid)), lawn = smoothstep(0.65, 0.80, laid);
        A = lerp(A, float4(0.04, 0.45, 0.04, 0), earth), B = lerp(B, 0, earth);
        A = lerp(A, float4(0.50, 0.10, 0.22, 0), park), B = lerp(B, float4(0.02, 0, 0.30, 0), park);
        A = lerp(A, float4(1, 0, 0, 0), lawn), B = lerp(B, float4(0, 0, 1, 0), lawn);

        float u1 = smoothstep(0.06, 0.94, wide.r * 0.42 + middle.r * 0.43 + fine.r * 0.15 + grain * 0.12), u2 = smoothstep(0.06, 0.94, wide.g * 0.35 + middle.g * 0.45 + fine.g * 0.2 + grain * 0.15);
        float u3 = smoothstep(0.04, 0.96, middle.b * 0.65 + fine.r * 0.35);
        float rockAmount = saturate(B.x + smoothstep(0.05, 0.24, slope) * 0.9 * (1 - A.w));
        float grass = covers(A.x, u1, 0.30), stones = covers(saturate(A.y + smoothstep(0.11, 0.20, slope) * 0.45 * (1 - A.w) * (1 - A.z)), u2, 0.22), litter = covers(A.z, smoothstep(0.05, 0.95, middle.g * 0.6 + fine.g * 0.4), 0.35), yard = covers(A.w, u2, 0.10);
        float rock = covers(rockAmount, u3, 0.14), sand = B.y;
        bool bumps = distance < 110;

        // Colour of grass through the year; some spots stay green in summer
        float3 dry = fSeason.x * float3(0.115, 0.165, 0.052) + fSeason.y * float3(0.355, 0.275, 0.150) + fSeason.z * float3(0.275, 0.225, 0.125) + fSeason.w * float3(0.105, 0.142, 0.055);
        float3 lush = float3(0.072, 0.118, 0.036);
        float3 grassColour = lerp(dry, lush, saturate(B.z + smoothstep(0.86, 0.97, wide.g) * 0.5 * (1 - island))) * (0.85 + 0.3 * middle.g);
        grassColour *= lerp(1, clamp(s * 1.10 / dry, 0.55, 1.5), 0.55 * (1 - B.z));

        // The satellite sees the same mixture from above: every material takes a part of its colour
        float follow = lerp(0.45, 0.85, smoothstep(30, 300, distance)) * lerp(1, 0.45, max(A.w, B.w)) * (1 - 0.8 * beach);
        float3 real = clamp(s, 0.03, 0.6);

        Layer l = lay(T_SOIL, T_SOIL_N, g, 1171, bumps);
        l.colour *= 0.55 + 0.45 * lum(look(T_SOIL, g, 131).rgb) / lum(mean_soil_a);
        l.colour *= lerp(1, clamp(real * 1.08 / mean_soil_a, 0.5, 2), follow);
        if (stones > 0.01) {
            Layer x = lay(T_SCREE, T_SCREE_N, g, 4551, bumps);
            x.colour *= lerp(1, clamp(real * 1.35 / mean_scree_a, 0.5, 1.8), follow * 0.8);
            l = blend(l, x, grown(stones, x.colour, mean_scree_a) * 0.9);
        }
        if (litter > 0.01) {
            Layer x = lay(T_LITTER, T_LITTER_N, g, 4819, bumps);
            x.colour *= float3(0.62, 0.55, 0.50) * lerp(1, clamp(real * 0.85 / (mean_litter_a * 0.58), 0.5, 1.6), follow * 0.7);
            l = blend(l, x, grown(litter, x.colour, mean_litter_a * 0.58));
        }
        if (grass > 0.01) {
            Layer x = lay(T_GRASS, T_GRASS_N, g, 5120, bumps);
            float3 e = x.colour / mean_grass_a;
            x.colour = lerp(e, lum(e), 0.4) * grassColour * (0.7 + 0.3 * lum(look(T_GRASS, g, 613).rgb) / lum(mean_grass_a));
            l = blend(l, x, grown(grass, e, 1));
        }
        if (rock > 0.01) {
            Layer x = lay(T_OUTCROP, T_OUTCROP_N, g, 585, bumps);
            float plants = smoothstep(0.35, 0.65, (x.colour.g - x.colour.b) / max(x.colour.g, 0.01)) ; // the photograph has green grass between the rocks
            float3 stone = lum(x.colour) * float3(1.05, 1.0, 0.91) * 1.75;
            stone *= lerp(1, clamp(real * 1.25 / 0.19, 0.6, 1.6), follow * 0.7);
            x.colour = lerp(stone, lum(x.colour) / 0.12 * lerp(grassColour, l.colour, 0.5) * 0.9, plants);
            x.roughness = max(x.roughness, 0.7);
            l = blend(l, x, rock);
        }
        if (sand > 0.01) {
            Layer x = lay(T_SAND, T_SAND_N, g, 1638, bumps);
            x.colour *= float3(1.42, 1.38, 1.22) * lerp(0.42, 1, smoothstep(-0.3, 2.2, toWater + fine.r * 0.8));
            x.roughness = lerp(0.35, 0.9, smoothstep(0, 1.6, toWater));
            float shingle = covers(0.35, u2, 0.12);
            if (shingle > 0.01) x = blend(x, lay(T_GRAVEL, T_GRAVEL_N, g, 5461, bumps), shingle);
            l = blend(l, x, sand);
        }
        if (yard > 0.01 && B.w < 0.9) {
            Layer x = lay(T_CONCRETE, T_CONCRETE_N, g, 2731, bumps);
            x.colour *= float3(0.78, 0.77, 0.78) * (0.8 + 0.3 * middle.r) * lerp(1, clamp(real * 1.3 / 0.23, 0.6, 1.5), 0.5);
            l = blend(l, x, yard);
        }
        if (B.w > 0.01) { // marble slabs of a square
            float2 slab;
            float line_ = joints(q, float2(1, 0.5), 0.012, slab);
            Layer x = lay(T_CONCRETE, T_CONCRETE_N, g, 2731, false);
            x.colour = lerp(float3(0.46, 0.43, 0.38), float3(0.54, 0.51, 0.46), hash21(slab)) * (0.45 + 0.55 * x.colour / mean_concrete_a) * (1 - 0.45 * line_);
            x.roughness = 0.62;
            l = blend(l, x, smoothstep(0.4, 0.6, B.w));
        }
        if (steep > 0.01) { // bare rock: grey limestone, reddish where iron or the satellite says so
            float3 small_, large_, iron_;
            float along = abs(wn.x) > abs(wn.z) ? i.world.z : i.world.x;
            Layer x = onRock(T_GREY_CLIFF, T_GREY_CLIFF_N, p, i.world, wn, 1489, bumps, small_), big = onRock(T_CLIFF, T_CLIFF_N, p, i.world, wn, 262, distance < 900, large_);
            float3 e = x.colour / mean_cliff_grey_a, f = lum(big.colour / mean_cliff_a);
            float reddish = saturate((s.r - s.b) / max(s.r, 0.02) * 1.5 - 0.42), iron = covers(0.10 + 0.55 * reddish, wide.b * 0.55 + middle.b * 0.45, 0.22);
            if (iron > 0.01) { // the broken, warmer kind
                Layer y = onRock(T_CLIFF, T_CLIFF_N, p, i.world, wn, 1260, bumps, iron_);
                e = lerp(e, y.colour / mean_cliff_a, iron), small_ = lerp(small_, iron_, iron);
            }
            iron *= 1 - pillar;
            float3 stone = lerp(lerp(float3(0.318, 0.298, 0.262), float3(0.225, 0.205, 0.178), pillar), float3(0.330, 0.245, 0.165), iron) * lerp(1, clamp(lum(s) / 0.17, 0.75, 1.3), 0.6);
            float beds = pattern(p, 3.1).r * 0.04 + (height + (i.world.x * 0.05 - i.world.z * 0.035)) / 5.5; // layers of different kinds of stone, thick and thin
            float layer = hash21(float2(floor(beds), 5)), crack = smoothstep(0.10, 0.0, abs(frac(beds) - 0.5) * 2 - 0.02 + (fine.g - 0.5) * 0.25);
            x.colour = stone * lerp(e, lum(e), 0.35) * lerp(1, f, 0.72) * lerp(1, lerp(0.84, 1.12, layer) * (1 - 0.40 * crack), 1 - 0.6 * pillar);
            float drips = smoothstep(0.52, 0.80, pattern(placeOn(float2(along * 3.1, height * 0.16)), 331).g * 0.75 + middle.r * 0.25); // dark streaks where water runs down
            x.colour *= 1 - lerp(0.42, 0.62, pillar) * drips * smoothstep(0.30, 0.55, slope);
            x.colour *= lerp(1, 0.78 + 0.62 * smoothstep(0.55, 0.85, slope) * middle.b, pillar); // dark weathered tops, paler walls
            x.colour = lerp(x.colour, x.colour * float3(0.80, 0.86, 0.62), 0.55 * smoothstep(0.55, 0.85, u3)); // lichen
            x.roughness = 0.9;
            // Plants and earth hold on where it is less steep: a border like torn paper instead of a soft one
            float bare = smoothstep(-0.05, 0.05, slope - 0.265 + (u3 - 0.5) * 0.16 + (fine.b - 0.5) * 0.09 + (lum(e) - 1) * 0.05);
            bare = max(bare, pillar * smoothstep(0.10, 0.16, slope + (1 - u3) * 0.30 + 0.02)); // thin grass only in the hollows
            l = blend(l, x, bare);
            rockNormal = small_ * close + large_ * 1.25;
            rocky = bare;
        }

        colour = lerp(l.colour, s * (0.80 + 0.40 * middle.r * wide.g + 0.2 * (fine.g - 0.5)), smoothstep(60, 420, distance) * 0.85 * (1 - 0.85 * rocky));
        colour = lerp(colour, float3(0.30, 0.285, 0.252) * (0.65 + 0.7 * fine.r), 0.60 * rock * (1 - rocky) * smoothstep(90, 420, distance)); // from far away the bare stones still show between the grass
        bump = l.normal;
        roughness = l.roughness;
        if (toWater < 0.5) { // sea floor: sand, stones and dark meadows of sea grass
            float below = smoothstep(0.5, -1.0, toWater), meadow = covers(0.42 * smoothstep(-6, -30, toWater), u2, 0.10), boulders = covers(0.25, u3, 0.08);
            float3 floor_ = lerp(float3(0.44, 0.40, 0.32) * (0.8 + 0.4 * fine.r), float3(0.17, 0.15, 0.12) * (0.6 + 0.8 * fine.g), boulders);
            colour = lerp(colour, lerp(floor_, float3(0.035, 0.050, 0.028), meadow), below);
        }

        // Edge of the road and pavement
        if (toRoad < 40) {
            if (pavement < 0.01 && pavement > -0.5 && i.colour.b < 0.3) { // gravel and dust beside the asphalt
                float4 tiny = pattern(p, 5851);
                float reach = toRoad + (middle.g - 0.4) * 0.9 + (fine.r - 0.5) * 0.9 + (tiny.g - 0.5) * 0.5, edge = 1 - smoothstep(0.45, 0.95, reach);
                if (edge > 0.01) {
                    Layer x = lay(T_GRAVEL, T_GRAVEL_N, p, 5461, bumps); // the same stones as on the edge of the asphalt
                    x.colour *= float3(0.72, 0.80, 0.98) * lerp(1, clamp(real / 0.2, 0.7, 1.4), 0.35 * smoothstep(0.1, 0.7, toRoad));
                    colour = lerp(colour, x.colour, edge);
                    bump = lerp(bump, x.normal, edge);
                    roughness = lerp(roughness, x.roughness, edge);
                }
            } else if (toRoad < pavement + 0.06 && pavement < 35 && laid < 0.1) {
                float2 slab;
                float line_ = joints(q, 0.4, 0.012, slab);
                float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
                float grime = middle.r * fine.g;
                float3 c0 = lerp(float3(0.36, 0.345, 0.315), float3(0.43, 0.405, 0.36), hash21(slab)) * (0.55 + 0.45 * concrete) * (1 - 0.45 * line_) * (1 - 0.4 * grime);
                float3 slabBump = float3(0, 0, 1);
                if (hash21(floor((q + float2(middle.g * 9, 0)) / 170) + 3) < 0.62) {
                    float3 e = look(T_PAVER, p, 2560).rgb / mean_paver_a;
                    c0 = float3(0.36, 0.35, 0.325) * lerp(e, lum(e), 0.5) * (1 - 0.35 * grime);
                    slabBump = unpackNormal(look(T_PAVER_N, p, 2560));
                }
                if (athens && hash21(floor((q + float2(middle.g * 9, 0)) / 230) + 11) < 0.80) { // tiles of 40 cm, nine by nine knobs: rose, some of them mended with grey
                    float2 tile, knob, t = tiled;
                    float gap = joints(t, 0.4, 0.007, tile), groove = joints(t, 0.4 / 9, 0.008, knob), r = hash21(tile);
                    float3 rose = lerp(float3(0.385, 0.190, 0.195), float3(0.300, 0.150, 0.160), r);
                    rose = lerp(rose, float3(0.33, 0.315, 0.285), step(0.965, hash21(tile + 5)));
                    c0 = rose * (0.5 + 0.5 * concrete) * (1 - 0.55 * gap) * (1 - 0.34 * groove) * (1 - 0.35 * grime) * (0.85 + 0.3 * middle.b);
                    // rows of dark tiles beside the strip for the blind, on some stretches
                    float stretch = hash21(floor((q + float2(middle.g * 9, 0)) / 95) + 23);
                    if (stretch < 0.45 && toRoad > 1.0 && toRoad < 1.8) c0 = lerp(0.075, 0.105, r) * float3(1, 1.03, 1.10) * (0.5 + 0.5 * concrete) * (1 - 0.5 * gap) * (1 - 0.3 * groove) * (1 + 0.5 * grime);
                    // covers of shafts in their frames
                    float cell = floor(tiled.x / 13), which = hash21(float2(cell, floor(turn * 40) + 3));
                    float2 m = abs(float2(tiled.x - (cell + 0.2 + 0.6 * hash21(float2(cell, 9))) * 13, toRoad - 1.55));
                    if (which < 0.42 && pavement > 2.0 && max(m.x, m.y) < 0.33) {
                        float2 chequer;
                        float plate_ = joints(tiled, 0.05, 0.012, chequer);
                        c0 = max(m.x, m.y) > 0.30 ? 0.045 : float3(0.075, 0.074, 0.072) * (1 - 0.35 * plate_) * (0.7 + 0.6 * fine.r);
                    }
                    slabBump = float3(0, 0, 1);
                }
                if (pavement > 1.9 && bigCity > 0.5) { // yellow strip for the blind; only where the kerb is straight and the pavement flat, not on islands and walls
                    float2 ax = ddx(q), ay = ddy(q);
                    float det = ax.x * ay.y - ax.y * ay.x, rx = ddx(toRoad), ry = ddy(toRoad);
                    float2 rise = abs(det) > 1e-12 ? float2(rx * ay.y - ry * ax.y, ry * ax.x - rx * ay.x) / det : float2(1, 0); // how fast the distance to the road grows
                    float strip = smoothstep(0.58, 0.60, toRoad) * (1 - smoothstep(0.98, 1.0, toRoad)) * smoothstep(0.86, 0.94, length(rise)) * (1 - smoothstep(0.02, 0.06, slope)) * (bends ? 0 : 1);
                    if (athens) { // plates with ribs, yellow once
                        float2 plate_, rib;
                        float gap = joints(tiled, 0.4, 0.008, plate_), ribs = joints(float2(0.02, tiled.y), 0.4 / 7, 0.020, rib);
                        c0 = lerp(c0, lerp(float3(0.50, 0.385, 0.17), float3(0.40, 0.32, 0.18), hash21(plate_)) * (0.6 + 0.4 * concrete) * (1 - 0.5 * gap) * (1 - 0.3 * ribs) * (1 - 0.4 * grime), strip);
                    } else c0 = lerp(c0, float3(0.52, 0.40, 0.12) * (0.6 + 0.4 * concrete), strip * 0.85);
                }
                if (fSkyMove.w > 0.5) {
                    float4 lane = whiteJoints(q, max(fwidth(q.x), fwidth(q.y)), middle.g * fine.r * 1.6);
                    c0 = lane.rgb * (0.86 + 0.28 * fine.g), slabBump = float3(0, 0, 1);
                }
                float kerb = (1 - smoothstep(0.15, 0.17, toRoad)) * smoothstep(60, 110, distance); // near the eye it is a strip of its own
                float3 stone = float3(0.47, 0.455, 0.42) * (0.5 + 0.5 * concrete);
                if (athens) {
                    float stretch = hash21(float2(floor(tiled.x / 24), 7));
                    float4 c = stripes(stretch < 0.55 || pavement < 1.7 ? tiled.x : 0.2, middle.g * 0.6 + fine.r * 0.4);
                    if (stretch > 0.80 && pavement > 1.7) c.a = 0;
                    stone = lerp(stone * 0.85, c.rgb * (0.5 + 0.5 * concrete), c.a);
                }
                colour = lerp(c0, stone, kerb);
                roughness = 0.80;
                bump = lerp(float3(0, 0, 1), slabBump, (1 - kerb) * (1 - smoothstep(20, 60, distance)));
            } else if (town > 0.5) { // concrete yards along the street
                float city = step(0.5, bigCity) * (B.z > 0.6 || A.z > 0.5 ? 0 : 1);
                float y = 1 - smoothstep(pavement + lerp(3, 9, city), pavement + lerp(9, 24, city), toRoad + (middle.r - 0.5) * 5 * city);
                y *= lerp(0.55, 0.94, city) * (1 - saturate(laid * 8));
                float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
                float3 poured = float3(0.27, 0.255, 0.235) * concrete * (1 - 0.3 * middle.g * fine.r);
                if (city > 0) { // the yards of Athens: poured in squares of three metres, every one of another year, weeds in the joints, old repairs
                    float2 plate_;
                    float near_ = 1 - smoothstep(35, 80, distance), gap = joints(q, float2(3.2, 3.2), 0.018, plate_) * near_, age = hash21(plate_ + 7), oil = smoothstep(0.62, 0.80, middle.b * 0.6 + fine.b * 0.4);
                    poured = lerp(float3(0.255, 0.245, 0.228), float3(0.335, 0.315, 0.285), age) * (0.35 + 0.65 * concrete) * (1 - 0.28 * middle.g * fine.r) * (1 - 0.30 * oil);
                    if (age > 0.86) poured = lerp(float3(0.40, 0.375, 0.335), float3(0.30, 0.17, 0.12), step(0.93, age)) * (0.5 + 0.5 * concrete) * (1 - 0.35 * joints(q, float2(0.4, 0.4), 0.010, plate_) * near_); // small tiles
                    poured *= 1 - 0.55 * gap;
                    poured = lerp(poured, float3(0.075, 0.095, 0.035) * (0.6 + 0.8 * fine.r), gap * smoothstep(0.48, 0.66, fine.g * 0.5 + middle.r * 0.5) * 0.85);
                }
                colour = lerp(colour, poured, y);
                bump = lerp(bump, float3(0, 0, 1), y * city);
                roughness = lerp(roughness, 0.84, y);
            }
            float hold = pavement > 0.01 && pavement < 35 ? smoothstep(0.24, 0.34, slope) * (1 - smoothstep(pavement + 4, pavement + 9, toRoad)) : 0;
            if (hold > 0.01) { // a wall of concrete holds the ground beside a street that goes down
                float2 wall = abs(wn.x) > abs(wn.z) ? float2(q.y, height) : float2(q.x, height), wx = ddx(wall), wy = ddy(wall), panel;
                float3 a = gTex[tex(T_CONCRETE)].SampleGrad(sWrap, wall / 2.7, wx / 2.7, wy / 2.7).rgb / mean_concrete_a, b = gTex[tex(T_CONCRETE)].SampleGrad(sWrap, wall / 11 + 0.4, wx / 11, wy / 11).rgb / mean_concrete_a;
                float line_ = joints(wall, float2(2.4, 1.2), 0.015, panel), stain = gTex[tex(T_CONCRETE)].SampleGrad(sWrap, wall * float2(0.45, 0.04), wx * float2(0.45, 0.04), wy * float2(0.45, 0.04)).g / mean_concrete_a.g;
                float3 c = float3(0.33, 0.32, 0.30) * lerp(a, a * b, 0.6) * lerp(0.72, 1.05, saturate(stain * 0.8)) * lerp(0.93, 1.04, hash21(panel)) * (1 - 0.4 * line_ * close);
                colour = lerp(colour, c, hold);
                bump = lerp(bump, float3(0, 0, 1), hold);
                roughness = lerp(roughness, 0.86, hold);
            }
        }
        if (i.colour.b > 0.01) { // squares, pedestrian streets, courts: the kind is in the width of the pavement
            float seen = smoothstep(0.42, 0.58, i.colour.b), kerb = (1 - smoothstep(0.15, 0.17, toRoad)) * smoothstep(60, 110, distance), grime = middle.r * fine.g;
            float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a, c0, plate = float3(0, 0, 1);
            float smoothness = 0.78;
            float2 slab;
            if (pavement < 45 && athens) { // the squares of Athens: grey blocks of 20 x 10 cm in bond, borders and rows of rose ones
                float2 b = q / float2(0.205, 0.105);
                b.x += 0.5 * fmod(abs(floor(b.y)), 2);
                float2 f = frac(b), w = max(fwidth(q) / float2(0.205, 0.105), 1e-4), e2 = min(f, 1 - f);
                float line_ = max(1 - smoothstep(0.02, 0.02 + w.x * 1.2, e2.x), 1 - smoothstep(0.04, 0.04 + w.y * 1.2, e2.y)) * (1 - smoothstep(0.25, 0.7, max(w.x, w.y)));
                float r = hash21(floor(b)), rows = step(frac(q.x / 7.2), 0.085) + step(frac(q.y / 7.2), 0.085) + step(toRoad, 0.75);
                float3 grey = lerp(float3(0.205, 0.210, 0.205), float3(0.33, 0.335, 0.32), r), rose = lerp(float3(0.33, 0.185, 0.175), float3(0.42, 0.25, 0.235), r);
                c0 = lerp(grey, rose, saturate(rows + step(0.985, hash21(floor(b) + 7)))) * (0.45 + 0.55 * concrete) * (1 - 0.55 * line_) * (1 - 0.35 * grime);
            } else if (pavement < 45) { // slabs of concrete or stone, rows of a darker kind between them
                float line_ = joints(q, 0.5, 0.010, slab), row = step(frac(q.x / 6), 0.0833) + step(frac(q.y / 6), 0.0833);
                float3 e = look(T_PAVING, p, 3413).rgb / mean_paving_a;
                c0 = lerp(float3(0.40, 0.385, 0.35), float3(0.45, 0.43, 0.385), hash21(slab)) * lerp(e, lum(e), 0.6) * (1 - 0.42 * line_) * (1 - 0.32 * grime) * (1 - 0.34 * saturate(row));
            } else if (pavement < 55) { // marble
                float line_ = joints(q + float2(0, 0), float2(0.9, 0.6), 0.006, slab);
                float vein = smoothstep(0.45, 0.62, middle.g * 0.5 + fine.b * 0.5);
                c0 = lerp(float3(0.56, 0.54, 0.50), float3(0.64, 0.62, 0.575), hash21(slab)) * lerp(1, concrete, 0.25) * (1 - 0.16 * vein) * (1 - 0.35 * line_) * (1 - 0.22 * grime);
                smoothness = 0.42;
            } else if (pavement < 65) { // cobbles
                float3 e = look(T_COBBLE, p, 5851).rgb / mean_cobble_a;
                c0 = lerp(e, lum(e), 0.45) * float3(0.29, 0.27, 0.24) * (0.8 + 0.4 * middle.r);
                plate = unpackNormal(look(T_COBBLE_N, p, 5851));
            } else if (pavement < 75) { // painted courts
                float3 green = float3(0.055, 0.17, 0.10), blue = float3(0.05, 0.12, 0.24), red = float3(0.26, 0.075, 0.05);
                float pickOne = hash21(floor(q / 90) + 4);
                c0 = (pickOne < 0.45 ? green : (pickOne < 0.7 ? blue : red)) * lerp(1, concrete, 0.3) * (0.85 + 0.25 * middle.g);
                smoothness = 0.7;
            } else {
                c0 = float3(0.30, 0.115, 0.060) * (0.75 + 0.45 * middle.g) * lerp(1, concrete, 0.25); // clay
                smoothness = 0.9;
            }
            c0 = lerp(c0, float3(0.47, 0.455, 0.42) * (0.5 + 0.5 * concrete), kerb);
            if (fSkyMove.w > 0.5 && pavement < 65) {
                float4 lane = whiteJoints(q, max(fwidth(q.x), fwidth(q.y)), middle.g * fine.r * 1.6);
                c0 = lane.rgb * (0.86 + 0.28 * fine.g), smoothness = lane.a, plate = float3(0, 0, 1);
            }
            colour = lerp(colour, c0, seen);
            roughness = lerp(roughness, smoothness, seen);
            bump = lerp(bump, plate, seen * (1 - smoothstep(20, 60, distance)));
        }
        if (pavement < -0.5) { // between two carriageways: a kerb, then earth with weeds and bushes
            float3 concrete = look(T_CONCRETE, p, 2731).rgb / mean_concrete_a;
            float kerb = (1 - smoothstep(0.17, 0.20, toRoad)) * smoothstep(60, 110, distance);
            colour = lerp(lerp(l.colour, l.colour * float3(0.9, 0.95, 0.8), 0.5), athens ? lerp(0.36, stripes(tiled.x, middle.g * 0.6 + fine.r * 0.4).rgb, 0.9) * (0.5 + 0.5 * concrete) : float3(0.47, 0.455, 0.42) * (0.5 + 0.5 * concrete), kerb);
            roughness = lerp(0.95, 0.8, kerb);
        }
    } else { // kilometres away
        // Rock looks through on steep slopes: grey, with gullies that run down
        float cut = smoothstep(0.10, 0.26, slope + (middle.g - 0.5) * 0.14 + (wide.r - 0.5) * 0.10);
        float3 far_ = lerp(lum(s) * float3(1.05, 1.0, 0.92), float3(0.255, 0.245, 0.222), 0.45) * (0.72 + 0.56 * middle.b);
        cut = max(cut, pillar), far_ *= 1 - 0.25 * pillar;
        colour = lerp(s * (0.80 + 0.40 * middle.r * wide.g + 0.1), far_, cut * 0.75);
        if (toWater < -1) {
            colour = lerp(float3(0.05, 0.11, 0.13), colour, 0.25);
            roughness = 0.1;
        }
    }

    // Gullies and ribs that the coarse triangles of far mountains do not have: only in the light, not in the shape
    float relief = smoothstep(120, 700, distance) * (1 - smoothstep(9000, 22000, distance)) * smoothstep(0.03, 0.18, slope) * step(0.5, toWater);
    if (relief > 0.01) {
        Place e1 = p, e2 = p;
        e1.xz.x += 5, e2.xz.y += 5;
        float2 fall = float2(pattern(e1, 137).r - middle.r, pattern(e2, 137).r - middle.r) * 2.6 + float2(pattern(e1, 41).g - pattern(p, 41).g, pattern(e2, 41).g - pattern(p, 41).g) * 5.0;
        wn = normalize(wn - float3(fall.x, 0, fall.y) * relief);
        colour *= lerp(1, 0.80 + 0.40 * middle.r, relief * 0.7);
    }

    float wet = fWeather.x;
    colour *= lerp(1, 0.58, wet);
    roughness = lerp(roughness, 0.45, wet * 0.7);
    o.albedo = clamp(colour, 0.004, 0.85);
    o.roughness = clamp(roughness, 0.05, 1);
    o.specular = 0.35;
    o.normal = flatNormal(wn, normalize(float3(bump.xy * close, bump.z)), 1.15);
    if (rocky > 0.01) o.normal = normalize(lerp(o.normal, normalize(wn + rockNormal), rocky)); // the bumps of a wall stand out sideways
    o.occlusion = lerp(1, saturate(0.45 + 0.55 * bump.z), close);
    return o;
}

#endif

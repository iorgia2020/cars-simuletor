// Houses far away: a box with a roof each, drawn from the list of objects of the map
#include "envlight.hlsli"

struct Blocks {
    float3 offset; // corner of the square relative to the origin
    uint objects, first;
};
ConstantBuffer<Blocks> blocks : register(b0);

struct BlockVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float2 at : PLACE;                       // along the wall, above the ground
    nointerpolation float4 look : LOOK;      // colour, kind of roof
    nointerpolation float2 part : PART;      // 0 wall, 1 roof; random number of the house
    float4 now : NOW;
    float4 before : BEFORE;
};

BlockVertex vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    uint a = (blocks.first + instance) * 64;
    float4 r0 = asfloat(gBuffers[blocks.objects].Load4(a)), r1 = asfloat(gBuffers[blocks.objects].Load4(a + 16)), r2 = asfloat(gBuffers[blocks.objects].Load4(a + 32));
    BlockVertex o;
    o.look = asfloat(gBuffers[blocks.objects].Load4(a + 48));
    float3 along = float3(r0.x, 0, r2.x), deep = float3(r0.z, 0, r2.z);
    float wide = length(along), far = length(deep), tall = r1.y;
    along /= wide;
    deep /= far;
    bool tiles = o.look.a > 0.5 && o.look.a < 1.5;
    float eaves = tall - (tiles ? 1.0 : (o.look.a > 1.5 ? 0.5 : -0.4)), ridge = tiles ? eaves + min(wide, far) * 0.21 : eaves;
    static const uint kCorner[6] = {0, 1, 2, 0, 2, 3};
    float3 p, n; // to the side, up, deep
    o.part = float2(0, frac(dot(r0.w, 0.137) + r2.w * 0.071));
    if (vertex < 24) {
        uint side = vertex / 6, c = kCorner[vertex % 6];
        float x = c == 0 || c == 3 ? -0.5 : 0.5, y = c < 2 ? 0 : eaves;
        if (side == 0) p = float3(x * wide, y, 0.5 * far), n = float3(0, 0, 1);
        else if (side == 1) p = float3(-x * wide, y, -0.5 * far), n = float3(0, 0, -1);
        else if (side == 2) p = float3(0.5 * wide, y, -x * far), n = float3(1, 0, 0);
        else p = float3(-0.5 * wide, y, x * far), n = float3(-1, 0, 0);
        o.at = float2((x + 0.5) * (side < 2 ? wide : far), y - 2);
    } else { // four slopes that meet in a ridge along the longer side
        float w = wide * 0.5 + (tiles ? 0.4 : 0), f = far * 0.5 + (tiles ? 0.4 : 0), half_ = max(w - f, 0) * (wide >= far ? 1 : 0), halfDeep = max(f - w, 0) * (wide >= far ? 0 : 1);
        float3 low[4] = {float3(-w, eaves, f), float3(w, eaves, f), float3(w, eaves, -f), float3(-w, eaves, -f)}, top[2] = {float3(-half_, ridge, halfDeep), float3(half_, ridge, -halfDeep)};
        uint k = vertex - 24, side = k / 6;
        // Every side: its lower edge and the two ends of the ridge
        uint e0 = side, e1 = (side + 1) % 4;
        uint t0 = wide >= far ? (e0 == 0 || e0 == 3 ? 0 : 1) : (e0 < 2 ? 0 : 1), t1 = wide >= far ? (e1 == 0 || e1 == 3 ? 0 : 1) : (e1 < 2 ? 0 : 1);
        float3 q[4] = {low[e0], low[e1], top[t1], top[t0]};
        p = q[kCorner[k % 6]];
        float3 s = side == 0 ? float3(0, 0, 1) : (side == 1 ? float3(1, 0, 0) : (side == 2 ? float3(0, 0, -1) : float3(-1, 0, 0)));
        n = tiles ? normalize(float3(s.x * 0.42, 1, s.z * 0.42)) : float3(0, 1, 0);
        o.at = p.xz;
        o.part.x = 1;
    }
    o.world = float3(r0.w, r1.w, r2.w) + blocks.offset + along * p.x + float3(0, p.y, 0) + deep * p.z;
    o.normal = along * n.x + float3(0, n.y, 0) + deep * n.z;
    o.position = mul(vViewProj, float4(o.world, 1));
    o.now = mul(fViewProjPlain, float4(o.world, 1));
    o.before = mul(vPrevViewProj, float4(o.world, 1));
    return o;
}

float3 blockColour(BlockVertex i, out float light, out float gloss) {
    float3 paint = i.look.rgb * i.look.rgb;
    light = 0;
    gloss = 0.85;
    if (i.part.x > 0.5) {
        if (i.look.a > 1.5) return float3(0.36, 0.38, 0.39);
        if (i.look.a > 0.5) return lerp(float3(0.34, 0.135, 0.07), float3(0.22, 0.135, 0.095), i.part.y);
        return dot(paint, 0.333) > 0.7 ? paint * 0.9 : lerp(float3(0.30, 0.29, 0.275), float3(0.40, 0.38, 0.34), i.part.y);
    }
    float2 g = i.at / float2(3.1, 3.05), f = frac(g), w = fwidth(g);
    float far = smoothstep(0.35, 0.9, max(w.x, w.y));
    float window = (f.x > 0.22 && f.x < 0.78 && f.y > 0.12 && f.y < 0.76 ? 1 : 0), slab = f.y > 0.90 ? 1 : 0;
    window = lerp(window, 0.34, far) * (i.at.y > 0 ? 1 : 0);
    float3 c = lerp(paint, float3(0.055, 0.060, 0.065), window * 0.8) * (1 + 0.1 * slab * (1 - far));
    gloss = lerp(0.85, 0.3, window * 0.6);
    light = window * lerp(step(0.68, hash21(floor(g) + i.part.y * 91)), 0.30, far) * fNight * 0.018;
    return c;
}

GBuffer ps(BlockVertex i) {
    float light, gloss;
    Surface o = defaultSurface();
    o.albedo = blockColour(i, light, gloss) * lerp(1, 0.75, fWeather.x);
    o.normal = normalize(i.normal);
    o.roughness = gloss;
    o.specular = 0.35;
    o.emission = light * float3(1, 0.70, 0.42);
    o.occlusion = i.part.x > 0.5 ? 1 : lerp(0.6, 1, saturate(i.at.y / 6));
    return pack(o, i.now, i.before);
}
float4 psLit(BlockVertex i) : SV_Target {
    float light, gloss;
    float3 c = blockColour(i, light, gloss);
    return float4(litSurface(c, normalize(i.normal), i.world) + light * float3(1, 0.70, 0.42), 1);
}

// Vertices of the map squares
#ifndef WORLD_HLSLI
#define WORLD_HLSLI
#include "materials.hlsli"

struct Draw {
    float3 offset; // corner of the square relative to the origin
    uint flags;    // bit 0: near square with all detail
    float4 tile;   // ground: place of the square in its picture (metres), metres per picture, pixels per picture
    uint texColour, sliceColour, texClass, sliceClass;
    float bias, border, spare0, spare1;
};
ConstantBuffer<Draw> draw : register(b0);

struct VertexIn {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR;
    float2 uv0 : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};
struct WorldVertex {
    float4 position : SV_Position;
    float3 world : WORLD; // relative to the origin
    float3 normal : NORMAL;
    float4 colour : COLOR;
    float4 uv : TEXCOORD0;
    float4 now : NOW;
    float4 before : BEFORE;
};
WorldVertex worldVertex(VertexIn i) {
    WorldVertex o;
    o.world = i.position + draw.offset;
    o.normal = octDecode(i.normal);
    o.colour = i.colour;
    o.uv = float4(i.uv0, i.uv1);
    o.position = mul(vViewProj, float4(o.world, 1));
    o.position.z *= 1 + draw.bias; // roads and lines lie a little in front of the ground
    o.now = mul(fViewProjPlain, float4(o.world, 1));
    o.before = mul(vPrevViewProj, float4(o.world, 1));
    return o;
}
// Place on the ground for patterns: does not move when the origin does
float2 patternPlace(float3 world) { return world.xz + fOrigin.xz; }

// The lanes of the Cyclades: slabs of grey stone without a common shape, their joints painted white by hand. q: metres; a: roughness
float4 whiteJoints(float2 q, float pixel, float grime) {
    float2 g = q / 0.62, c = floor(g), f = frac(g), nearest = 0, id = 0;
    float best = 8, edge = 8;
    [unroll] for (int k = 0; k < 9; k++) {
        float2 o = float2(k % 3 - 1, k / 3 - 1), r = o + 0.12 + 0.76 * hash22(c + o) - f;
        float d = dot(r, r);
        if (d < best) best = d, nearest = r, id = c + o;
    }
    [unroll] for (int m = 0; m < 25; m++) {
        float2 o = float2(m % 5 - 2, m / 5 - 2), r = o + 0.12 + 0.76 * hash22(c + o) - f, w = r - nearest;
        if (dot(w, w) > 1e-4) edge = min(edge, dot(0.5 * (r + nearest), normalize(w)));
    }
    edge *= 0.62;
    float one = hash21(id + 3.7), soft = max(pixel, 0.006), wide = 0.030 + 0.012 * one;
    float joint = lerp(1 - smoothstep(wide - soft, wide + soft, edge), 0.24, smoothstep(0.05, 0.16, pixel));
    float3 stone = lerp(float3(0.235, 0.232, 0.225), float3(0.375, 0.355, 0.320), one) * (1 - 0.30 * grime);
    return float4(lerp(stone, float3(0.80, 0.795, 0.775) * (1 - 0.22 * grime), joint), lerp(0.70, 0.88, joint));
}

#endif

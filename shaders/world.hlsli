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

#endif

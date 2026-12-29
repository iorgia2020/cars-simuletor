// What the material shaders give to the lighting
#ifndef SURFACE_HLSLI
#define SURFACE_HLSLI
#include "common.hlsli"

static const float kStandard = 0.25, kFoliage = 0.5, kForward = 0.75, kRoom = 0.30, kSkin = 0.36; // kinds of surfaces in the picture of the surfaces

struct Surface {
    float3 albedo;
    float3 normal;
    float roughness;
    float metal;
    float specular; // 0.5: reflects 4 percent, like stone, plastic and paint
    float occlusion;
    float translucency; // light that passes through a leaf
    float3 emission;
    float kind;
    float shade; // the sun does not reach this part of the surface: found by the shader of the material
    bool glint;  // but its mirror image does (glass before a dark room)
};
Surface defaultSurface() {
    Surface s;
    s.albedo = 0.5;
    s.normal = float3(0, 1, 0);
    s.roughness = 0.8;
    s.metal = 0;
    s.specular = 0.5;
    s.occlusion = 1;
    s.translucency = 0;
    s.emission = 0;
    s.kind = kStandard;
    s.shade = 0;
    s.glint = false;
    return s;
}

struct GBuffer {
    float4 albedo : SV_Target0;   // colour, small-scale occlusion
    float4 normal : SV_Target1;   // octahedral normal, roughness, kind
    float4 material : SV_Target2; // metal, specular, translucency, own shadow
    float2 velocity : SV_Target3; // movement on the screen since the last frame
    float4 emission : SV_Target4;
};

// Bumps smaller than a pixel make a surface look rougher; without this, smooth curved parts sparkle
float filteredRoughness(float3 n, float roughness) {
    float3 a = ddx(n), b = ddy(n);
    float variance = 0.25 * (dot(a, a) + dot(b, b)), k = min(2 * variance, 0.18), r2 = roughness * roughness;
    return sqrt(sqrt(saturate(r2 * r2 + k)));
}
float2 velocityOf(float4 now, float4 before) {
    float2 a = now.xy / now.w, b = before.xy / max(before.w, 1e-4);
    return (a - b) * float2(0.5, -0.5);
}
GBuffer pack(Surface s, float4 now, float4 before) {
    GBuffer g;
    g.albedo = float4(saturate(s.albedo), s.occlusion);
    g.normal = float4(octEncode(normalize(s.normal)) * 0.5 + 0.5, clamp(s.roughness, 0.02, 1), s.kind);
    g.material = float4(s.metal, s.specular, s.translucency, (round(saturate(s.shade) * 127) + (s.glint ? 128 : 0)) / 255);
    g.velocity = velocityOf(now, before);
    g.emission = float4(s.emission * fExposure, 0);
    return g;
}

// ---------------------------------------------------------------- textures without visible repetition (after I. Quilez)
struct Untiled {
    float2 a, b, dx, dy;
    float blend;
};
Untiled untile(float2 uv, float2 where) {
    Untiled u;
    float k = valueNoise(where) * 8, i = floor(k), f = frac(k);
    u.dx = ddx(uv);
    u.dy = ddy(uv);
    u.a = uv + sin(float2(3, 7) * (i + 0));
    u.b = uv + sin(float2(3, 7) * (i + 1));
    u.blend = smoothstep(0.2, 0.8, f);
    return u;
}
float4 sampleUntiled(uint t, Untiled u) {
    float4 a = gTex[NonUniformResourceIndex(t)].SampleGrad(sWrap, u.a, u.dx, u.dy), b = gTex[NonUniformResourceIndex(t)].SampleGrad(sWrap, u.b, u.dx, u.dy);
    float d = dot(a.rgb - b.rgb, 1);
    return lerp(a, b, smoothstep(0.2, 0.8, u.blend - 0.1 * d));
}

// Normal map on a surface without stored tangents: they follow from the change of place and texture (after C. Schueler)
float3 bumped(float3 n, float3 world, float2 uv, float3 t, float strength) {
    float3 dx = ddx(world), dy = ddy(world), a = cross(dy, n), b = cross(n, dx);
    float2 ux = ddx(uv), uy = ddy(uv);
    float side = dot(dx, a) < 0 ? -1 : 1;
    float3 along = (a * ux.x + b * uy.x) * side, down = (a * ux.y + b * uy.y) * side;
    float k = strength / sqrt(max(max(dot(along, along), dot(down, down)), 1e-20));
    return normalize(along * (k * t.x) - down * (k * t.y) + n * t.z);
}

// Normal map lying on a surface whose texture runs along x and z (roads, fields)
float3 flatNormal(float3 n, float3 t, float strength) {
    float3 q = float3(t.x * strength, t.z, t.y * strength); // u along x, v along z; green points up in the picture = -z
    q.z = -q.z;
    return normalize(float3(n.x + q.x * n.y, n.y * q.y, n.z + q.z * n.y));
}

#endif

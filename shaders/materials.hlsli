// Photographed materials of the landscape, laid on the ground without visible repetition
#ifndef MATERIALS_HLSLI
#define MATERIALS_HLSLI
#include "surface.hlsli"
#include "texturemeans.hlsli"

enum WorldTexture {
#define WORLD_TEXTURE(name, file) T_##name,
#include "worldtextures.inc"
#undef WORLD_TEXTURE
};
cbuffer WorldMaterial : register(b3) {
    uint4 mTex[16];
};
uint tex(WorldTexture t) { return mTex[uint(t) >> 2][uint(t) & 3]; }

float lum(float3 c) { return dot(c, float3(0.30, 0.55, 0.15)); }

// A place on the ground. Textures repeat a whole number of times on 8192 m: they stay where they are when the origin moves.
struct Place {
    float2 xz, dx, dy; // metres from the origin, change from pixel to pixel
    float shift;       // chooses the part of the texture
};
static const float kPlaceUnit = 1.0 / 8192;

float2 placeUv(Place p, float repeats) { return p.xz * (repeats * kPlaceUnit) + frac(fOrigin.xz * (repeats * kPlaceUnit)); }
float4 pattern(Place p, float repeats) {
    float s = repeats * kPlaceUnit;
    return gTex[tex(T_PATTERNS)].SampleGrad(sLinearWrap, placeUv(p, repeats), p.dx * s, p.dy * s);
}
float4 look(WorldTexture t, Place p, float repeats) {
    float s = repeats * kPlaceUnit;
    return gTex[tex(t)].SampleGrad(sWrap, placeUv(p, repeats), p.dx * s, p.dy * s);
}
Place placeOn(float2 xz) {
    Place p;
    p.xz = xz;
    p.dx = ddx(xz);
    p.dy = ddy(xz);
    p.shift = 0;
    p.shift = pattern(p, 331).g * 9;
    return p;
}

// On a slope the textures follow the slope: seen straight from above they would be drawn out. n: direction of the ground,
// chance: 0..1, different for every pixel and picture; the few projections melt into each other over some pictures
Place onSlope(Place p, float3 world, float3 n, float chance) {
    float2 rise = float2(ddx(world.y), ddy(world.y));
    if (chance < smoothstep(0.04, 0.15, 1 - n.y)) {
        float2 down = abs(n.x) + 0.2 * (frac(chance * 13) - 0.5) > abs(n.z) ? float2(n.x > 0 ? -1 : 1, 0) : float2(0, n.z > 0 ? -1 : 1);
        p.xz += down * world.y;
        p.dx += down * rise.x;
        p.dy += down * rise.y;
    }
    return p;
}

struct Layer {
    float3 colour;
    float roughness;
    float3 normal; // of the texture, z up
};
// Two parts of the same texture melt into each other, so that nobody sees it repeat (after I. Quilez)
Layer lay(WorldTexture colour, WorldTexture normal, Place p, float repeats, bool bumps) {
    float s = repeats * kPlaceUnit, i = floor(p.shift), f = p.shift - i;
    float2 uv = placeUv(p, repeats), dx = p.dx * s, dy = p.dy * s, a = uv + sin(float2(3, 7) * i), b = uv + sin(float2(3, 7) * (i + 1));
    float4 ca = gTex[tex(colour)].SampleGrad(sWrap, a, dx, dy), cb = gTex[tex(colour)].SampleGrad(sWrap, b, dx, dy);
    float t = smoothstep(0.25, 0.75, f - 0.12 * dot(ca.rgb - cb.rgb, 1));
    float4 c = lerp(ca, cb, t);
    Layer l;
    l.colour = c.rgb;
    l.roughness = c.a;
    l.normal = float3(0, 0, 1);
    if (bumps) l.normal = unpackNormal(lerp(gTex[tex(normal)].SampleGrad(sWrap, a, dx, dy), gTex[tex(normal)].SampleGrad(sWrap, b, dx, dy), t));
    return l;
}
Layer blend(Layer a, Layer b, float t) {
    a.colour = lerp(a.colour, b.colour, t);
    a.roughness = lerp(a.roughness, b.roughness, t);
    a.normal = lerp(a.normal, b.normal, t);
    return a;
}
// A place on something that is not the ground: a wall, a roof, a wall of concrete
struct Spot {
    float2 at, dx, dy; // metres to the right and up, change from pixel to pixel
    float pixel;       // size of a pixel, metres
    float seed;        // chooses the part of the textures
};
Spot spotOn(float2 at, float seed) {
    Spot q;
    q.at = at;
    q.dx = ddx(at);
    q.dy = ddy(at);
    q.pixel = max(length(q.dx), length(q.dy));
    q.seed = seed;
    return q;
}
float4 pattern(Spot q, float size) { return gTex[tex(T_PATTERNS)].SampleGrad(sLinearWrap, (q.at + q.seed) / size, q.dx / size, q.dy / size); }
// size: metres of one repeat of the texture
Layer lay(WorldTexture colour, WorldTexture normal, Spot q, float size, bool bumps) {
    float2 flip = float2(1, -1) / size, uv = q.at * flip, dx = q.dx * flip, dy = q.dy * flip;
    float part = pattern(q, 17).g * 7 + q.seed, i = floor(part);
    float2 a = uv + sin(float2(3, 7) * i), b = uv + sin(float2(3, 7) * (i + 1));
    float4 ca = gTex[tex(colour)].SampleGrad(sWrap, a, dx, dy), cb = gTex[tex(colour)].SampleGrad(sWrap, b, dx, dy);
    float t = smoothstep(0.35, 0.65, part - i - 0.12 * dot(ca.rgb - cb.rgb, 1));
    float4 c = lerp(ca, cb, t);
    Layer l;
    l.colour = c.rgb;
    l.roughness = c.a;
    l.normal = float3(0, 0, 1);
    if (bumps) l.normal = unpackNormal(lerp(gTex[tex(normal)].SampleGrad(sWrap, a, dx, dy), gTex[tex(normal)].SampleGrad(sWrap, b, dx, dy), t));
    return l;
}
// A texture on rock: seen from the sides and from above. Where two views meet the higher stones win, so that both stay sharp. bumps: into the world
Layer onRock(WorldTexture colour, WorldTexture normal, Place p, float3 world, float3 n, float repeats, bool bumps, out float3 bump) {
    float3 w = pow(abs(n) * float3(1, 0.72, 1), 6);
    w /= w.x + w.y + w.z;
    float2 rise = float2(ddx(world.y), ddy(world.y));
    Layer l;
    l.colour = 0, l.roughness = 0, l.normal = float3(0, 0, 1);
    bump = 0;
    float sum = 0;
    [loop] for (int k = 0; k < 3; k++) {
        if (w[k] < 0.06) continue;
        Place q = p;
        float3 right = k == 0 ? float3(0, 0, 1) : float3(1, 0, 0), up = k == 1 ? float3(0, 0, -1) : float3(0, 1, 0);
        if (k != 1) {
            q.xz = float2(k == 0 ? world.z : world.x, -world.y);
            q.dx = float2(k == 0 ? p.dx.y : p.dx.x, -rise.x);
            q.dy = float2(k == 0 ? p.dy.y : p.dy.x, -rise.y);
        }
        Layer x = lay(colour, normal, q, repeats, bumps);
        float much = pow(w[k] * (0.35 + 4 * lum(x.colour)), 5);
        l.colour += x.colour * much, l.roughness += x.roughness * much, bump += (right * x.normal.x + up * x.normal.y) * much;
        sum += much;
    }
    sum = max(sum, 1e-12);
    l.colour /= sum, l.roughness /= sum, bump /= sum;
    return l;
}
// Covers the given part of the surface; u: evenly distributed random pattern
float covers(float amount, float u, float soft) { return saturate((amount * (1 + soft) - u) / soft); }
// Stones and tufts of the upper layer appear first
float grown(float mask, float3 colour, float3 mean) { return saturate(mask * 1.5 - 0.25 + (lum(colour) / lum(mean) - 1) * 0.35 * (1 - abs(mask * 2 - 1))); }

#endif

// Trees, bushes, vines, reeds and rocks: near ones with wood and leaves, far ones as pictures from 24 sides
#include "envlight.hlsli"

struct PlantDraw { // must match struct PlantDraw in src/world/VegetationSystem.cpp
    uint lists, objects, first, squares; // buffers; places in the lists of this frame
    uint colour, normal, flags;          // flags: 1 bare in winter, 2 has a normal map, 4 rock, 8 fruit
    float reach;                         // largest distance of a leaf corner from the point it hangs from
    float3 middle;                       // of the pictures for far away
    float half_;
    float height, larger, soft, roughness;
};
ConstantBuffer<PlantDraw> plant : register(b0);

static const float kSides = 12, kHeights = 2; // pictures around the plant, and from two heights
static const float kLowEye = 8.0 * PI / 180, kHighEye = 45.0 * PI / 180;

struct Object {
    float4 r0, r1, r2; // rows of the matrix
    float2 random;
    float dry;    // 1: a cushion of the bare islands, brown in summer
    float3 place; // of its square
    float share, near;
};
Object loadObject(uint number) {
    ByteAddressBuffer lists = gBuffers[plant.lists], all = gBuffers[plant.objects];
    uint2 e = lists.Load2(plant.first + number * 8);
    uint at = (e.x & 0xFFFFF) * 64;
    Object o;
    o.r0 = asfloat(all.Load4(at));
    o.r1 = asfloat(all.Load4(at + 16));
    o.r2 = asfloat(all.Load4(at + 32));
    o.random = asfloat(all.Load2(at + 48));
    o.dry = step(1.5, o.random.y);
    o.random.y -= 2 * o.dry;
    o.place = asfloat(lists.Load3(plant.squares + (e.x >> 20) * 16));
    o.share = (e.y & 0xFFFF) / 65535.0 * 1.6;
    o.near = ((e.y >> 16) & 255) / 255.0;
    return o;
}
float3 toWorld(Object o, float3 p) { return float3(dot(o.r0, float4(p, 1)), dot(o.r1, float4(p, 1)), dot(o.r2, float4(p, 1))) + o.place; }
float3 turned(Object o, float3 n) { return normalize(float3(dot(o.r0.xyz, n), dot(o.r1.xyz, n), dot(o.r2.xyz, n))); }

// How far the wind moves a point of a plant. p: from the foot of the plant, world: the same point on the map
float3 sway(float3 p, Object o, float leaf, float time) {
    float speed = fWeather.w;
    float2 to = fWind.xy / max(length(fWind.xy), 1e-4), foot = float2(o.r0.w + o.place.x, o.r2.w + o.place.z) + fOrigin.xz;
    float turn = o.random.x * 6.28, wave = sin((dot(foot, to) - speed * time) * 0.13 + o.random.y * 2), gust = 0.55 + 0.45 * wave * saturate(fWind.z + 0.35);
    float h = saturate(p.y / plant.height), away = length(p.xz);
    float lean = min(0.0042 * speed * gust, 0.09) * h * h * plant.height * (1 + 0.35 * sin(time * (1.1 + 0.5 * o.random.y) + turn));
    float3 move = float3(to.x, 0, to.y) * lean;
    float small = 0.0020 * speed * gust * away;
    move += small * float3(sin(time * 2.1 + dot(p, float3(0.9, 1.3, 0.4)) + turn), 0.7 * sin(time * 2.7 + dot(p, float3(0.5, 0.8, 1.2)) + turn), sin(time * 1.8 + dot(p, float3(1.1, 0.3, 0.9)) + turn));
    if (leaf > 0) move += min(0.0035 * speed * gust, 0.05) * float3(sin(time * 8.3 + leaf * 40), sin(time * 9.7 + leaf * 63), sin(time * 7.1 + leaf * 51));
    return move;
}

struct VertexIn {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR; // light that reaches the place, variation, leaf, order of the leaf
    float2 uv0 : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};
struct PlantVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float4 look : LOOK; // light, variation of the leaf, variation of the plant, share of the near model
    nointerpolation float dry : DRY;
    float4 now : NOW;
    float4 before : BEFORE;
};

PlantVertex finish(float3 p, float3 still, float3 past, Object o, VertexIn i) {
    PlantVertex v;
    v.world = p;
    v.normal = turned(o, octDecode(i.normal));
    v.uv = i.uv0;
    v.look = float4(i.colour.rg, o.random.y, o.near);
    v.dry = o.dry;
    v.position = mul(vViewProj, float4(p, 1));
    v.now = mul(fViewProjPlain, float4(p, 1));
    v.before = mul(vPrevViewProj, float4(past, 1));
    return v;
}
PlantVertex vsWood(VertexIn i, uint number : SV_InstanceID) {
    Object o = loadObject(number);
    float3 p = toWorld(o, i.position), a = 0, b = 0;
    if (!(plant.flags & 4)) {
        a = sway(i.position, o, 0, fTime);
        b = sway(i.position, o, 0, fTime - fDeltaTime);
    }
    return finish(p + a, p, p + b, o, i);
}
PlantVertex vsLeaf(VertexIn i, uint number : SV_InstanceID) {
    Object o = loadObject(number);
    float order = i.colour.a * i.colour.a * i.colour.a, share = o.share;
    float keep = saturate((share - order) / (0.35 * share)), grow = min(1 / sqrt(min(0.767 * share, 1)), plant.larger);
    if (plant.flags & 1) keep *= order > 0.04 + 0.96 * saturate(1 - fSeason.w * 1.1) ? 0 : 1; // fallen
    float2 low = fmod(i.uv1, 4096), high = floor(i.uv1 / 4096);
    float3 offset = (float3(low.x, high.x, low.y) / 2047.0 - 1) * plant.reach, foot = i.position - offset;
    float leaf = high.y / 4096 + 0.01;
    if (vPass != 1) keep *= smoothstep(0.7, 2.6, length(toWorld(o, foot) - vEye)); // nobody looks through a leaf before the eye
    float3 p = toWorld(o, foot + offset * (grow * keep));
    return finish(p + sway(foot, o, leaf, fTime), p, p + sway(foot, o, leaf, fTime - fDeltaTime), o, i);
}

// ---------------------------------------------------------------- near
static const float3 kAutumn = float3(2.1, 1.05, 0.35);

float3 seasonal(float3 c, float variation, float dry) { // green of the leaves through the year
    c = lerp(c, dot(c, float3(0.2126, 0.7152, 0.0722)) * float3(2.05, 1.62, 0.98), dry * (0.10 + 0.52 * fSeason.y + 0.42 * fSeason.z)); // thyme and spiny broom without rain
    if (plant.flags & 1) c *= lerp(1, kAutumn * (0.7 + 0.6 * variation), saturate(fSeason.z * 1.2 - 0.25 * variation));
    return c * lerp(1, float3(1.12, 1.0, 0.86), 0.5 * fSeason.y);
}

GBuffer psWood(PlantVertex i) {
    clip(i.look.w - 0.002 - ditherNoise(i.position.xy) * 0.996);
    Surface s = defaultSurface();
    float4 t = gTex[plant.colour].Sample(sWrap, i.uv);
    float3 n = normalize(i.normal), v = normalize(vEye - i.world);
    if (dot(n, v) < -0.2) n = -n;
    s.albedo = t.rgb * (0.86 + 0.28 * i.look.z);
    s.roughness = plant.flags & 8 ? 0.42 : 0.86;
    if (plant.flags & 2) n = bumped(n, i.world, i.uv, unpackNormal(gTex[plant.normal].Sample(sWrap, i.uv)), 1.0);
    if (plant.flags & 4) s.albedo *= lerp(float3(1, 0.97, 0.92), float3(0.86, 0.90, 0.95), valueNoise(i.world.xz * 0.7 + i.look.z * 40));
    s.normal = n;
    s.occlusion = i.look.x;
    s.albedo *= lerp(1, 0.62, fWeather.x);
    s.roughness = lerp(s.roughness, s.roughness * 0.55, fWeather.x);
    s.roughness = filteredRoughness(s.normal, s.roughness);
    return pack(s, i.now, i.before);
}

// Is this pixel covered? alpha: the share of the pixel that is covered by the leaf. Over some frames the picture shows this share.
// Where the texture is enlarged the edge stays one pixel wide. other: a different number for every leaf, so that several leaves cover more
float leafCover(float alpha, float2 uv, float2 pixel, float other) {
    uint w, h;
    gTex[plant.colour].GetDimensions(w, h);
    float2 dx = ddx(uv) * float2(w, h), dy = ddy(uv) * float2(w, h);
    float sharp = max(1 / max(sqrt(max(dot(dx, dx), dot(dy, dy))), 1e-3), 1);
    return saturate((alpha - 0.5) * sharp + 0.5) - 0.998 * frac(ditherNoise(pixel.yx + 17) + other) - 0.001;
}

GBuffer psLeaf(PlantVertex i) {
    clip(i.look.w - 0.002 - ditherNoise(i.position.xy) * 0.996);
    float4 t = gTex[plant.colour].Sample(sWrap, i.uv);
    clip(leafCover(t.a, i.uv, i.position.xy, i.look.y * 7.31));
    Surface s = defaultSurface();
    float3 v = normalize(vEye - i.world), flat_ = cross(ddx(i.world), ddy(i.world));
    flat_ = dot(flat_, flat_) > 1e-20 ? normalize(flat_) : v;
    if (dot(flat_, v) < 0) flat_ = -flat_;
    s.normal = normalize(lerp(flat_, normalize(i.normal), plant.soft));
    if (dot(s.normal, v) < 0.02) s.normal = normalize(s.normal + v * (0.02 - dot(s.normal, v) + 0.05));
    s.albedo = seasonal(t.rgb, i.look.y, i.dry) * (0.80 + 0.40 * i.look.y) * lerp(float3(0.92, 0.96, 0.9), float3(1.10, 1.04, 1.0), i.look.z) * lerp(0.62, 1.0, i.look.x) * lerp(1, 0.78, fWeather.x);
    s.occlusion = i.look.x;
    s.roughness = lerp(lerp(plant.roughness, 0.8, saturate(length(vEye - i.world) / 60)), 0.25, 0.7 * fWeather.x); // far leaves of all directions in one pixel
    s.specular = 0.35;
    s.translucency = 0.75;
    s.kind = kFoliage;
    return pack(s, i.now, i.before);
}
void psLeafShadow(PlantVertex i) {
    float4 t = gTex[plant.colour].Sample(sLinearWrap, i.uv);
    float noise = frac(52.9829189 * frac(dot(i.position.xy, float2(0.06711056, 0.00583715))) + i.look.y * 7.31); // does not change with time
    clip(t.a - lerp(0.25, 0.75, noise));
}

// ---------------------------------------------------------------- far
struct FarVertex {
    noperspective centroid float4 position : SV_Position; // a rule for shaders that only move the depth back
    float3 world : WORLD;
    float2 place : PLACE; // on the picture, 0..1
    nointerpolation float4 eye : EYE;     // direction to the eye, size
    nointerpolation float4 right : RIGHT; // right hand side, number of the picture
    nointerpolation float4 look : LOOK;   // share of the high picture, two variations, share of the near model
    nointerpolation float dry : DRY;
};
FarVertex vsFar(uint corner : SV_VertexID, uint number : SV_InstanceID) {
    static const float2 corners[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    Object o = loadObject(number);
    float size = length(float2(o.r0.x, o.r2.x));
    float3 middle = toWorld(o, plant.middle), eye = vPass == 1 ? fSunDir : normalize(vEye - middle);
    eye = normalize(float3(eye.x, max(eye.y, -0.2), eye.z) + float3(1e-4, 0, 0));
    float2 level = normalize(eye.xz);
    float3 right = float3(level.y, 0, -level.x), up = cross(eye, right);
    float2 local = float2(dot(level, float2(o.r0.x, o.r2.x)), dot(level, float2(o.r0.z, o.r2.z)));
    FarVertex v;
    float2 c = corners[corner];
    v.world = middle + (right * c.x + up * c.y) * plant.half_ * size;
    // The card stands in front of the crown, but covers the same pixels. The pixel shader only moves the depth back, so the
    // graphics card can skip what is hidden before it runs the shader
    float3 front = v.world + eye * plant.half_ * size;
    if (vPass != 1) {
        float away = length(vEye - middle);
        front = vEye + (v.world - vEye) * max(1 - plant.half_ * size / max(away, 0.01), 0.05);
    }
    v.position = mul(vViewProj, float4(front, 1));
    v.place = float2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5);
    v.eye = float4(eye, plant.half_ * size);
    v.right = float4(right, frac(atan2(local.x, local.y) / (2 * PI)) * kSides);
    v.look = float4(saturate((asin(clamp(eye.y, -1, 1)) - kLowEye) / (kHighEye - kLowEye)), o.random, o.near);
    v.dry = o.dry;
    return v;
}

struct FarPicture {
    float4 colour, shape;
};
FarPicture farPicture(FarVertex i, float2 noise) { // one of the four nearest pictures; over some frames they mix
    float between = frac(i.right.w), side = floor(i.right.w) + (noise.x < smoothstep(0.35, 0.65, between) ? 1 : 0), row = noise.y < smoothstep(0.3, 0.7, i.look.x) ? 1 : 0;
    side = side >= kSides ? side - kSides : side;
    float2 grid = float2(kSides, kHeights), dx = ddx(i.place) / grid, dy = ddy(i.place) / grid;
    float2 uv = (float2(side, row) + clamp(i.place, 0.004, 0.996)) / grid;
    FarPicture p;
    p.colour = gTex[plant.colour].SampleGrad(sAnisoClamp, uv, dx, dy);
    p.shape = gTex[plant.normal].SampleGrad(sClamp, uv, dx, dy);
    return p;
}
float3 farColour(FarVertex i, FarPicture p) {
    float3 c = seasonal(p.colour.rgb, i.look.z, i.dry) * (0.84 + 0.32 * i.look.z) * lerp(float3(0.92, 0.96, 0.9), float3(1.10, 1.04, 1.0), i.look.y);
    return c * lerp(0.62, 1.0, p.shape.a) * lerp(1, 0.78, fWeather.x);
}
float3 farNormal(FarVertex i, FarPicture p) {
    float2 xy = p.shape.xy * 2 - 1;
    float3 eye = i.eye.xyz, up = cross(eye, i.right.xyz);
    return normalize(i.right.xyz * xy.x + up * xy.y + eye * sqrt(saturate(1 - dot(xy, xy))));
}

struct FarOut {
    GBuffer g;
    float depth : SV_DepthLessEqual;
};
FarOut psFar(FarVertex i) {
    clip(ditherNoise(i.position.xy) * 0.996 + 0.002 - i.look.w);
    FarPicture p = farPicture(i, ditherNoise2(i.position.xy));
    clip(leafCover(p.colour.a, i.place / float2(kSides, kHeights), i.position.xy, i.look.y * 7.31));
    Surface s = defaultSurface();
    s.albedo = farColour(i, p);
    s.normal = farNormal(i, p);
    s.occlusion = p.shape.a;
    s.roughness = lerp(0.85, 0.45, fWeather.x);
    s.specular = 0.12; // leaves of all directions: no common reflection
    s.translucency = plant.flags & 4 ? 0 : 0.45;
    s.kind = kFoliage;
    float3 world = i.world + normalize(vEye - i.world) * ((p.shape.z * 2 - 1) * i.eye.w);
    float4 clip_ = mul(vViewProj, float4(world, 1));
    FarOut o;
    o.g = pack(s, mul(fViewProjPlain, float4(world, 1)), mul(vPrevViewProj, float4(world, 1)));
    o.depth = saturate(clip_.z / clip_.w);
    return o;
}
void psFarShadowFlat(FarVertex i) { // for the coarse maps: the outline is enough
    float2 grid = float2(kSides, kHeights), uv = (float2(min(floor(i.right.w + 0.5), kSides - 1), i.look.x > 0.5 ? 1 : 0) + clamp(i.place, 0.004, 0.996)) / grid;
    clip(gTex[plant.colour].SampleGrad(sClamp, uv, ddx(i.place) / grid, ddy(i.place) / grid).a - 0.45);
}
float psFarShadow(FarVertex i) : SV_DepthLessEqual {
    float2 grid = float2(kSides, kHeights), uv = (float2(min(floor(i.right.w + 0.5), kSides - 1), i.look.x > 0.5 ? 1 : 0) + clamp(i.place, 0.004, 0.996)) / grid;
    clip(gTex[plant.colour].Sample(sClamp, uv).a - 0.45);
    float4 c = mul(vViewProj, float4(i.world + i.eye.xyz * ((gTex[plant.normal].SampleLevel(sClamp, uv, 1).z * 2 - 1) * i.eye.w), 1));
    return saturate(c.z / c.w);
}
float4 psFarLit(FarVertex i) : SV_Target {
    FarPicture p = farPicture(i, float2(0.5, 0.5));
    clip(p.colour.a - 0.5);
    return float4(litSurface(farColour(i, p), farNormal(i, p), i.world), 1);
}

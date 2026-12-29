// The sea and lakes: waves, reflections of sky and hills, light that goes down to the sea floor and comes back
#include "lighting.hlsli"

struct Push {
    float3 offset;
    uint waves;       // texture
    float inland;     // 1: lake or reservoir
    float wind, spare0, spare1;
};
ConstantBuffer<Push> push : register(b0);

cbuffer DryLand : register(b3) { // must match WaterSystem::DryLand
    float4 dPlace;
    uint4 dBits[512];
};
bool isDry(float2 p) { // land that is no beach: whatever lies below the level of the sea there has no water
    if (dPlace.w < 0.5) return false;
    int2 q = int2(floor((p - dPlace.xy) / dPlace.z));
    if (any(q < 0) || any(q > 255)) return false;
    uint i = uint(q.y * 256 + q.x);
    return (dBits[i >> 7][(i >> 5) & 3] >> (i & 31)) & 1;
}

struct WaterVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
};
struct VertexIn {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR;
    float2 uv0 : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};

static const float kUnit = 1.0 / 8192;
static const int kRings = 72, kSectors = 128;

// Four layers of the same waves in different sizes and directions; every one repeats a whole number of times on 8192 m
static const float4 kLayer[4] = {float4(28, 0.42, 7.0, 0), float4(131, 0.62, 5.2, 1), float4(397, 0.55, 3.1, 2), float4(1283, 0.42, 1.7, 3)}; // repeats, strength, speed, direction
float2 turned(float2 p, float k) { return k < 0.5 ? p : (k < 1.5 ? float2(p.y, -p.x) : (k < 2.5 ? float2(-p.y, p.x) : float2(p.x, -p.y))); }
float2 turnedBack(float2 s, float k) { return k < 0.5 ? s : (k < 1.5 ? float2(-s.y, s.x) : (k < 2.5 ? float2(s.y, -s.x) : float2(s.x, -s.y))); }
float2 layerUv(float2 xz, float4 l) {
    float2 q = turned(xz * (l.x * kUnit) + frac(fOrigin.xz * (l.x * kUnit)), l.w);
    return q + float2(-0.86, -0.51) * (fTime * l.z * l.x * kUnit);
}

WaterVertex vsSea(uint id : SV_VertexID) { // rings around the camera, wider and wider up to 90 km
    static const uint2 corner[6] = {uint2(0, 0), uint2(1, 1), uint2(1, 0), uint2(0, 0), uint2(0, 1), uint2(1, 1)};
    uint quad = id / 6;
    uint2 c = uint2(quad / kSectors, quad % kSectors) + corner[id % 6];
    float r = c.x == 0 ? 0 : 0.35 * exp2(float(c.x - 1) * (18.0 / (kRings - 1))), a = float(c.y % uint(kSectors)) * (2 * PI / kSectors);
    WaterVertex o;
    o.world = float3(fCamera.x + cos(a) * r, 0, fCamera.z + sin(a) * r);
    float close = 1 - smoothstep(120, 600, r), h = 0;
    if (close > 0 && r > 0) h = gTex[push.waves].SampleLevel(sLinearWrap, layerUv(o.world.xz, kLayer[0]), 2).b * 0.8 + gTex[push.waves].SampleLevel(sLinearWrap, layerUv(o.world.xz, kLayer[1]), 2).b * 0.5;
    o.world.y = h * close * push.wind;
    o.position = mul(vViewProj, float4(o.world, 1));
    return o;
}
WaterVertex vsLake(VertexIn i) {
    WaterVertex o;
    o.world = i.position + push.offset;
    o.position = mul(vViewProj, float4(o.world, 1));
    return o;
}

struct Output {
    float4 light : SV_Target0; // added to the picture
    float4 through : SV_Target1; // the picture behind is multiplied with it
};

Output ps(WaterVertex i) {
    float2 uv = i.position.xy * fRenderSize.zw;
    float3 p = i.world, toEye = fCamera - p;
    float distance = length(toEye), depth = i.position.w;
    if (push.inland < 0.5 && isDry(p.xz)) discard;
    float3 v = toEye / distance;

    float2 slope = 0;
    float lost = 0.0004, height = 0;
    for (int k = 0; k < 4; k++) {
        float4 w = gTex[push.waves].Sample(sWrap, layerUv(p.xz, kLayer[k]));
        float strength = kLayer[k].y * push.wind * (k == 0 ? 1 - push.inland : 1);
        slope += turnedBack(w.xy, kLayer[k].w) * strength;
        lost += max(w.a - dot(w.xy, w.xy), 0) * strength * strength; // waves smaller than a pixel
        height += w.b * strength;
    }

    // How much water is behind this point
    float behind = gTex[fTexDepth].Load(int3(i.position.xy, 0)).r;
    float path = behind > 0 ? max(linearDepth(behind) - depth, 0) * distance / depth : 1000, deep = path * max(v.y, 0.03);
    slope *= saturate(0.25 + deep * 1.2);
    float3 n = normalize(float3(-slope.x, 1, -slope.y));
    if (dot(n, v) < 0.02) n = normalize(n + v * (0.02 - dot(n, v)));
    float rough = sqrt(lost), nv = saturate(dot(n, v));

    float shadow = sunShadow(p, float3(0, 1, 0), ditherNoise2(i.position.xy)) * cloudShadow(p);
    float3 sun = fSunColour * shadow, sky = skyIrradiance(float3(0, 1, 0));

    // Mirror. Small waves tilt towards the viewer and show a higher, darker part of the sky
    float mirrored = 0.02 + 0.98 * pow(saturate(1 - nv), 5 * exp(-2.69 * rough)) / (1 + 22.7 * pow(rough, 1.5));
    float3 r = reflect(-v, n);
    r = normalize(float3(r.x, abs(r.y) + rough * 1.1, r.z));
    float3 light = environment(r, saturate(0.10 + rough * 1.1)) * mirrored;
    float alpha = sqrt(sqrt(2 * lost) + 0.0025);
    light += sun * sunSpecular(0.02, alpha, n, v, fSunDir, fSunSize) ;

    // Water: takes red light first, clear water sends back blue, shallow water shows the bright sand
    float3 absorb = lerp(float3(0.36, 0.062, 0.040), float3(0.55, 0.22, 0.30), push.inland), scatter = lerp(float3(0.0030, 0.0200, 0.0400), float3(0.020, 0.040, 0.026), push.inland);
    float way = path * 0.55 + deep * 0.75; // to the eye and down from the sun
    float3 through = exp(-absorb * way) * (1 - mirrored);
    float3 down = sun * saturate(fSunDir.y) + sky;
    light += down / PI * scatter * (1 - exp(-absorb * way * 1.6)) * (1 - mirrored);
    light += sun / PI * scatter * float3(0.6, 2.2, 1.6) * saturate(height * 1.2 + 0.1) * pow(saturate(dot(v, -fSunDir) * 0.5 + 0.5), 3) * (1 - push.inland); // sun shining through the crests

    // Foam at the shore and on the crests in strong wind
    float2 q = p.xz + frac(fOrigin.xz * kUnit) * 8192;
    float a = gTex[push.waves].SampleLevel(sLinearWrap, q / 11 + fTime * 0.012, 0).b, b = gTex[push.waves].SampleLevel(sLinearWrap, q.yx / 3.1 - fTime * 0.02, 0).b;
    float surge = 0.5 + 0.5 * sin(fTime * 0.9 + a * 9 + deep * 4.5), line_ = smoothstep(0.75, 0.0, deep) * smoothstep(-0.10, 0.22, b + a * 0.6 + surge * 0.28 - deep * 0.25);
    float foam = line_ * (1 - push.inland) * (1 - smoothstep(300, 1200, distance));
    foam = max(foam, smoothstep(0.52, 0.95, height * 0.9 + a * 0.6 + b * 0.35) * saturate(push.wind - 1.05) * 2);
    foam *= step(1e-4, deep);
    light = lerp(light, down / PI * 0.72, foam);
    through *= 1 - foam;

    float edge = saturate(deep * 14); // thin water at the edge
    light *= edge;
    through = lerp(1, through, edge);

    float4 air = airTo(uv, distance);
    Output o;
    o.light = float4((light * fExposure * air.a) + air.rgb * (1 - luminance(through)), 1);
    o.through = float4(through, 1);
    return o;
}

// Rain, splashes, spray, smoke, dust and the traces of tyres
#include "lighting.hlsli"

struct Push {
    float3 motion; // of the camera, m/s
    float rain;    // 0..1
    float3 fall;   // speed of the drops with the wind, m/s
    float inside;  // 1: the camera is in the car
    uint buffer, layer;
    float box, spare;
};
ConstantBuffer<Push> push : register(b0);

static const float2 kCorner[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};

float random1(uint k) { return float(hashUint(k) >> 8) / 16777216.0; }
float3 random3(uint k) { return float3(random1(k), random1(k + 0x9E3779B9u), random1(k + 0x3C6EF372u)); }

// Light of lamps in the air around a point, thousand lux without a direction
float3 lampsAround(float3 p, float3 v) {
    float3 sum = 0;
    if (max(fHeadDir[0].w, fHeadDir[1].w) > 0.5) {
        [unroll] for (int i = 0; i < 2; i++) {
            float3 l;
            float3 e = headLight(i, p, l);
            sum += e * (0.35 + 0.9 * pow(saturate(dot(-v, l)), 6));
        }
    }
    LampList lamps = lampsNear(p);
    [loop] for (uint k = 0; k < lamps.count; k++) {
        Lamp q = lampOf(lamps, k);
        float3 d = q.position - p;
        float r2 = max(dot(d, d), 0.05);
        float3 l = d / sqrt(r2);
        float window = sq(saturate(1 - sq(r2 / (q.range * q.range))));
        sum += q.colour * window * smoothstep(q.cone, q.cone + q.softness, dot(-l, q.direction)) / r2 * (0.35 + 0.9 * pow(saturate(dot(-v, l)), 6));
    }
    return sum;
}

// ---------------------------------------------------------------- smoke, spray and dust
struct PuffVertex {
    float4 position : SV_Position;
    float3 light : LIGHT;
    float2 corner : CORNER;
    float2 place : PLACE; // in the noise
    float alpha : ALPHA;
    float size : SIZE;
};
PuffVertex vsPuff(uint id : SV_VertexID, uint k : SV_InstanceID) {
    ByteAddressBuffer b = gBuffers[push.buffer];
    uint at = k * 64;
    float4 a = asfloat(b.Load4(at)), s = asfloat(b.Load4(at + 16)), c = asfloat(b.Load4(at + 32));
    float seed = asfloat(b.Load(at + 48)), glow = asfloat(b.Load(at + 52));
    float3 toEye = fCamera - a.xyz, v = normalize(toEye);
    float3 right = normalize(cross(float3(0, 1, 0), v) + 1e-5), up = cross(v, right);
    float2 q = kCorner[id];
    float cs = cos(c.w * 6.28318), sn = sin(c.w * 6.28318);
    float2 r = float2(q.x * cs - q.y * sn, q.x * sn + q.y * cs);
    float3 p = a.xyz + (right * r.x + up * r.y) * a.w + s.xyz * dot(normalize(s.xyz + 1e-6), right * r.x + up * r.y);
    PuffVertex o;
    o.position = mul(vViewProj, float4(p, 1));
    float forward = pow(saturate(dot(-v, fSunDir)), 5);
    float3 sun = fSunColour * sunShadow(a.xyz + float3(0, 0.3, 0), float3(0, 1, 0), 0.5) * cloudShadow(a.xyz);
    float3 light = sun * (0.55 + 0.35 * r.y + 2.2 * forward) + skyIrradiance(float3(0, 1, 0)) * (0.75 + 0.25 * r.y) + lampsAround(a.xyz, v);
    o.light = (light / PI + min(glow, 2.6 / fExposure)) * c.rgb; // a flame keeps its colour at night
    o.corner = q;
    o.place = q * 0.13 + float2(seed, frac(seed * 7.31));
    o.alpha = s.w;
    o.size = a.w;
    return o;
}
float4 psPuff(PuffVertex i) : SV_Target0 {
    float r = length(i.corner), depth = i.position.w;
    float n = gTex[fTexNoise].Sample(sLinearWrap, i.place).r * 0.6 + gTex[fTexNoise].Sample(sLinearWrap, i.place * 2.7 + 0.37).g * 0.4;
    float shape = saturate(1 - r * r) * saturate((n - 0.20 + 0.55 * (1 - r)) * 1.35);
    float behind = linearDepth(gTex[fTexDepth].Load(int3(i.position.xy, 0)).r);
    float soft = saturate((behind - depth) / max(i.size * 0.55, 0.05)) * saturate((depth - 0.12) * 1.5);
    float a = saturate(i.alpha * shape * soft);
    float4 air = airTo(i.position.xy * fRenderSize.zw, depth);
    return float4((i.light * fExposure * air.a + air.rgb) * a, a);
}

// ---------------------------------------------------------------- falling drops
struct RainVertex {
    float4 position : SV_Position;
    float3 light : LIGHT;
    float2 corner : CORNER;
    float alpha : ALPHA;
};
RainVertex vsRain(uint id : SV_VertexID, uint k : SV_InstanceID) {
    uint key = k * 4 + push.layer * 100003u + 17u;
    float3 h = random3(key);
    float mass = random1(key + 77u), b = push.box, tall = min(b, 24.0);
    float3 fall = push.fall * float3(1, 0.82 + 0.36 * mass, 1);
    float3 size = float3(b, tall, b), camera = float3(fCamera.x + fOrigin.x, fCamera.y, fCamera.z + fOrigin.z);
    float3 at = frac(h + frac(fall * (fTime / size)) - frac(camera / size) ) * size - size * 0.5; // relative to the camera
    float3 p = fCamera + at;
    float distance = length(at);
    // A drop draws a line while the picture is taken
    float3 way = (fall - push.motion) / 75.0;
    float l = length(way);
    way *= min(l, 1.3) / max(l, 1e-4);
    float3 v = -at / max(distance, 1e-3), dir = normalize(way + 1e-6);
    float3 side = normalize(cross(dir, v) + 1e-6);
    float pixel = 2 * fProjection.y * fRenderSize.w * distance, drop = lerp(0.0007, 0.0016, mass * mass);
    float wide = max(drop, pixel * 0.55);
    float2 q = kCorner[id];
    float3 w = p + way * (q.y * 0.5) + side * (q.x * wide);
    // Not in the car, not under the ground
    float3 c = p - fCarPos.xyz;
    bool within = abs(dot(c, fCarAxisX.xyz)) < fCarAxisX.w && abs(dot(c, fCarAxisY.xyz)) < fCarAxisY.w + 0.05 && abs(dot(c, fCarAxisZ.xyz)) < fCarAxisZ.w;
    bool gone = (within && fCarPos.w > 0.5) || distance < 0.35;
    RainVertex o;
    o.position = gone ? float4(0, 0, -1, 1) : mul(vViewProj, float4(w, 1));
    float3 sky = skyIrradiance(normalize(float3(-v.x, 0.7, -v.z))) / PI;
    o.light = sky * 1.15 + fSunColour * (0.02 + 0.25 * pow(saturate(dot(-v, fSunDir)), 8)) * (1 - fCloud.z) + lampsAround(p, v) * 0.55;
    o.corner = q;
    float near_ = push.layer == 0 ? 7.0 : (push.layer == 1 ? 3.5 : 0.7);
    o.alpha = 0.62 * saturate(drop / wide * 2.4) * smoothstep(near_ * 0.6, near_, distance) * (1 - smoothstep(0.36, 0.5, distance / b)) * lerp(0.6, 1.0, push.rain);
    return o;
}
float4 psRain(RainVertex i) : SV_Target0 {
    float shape = (1 - i.corner.x * i.corner.x) * smoothstep(1.0, 0.55, abs(i.corner.y));
    float a = saturate(i.alpha * shape);
    float4 air = airTo(i.position.xy * fRenderSize.zw, i.position.w);
    return float4((i.light * fExposure * air.a + air.rgb) * a, a);
}

// ---------------------------------------------------------------- drops that hit the ground
// The surface below a point is looked up in the depth picture; places that are hidden from the camera get no splash
RainVertex vsSplash(uint id : SV_VertexID, uint k : SV_InstanceID) {
    float2 seed = float2(random1(k * 2 + 1), random1(k * 2 + 2));
    float clock = fTime * (2.6 + seed.x) + seed.y * 7, slot = floor(clock), phase = clock - slot;
    float3 h = random3(k * 7919u + uint(slot) * 104729u);
    float b = k % 3 == 0 ? 8 : 24; // divides 8192
    float2 camera = fCamera.xz + fOrigin.xz, at = (frac(h.xy - frac(camera / b)) - 0.5) * b;
    float3 p = float3(fCamera.x + at.x, fCamera.y - 1.3, fCamera.z + at.y);
    float missed = 1;
    [unroll] for (int i = 0; i < 5; i++) {
        float4 c = mul(fViewProj, float4(p, 1));
        float2 uv = uvFromClip(c);
        bool seen = c.w > 0.2 && all(uv > 0.001) && all(uv < 0.999);
        float3 s = seen ? worldFromDepth(uv, gTex[fTexDepth].SampleLevel(sPoint, uv, 0).r) : p + 100;
        missed = length(s.xz - p.xz);
        p.y = seen && abs(s.y - fCamera.y) < 60 ? s.y : p.y;
    }
    float3 toEye = fCamera - p;
    float distance = length(toEye);
    float3 v = toEye / distance, right = normalize(cross(float3(0, 1, 0), v) + 1e-5);
    float2 q = kCorner[id];
    float wide = lerp(0.007, 0.024, phase) * (0.5 + 0.8 * h.z), high = 0.040 * phase * (1 - phase) * 4 * (0.5 + h.z) + 0.004;
    float3 w = p + right * (q.x * wide) + float3(0, (q.y * 0.5 + 0.5) * high, 0) + v * 0.01;
    bool good = missed < 0.03 + distance * 0.012 && distance > 0.5;
    RainVertex o;
    o.position = good ? mul(vViewProj, float4(w, 1)) : float4(0, 0, -1, 1);
    o.light = skyIrradiance(float3(0, 1, 0)) / PI * 1.05 + lampsAround(p, v) * 0.5;
    o.corner = q;
    o.alpha = 0.42 * (1 - phase) * (1 - smoothstep(6, 12, distance)) * saturate(push.rain * 1.5);
    return o;
}
float4 psSplash(RainVertex i) : SV_Target0 {
    float2 q = i.corner;
    float y = q.y * 0.5 + 0.5;
    float crown = exp(-sq((abs(q.x) - 0.25 - 0.6 * y) / 0.20)) * (1 - y) + exp(-sq(q.x / 0.22)) * exp(-y * 2.5) * 0.7;
    float a = saturate(i.alpha * crown);
    float4 air = airTo(i.position.xy * fRenderSize.zw, i.position.w);
    return float4((i.light * fExposure * air.a + air.rgb) * a, a);
}

// ---------------------------------------------------------------- rubber on the road
struct TraceVertex {
    float4 position : SV_Position;
    float3 data : DATA; // across, along, strength
};
TraceVertex vsTrace(uint id : SV_VertexID, uint k : SV_InstanceID) {
    static const uint corner[6] = {0, 1, 3, 0, 3, 2};
    uint c = corner[id];
    float4 a = asfloat(gBuffers[push.buffer].Load4((k * 4 + c) * 16));
    TraceVertex o;
    o.position = mul(vViewProj, float4(a.xyz + float3(0, 0.004, 0), 1));
    o.data = float3((c & 1) ? 1 : -1, float(k) + float(c >> 1), a.w);
    return o;
}
float4 psTrace(TraceVertex i) : SV_Target0 {
    float x = abs(i.data.x), edge = smoothstep(1.0, 0.72, x), ribs = 0.80 + 0.20 * cos(i.data.x * 14.0);
    float n = gTex[fTexNoise].Sample(sWrap, float2(i.data.x * 0.05 + i.data.y * 0.021, i.data.y * 0.013)).r;
    float air = airTo(i.position.xy * fRenderSize.zw, i.position.w).a;
    float a = saturate(i.data.z * edge * ribs * (0.55 + 0.9 * n)) * 0.72 * air;
    return float4((1 - a * float3(1.0, 0.99, 0.97)), 1);
}

// Reflections of what is on the screen: wet roads, sea, polished stone
#include "lighting.hlsli"

struct Push {
    uint normal, material, target, source;
    uint history, velocity;
    float2 size;
    uint reset, steps;
};
ConstantBuffer<Push> push : register(b0);

// Walks through the depth pyramid: big steps over empty space, small ones near surfaces
bool trace(float3 o, float3 d, int maxSteps, out float3 hit) {
    float2 first = fPyramid.zw * fPyramid.xy;                         // pixels of the first level that are used
    float3 inverse = float3(abs(d.x) < 1e-7 ? 1e7 : 1 / d.x, abs(d.y) < 1e-7 ? 1e7 : 1 / d.y, abs(d.z) < 1e-9 ? 1e9 : 1 / d.z);
    float2 corner = float2(d.x < 0 ? 0 : 1, d.y < 0 ? 0 : 1), beyond = float2(d.x < 0 ? -1 : 1, d.y < 0 ? -1 : 1) * 0.005 / first;
    int level = 0;
    float t = 0;
    float3 p = o;
    { // leave the pixel we start on
        float2 plane = (floor(p.xy * first) + corner) / first + beyond, s = (plane - o.xy) * inverse.xy;
        t = min(s.x, s.y);
        p = o + d * t;
    }
    for (int i = 0; i < maxSteps && level >= 0; i++) {
        if (any(p.xy <= 0) || any(p.xy >= 1) || p.z <= 0) break;
        float2 res = first / float(1u << level);
        float surface = gTex[fTexDepthPyramid].SampleLevel(sPoint, p.xy * fPyramid.xy, level).r;
        float2 plane = (floor(p.xy * res) + corner) / res + beyond;
        float3 s = (float3(plane, surface) - o) * inverse;
        if (d.z >= 0) s.z = 1e9; // coming towards the camera
        float next = min(min(s.x, s.y), s.z);
        bool above = p.z > surface, skipped = above && next != s.z;
        if (above) t = max(t, next);
        p = o + d * t;
        level = skipped ? min(level + 1, 6) : level - 1;
    }
    hit = p;
    return level < 0;
}

[numthreads(8, 8, 1)]
void csTrace(uint3 id : SV_DispatchThreadID) {
    int3 at = int3(id.xy * 2, 0);
    float d = gTex[fTexDepth].Load(at).r;
    float4 result = 0;
    float4 b = gTex[push.normal].Load(at);
    float limit = 0.42;
    if (d > 0 && b.z < limit) {
        float2 uv = (id.xy * 2 + 0.5) * fRenderSize.zw, noise = ditherNoise2(id.xy);
        float3 p = worldFromDepth(uv, d), v = normalize(fCamera - p), n = octDecode(b.xy * 2 - 1);
        float a = b.z * b.z, phi = 2 * PI * noise.x, k = noise.y * 0.75; // the widest part of the lobe is left out: less noise
        float c = sqrt((1 - k) / (1 + (a * a - 1) * k)), s = sqrt(1 - c * c);
        float3 t, bt;
        basis(n, t, bt);
        float3 h = t * cos(phi) * s + bt * sin(phi) * s + n * c, r = reflect(-v, h);
        if (dot(r, n) < 0) r = reflect(r, n);
        float depth = linearDepth(d);
        float3 start = p + n * depth * 0.002;
        float4 c0 = mul(fViewProj, float4(start, 1)), c1 = mul(fViewProj, float4(start + r * max(depth * 0.1, 0.1), 1));
        if (c1.w > 0.05) {
            float3 o = float3(uvFromClip(c0), c0.z / c0.w), e = float3(uvFromClip(c1), c1.z / c1.w), dir = e - o, hit;
            dir /= max(max(abs(dir.x), abs(dir.y)), 1e-6);
            if (trace(o, dir, int(push.steps), hit)) {
                float scene = linearDepth(gTex[fTexDepth].SampleLevel(sPoint, hit.xy, 0).r), ray = linearDepth(hit.z);
                float thick = 0.25 + ray * 0.025;
                bool sky = gTex[fTexDepth].SampleLevel(sPoint, hit.xy, 0).r <= 0;
                float3 q = worldFromDepth(hit.xy, hit.z), nh = octDecode(gTex[push.normal].SampleLevel(sPoint, hit.xy, 0).xy * 2 - 1);
                if (!sky && ray - scene < thick && ray - scene > -thick * 2 && dot(nh, r) < 0.25) {
                    float4 old = mul(fPrevViewProj, float4(q, 1));
                    float2 was = uvFromClip(old);
                    float2 edge = saturate((0.5 - abs(was - 0.5)) * float2(9, 7)), edge2 = saturate((0.5 - abs(hit.xy - 0.5)) * float2(9, 7));
                    float w = edge.x * edge.y * edge2.x * edge2.y * smoothstep(limit, limit * 0.6, b.z) * step(0, old.w);
                    float cone = b.z * length(q - p) / max(ray, 0.1) * push.size.y * 0.35;
                    float3 light = gTex[fTexPrevColour].SampleLevel(sClamp, was, clamp(log2(max(cone, 1)), 0, 5)).rgb / fPrevExposure;
                    result = float4(min(light, 2000), w);
                }
            }
        }
    }
    gRwTex[push.target][id.xy] = result;
}

// Averages neighbours and the last frames
[numthreads(8, 8, 1)]
void csFilter(uint3 id : SV_DispatchThreadID) {
    int2 limit = int2(push.size) - 1;
    float4 b = gTex[push.normal].Load(int3(id.xy * 2, 0));
    float3 n = octDecode(b.xy * 2 - 1);
    float depth = linearDepth(gTex[fTexDepth].Load(int3(id.xy * 2, 0)).r);
    float4 sum = 0, lo = 1e9, hi = 0;
    float weight = 0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            int2 q = clamp(int2(id.xy) + int2(x, y) * (b.z > 0.12 ? 2 : 1), 0, limit);
            float4 c = gTex[push.source].Load(int3(q, 0));
            float z = linearDepth(gTex[fTexDepth].Load(int3(q * 2, 0)).r);
            float w = (x == 0 && y == 0 ? 1.0 : smoothstep(0.02, 0.12, b.z) * 0.9) * saturate(1 - abs(z / depth - 1) * 12);
            float4 k = float4(c.rgb * c.a, c.a) / (1 + luminance(c.rgb) * fExposure);
            sum += k * w;
            weight += w;
            lo = min(lo, c);
            hi = max(hi, c);
        }
    float4 c = sum / max(weight, 1e-4);
    float white = 1 / max(1 - luminance(c.rgb) * fExposure, 0.02);
    c *= white;
    c = c.a > 1e-4 ? float4(c.rgb / c.a, saturate(c.a)) : 0;
    if (!push.reset) {
        float2 uv = (id.xy + 0.5) / push.size, old = uv - gTex[push.velocity].Load(int3(id.xy * 2, 0)).xy;
        if (all(old > 0) && all(old < 1)) {
            float4 h = gTex[push.history].SampleLevel(sClamp, old, 0);
            h = clamp(h, lo, hi);
            c = lerp(h, c, 0.14);
        }
    }
    gRwTex[push.target][id.xy] = c;
}

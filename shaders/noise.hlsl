// Noise pictures made once at the start: cloud shapes and the drifting cloud map
#include "common.hlsli"

struct Push { uint target, size; };
ConstantBuffer<Push> push : register(b0);

uint hash3(int3 p) { return hashUint(uint(p.x) * 374761393u + hashUint(uint(p.y) * 668265263u + hashUint(uint(p.z) * 2246822519u + 77u))); }
float3 hash3f(int3 p) {
    uint h = hash3(p);
    return float3(h & 1023, (h >> 10) & 1023, (h >> 20) & 1023) / 1023.0;
}
int3 wrap(int3 p, int n) { return ((p % n) + n) % n; }
float gradientNoise(float3 p, int period) {
    int3 i = int3(floor(p));
    float3 f = p - i, u = f * f * f * (f * (f * 6 - 15) + 10);
    float v[8];
    for (int k = 0; k < 8; k++) {
        int3 o = int3(k & 1, (k >> 1) & 1, k >> 2);
        v[k] = dot(normalize(hash3f(wrap(i + o, period)) * 2 - 1 + 1e-4), f - o);
    }
    return lerp(lerp(lerp(v[0], v[1], u.x), lerp(v[2], v[3], u.x), u.y), lerp(lerp(v[4], v[5], u.x), lerp(v[6], v[7], u.x), u.y), u.z);
}
float cellNoise(float3 p, int period) { // 1 in the middle of a cell, 0 between the cells
    int3 i = int3(floor(p));
    float d = 9;
    for (int z = -1; z <= 1; z++)
        for (int y = -1; y <= 1; y++)
            for (int x = -1; x <= 1; x++) {
                int3 c = i + int3(x, y, z);
                float3 q = c + hash3f(wrap(c, period) + 1000) - p;
                d = min(d, dot(q, q));
            }
    return saturate(1 - sqrt(d));
}
float cellFbm(float3 p, int period) { return cellNoise(p * period, period) * 0.625 + cellNoise(p * period * 2, period * 2) * 0.25 + cellNoise(p * period * 4, period * 4) * 0.125; }

[numthreads(4, 4, 4)]
void csShape(uint3 id : SV_DispatchThreadID) {
    float3 p = (id + 0.5) / push.size;
    float n = 0, a = 0.5;
    for (int o = 0; o < 5; o++) {
        int f = int(4u << uint(o));
        n += a * gradientNoise(p * f, f);
        a *= 0.5;
    }
    n = saturate(n * 1.1 + 0.5);
    float w = cellFbm(p, 4), v = remap(n, 0, 1, w * 0.85, 1);
    gRwVolume[push.target][id] = saturate(remap(v, 0.25, 0.95, 0, 1));
}
[numthreads(4, 4, 4)]
void csDetail(uint3 id : SV_DispatchThreadID) { gRwVolume[push.target][id] = cellFbm((id + 0.5) / push.size, 3); }

[numthreads(8, 8, 1)]
void csMap(uint3 id : SV_DispatchThreadID) { // tiles; about 0.5 on average with values from 0 to 1
    float2 p = (id.xy + 0.5) / push.size;
    float n = 0, a = 0.5;
    for (int o = 0; o < 6; o++) {
        int f = int(4u << uint(o));
        n += a * gradientNoise(float3(p * f, 0.37), f);
        a *= 0.55;
    }
    float w = cellNoise(float3(p * 5, 0.5), 5);
    float soft = gradientNoise(float3(p * 4, 7.6), 4) * 0.62 + gradientNoise(float3(p * 9, 3.4), 9) * 0.40; // without small features: shape of whole clouds
    gRwTex[push.target][id.xy] = float4(saturate(n * 1.15 + 0.32 + w * 0.36), saturate(soft * 1.25 + 0.5), 0, 0);
}

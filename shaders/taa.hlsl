// Temporal anti-aliasing and enlargement: every frame looks at slightly different points, the history holds the average
#include "common.hlsli"

struct Push {
    uint colour, velocity, history, target;
    uint reset;
    float sharpness;
};
ConstantBuffer<Push> push : register(b0);

float3 toYcocg(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 toRgb(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
float3 squeeze(float3 c) { return c / (1 + luminance(c)); } // bright pixels must not dominate the average
float3 expand(float3 c) { return c / max(1 - luminance(c), 1e-3); }

float3 catmullRom(uint t, float2 uv, float2 size) { // sharper than bilinear
    float2 p = uv * size, c = floor(p - 0.5) + 0.5, f = p - c;
    float2 w0 = f * (-0.5 + f * (1 - 0.5 * f)), w1 = 1 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2, p0 = (c - 1) / size, p3 = (c + 2) / size, p12 = (c + w2 / w12) / size;
    float3 r = 0;
    r += gTex[t].SampleLevel(sClamp, float2(p12.x, p0.y), 0).rgb * w12.x * w0.y;
    r += gTex[t].SampleLevel(sClamp, float2(p0.x, p12.y), 0).rgb * w0.x * w12.y;
    r += gTex[t].SampleLevel(sClamp, float2(p12.x, p12.y), 0).rgb * w12.x * w12.y;
    r += gTex[t].SampleLevel(sClamp, float2(p3.x, p12.y), 0).rgb * w3.x * w12.y;
    r += gTex[t].SampleLevel(sClamp, float2(p12.x, p3.y), 0).rgb * w12.x * w3.y;
    float k = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(r / k, 0);
}

[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) * fOutputSize.zw, p = uv * fRenderSize.xy, jitter = fJitter * float2(0.5, -0.5) * fRenderSize.xy; // in pixels of the drawn picture
    int2 centre = int2(floor(p + jitter)), limit = int2(fRenderSize.xy) - 1;
    float3 sum = 0, m1 = 0, m2 = 0, lo = 1e9, hi = -1e9;
    float weight = 0, nearest = -1, best = 0;
    int2 edge = centre;
    float scale = fOutputSize.x * fRenderSize.z;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            int2 q = clamp(centre + int2(x, y), 0, limit);
            float3 c = toYcocg(squeeze(gTex[push.colour].Load(int3(q, 0)).rgb));
            float2 d = (float2(q) + 0.5 - jitter - p); // distance of this sample to the wanted point
            float w = exp(-2.29 * dot(d, d) * lerp(1, scale, 0.5));
            sum += c * w;
            weight += w;
            m1 += c;
            m2 += c * c;
            lo = min(lo, c);
            hi = max(hi, c);
            best = max(best, w);
            float z = gTex[fTexDepth].Load(int3(q, 0)).r;
            if (z > nearest) {
                nearest = z;
                edge = q;
            }
        }
    float3 now = sum / max(weight, 1e-4);
    m1 /= 9;
    float3 deviation = sqrt(max(m2 / 9 - m1 * m1, 0));
    float2 v = gTex[push.velocity].Load(int3(edge, 0)).xy, old = uv - v;
    float3 result = now;
    if (!push.reset && all(old > 0) && all(old < 1)) {
        float3 h = toYcocg(squeeze(catmullRom(push.history, old, fOutputSize.xy) * (fExposure / fPrevExposure)));
        float speed = length(v * fOutputSize.xy);
        float gamma = lerp(1.35, 1.0, saturate(speed / 24));
        float3 a = max(min(m1 - deviation * gamma, m1 + deviation * gamma), lo), b = min(m1 + deviation * gamma, hi);
        float3 middle = 0.5 * (a + b), extent = 0.5 * (b - a) + 1e-5, d = h - middle, r = abs(d / extent);
        float k = max(r.x, max(r.y, r.z));
        if (k > 1) h = middle + d / k; // colours that cannot be there any more are pulled to the neighbours
        float blend = lerp(0.055, 0.16, saturate(speed / 60)) * (scale > 1.01 ? lerp(0.35, 1.6, best) : 1);
        result = lerp(h, now, saturate(blend));
    }
    gRwTex[push.target][id.xy] = float4(max(expand(toRgb(result)), 0), 1);
}

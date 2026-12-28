// Real volume clouds. In every frame a ray goes through one of sixteen pixels; the second program puts
// them together to a picture of half the size, helped by the earlier frames
#include "clouds.hlsli"

struct Push {
    uint target, history, raw, steps;
    float2 size; // of the finished picture, twice the size of the rays
    uint which;  // which of four pixels this frame looks at
    uint reset;
};
ConstantBuffer<Push> push : register(b0);

static const uint2 kOrder[4] = {uint2(0, 0), uint2(1, 1), uint2(1, 0), uint2(0, 1)};

float phaseHg(float c, float g) { return (1 - g * g) / (4 * PI * pow(max(1 + g * g - 2 * g * c, 1e-3), 1.5)); }

float towardsSun(float3 p, float height, float thickness) { // how much cloud lies between a place and the sun, metres of full density
    float shade = 0, s = 45;
    for (int k = 0; k < 5; k++) {
        float3 q = p + fSunDir * s;
        float h = height + (q.y - p.y) / thickness;
        if (h < 1) shade += cloudDensity(q, h, cloudAmount(q.xz), k < 2) * s * 0.9;
        s *= 1.85;
    }
    return shade;
}

float4 trace(float3 dir, float dither) { // light, transmittance
    // Distances to the two spheres, written so that the size of the earth does not eat the precision
    const float R = 6360000, sigma = 0.052;
    float thickness = cloudThickness(), y = fCamera.y, b = (R + y) * dir.y, top = kCloudBottom + thickness;
    float c0 = (kCloudBottom - y) * (2 * R + kCloudBottom + y), c1 = (top - y) * (2 * R + top + y);
    float a0 = c0 / (b + sqrt(b * b + c0)), a1 = min(c1 / (b + sqrt(b * b + c1)), a0 + 14000);
    float through = 1, where = 0, whereWeight = 0;
    float3 light = 0;
    if (a0 < 80000) {
        float c = dot(dir, fSunDir);
        float phase = lerp(phaseHg(c, 0.78), phaseHg(c, -0.15), 0.42);
        float3 ground = (fSunColour * max(fSunDir.y, 0) + skyLight(float3(0, 1, 0)) * PI) * float3(0.17, 0.16, 0.14) / PI; // thrown back by the ground
        // Large steps through clear air, small ones inside a cloud
        float fine = clamp((a1 - a0) / push.steps, 28, 260), coarse = fine * 3, t = a0 + coarse * dither;
        int empty = 9;
        for (uint i = 0; i < push.steps * 2 && t < a1 && through > 0.01; i++) {
            float3 p = fCamera + dir * t;
            float height = saturate((p.y + dot(p.xz - fCamera.xz, p.xz - fCamera.xz) / (2 * R) - kCloudBottom) / thickness);
            float map = cloudAmount(p.xz), d = map > 0.001 ? cloudDensity(p, height, map, true, t) : 0;
            if (d > 0.001) {
                if (empty > 4) { // just entered: go back a little and begin with small steps
                    t = max(t - coarse + fine, a0);
                } else {
                    // Light straight from the sun, light that was scattered many times inside the cloud (it also comes through
                    // thick clouds), the sky from above and the sunlit ground from below
                    float od = towardsSun(p, height, thickness) * sigma, edge = 1 - exp(-d * 7);
                    float sun = phase * (exp(-od) + 0.35 * exp(-od * 0.25)) + 0.21 / (1 + 0.12 * od) * lerp(0.55, 1, edge);
                    float3 source = fSunColour * sun + cloudAmbient(height) * (0.30 + 0.55 * height) + ground * (1 - height) * 0.55;
                    float step = exp(-d * sigma * fine);
                    light += through * source * (1 - step);
                    where += t * through * (1 - step);
                    whereWeight += through * (1 - step);
                    through *= step;
                    t += fine;
                }
                empty = 0;
            } else {
                empty++;
                t += empty > 4 ? coarse : fine;
            }
        }
    }
    if (whereWeight > 0) { // air in front of the cloud
        float far = where / whereWeight, haze = exp(-far * (fHaze.x * 0.35 + 0.9e-5));
        light = lerp(skyLight(dir) * (1 - through), light, haze);
    }
    return float4(light, through < 0.012 ? 0 : through);
}

[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy * 2 + kOrder[push.which] + 0.5) / push.size;
    float3 dir = rayFromUv(uv);
    gRwTex[push.target][id.xy] = dir.y > 0.004 && fCloud.x > 0.01 ? trace(dir, ditherNoise2(id.xy).x) : float4(0, 0, 0, 1);
}

[numthreads(8, 8, 1)]
void csResolve(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / push.size;
    float3 dir = rayFromUv(uv);
    int2 q = id.xy / 2, most = int2(push.size) / 2 - 1;
    float4 now = gTex[push.raw].Load(int3(min(q, most), 0)), lo = now, hi = now, mean = 0;
    for (int k = 0; k < 9; k++) {
        float4 n = gTex[push.raw].Load(int3(clamp(q + int2(k % 3, k / 3) - 1, 0, most), 0));
        mean += n * (k == 4 ? 0.25f : (k & 1 ? 0.125f : 0.0625f));
        lo = min(lo, n);
        hi = max(hi, n);
    }
    // Where was this piece of sky in the last frame?
    float4 c = mul(fPrevViewProj, float4(fPrevCamera + dir * 20000, 1));
    float2 old = uvFromClip(c);
    bool known = !push.reset && c.w > 0 && all(old > 0) && all(old < 1), traced = all((id.xy & 1) == kOrder[push.which]);
    float4 result = gTex[push.raw].SampleLevel(sClamp, uv + (0.5 - float2(kOrder[push.which])) / push.size, 0);
    if (known) {
        float4 margin = (hi - lo) * 0.25 + 0.002;
        float4 before = clamp(gTex[push.history].SampleLevel(sClamp, old, 0), lo - margin, hi + margin);
        result = traced ? lerp(before, lerp(now, mean, 0.35), 0.18) : before;
    } else result = mean;
    gRwTex[push.target][id.xy] = result;
}

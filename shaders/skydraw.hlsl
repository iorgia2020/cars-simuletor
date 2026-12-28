// Sky behind everything: air, sun, moon, stars, clouds
#include "lighting.hlsli"
#include "atmosphere.hlsli"
#include "fullscreen.hlsli"

Screen vs(uint i : SV_VertexID) {
    Screen s = fullscreen(i);
    s.position.z = 0; // infinitely far
    return s;
}

float3 stars(float3 d) {
    float3 q = d * 180;
    float3 i = floor(q), f = frac(q) - 0.5;
    float h = hash31(i);
    if (h < 0.992) return 0;
    float3 o = float3(hash31(i + 3.1), hash31(i + 7.7), hash31(i + 1.3)) - 0.5;
    float b = smoothstep(0.10, 0.0, length(f - o * 0.7)) * pow((h - 0.992) / 0.008, 4);
    return b * lerp(float3(1.0, 0.8, 0.6), float3(0.7, 0.85, 1.0), hash31(i + 5)) * 4e-5;
}

float4 ps(Screen s) : SV_Target {
    float3 dir = rayFromUv(s.uv);
    float3 light = skyLight(dir);
    float height = cameraHeightKm();
    if (dir.y > -0.02) {
        float c = dot(dir, fTrueSunDir), radius = 0.00465;
        if (c > 0.9998) { // the disc, darker towards the edge
            float r = acos(min(c, 1)) / radius, inside = smoothstep(1.06, 0.94, r), limb = 1 - 0.6 * (1 - sqrt(saturate(1 - r * r)));
            light += transmittanceTo(height, dir.y) * kSunIlluminance / (PI * radius * radius) * limb * inside;
        }
        if (fNight > 0) light += stars(dir) * transmittanceTo(height, dir.y) * fNight;
        float m = dot(dir, fSunDir);
        if (fNight > 0.5 && m > 0.99995) { // the moon
            float r = acos(min(m, 1)) / 0.0062;
            light += smoothstep(1.04, 0.96, r) * (0.7 + 0.5 * fbm(dir.xy * 900, 4)) * 2.5e-3 * transmittanceTo(height, dir.y);
        }
    }
    float2 cw, ch;
    gTex[fTexCloud].GetDimensions(cw.x, cw.y);
    ch = 0.55 / cw; // the picture of the clouds is smaller: a soft enlargement without steps
    float4 cloud = gTex[fTexCloud].SampleLevel(sClamp, s.uv, 0) * 0.25;
    [unroll] for (int k = 0; k < 4; k++) {
        float2 o = float2(k & 1 ? 1 : -1, k >> 1 ? 1 : -1);
        cloud += gTex[fTexCloud].SampleLevel(sClamp, s.uv + o * ch, 0) * 0.0625;
        cloud += gTex[fTexCloud].SampleLevel(sClamp, s.uv + float2(k < 2 ? o.x : 0, k < 2 ? 0 : o.x) * ch, 0) * 0.125;
    }
    light = light * cloud.a + cloud.rgb;
    // Haze and rain hide the horizon
    float fog = fWind.w;
    if (fog > 0) {
        float path = dir.y > 0 ? min(700 / max(dir.y, 0.004), 60000) : 60000;
        float hidden = 1 - exp(-fog * path * 0.5);
        light = lerp(light, skyIrradiance(float3(0, 1, 0)) / PI * 0.95, hidden);
    }
    return float4(min(light * fExposure, 30000), 1);
}

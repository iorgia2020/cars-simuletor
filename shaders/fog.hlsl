// Air and fog between the camera and everything: every column of the volume is walked from the camera outwards
#include "lighting.hlsli"
#include "atmosphere.hlsli"

struct Push {
    uint target, width, height, depth;
};
ConstantBuffer<Push> push : register(b0);

[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / float2(push.width, push.height);
    float3 dir = rayFromUv(uv);
    float noise = ditherNoise2(id.xy * 1.0).x;
    float c = dot(dir, fSunDir), pr = phaseRayleigh(c), pm = phaseMie(c, fHaze.z), pf = lerp(phaseMie(c, 0.6), 1 / (4 * PI), 0.4);
    float3 light = 0, sky = skyIrradiance(float3(0, 1, 0)) / PI, through = 1;
    float last = 0, low = 5.5e-5 * smoothstep(0.50, 0.10, fTrueSunDir.y) * smoothstep(-0.05, 0.02, fTrueSunDir.y); // dust of the evening: beams between trees and houses
    for (uint z = 0; z < push.depth; z++) {
        float end = fogDepth((z + 0.5) / push.depth), dt = end - last, t = last + dt * noise;
        float3 p = fCamera + dir * t;
        float height = max(p.y, 0);
        float3 rayleigh = kRayleigh * 1e-3 * exp(-height / 8000);
        float mie = fHaze.x * exp(-height / fHaze.y) + low * exp(-height / 220), fog = fWind.w * exp(-height / 260) * (0.75 + 0.5 * gTexVolume[fTexCloudShape].SampleLevel(sLinearWrap, (p + fOrigin) / 190 + fTime * 0.01, 0).r);
        float3 extinction = rayleigh + mie + fog;
        float shadow = 1;
        if (t < 900) {
            for (int k = 0; k < 4; k++) {
                float3 s = toShadow(k, p);
                if (max(abs(s.x - 0.5), abs(s.y - 0.5)) < 0.49) {
                    shadow = gTexArray[fTexShadow].SampleCmpLevelZero(sShadow, float3(s.xy, k), s.z);
                    break;
                }
            }
        }
        shadow *= cloudShadow(p);
        float up = height * 0.001;
        float3 sun = fSunColour * shadow, ms = multiScatter(up, fTrueSunDir.y) * kSunIlluminance;
        float3 source = sun * (rayleigh * pr + mie * (1 - fHaze.w) * pm + fog * 0.95 * pf) + ms * (rayleigh + mie * (1 - fHaze.w)) + sky * fog * 0.95;
        // Headlamps in rain and mist
        if (t < 60 && (fHeadDir[0].w > 0.5)) {
            for (int h = 0; h < 2; h++) {
                float3 l;
                source += headLight(h, p, l) * (mie + fog + fWeather.y * 0.004) * phaseMie(dot(dir, -l), 0.5);
            }
        }
        float3 step = exp(-extinction * dt);
        light += through * (source - source * step) / max(extinction, 1e-9);
        through *= step;
        last = end;
        gRwVolume[push.target][uint3(id.xy, z)] = float4(light * fExposure, dot(through, 1.0 / 3));
    }
}

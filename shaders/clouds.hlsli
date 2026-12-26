#ifndef CLOUDS_HLSLI
#define CLOUDS_HLSLI
#include "atmosphere.hlsli"

static const float kCloudBottom = 1350;
float cloudThickness() { return lerp(900, 2300, fCloud.x * fCloud.x); } // flat fair-weather clouds, high ones when it rains

// height: 0 at the bottom, 1 at the top. map: 0 beside a cloud, 1 in its middle. The noise repeats a whole number of times on 32768 m
float cloudDensity(float3 p, float height, float map, bool detail, float away = 0) {
    float3 q = float3(p.x + fSkyMove.x, p.y, p.z + fSkyMove.y);
    float large = gTexVolume[fTexCloudShape].SampleLevel(sLinearWrap, q / 2730.6667, 0).r, small = gTexVolume[fTexCloudShape].SampleLevel(sLinearWrap, q.zyx / 1024.0, 0).r;
    // A hill over a nearly flat base, pushed in and out by the noise
    float bulge = large * 0.55 + small * 0.45 - 0.42;
    height -= bulge * 0.14;
    float d = saturate((map * 0.86 - height) * 2.1 + bulge * 2.3) * saturate(height * 16) * saturate(map * 9);
    if (detail && d > 0) { // round bumps on top, torn threads below
        float f = gTexVolume[fTexCloudDetail].SampleLevel(sLinearWrap, q / 390.09524, 0).r;
        f = lerp(f, 0.42, saturate(away / 16000)); // far away the threads are smaller than a point of the picture
        d = saturate(remap(d, lerp(f, 1 - f, saturate(height * 5)) * 0.48, 1, 0, 1));
    }
    return d * fCloud.y;
}
float3 cloudAmbient(float height) { return lerp(skyLight(normalize(float3(-fTrueSunDir.x, 0.35, -fTrueSunDir.z))), skyLight(float3(0, 1, 0)), height); }

// Cheap version for reflections: one layer without volume
float3 flatClouds(float3 dir, float3 sky) {
    if (dir.y < 0.01 || fCloud.x <= 0.01) return sky;
    float t = (kCloudBottom + 300 - fCamera.y) / dir.y;
    if (t > 60000 || t < 0) return sky;
    float2 p = fCamera.xz + dir.xz * t;
    float m = cloudAmount(p), base = gTexVolume[fTexCloudShape].SampleLevel(sLinearWrap, float3(p.x + fSkyMove.x, 700, p.y + fSkyMove.y) / 2730.6667, 1).r;
    float d = saturate((m * 1.4 + base - 1.0) * 1.4), a = 1 - exp(-d * 5);
    float c = dot(dir, fSunDir);
    float3 lit = fSunColour * (0.10 + 0.25 * pow(saturate(c), 6)) * exp(-d * 1.6) + cloudAmbient(0.5) * 1.1;
    return lerp(sky, lit, a * exp(-t / 26000));
}

#endif

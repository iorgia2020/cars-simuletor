// Simple light for the pictures that are only seen in reflections
#ifndef ENVLIGHT_HLSLI
#define ENVLIGHT_HLSLI
#include "lighting.hlsli"

struct SimpleLight {
    float3 on, haze, air;
};
SimpleLight simpleLight(float3 n, float3 p) {
    float3 q = p + n * 0.3, place = float3(0, 0, -1);
    float map = 0;
    [unroll] for (int c = 3; c > 0; c--) { // the finest shadow map that shows this place
        float3 s = toShadow(c, q);
        if (max(abs(s.x - 0.5), abs(s.y - 0.5)) < 0.48) {
            place = s;
            map = c;
        }
    }
    float shadow = gTexArray[fTexShadow].SampleCmpLevelZero(sShadow, float3(place.xy, map), place.z);
    shadow = (map > 0 ? shadow : 1) * cloudShadow(p);
    SimpleLight l;
    l.on = fSunColour * shadow * saturate(dot(n, fSunDir)) + skyIrradiance(n);
    l.haze = exp(-length(p - vEye) * (float3(5.8, 13.5, 33.1) * 1e-6 + fHaze.x + fWind.w));
    l.air = skyIrradiance(float3(0, 1, 0)) / PI;
    return l;
}
float3 lit(float3 albedo, SimpleLight l) { return min(lerp(l.air, albedo / PI * l.on, l.haze), 2000); }
float3 litSurface(float3 albedo, float3 n, float3 p) { return lit(albedo, simpleLight(n, p)); }

#endif

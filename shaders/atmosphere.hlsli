// Light scattering in the air after S. Hillaire, "A Scalable and Production Ready Sky and Atmosphere Rendering Technique" (2020)
#ifndef ATMOSPHERE_HLSLI
#define ATMOSPHERE_HLSLI
#include "common.hlsli"

static const float kGround = 6360.0; // kilometres
static const float kTop = 6460.0;
static const float3 kRayleigh = float3(5.802, 13.558, 33.1) * 1e-3; // per kilometre
static const float3 kOzone = float3(0.650, 1.881, 0.085) * 1e-3;
static const float kSunIlluminance = 128.0; // thousand lux above the atmosphere

struct Medium {
    float3 rayleigh;
    float mie;
    float3 extinction;
};
Medium sampleMedium(float height) {
    Medium m;
    float r = exp(-height / 8.0), a = fHaze.x * 1000.0 * exp(-height * 1000.0 / fHaze.y), o = max(0.0, 1.0 - abs(height - 25.0) / 15.0);
    m.rayleigh = kRayleigh * r;
    m.mie = a * (1.0 - fHaze.w);
    m.extinction = m.rayleigh + a + kOzone * o;
    return m;
}
float raySphere(float3 o, float3 d, float radius) { // nearest hit in front of the origin, or -1
    float b = dot(o, d), c = dot(o, o) - radius * radius, h = b * b - c;
    if (h < 0) return -1;
    h = sqrt(h);
    return -b - h > 0 ? -b - h : (-b + h > 0 ? -b + h : -1);
}
float phaseRayleigh(float c) { return 3.0 / (16.0 * PI) * (1.0 + c * c); }
float phaseMie(float c, float g) { // Cornette-Shanks
    float k = 3.0 / (8.0 * PI) * (1.0 - g * g) / (2.0 + g * g);
    return k * (1.0 + c * c) / pow(max(1.0 + g * g - 2.0 * g * c, 1e-4), 1.5);
}

float2 transmittanceUv(float height, float cosZenith) {
    float r = kGround + height, H = sqrt(kTop * kTop - kGround * kGround), rho = sqrt(max(r * r - kGround * kGround, 0));
    float d = max(0, -r * cosZenith + sqrt(max(r * r * (cosZenith * cosZenith - 1) + kTop * kTop, 0)));
    float dMin = kTop - r, dMax = rho + H;
    return float2((d - dMin) / (dMax - dMin), rho / H);
}
float3 transmittanceTo(float height, float cosZenith) { return gTex[fTexTransmittance].SampleLevel(sClamp, transmittanceUv(max(height, 0.0), cosZenith), 0).rgb; }
float3 multiScatter(float height, float cosZenith) { return gTex[fTexMultiScatter].SampleLevel(sClamp, float2(cosZenith * 0.5 + 0.5, saturate(height / (kTop - kGround))), 0).rgb; }

// The sky seen from the camera: more pixels near the horizon
float2 skyViewUv(float3 dir, float height) {
    float r = kGround + height, horizon = acos(clamp(sqrt(max(r * r - kGround * kGround, 0)) / r, -1, 1)); // angle between down and the horizon
    float zenith = acos(clamp(dir.y, -1, 1)), limit = PI - horizon, v;
    if (zenith < limit) {
        float c = zenith / limit;
        v = (1 - sqrt(saturate(1 - c))) * 0.5;
    } else {
        float c = (zenith - limit) / horizon;
        v = sqrt(saturate(c)) * 0.5 + 0.5;
    }
    float2 a = normalize(dir.xz + 1e-6), b = normalize(fTrueSunDir.xz + 1e-6);
    float cosAngle = clamp(dot(a, b), -1, 1);
    float u = sqrt(saturate(-cosAngle * 0.5 + 0.5));
    return float2((u * 191 + 0.5) / 192, (v * 107 + 0.5) / 108);
}
float cameraHeightKm() { return max(fCamera.y * 0.001, 0.0) + 0.002; }
float3 skyLight(float3 dir) { // thousand candela per square metre
    float low = saturate(1 - dir.y);
    float3 town = float3(1.0, 0.74, 0.50) * (0.4e-4 + 1.6e-4 * low * low * low) * fSkyMove.z; // haze above a town that is lit by its lamps
    return gTex[fTexSkyView].SampleLevel(sClamp, skyViewUv(dir, cameraHeightKm()), 0).rgb + town + float3(0.22, 0.42, 1.0) * (5.0e-5 + 7.0e-5 * low * low) * fNight; // the moon lights the air a little
}

#endif

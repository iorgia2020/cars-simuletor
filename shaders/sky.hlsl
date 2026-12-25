// Tables of the atmosphere
#include "atmosphere.hlsli"

struct Push { uint target; };
ConstantBuffer<Push> push : register(b0);

[numthreads(8, 8, 1)]
void csTransmittance(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / float2(256, 64);
    float H = sqrt(kTop * kTop - kGround * kGround), rho = H * uv.y, r = sqrt(rho * rho + kGround * kGround);
    float dMin = kTop - r, dMax = rho + H, d = dMin + uv.x * (dMax - dMin);
    float mu = d == 0 ? 1 : clamp((H * H - rho * rho - d * d) / (2 * r * d), -1, 1);
    float3 o = float3(0, r, 0), dir = float3(sqrt(1 - mu * mu), mu, 0), depth = 0;
    const int N = 40;
    float dt = d / N;
    for (int i = 0; i < N; i++) depth += sampleMedium(length(o + dir * dt * (i + 0.5)) - kGround).extinction * dt;
    gRwTex[push.target][id.xy] = float4(exp(-depth), 1);
}

struct Scatter {
    float3 light, multi;
};
Scatter integrate(float3 o, float3 dir, float3 sun, float maxDistance, int steps, bool forTable) {
    Scatter s;
    s.light = 0;
    s.multi = 0;
    float top = raySphere(o, dir, kTop), ground = raySphere(o, dir, kGround), t = top;
    bool hitsGround = ground > 0;
    if (hitsGround) t = ground;
    t = min(t, maxDistance);
    if (t <= 0) return s;
    float c = dot(dir, sun), pr = forTable ? 1.0 / (4.0 * PI) : phaseRayleigh(c), pm = forTable ? 1.0 / (4.0 * PI) : phaseMie(c, fHaze.z);
    float3 through = 1;
    float last = 0;
    for (int i = 0; i < steps; i++) {
        float x = (i + 1.0) / steps, now = t * x * x, dt = now - last; // finer near the viewer
        if (forTable) { now = t * x; dt = now - last; }
        float3 p = o + dir * (last + dt * 0.3);
        last = now;
        float r = length(p), height = r - kGround, mu = dot(p, sun) / r;
        Medium m = sampleMedium(height);
        float3 T = transmittanceTo(height, mu);
        float shadow = raySphere(p + p / r * 0.01, sun, kGround) > 0 ? 0 : 1;
        float3 ms = forTable ? 0 : multiScatter(height, mu);
        float3 source = shadow * T * (m.rayleigh * pr + m.mie * pm) + ms * (m.rayleigh + m.mie);
        float3 step = exp(-m.extinction * dt), scatter = m.rayleigh + m.mie;
        s.light += through * (source - source * step) / max(m.extinction, 1e-7);
        s.multi += through * (scatter - scatter * step) / max(m.extinction, 1e-7);
        through *= step;
    }
    if (hitsGround && forTable && t == ground) {
        float3 p = o + dir * t;
        float mu = dot(p, sun) / kGround;
        s.light += through * transmittanceTo(0, mu) * saturate(mu) * 0.25 / PI;
    }
    return s;
}

[numthreads(8, 8, 1)]
void csMultiScatter(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / 32.0;
    float cosSun = uv.x * 2 - 1, height = max(uv.y * (kTop - kGround), 0.01);
    float3 o = float3(0, kGround + height, 0), sun = float3(sqrt(saturate(1 - cosSun * cosSun)), cosSun, 0), light = 0, multi = 0;
    const int N = 8;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float a = 2 * PI * (i + 0.5) / N, z = 1 - 2 * (j + 0.5) / N, q = sqrt(saturate(1 - z * z));
            Scatter s = integrate(o, float3(cos(a) * q, z, sin(a) * q), sun, 9e6, 20, true);
            light += s.light;
            multi += s.multi;
        }
    light /= N * N;
    multi /= N * N;
    gRwTex[push.target][id.xy] = float4(light / (1 - multi), 1);
}

[numthreads(8, 8, 1)]
void csSkyView(uint3 id : SV_DispatchThreadID) {
    float2 uv = float2(id.x / 191.0, id.y / 107.0);
    float height = cameraHeightKm(), r = kGround + height, horizon = acos(clamp(sqrt(max(r * r - kGround * kGround, 0)) / r, -1, 1)), limit = PI - horizon, zenith;
    if (uv.y < 0.5) {
        float c = 1 - uv.y * 2;
        zenith = limit * (1 - c * c);
    } else {
        float c = uv.y * 2 - 1;
        zenith = limit + horizon * c * c;
    }
    float cosAngle = -(uv.x * uv.x * 2 - 1), sinAngle = sqrt(saturate(1 - cosAngle * cosAngle));
    float cs = fTrueSunDir.y;
    float3 sun = float3(sqrt(saturate(1 - cs * cs)), cs, 0);
    float3 dir = float3(sin(zenith) * cosAngle, cos(zenith), sin(zenith) * sinAngle);
    Scatter s = integrate(float3(0, r, 0), dir, sun, 9e6, 32, false);
    // Night sky: a little airglow and moonlight, so that hills stand out against it
    float3 night = float3(0.55, 0.75, 1.2) * 1.6e-6 * (1 + 0.6 * saturate(1 - abs(dir.y) * 3));
    gRwTex[push.target][id.xy] = float4(s.light * kSunIlluminance + night, 1);
}

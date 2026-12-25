// The surroundings of the car as a cube picture: reflections and light from the sky and the ground
#include "atmosphere.hlsli"
#include "clouds.hlsli"

struct Push {
    uint source, target, mip, size;
    uint buffer, sky;
    float2 pad;
};
ConstantBuffer<Push> push : register(b0);

float3 cubeDirection(uint face, float2 uv) {
    float2 c = uv * 2 - 1;
    float3 d;
    if (face == 0) d = float3(1, -c.y, -c.x);
    else if (face == 1) d = float3(-1, -c.y, c.x);
    else if (face == 2) d = float3(c.x, 1, c.y);
    else if (face == 3) d = float3(c.x, -1, -c.y);
    else if (face == 4) d = float3(c.x, -c.y, 1);
    else d = float3(-c.x, -c.y, -1);
    return normalize(d);
}

// Sky and an average ground; the landscape is drawn over them
[numthreads(8, 8, 1)]
void csSky(uint3 id : SV_DispatchThreadID) {
    if (push.sky) id.z = push.sky - 1; // one face only
    float3 d = cubeDirection(id.z, (id.xy + 0.5) / push.size);
    float3 up = normalize(float3(d.x, max(d.y, 0.002), d.z)), light = skyLight(up);
    light = lerp(light, flatClouds(up, light), smoothstep(0.0, 0.08, d.y));
    if (d.y < 0) { // average ground
        float3 albedo = lerp(float3(0.14, 0.125, 0.09), float3(0.05, 0.05, 0.05), fWeather.x * 0.4);
        float3 ground = albedo / PI * (fSunColour * saturate(fSunDir.y) * (1 - 0.7 * fCloud.x) + skyLight(float3(0, 1, 0)) * PI);
        light = lerp(light, ground, smoothstep(0, -0.05, d.y));
    }
    gRwTexArray[push.target][id] = float4(min(light, 2000), 1);
}

float2 hammersley(uint i, uint n) { return float2((i + 0.5) / n, reversebits(i) * 2.3283064365386963e-10); }

[numthreads(8, 8, 1)]
void csPrefilter(uint3 id : SV_DispatchThreadID) { // each smaller level: the same picture seen in a rougher mirror
    float3 n = cubeDirection(id.z, (id.xy + 0.5) / push.size), t, b;
    basis(n, t, b);
    float x = push.mip / fEnvLevels, roughness = (1.7 - sqrt(2.89 - 2.8 * x)) / 1.4; // inverse of the curve used for reading
    float a = max(roughness * roughness, 0.002);
    const uint N = 48;
    float3 sum = 0;
    float weight = 0;
    for (uint i = 0; i < N; i++) {
        float2 u = hammersley(i, N);
        float phi = 2 * PI * u.x, c = sqrt((1 - u.y) / (1 + (a * a - 1) * u.y)), s = sqrt(1 - c * c);
        float3 h = t * cos(phi) * s + b * sin(phi) * s + n * c, l = 2 * dot(n, h) * h - n;
        float nl = dot(n, l);
        if (nl <= 0) continue;
        float d = c * c * (a * a - 1) + 1, pdf = a * a / (PI * d * d) * 0.25;
        float base = push.pad.x, level = 0.5 * log2(1 / (N * pdf + 1e-4) / (4 * PI / (6.0 * base * base))) + 0.5;
        sum += min(gTexCube[push.source].SampleLevel(sClamp, l, clamp(level, 0, fEnvLevels)).rgb, 400) * nl;
        weight += nl;
    }
    gRwTexArray[push.target][id] = float4(sum / max(weight, 1e-4), 1);
}

[numthreads(8, 8, 1)]
void csDownsample(uint3 id : SV_DispatchThreadID) {
    gRwTexArray[push.target][id] = gTexCube[push.source].SampleLevel(sClamp, cubeDirection(id.z, (id.xy + 0.5) / push.size), 0);
}

[numthreads(1, 1, 1)]
void csIrradiance(uint3 id : SV_DispatchThreadID) {
    float3 c[9];
    for (int q = 0; q < 9; q++) c[q] = 0;
    float total = 0;
    const uint N = 16;
    for (uint f = 0; f < 6; f++)
        for (uint y = 0; y < N; y++)
            for (uint x = 0; x < N; x++) {
                float2 uv = (float2(x, y) + 0.5) / N, k = uv * 2 - 1;
                float3 d = cubeDirection(f, uv), l = gTexCube[push.source].SampleLevel(sClamp, d, fEnvLevels - 3).rgb;
                float w = pow(1 + dot(k, k), -1.5);
                total += w;
                l *= w;
                c[0] += l * 0.282095;
                c[1] += l * 0.488603 * d.y;
                c[2] += l * 0.488603 * d.z;
                c[3] += l * 0.488603 * d.x;
                c[4] += l * 1.092548 * d.x * d.y;
                c[5] += l * 1.092548 * d.y * d.z;
                c[6] += l * 0.315392 * (3 * d.z * d.z - 1);
                c[7] += l * 1.092548 * d.x * d.z;
                c[8] += l * 0.546274 * (d.x * d.x - d.y * d.y);
            }
    float k = 4 * PI / total;
    const float A0 = PI * 0.282095, A1 = 2 * PI / 3 * 0.488603, A2 = PI / 4;
    float s[9] = {A0, A1, A1, A1, A2 * 1.092548, A2 * 1.092548, A2 * 0.315392, A2 * 1.092548, A2 * 0.546274};
    for (int i = 0; i < 9; i++) gRwBuffers[push.buffer].Store4(i * 16, asuint(float4(c[i] * k * s[i], 0)));
}

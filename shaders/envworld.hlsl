// The landscape in reflections: right colours and light, no fine detail
#include "envlight.hlsli"
#include "world.hlsli"

float4 psGround(WorldVertex i) : SV_Target {
    float2 picture = (draw.tile.xy + i.world.xz - draw.offset.xz) / draw.tile.z, uv = (picture * draw.tile.w + draw.border) / (draw.tile.w + 2 * draw.border);
    float3 s = gTexArray[draw.texColour].SampleLevel(sClamp, float3(uv, draw.sliceColour), 0).rgb;
    s = s * s * 0.58 * lerp(1, 0.62, fWeather.x);
    if (i.uv.x < i.uv.y) s = 0.3; // pavement
    return float4(litSurface(s, normalize(i.normal), i.world), 1);
}
float4 psRoad(WorldVertex i) : SV_Target {
    float m = i.colour.r * 3;
    float3 c = m > 1.5 ? float3(0.27, 0.21, 0.15) : (m > 0.5 ? float3(0.24, 0.23, 0.22) : lerp(0.055, 0.12, i.colour.g));
    float3 n = normalize(i.normal), light = litSurface(c * lerp(1, 0.5, fWeather.x), n, i.world);
    if (fWeather.x > 0.01) { // wet asphalt mirrors the sky
        float3 v = normalize(vEye - i.world);
        float f = 0.02 + 0.98 * pow5(1 - saturate(dot(n, v)));
        light = lerp(light, environment(reflect(-v, n), 0.2), f * fWeather.x * 0.8);
    }
    return float4(light, 1);
}

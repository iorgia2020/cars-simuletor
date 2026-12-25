#ifndef BRDF_HLSLI
#define BRDF_HLSLI
#include "common.hlsli"

float distributionGgx(float nh, float a) {
    float a2 = a * a, d = (nh * a2 - nh) * nh + 1;
    return a2 / (PI * d * d + 1e-9);
}
float visibilitySmith(float nv, float nl, float a) { // height-correlated, already divided by 4 nl nv
    float a2 = a * a;
    return 0.5 / (nl * sqrt(nv * nv * (1 - a2) + a2) + nv * sqrt(nl * nl * (1 - a2) + a2) + 1e-6);
}
float3 fresnel(float3 f0, float vh) { return f0 + (saturate(50 * dot(f0, 0.3333)) - f0) * pow5(1 - vh); }

// How much of the surroundings a surface mirrors, for all directions together (fit by B. Karis)
float2 environmentTerms(float nv, float roughness) {
    const float4 c0 = float4(-1, -0.0275, -0.572, 0.022), c1 = float4(1, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    return float2(-1.04, 1.04) * a + r.zw;
}
float3 environmentBrdf(float3 f0, float nv, float roughness) {
    float2 t = environmentTerms(nv, roughness);
    float3 single = f0 * t.x + saturate(50 * dot(f0, 0.3333)) * t.y;
    float e = t.x + t.y; // light that bounces more than once between the micro facets
    return single * (1 + f0 * (1 / max(e, 0.05) - 1));
}
// The sun is a disc, not a point: widens the highlight of smooth surfaces and keeps it at the right brightness
float3 sunSpecular(float3 f0, float roughness, float3 n, float3 v, float3 l, float size) {
    float a = max(roughness * roughness, 0.0015);
    float3 r = reflect(-v, n), c = dot(l, r) * r - l; // nearest point of the disc to the mirror direction
    float3 q = normalize(l + c * saturate(size / max(length(c), 1e-5)));
    float widened = saturate(a + size * 0.5), norm = sq(a / widened);
    float3 h = normalize(v + q);
    float nl = saturate(dot(n, l)), nv = max(abs(dot(n, v)), 1e-3), nh = saturate(dot(n, h)), vh = saturate(dot(v, h));
    return fresnel(f0, vh) * distributionGgx(nh, a) * norm * visibilitySmith(nv, max(nl, 1e-3), a) * nl;
}
float3 lightSpecular(float3 f0, float roughness, float3 n, float3 v, float3 l) {
    float a = max(roughness * roughness, 0.002);
    float3 h = normalize(v + l);
    float nl = saturate(dot(n, l)), nv = max(abs(dot(n, v)), 1e-3), nh = saturate(dot(n, h)), vh = saturate(dot(v, h));
    return fresnel(f0, vh) * min(distributionGgx(nh, a), 4000) * visibilitySmith(nv, max(nl, 1e-3), a) * nl;
}
// Rough surfaces throw more light back towards the viewer than Lambert's law says
float burley(float nv, float nl, float vh, float roughness) {
    float f90 = 0.5 + 2 * vh * vh * roughness;
    return (1 + (f90 - 1) * pow5(1 - nl)) * (1 + (f90 - 1) * pow5(1 - nv)) / PI;
}

#endif

// Lights the picture of the surfaces
#include "lighting.hlsli"

struct Push {
    uint albedo, normal, material, emission;
    uint depth, target, ambient, mirror;
    uint debug;
};
ConstantBuffer<Push> push : register(b0);

[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    int3 at = int3(id.xy, 0);
    float d = gTex[push.depth].Load(at).r;
    if (d <= 0) return; // sky: drawn later
    float2 uv = (id.xy + 0.5) * fRenderSize.zw;
    float4 b = gTex[push.normal].Load(at);
    if (b.w > 0.7 && !push.debug) return; // the car: drawn later with its own paint
    float4 a = gTex[push.albedo].Load(at), c = gTex[push.material].Load(at);
    Surface s = defaultSurface();
    s.albedo = a.rgb;
    s.occlusion = a.a;
    s.normal = octDecode(b.xy * 2 - 1);
    s.roughness = b.z;
    s.metal = c.r;
    s.specular = c.g;
    s.translucency = c.b;
    float own = round(c.a * 255);
    s.glint = own > 127.5;
    s.shade = (own - (s.glint ? 128 : 0)) / 127;
    s.emission = 0;
    float3 p = worldFromDepth(uv, d), toEye = fCamera - p;
    float distance = length(toEye), depth = linearDepth(d);
    float3 v = toEye / distance;
    s.occlusion = min(s.occlusion, roomShare(p));
    float2 noise = ditherNoise2(id.xy);

    Lighting g;
    g.ao = push.ambient != 0xFFFFFFFF ? gTex[push.ambient].SampleLevel(sClamp, uv, 0).r : 1;
    g.ao *= carOcclusion(p, s.normal);
    g.shadow = 0;
    if ((s.shade < 0.99 || s.glint) && (dot(s.normal, fSunDir) > 0 || s.translucency > 0)) {
        g.shadow = sunShadow(p, s.normal, noise);
        if (g.shadow > 0) g.shadow *= contactShadow(p, s.normal, depth, noise.x) * cloudShadow(p);
    }
    g.mirror = push.mirror != 0xFFFFFFFF ? gTex[push.mirror].SampleLevel(sClamp, uv, 0) : 0;
    if (abs(b.w - 0.30) > 0.02) s.emission += roomGlow(p, s.normal) * (s.albedo * (1 - s.metal) * g.ao);
    if (abs(b.w - 0.30) > 0.02 && roomShare(p) < 0.995) s.emission += roomMirror(p, reflect(-v, s.normal), s.roughness) * environmentBrdf(lerp(0.08 * s.specular, s.albedo, s.metal), max(dot(s.normal, v), 0.05), s.roughness);
    float3 light = shade(s, p, v, g) * fExposure + gTex[push.emission].Load(at).rgb;
    if (push.debug == 1) light = s.albedo;
    if (push.debug == 2) light = s.normal * 0.5 + 0.5;
    if (push.debug == 3) light = s.roughness;
    if (push.debug == 4) light = g.ao;
    if (push.debug == 5) light = g.shadow;
    if (push.debug == 6) light = g.mirror.rgb * g.mirror.a;
    if (!push.debug) light = throughAir(light, uv, distance);
    gRwTex[push.target][id.xy] = float4(light, 1);
}

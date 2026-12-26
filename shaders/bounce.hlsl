// Light that is thrown from one surface to the next: a sunny wall brightens the shady side of the street. The picture of the
// last frame says how bright the surfaces around a point are, the horizon in every direction how much of them it sees.
#include "lighting.hlsli"

struct Push {
    uint normal, target, source, history, velocity, steps;
    float2 size; // of the target, half of the picture
    uint reset, slices;
    float radius;
};
ConstantBuffer<Push> push : register(b0);

float3 viewPosition(float2 uv, float depth) { return float3((uv * float2(2, -2) + float2(-1, 1)) * fProjection.xy * depth, -depth); }
float fastAcos(float x) {
    float r = (-0.156583 * abs(x) + PI / 2) * sqrt(1 - abs(x));
    return x >= 0 ? r : PI - r;
}
float arc(float h, float n, float cosN) { return (cosN + 2 * h * sin(n) - cos(2 * h - n)) / 4; } // share of the light between the eye and angle h

[numthreads(8, 8, 1)]
void csTrace(uint3 id : SV_DispatchThreadID) {
    int3 at = int3(id.xy * 2, 0);
    float d = gTex[fTexDepth].Load(at).r;
    float4 result = 0;
    float depth = linearDepth(d);
    if (d > 0 && !push.reset && depth < 400) {
        depth *= 0.9995;
        float2 centre = (id.xy * 2 + 0.5) * fRenderSize.zw;
        float3 p = viewPosition(centre, depth), v = normalize(-p), world = octDecode(gTex[push.normal].Load(at).xy * 2 - 1), n = mul((float3x3)fView, world);
        float reach = push.radius * (1 + depth * 0.02), pixels = min(reach / (depth * fProjection.y * 2) * push.size.y, push.size.y * 0.55);
        float2 noise = ditherNoise2(id.xy);
        for (uint s = 0; s < push.slices; s++) {
            float phi = (s + noise.x) * PI / push.slices;
            float2 dir = float2(cos(phi), sin(phi));
            float3 direction = float3(dir, 0), ortho = direction - dot(direction, v) * v, axis = normalize(cross(ortho, v)), projected = n - axis * dot(n, axis);
            float weight = length(projected), signN = sign(dot(ortho, projected)), cosN = saturate(dot(projected, v) / max(weight, 1e-4)), angleN = signN * fastAcos(cosN);
            for (int side = 0; side < 2; side++) {
                float way = side ? -1 : 1, low = cos(angleN + way * PI / 2), horizon = low, last = way * fastAcos(low);
                for (uint k = 0; k < push.steps; k++) {
                    float t = (k + frac(noise.y + s * 0.37 + side * 0.5)) / push.steps;
                    float2 offset = dir * float2(1, -1) * way * (t * t * pixels + 1.5);
                    float2 uv = centre + offset / push.size;
                    if (any(uv <= 0) || any(uv >= 1)) break;
                    float level = clamp(log2(length(offset)) - 3.0, 0, 5);
                    float z = gTex[fTexDepthPyramid].SampleLevel(sPoint, uv * fPyramid.xy, level).r;
                    if (z <= 0) continue; // the sky
                    float3 q = viewPosition(uv, linearDepth(z)), e = q - p;
                    float l = length(e), near = saturate((reach - l) / (reach * 0.4));
                    float h = lerp(low, dot(e / l, v), near);
                    if (h <= horizon) continue;
                    horizon = h;
                    float now = way * fastAcos(h), share = weight * max(arc(last, angleN, cosN) - arc(now, angleN, cosN), 0);
                    last = now;
                    float3 place = mul(transpose((float3x3)fView), q) + fCamera, back = octDecode(gTex[push.normal].SampleLevel(sPoint, uv, 0).xy * 2 - 1);
                    float4 old = mul(fPrevViewProj, float4(place, 1));
                    float2 was = uvFromClip(old);
                    if (old.w <= 0 || any(was <= 0) || any(was >= 1)) continue; // not seen: the surroundings stand in for it
                    float faces = saturate(0.35 - dot(back, mul(transpose((float3x3)fView), e / l)) * 2);
                    float3 light = min(gTex[fTexPrevColour].SampleLevel(sClamp, was, clamp(level - 1, 0, 5)).rgb / fPrevExposure, 60);
                    share *= faces;
                    result += float4(light, 1) * share;
                }
            }
        }
        result /= push.slices;
        result *= 1 - smoothstep(250, 400, depth);
    }
    gRwTex[push.target][id.xy] = float4(min(result.rgb, 60), saturate(result.a));
}

[numthreads(8, 8, 1)]
void csFilter(uint3 id : SV_DispatchThreadID) { // neighbours on the same surface, and the last frames
    int2 limit = int2(push.size) - 1;
    float d = gTex[fTexDepth].Load(int3(id.xy * 2, 0)).r;
    if (d <= 0) {
        gRwTex[push.target][id.xy] = 0;
        return;
    }
    float depth = linearDepth(d);
    float3 n = octDecode(gTex[push.normal].Load(int3(id.xy * 2, 0)).xy * 2 - 1);
    float4 sum = 0, m1 = 0, m2 = 0;
    float weight = 0;
    for (int y = -2; y <= 2; y++)
        for (int x = -2; x <= 2; x++) {
            int2 q = clamp(int2(id.xy) + int2(x, y) * 2, 0, limit);
            float4 c = gTex[push.source].Load(int3(q, 0));
            c.rgb /= 1 + luminance(c.rgb) * fExposure;
            float z = linearDepth(gTex[fTexDepth].Load(int3(q * 2, 0)).r);
            float w = saturate(1 - abs(z / depth - 1) * 14) * pow(saturate(dot(n, octDecode(gTex[push.normal].Load(int3(q * 2, 0)).xy * 2 - 1))), 6) * exp(-0.14 * (x * x + y * y)) + 1e-5;
            sum += c * w;
            m1 += c, m2 += c * c;
            weight += w;
        }
    float4 c = sum / weight;
    if (!push.reset) {
        float2 uv = (id.xy + 0.5) / push.size, old = uv - gTex[push.velocity].Load(int3(id.xy * 2, 0)).xy;
        if (all(old > 0) && all(old < 1)) {
            m1 /= 25;
            float4 spread = sqrt(max(m2 / 25 - m1 * m1, 0)) * 1.5 + 0.004, h = gTex[push.history].SampleLevel(sClamp, old, 0);
            h.rgb /= 1 + luminance(h.rgb) * fExposure;
            h = clamp(h, min(m1, c) - spread, max(m1, c) + spread);
            c = lerp(h, c, 0.07);
        }
    }
    c.rgb /= max(1 - luminance(c.rgb) * fExposure, 0.05);
    gRwTex[push.target][id.xy] = float4(max(c.rgb, 0), saturate(c.a));
}

// Ambient occlusion: how much of the sky the neighbourhood hides (ground truth ambient occlusion, J. Jimenez 2016)
#include "common.hlsli"

struct Push {
    uint normal, target, source, steps;
    float2 size; // of the target
    float radius, strength;
};
ConstantBuffer<Push> push : register(b0);

float3 viewPosition(float2 uv, float depth) { return float3((uv * float2(2, -2) + float2(-1, 1)) * fProjection.xy * depth, -depth); }
float depthAt(float2 uv, float level) { return linearDepth(gTex[fTexDepthPyramid].SampleLevel(sPoint, uv * fPyramid.xy, level).r); }

float fastAcos(float x) {
    float r = (-0.156583 * abs(x) + PI / 2) * sqrt(1 - abs(x));
    return x >= 0 ? r : PI - r;
}

[numthreads(8, 8, 1)]
void csTrace(uint3 id : SV_DispatchThreadID) {
    float2 uv = (id.xy + 0.5) / push.size;
    float d = gTex[fTexDepth].Load(int3(id.xy * 2, 0)).r;
    if (d <= 0) {
        gRwTex[push.target][id.xy] = float4(1, 0, 0, 0);
        return;
    }
    float depth = linearDepth(d) * 0.9995;
    float2 centre = (id.xy * 2 + 0.5) * fRenderSize.zw;
    float3 p = viewPosition(centre, depth), v = normalize(-p);
    float3 world = octDecode(gTex[push.normal].Load(int3(id.xy * 2, 0)).xy * 2 - 1), n = mul((float3x3)fView, world);
    float pixels = push.radius / (depth * fProjection.y * 2) * push.size.y; // radius on the screen
    pixels = min(pixels, push.size.y * 0.22);
    float visible = 0;
    float2 noise = ditherNoise2(id.xy);
    const int slices = 2;
    int steps = int(push.steps);
    if (pixels > 1.2) {
        for (int s = 0; s < slices; s++) {
            float phi = (s + noise.x) * PI / slices;
            float2 dir = float2(cos(phi), sin(phi));
            float3 direction = float3(dir.x, dir.y, 0), ortho = direction - dot(direction, v) * v, axis = normalize(cross(ortho, v)), projected = n - axis * dot(n, axis);
            float weight = length(projected), signN = sign(dot(ortho, projected)), cosN = saturate(dot(projected, v) / max(weight, 1e-4)), angleN = signN * fastAcos(cosN);
            float low0 = cos(angleN + PI / 2), low1 = cos(angleN - PI / 2), h0 = low0, h1 = low1;
            for (int k = 0; k < steps; k++) {
                float t = (k + frac(noise.y + k * 0.618034)) / steps;
                t = t * t + 1.3 / pixels;
                float2 offset = dir * float2(1, -1) * t * pixels;
                float level = clamp(log2(length(offset)) - 3.0, 0, 5);
                float2 uv0 = centre + offset / push.size, uv1 = centre - offset / push.size;
                float3 d0 = viewPosition(uv0, depthAt(uv0, level)) - p, d1 = viewPosition(uv1, depthAt(uv1, level)) - p;
                float l0 = length(d0), l1 = length(d1);
                float w0 = saturate((push.radius - l0) / (push.radius * 0.62)), w1 = saturate((push.radius - l1) / (push.radius * 0.62));
                h0 = max(h0, lerp(low0, dot(d0 / l0, v), w0));
                h1 = max(h1, lerp(low1, dot(d1 / l1, v), w1));
            }
            float a0 = -fastAcos(h1), a1 = fastAcos(h0);
            float arc0 = (cosN + 2 * a0 * sin(angleN) - cos(2 * a0 - angleN)) / 4, arc1 = (cosN + 2 * a1 * sin(angleN) - cos(2 * a1 - angleN)) / 4;
            visible += weight * (arc0 + arc1);
        }
        visible /= slices;
    } else {
        visible = 1;
    }
    visible = pow(saturate(visible), push.strength);
    visible = lerp(visible, 1, smoothstep(200, 500, depth));
    gRwTex[push.target][id.xy] = float4(visible, 1 / depth, 0, 0);
}

// Smooths the noise without crossing edges and brings the picture to full size
[numthreads(8, 8, 1)]
void csFilter(uint3 id : SV_DispatchThreadID) {
    float d = gTex[fTexDepth].Load(int3(id.xy, 0)).r;
    if (d <= 0) {
        gRwTexFloat[push.target][id.xy] = 1;
        return;
    }
    float here = 1 / linearDepth(d);
    float2 at = (id.xy + 0.5) * 0.5 - 0.5;
    int2 b = int2(floor(at)), limit = int2(push.size) - 1;
    float sum = 0, weight = 0;
    for (int y = -1; y <= 2; y++)
        for (int x = -1; x <= 2; x++) {
            float2 q = gTex[push.source].Load(int3(clamp(b + int2(x, y), 0, limit), 0)).rg;
            float w = saturate(1 - abs(q.y / here - 1) * 28) + 1e-4;
            float2 f = abs(float2(b + int2(x, y)) - at);
            w *= saturate(2.2 - f.x) * saturate(2.2 - f.y);
            sum += q.x * w;
            weight += w;
        }
    gRwTexFloat[push.target][id.xy] = sum / weight;
}

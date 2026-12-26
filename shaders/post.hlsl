// From light to the picture on the screen: glow of bright things, exposure, film curve, sharpening
#include "common.hlsli"
#include "fullscreen.hlsli"

struct Push {
    uint source, target, buffer, bloom;
    float2 size; // of the target
    uint first;
    float strength, sharpness, vignette, grain, motion;
    uint velocity, around;
    float contrast, saturation;
};
ConstantBuffer<Push> push : register(b0);

float3 tap(float2 uv) { return gTex[push.source].SampleLevel(sClamp, uv, 0).rgb; }

[numthreads(8, 8, 1)]
void csDown(uint3 id : SV_DispatchThreadID) { // 13 samples: no flicker (J. Jimenez, 2014)
    float2 t = 1 / (push.size * 2), uv = (id.xy + 0.5) / push.size;
    float3 a = tap(uv + t * float2(-2, -2)), b = tap(uv + t * float2(0, -2)), c = tap(uv + t * float2(2, -2));
    float3 d = tap(uv + t * float2(-2, 0)), e = tap(uv), f = tap(uv + t * float2(2, 0));
    float3 g = tap(uv + t * float2(-2, 2)), h = tap(uv + t * float2(0, 2)), i = tap(uv + t * float2(2, 2));
    float3 j = tap(uv + t * float2(-1, -1)), k = tap(uv + t * float2(1, -1)), l = tap(uv + t * float2(-1, 1)), m = tap(uv + t * float2(1, 1));
    float3 q[5] = {(j + k + l + m) / 4, (a + b + d + e) / 4, (b + c + e + f) / 4, (d + e + g + h) / 4, (e + f + h + i) / 4}, sum = 0;
    float w[5] = {0.5, 0.125, 0.125, 0.125, 0.125}, total = 0;
    for (int n = 0; n < 5; n++) {
        float s = w[n] * (push.first ? 1 / (1 + luminance(q[n])) : 1);
        sum += q[n] * s;
        total += s;
    }
    gRwTex[push.target][id.xy] = float4(min(sum / total, 60000), 1);
}

[numthreads(8, 8, 1)]
void csUp(uint3 id : SV_DispatchThreadID) { // adds the next smaller, wider glow
    float2 uv = (id.xy + 0.5) / push.size, t = 1 / push.size;
    float3 s = tap(uv) * 4;
    s += (tap(uv + t * float2(-1, 0)) + tap(uv + t * float2(1, 0)) + tap(uv + t * float2(0, -1)) + tap(uv + t * float2(0, 1))) * 2;
    s += tap(uv + t * float2(-1, -1)) + tap(uv + t * float2(1, -1)) + tap(uv + t * float2(-1, 1)) + tap(uv + t * float2(1, 1));
    float3 own = gTex[push.bloom].Load(int3(id.xy, 0)).rgb;
    gRwTex[push.target][id.xy] = float4(lerp(own, s / 16, push.strength), 1);
}

groupshared float gLight[8];
[numthreads(1, 1, 1)]
void csMeasure() { // average brightness and that of the bright parts; the middle and the lower half count more
    float sum = 0, weight = 0, steps[64];
    int2 n = int2(push.size);
    for (int k = 0; k < 64; k++) steps[k] = 0;
    for (int y = 0; y < n.y; y++)
        for (int x = 0; x < n.x; x++) {
            float3 c = gTex[push.source].Load(int3(x, y, 0)).rgb;
            float2 p = (float2(x, y) + 0.5) / push.size - float2(0.5, 0.56);
            float w = exp(-dot(p * float2(1.6, 2.1), p * float2(1.6, 2.1)) * 2.2) + 0.12;
            float light = log2(max(luminance(c) / fExposure, 1e-7));
            sum += light * w;
            weight += w;
            steps[clamp(int((light + 20) * 2), 0, 63)] += w; // half a stop each
        }
    float bright = 0, seen = 0; // brighter than 85 % of the picture
    for (int j = 0; j < 64; j++) {
        float after = seen + steps[j] / weight;
        if (seen < 0.85 && after >= 0.85) bright = (j + (0.85 - seen) / max(after - seen, 1e-5)) * 0.5 - 20;
        seen = after;
    }
    gRwBuffers[push.buffer].Store2(0, asuint(float2(sum / weight, bright)));
}

Screen vs(uint i : SV_VertexID) { return fullscreen(i); }

// Film response "AgX" by T. Sobotka, polynomial by B. Wrensch: bright colours fade to white like on film
float3 agxCurve(float3 x) {
    float3 a = x * x, b = a * a;
    return 15.5 * b * a - 40.14 * b * x + 31.96 * b - 6.868 * a * x + 0.4298 * a + 0.1191 * x - 0.00232;
}
float3 film(float3 c) {
    const float3x3 into = float3x3(0.842479062253094, 0.0784335999999992, 0.0792237451477643, 0.0423282422610123, 0.878468636469772, 0.0791661274605434, 0.0423756549057051,
                                   0.0784336, 0.879142973793104);
    const float3x3 back = float3x3(1.19687900512017, -0.0980208811401368, -0.0990297440797205, -0.0528968517574562, 1.15190312990417, -0.0989611768448433, -0.0529716355144438,
                                   -0.0980434501171241, 1.15107367264116);
    c = mul(into, max(c, 0));
    c = clamp(log2(max(c, 1e-10)), -12.47393, 4.026069);
    c = agxCurve((c + 12.47393) / (4.026069 + 12.47393));
    float l = dot(c, float3(0.2126, 0.7152, 0.0722)); // look: more contrast and colour than the neutral curve
    c = pow(max(c, 0), push.contrast);
    float l2 = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = l2 + push.saturation * (c - l2);
    c = mul(back, c);
    return saturate(c); // already for the screen (gamma 2.2)
}

float3 load(float2 uv) { return gTex[push.source].SampleLevel(sClamp, uv, 0).rgb; }

// The eye sees more in a dark street beside a sunny square than one exposure can show. The brightness of the neighbourhood is
// taken from a coarse picture, only from parts that are about as bright as this point: no glowing edges
float3 adapted(float3 c, float2 uv) {
    static const float2 ring[12] = {float2(1, 0), float2(0.5, 0.87), float2(-0.5, 0.87), float2(-1, 0), float2(-0.5, -0.87), float2(0.5, -0.87),
                                    float2(1.73, 1), float2(0, 2), float2(-1.73, 1), float2(-1.73, -1), float2(0, -2), float2(1.73, -1)};
    float own = log2(max(luminance(gTex[push.around].SampleLevel(sClamp, uv, 2).rgb) , 1e-5)), sum = own, weight = 1;
    float2 step_ = float2(fOutputSize.y / fOutputSize.x, 1) * 0.028;
    for (int i = 0; i < 12; i++) {
        float l = log2(max(luminance(gTex[push.around].SampleLevel(sClamp, uv + ring[i] * step_, i < 6 ? 3 : 4).rgb), 1e-5));
        float w = exp(-0.5 * sq((l - own) / 1.3)) * (i < 6 ? 0.8 : 0.5);
        sum += l * w;
        weight += w;
    }
    const float middle = log2(0.16);
    float away = middle - sum / weight; // stops below the middle
    float change = away > 0 ? 0.36 * away * (1 - 0.75 * fNight) : 0.07 * away;
    return c * exp2(clamp(change, -0.6, 1.9));
}

float4 psFinal(Screen s) : SV_Target {
    float2 t = fOutputSize.zw;
    float3 c = load(s.uv);
    if (push.motion > 0) { // things that move across the picture during the exposure are smeared
        float2 v = gTex[push.velocity].SampleLevel(sPoint, s.uv, 0).xy * push.motion;
        float l = length(v * fOutputSize.xy);
        if (l > 1.5) {
            v *= min(1, 40 / l);
            float n = ditherNoise(s.position.xy) - 0.5;
            float3 sum = c;
            float w = 1;
            for (int i = 0; i < 8; i++) {
                float k = (i + 0.5 + n) / 8 - 0.5;
                float2 q = s.uv + v * k;
                float2 vq = gTex[push.velocity].SampleLevel(sPoint, q, 0).xy * push.motion;
                float a = saturate(length(vq * fOutputSize.xy) / l); // sharp things stay sharp
                sum += load(q) * a;
                w += a;
            }
            c = sum / w;
        }
    }
    // Contrast-adaptive sharpening (after AMD CAS)
    float3 n = load(s.uv - float2(0, t.y)), w = load(s.uv - float2(t.x, 0)), e = load(s.uv + float2(t.x, 0)), o = load(s.uv + float2(0, t.y));
    float ln = sqrt(luminance(n)), lw = sqrt(luminance(w)), le = sqrt(luminance(e)), lo = sqrt(luminance(o)), lc = sqrt(luminance(c));
    float mn = min(lc, min(min(ln, lw), min(le, lo))), mx = max(lc, max(max(ln, lw), max(le, lo)));
    float amount = sqrt(saturate(mn / max(mx, 1e-4))) * push.sharpness;
    c = max((c - (n + w + e + o) * amount * 0.20) / (1 - 0.8 * amount), 0);

    float3 glow = gTex[push.bloom].SampleLevel(sClamp, s.uv, 0).rgb;
    c = lerp(c, glow, push.strength);
    float2 q = (s.uv - 0.5) * float2(fOutputSize.x * fOutputSize.w, 1);
    c *= 1 - push.vignette * smoothstep(0.35, 1.3, length(q));
    c = adapted(c, s.uv);
    c = film(c);
    c += (gTex[fTexBlueNoise].Load(int3(uint2(s.position.xy) & 127, 0)).z - 0.5) * (1.0 / 255 + push.grain);
    return float4(c, 1);
}

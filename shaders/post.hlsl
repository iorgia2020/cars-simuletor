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

struct FinalScreen {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float4 sun : SUN;  // place on the screen, how much of it is seen, 1: in front of the camera
    nointerpolation float3 glare : GLARE;
};
FinalScreen vs(uint i : SV_VertexID) {
    Screen s = fullscreen(i);
    FinalScreen o;
    o.position = s.position;
    o.uv = s.uv;
    o.sun = 0;
    o.glare = 0;
    float4 q = mul(fViewProjPlain, float4(fCamera + fTrueSunDir * 60000, 1));
    if (q.w > 0 && fTrueSunDir.y > -0.01) {
        float2 uv = uvFromClip(q);
        if (all(uv > -0.25) && all(uv < 1.25)) {
            float seen = 0;
            for (int k = 0; k < 24; k++) { // leaves and roofs in front of the sun take away from it
                float r = sqrt((k + 0.5) / 24) * 0.012, a = k * 2.39996323;
                float2 p = uv + float2(cos(a) * fOutputSize.y / fOutputSize.x, sin(a)) * r;
                if (all(p > 0) && all(p < 1)) seen += gTex[fTexDepth].SampleLevel(sPoint, p, 0).r <= 0 ? gTex[fTexCloud].SampleLevel(sClamp, p, 0).a : 0;
            }
            float strong = luminance(fSunColour) / 100;
            o.sun = float4(uv, seen / 24, 1);
            o.glare = fSunColour / max(luminance(fSunColour), 1e-5) * saturate(strong * 3) * (seen / 24) * exp(-fWind.w * 2500);
        }
    }
    return o;
}

// From light to the screen, after H. Uchimura's curve for "Gran Turismo": dark parts bend softly, the middle is straight, bright
// parts run out towards the brightest white that the screen can show. most: that white, 1 for an ordinary screen
float3 shoulder(float3 x, float most) {
    const float m = 0.22, l = 0.33, toe = 1.33;
    float l0 = (most - m) * l, s1 = m + l0, k = most / (most - s1) / most;
    float3 w0 = 1 - smoothstep(0, m, x), w2 = step(m + l0, x), w1 = 1 - w0 - w2;
    return m * pow(max(x / m, 0), toe) * w0 + x * w1 + (most - (most - s1) * exp(-k * (x - s1))) * w2;
}
float3 film(float3 c, float most) { // 1: paper white. The result is ready for a screen with gamma 2.2
    float l = max(luminance(c), 1e-6);
    c = max(l + push.saturation * (c - l), 0) * pow(l / 0.18, push.contrast - 1);
    l = max(luminance(c), 1e-6);
    // Half way between two ways: every colour on its own goes to white like on film, all together keep their hue
    float3 each = shoulder(c, most), all_ = c / l * shoulder(l, most);
    float high = max(all_.r, max(all_.g, all_.b)), own = luminance(all_);
    all_ = lerp(all_, own, saturate((high - most) / max(high - own, 1e-5)));
    return pow(clamp(lerp(each, all_, 0.35), 0, most), 1 / 2.2);
}

// The colours of a summer in Greece: the shade is not as blue as the sky that lights it, because the eye gets used to it, the sun is a little
// golden, and quiet colours come out more than those that are strong anyway. White stays white
float3 graded(float3 c) {
    float day = 1 - fNight, l = max(luminance(c), 1e-6);
    float high = max(c.r, max(c.g, c.b)), low = min(c.r, min(c.g, c.b)), strong = saturate((high - low) / max(high, 1e-5));
    float shade = 1 - smoothstep(0.10, 0.55, l), blue = saturate((c.b - max(c.r, c.g)) / max(high, 1e-5) * 4);
    c *= lerp(1, float3(1.045, 1.0, 0.925), day * shade * (1 - blue * strong)); // the blue of the sea, of paint and of the sky stays
    c *= lerp(1, float3(1.022, 1.004, 0.965), day * smoothstep(0.25, 0.8, l) * (1 - smoothstep(0.9, 1.6, l)) * (1 - blue));
    c *= lerp(1, float3(1.03, 1.0, 0.97), fNight);
    float grey = max(luminance(c), 1e-6);
    return max(grey + (1 + 0.16 * (1 - strong) * smoothstep(0.03, 0.25, strong)) * (c - grey), 0);
}

float3 load(float2 uv) { return gTex[push.source].SampleLevel(sClamp, uv, 0).rgb; }

// The eye sees more in a dark street beside a sunny square than one exposure can show. The brightness of the neighbourhood is
// taken from a coarse picture, only from parts that are about as bright as this point: no glowing edges
float3 adapted(float3 c, float3 bare, float2 uv) { // bare: without the glow around lamps, which must not count as a bright place
    static const float2 ring[12] = {float2(1, 0), float2(0.5, 0.87), float2(-0.5, 0.87), float2(-1, 0), float2(-0.5, -0.87), float2(0.5, -0.87),
                                    float2(1.73, 1), float2(0, 2), float2(-1.73, 1), float2(-1.73, -1), float2(0, -2), float2(1.73, -1)};
    float own = log2(max(luminance(gTex[push.around].SampleLevel(sClamp, uv, 2).rgb), 1e-5));
    float mine = log2(max(luminance(bare), 1e-5));
    own = lerp(own, mine, smoothstep(0.3, 3.2, own - mine)); // a dark thing right beside a lamp belongs to the dark: otherwise there is a black box around the lamp
    float sum = own, weight = 1;
    float2 step_ = float2(fOutputSize.y / fOutputSize.x, 1) * 0.028;
    for (int i = 0; i < 12; i++) {
        float l = log2(max(luminance(gTex[push.around].SampleLevel(sClamp, uv + ring[i] * step_, i < 6 ? 3 : 4).rgb), 1e-5));
        float w = exp(-0.5 * sq((l - own) / 1.3)) * (i < 6 ? 0.8 : 0.5);
        sum += l * w;
        weight += w;
    }
    const float middle = log2(0.16);
    float away = middle - sum / weight; // stops below the middle
    float change = away > 0 ? 0.33 * away * (1 - 0.75 * fNight) : 0.13 * max(away, -2.7) + 0.62 * min(away + 2.7, 0); // very bright places keep their drawing
    return c * exp2(clamp(change, -1.2, 1.9));
}

// The sun is a hundred thousand times brighter than white paper: in the eye and in a lens its light spreads over the picture
float3 sunGlare(FinalScreen s) {
    if (s.sun.w < 0.5) return 0;
    float2 d = (s.uv - s.sun.xy) * float2(fOutputSize.x * fOutputSize.w, 1);
    float r = length(d), a = atan2(d.y, d.x);
    float halo = 0.010 / (r * r + 0.0022) * exp(-r * 2.2) + 0.16 * exp(-r * 5.5);
    float rays = pow(abs(cos(a * 4 + 0.35)), 90) * 0.55 + pow(abs(cos(a * 7 + 1.1)), 60) * 0.22;
    return s.glare * (halo + rays * exp(-r * 9) * 0.55);
}

float4 psFinal(FinalScreen s) : SV_Target {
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
    float3 bare = c;
    c = lerp(c, glow, push.strength) + sunGlare(s);
    float2 q = (s.uv - 0.5) * float2(fOutputSize.x * fOutputSize.w, 1);
    c *= 1 - push.vignette * smoothstep(0.35, 1.3, length(q));
    c = graded(adapted(c, bare, s.uv));
    c = film(c * push.size.y, max(push.size.x, 1));
    c += (gTex[fTexBlueNoise].Load(int3(uint2(s.position.xy) & 127, 0)).z - 0.5) * (1.0 / 255 + push.grain);
    return float4(c, 1);
}

// For screens with HDR10: the finished picture with the menu over it, 1 is paper white, becomes absolute brightness.
// size: candela per square metre of paper white, brightest of the screen
float4 psHdr(Screen s) : SV_Target {
    float3 c = pow(max(gTex[push.source].Load(int3(s.position.xy, 0)).rgb, 0), 2.2);
    const float3x3 wide = float3x3(0.6274040, 0.3292820, 0.0433136, 0.0690970, 0.9195400, 0.0113612, 0.0163916, 0.0880132, 0.8955950); // BT.709 to BT.2020
    float3 y = pow(saturate(min(mul(wide, c) * push.size.x, push.size.y) / 10000), 0.1593017578125); // SMPTE ST 2084
    y = pow((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y), 78.84375);
    return float4(y + (gTex[push.bloom].Load(int3(uint2(s.position.xy) & 127, 0)).z - 0.5) / 1023, 1); // no frame constants here: it also runs while the game loads
}
Screen vsPlain(uint i : SV_VertexID) { return fullscreen(i); }

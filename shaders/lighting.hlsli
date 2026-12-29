// Light arriving at a surface: sun or moon with shadows, sky, reflections, lamps
#ifndef LIGHTING_HLSLI
#define LIGHTING_HLSLI
#include "brdf.hlsli"
#include "surface.hlsli"

// ---------------------------------------------------------------- shadows of the sun
float3 toShadow(int c, float3 p) { return mul(fCascade[c], float4(p, 1)).xyz; }

// s: place in the shadow map, c: which of the four maps
float shadowInCascade(int c, float3 s, float2 noise, int samples) {
    uint w, h, n;
    gTexArray[fTexShadow].GetDimensions(w, h, n);
    float texel = 1.0 / w, range = fCascadeRange[c], width = fCascadeSize[c] * w;
    float angle = noise.x * 2 * PI, blockers = 0, count = 0;
    float search = clamp(fSunSize * 40.0 / width, texel * 1.5, texel * 14);
    const int find = 6;
    [loop] for (int i = 0; i < find; i++) {
        float r = sqrt((i + noise.y) / find), a = angle + i * 2.39996323;
        float d = gTexArray[fTexShadow].SampleLevel(sPoint, float3(s.xy + float2(cos(a), sin(a)) * r * search, c), 0).r;
        float hit = step(s.z + 0.02 / range, d);
        blockers += d * hit;
        count += hit;
    }
    float distance = max((blockers / max(count, 1) - s.z) * range, 0);
    float radius = clamp(distance * fSunSize / width, texel * 0.9, search);
    float lit = 0;
    int taken = count < 0.5 ? 0 : samples; // nothing in the way: full sun
    [loop] for (int j = 0; j < taken; j++) {
        float r = sqrt((j + noise.y) / samples), a = angle + j * 2.39996323;
        lit += gTexArray[fTexShadow].SampleCmpLevelZero(sShadow, float3(s.xy + float2(cos(a), sin(a)) * r * radius, c), s.z);
    }
    return count < 0.5 ? 1 : lit / samples;
}

// The shadow of the player's car, on itself and on everything behind it
float carShadow(float3 p, float3 n, float2 noise) {
    if (fCarShadowSize.z < 0.5) return 1;
    uint w, h, count_;
    gTexArray[fTexShadow].GetDimensions(w, h, count_);
    float slope = 1 - saturate(dot(n, fSunDir)), size = fCarShadowSize.x, range = fCarShadowSize.y, texel = 1.0 / w, width = size * w;
    float3 s = mul(fCarShadow, float4(p + n * size * (1.0 + 2.0 * slope) + fSunDir * size * 1.5, 1)).xyz;
    if (any(abs(s.xy - 0.5) > 0.495) || s.z > 1) return 1;
    float z = max(s.z, 0), angle = noise.x * 2 * PI, blockers = 0, found = 0; // behind the car everything counts as just behind it
    float behind = max(-s.z, 0) * range, search = clamp((behind + 1.0) * fSunSize * 2.2 / width, texel * 1.5, texel * 60);
    const int find = 7;
    [loop] for (int i = 0; i < find; i++) {
        float r = sqrt((i + noise.y) / find), a = angle + i * 2.39996323;
        float d = gTexArray[fTexShadow].SampleLevel(sPoint, float3(s.xy + float2(cos(a), sin(a)) * r * search, 4), 0).r;
        float hit = step(z + 0.0015 / range, d);
        blockers += d * hit;
        found += hit;
    }
    float distance = max((blockers / max(found, 1) - s.z) * range, 0), radius = clamp(distance * fSunSize * 1.1 / width, texel * 0.8, search), lit = 0;
    int samples = 6 + int((fQuality >> 4) & 15), taken = found < 0.5 ? 0 : samples;
    [loop] for (int j = 0; j < taken; j++) {
        float r = sqrt((j + noise.y) / samples), a = angle + j * 2.39996323;
        lit += gTexArray[fTexShadow].SampleCmpLevelZero(sShadow, float3(s.xy + float2(cos(a), sin(a)) * r * radius, 4), z);
    }
    return found < 0.5 ? 1 : lit / samples;
}

float sunShadow(float3 p, float3 n, float2 noise) {
    float slope = 1 - saturate(dot(n, fSunDir)), edge = 0;
    int chosen = -1;
    float3 place = 0;
    [unroll] for (int c = 3; c >= 0; c--) { // the finest map that holds the point; a soft change to the next one
        float3 s = toShadow(c, p + n * fCascadeSize[c] * (1.2 + 2.5 * slope) + fSunDir * fCascadeSize[c]);
        float e = max(abs(s.x - 0.5), abs(s.y - 0.5)) * 2;
        if (e < 0.985 && s.z > 0 && s.z < 1 && (c == 3 || (e - 0.90) / 0.085 <= noise.x)) {
            chosen = c;
            place = s;
            edge = e;
        }
    }
    float lit = 1;
    if (chosen >= 0) lit = shadowInCascade(chosen, place, noise, 4 + int((fQuality >> 4) & 15));
    if (chosen == 3) lit = lerp(lit, 1, smoothstep(0.80, 0.985, edge));
    return lit * carShadow(p, n, noise.yx);
}

// Shadows of small things right next to the surface, found in the depth picture
float contactShadow(float3 p, float3 n, float viewDepth, float noise) {
    if (!(fQuality & 1) || viewDepth > 80) return 1;
    float reach = 0.10 + viewDepth * 0.012;
    float4 a = mul(fViewProj, float4(p + n * viewDepth * 0.0012, 1)), b = mul(fViewProj, float4(fSunDir * reach, 0));
    const int N = 10;
    float shadow = 0;
    [loop] for (int i = 0; i < N; i++) {
        float t = (i + noise) / N;
        float4 c = a + b * t;
        float2 uv = uvFromClip(c);
        float scene = linearDepth(gTex[fTexDepth].SampleLevel(sPoint, uv, 0).r), depth = c.w - scene;
        bool hit = depth > viewDepth * 0.0009 + 0.0015 && depth < 0.05 + reach * 0.7 && all(uv > 0) && all(uv < 1);
        shadow = max(shadow, hit ? 1 - t * t : 0);
    }
    return 1 - shadow * smoothstep(80, 50, viewDepth);
}

// The drifting clouds darken the ground
float cloudShadow(float3 p) {
    if (fCloud.z <= 0) return 1;
    return 1 - fCloud.z * smoothstep(0.15, 0.55, cloudAmount(p.xz + fSunDir.xz / max(fSunDir.y, 0.15) * (fCloud.w - p.y)));
}

// ---------------------------------------------------------------- sky and surroundings
float3 skyIrradiance(float3 n) { // nine numbers per colour describe the light from all directions
    ByteAddressBuffer b = gBuffers[fBufIrradiance];
    float3 c[9];
    for (int i = 0; i < 9; i++) c[i] = asfloat(b.Load3(i * 16));
    float3 r = c[0] + c[1] * n.y + c[2] * n.z + c[3] * n.x + c[4] * n.x * n.y + c[5] * n.y * n.z + c[6] * (3 * n.z * n.z - 1) + c[7] * n.x * n.z +
               c[8] * (n.x * n.x - n.y * n.y);
    return max(r, 0) + float3(1.0, 0.77, 0.53) * 0.0016 * fSkyMove.z; // in a town the light of lamps is thrown back and forth between the houses
}
float3 environment(float3 dir, float roughness) {
    float mip = roughness * (1.7 - 0.7 * roughness) * fEnvLevels;
    return gTexCube[fTexEnvironment].SampleLevel(sClamp, dir, mip).rgb;
}
// Smooth surfaces mirror a small part of the surroundings: less of it is hidden (S. Lagarde)
float specularOcclusion(float nv, float ao, float roughness) { return saturate(pow(max(nv + ao, 0), exp2(-16 * roughness - 1)) - 1 + ao); }
float3 multiBounce(float ao, float3 albedo) { // light between the surfaces of a bright corner (J. Jimenez)
    float3 a = 2.0404 * albedo - 0.3324, b = -4.7951 * albedo + 0.6417, c = 2.7552 * albedo + 0.6903;
    return max(ao, ((ao * a + b) * ao + c) * ao);
}

// How much of the sky the body of the car hides from the ground around and below it (box occlusion after I. Quilez)
float carOcclusion(float3 p, float3 n) {
    if (fCarPos.w < 0.5) return 1;
    float3 d = p - fCarPos.xyz;
    if (dot(d, d) > 30) return 1;
    float3x3 axes = float3x3(fCarAxisX.xyz, fCarAxisY.xyz, fCarAxisZ.xyz);
    float3 q = mul(axes, d), m = mul(axes, n), size = float3(fCarAxisX.w, fCarAxisY.w, fCarAxisZ.w);
    q += m * 0.02;
    float3 v[8];
    for (int i = 0; i < 8; i++) v[i] = normalize(float3(i & 1 ? size.x : -size.x, i & 2 ? size.y : -size.y, i & 4 ? size.z : -size.z) - q);
    static const int4 faces[6] = {int4(0, 2, 6, 4), int4(1, 5, 7, 3), int4(0, 4, 5, 1), int4(2, 3, 7, 6), int4(0, 1, 3, 2), int4(4, 6, 7, 5)};
    float occ = 0;
    [unroll] for (int f = 0; f < 6; f++) {
        int axis = f / 2;
        float side = (f & 1) ? 1 : -1;
        float sum = 0;
        [unroll] for (int e = 0; e < 4; e++) {
            float3 a = v[faces[f][e]], b = v[faces[f][(e + 1) & 3]];
            sum += dot(m, normalize(cross(a, b) + 1e-6)) * acos(clamp(dot(a, b), -1, 1));
        }
        occ += q[axis] * side < size[axis] ? 0 : abs(sum) / (2 * PI); // only the faces that look towards the point
    }
    return 1 - 0.95 * saturate(occ);
}

// ---------------------------------------------------------------- lamps
struct Lamp {
    float3 position;
    float range;
    float3 colour; // candela / 1000
    float cone;    // cosine of the half angle, -1 shines everywhere
    float3 direction;
    float softness;
};
Lamp loadLamp(uint i) {
    ByteAddressBuffer b = gBuffers[fBufLights];
    float4 x = asfloat(b.Load4(i * 48)), y = asfloat(b.Load4(i * 48 + 16)), z = asfloat(b.Load4(i * 48 + 32));
    Lamp l;
    l.position = x.xyz;
    l.range = x.w;
    l.colour = y.xyz;
    l.cone = y.w;
    l.direction = z.xyz;
    l.softness = z.w;
    return l;
}
// The lamps around are sorted into squares of the ground, so that a place only asks for the few that reach it
static const uint kLampSquares = 32, kMostLamps = 512; // must match LightingSystem::setLamps
struct LampList {
    uint at, count;
};
LampList lampsNear(float3 p) {
    ByteAddressBuffer b = gBuffers[fBufLights];
    uint grid = kMostLamps * 48;
    float3 place = asfloat(b.Load3(grid + kLampSquares * kLampSquares * 32)); // corner and size of the squares
    int2 c = int2(floor((p.xz - place.xy) / place.z));
    bool inside = fLightCount > 0 && all(c >= 0) && all(c < int(kLampSquares));
    LampList l;
    l.at = grid + uint(max(c.y, 0) * int(kLampSquares) + max(c.x, 0)) * 32;
    l.count = inside ? b.Load(l.at) & 0xFFFF : 0;
    return l;
}
Lamp lampOf(LampList l, uint k) {
    uint w = k + 1, two = gBuffers[fBufLights].Load(l.at + (w / 2) * 4);
    return loadLamp((w & 1) ? two >> 16 : two & 0xFFFF);
}
// Beam of a modern LED headlamp. x to the right, y up from the axis, both as tangents
float headBeam(float2 t, float mode) {
    float cut = t.x > 0 ? -0.010 + min(t.x * 0.20, 0.022) : -0.010; // the low beam rises on the right, where nobody is coming from ahead
    float low = smoothstep(cut + 0.006, cut - 0.010, t.y);
    float spread = exp(-sq(t.x / 0.62) * 1.2) * exp(-sq(min(t.y + 0.02, 0) / 0.20)) * 0.30 + exp(-sq(t.x / 0.16)) * exp(-sq((t.y + 0.03) / 0.045));
    float high = exp(-sq(t.x / 0.14)) * exp(-sq((t.y - 0.005) / 0.07)) * 3.2 + exp(-sq(t.x / 0.35) - sq(t.y / 0.14)) * 0.4;
    return low * spread + (mode > 1.5 ? high : 0) + 0.0012 * exp(-sq(t.x) - sq(t.y));
}
float3 headLight(int i, float3 p, out float3 l) {
    float3 d = p - fHead[i].xyz;
    float r2 = max(dot(d, d), 0.05), r = sqrt(r2);
    l = -d / r;
    float3 f = fHeadDir[i].xyz, right = normalize(cross(f, float3(0, 1, 0)) + 1e-5), up = cross(right, f);
    float z = dot(d, f);
    bool on = fHeadDir[i].w > 0.5 && z > 0.02;
    return on ? float3(0.93, 0.97, 1.0) * fHead[i].w * headBeam(float2(dot(d, right), dot(d, up)) / max(z, 0.02), fHeadDir[i].w) / r2 : 0;
}

// ---------------------------------------------------------------- everything together
struct Lighting {
    float ao;       // from the depth picture
    float shadow;   // sun
    float4 mirror;  // reflection found on the screen, weight
    float4 bounce;  // light from the surfaces around, share of the directions where they are
};

float3 shade(Surface s, float3 p, float3 v, Lighting g) {
    // Windows have two panes with four surfaces that reflect
    float3 n = s.normal, f0 = s.glint ? 0.10 : lerp(0.08 * s.specular, s.albedo, s.metal), diffuse = s.albedo * (1 - s.metal);
    float nv = max(abs(dot(n, v)), 1e-3), ao = min(g.ao, s.occlusion), rest = 1 - luminance(environmentBrdf(f0, nv, s.roughness)) * (1 - s.metal);
    float3 light = 0;

    // Sun
    float nl = saturate(dot(n, fSunDir));
    float3 h = normalize(v + fSunDir), sun = fSunColour * g.shadow;
    const bool skin = abs(s.kind - kSkin) < 0.02;
    if (skin) { // light goes into the skin and comes out beside: red the farthest, so the edge of a shadow is warm and never hard
        const float3 far = float3(0.18, 0.10, 0.07), lit = saturate((dot(n, fSunDir) + far) / (1 + far)), soft = pow(max(g.shadow, 1e-4), float3(0.92, 1.01, 1.04));
        light += fSunColour * soft * diffuse * rest * lit / ((1 + far * 0.5) * PI);
        // Oil on the skin: a wide shine and a small sharp one
        if (nl > 0) light += sun * (0.80 * sunSpecular(f0, s.roughness, n, v, fSunDir, fSunSize) + 0.20 * sunSpecular(f0, s.roughness * 0.62, n, v, fSunDir, fSunSize));
    } else if (nl > 0) light += sun * (diffuse * rest * (1 - s.shade) * burley(nv, nl, saturate(dot(v, h)), s.roughness) * nl + (s.glint ? 1 : 1 - s.shade) * sunSpecular(f0, s.roughness, n, v, fSunDir, fSunSize));
    if (s.translucency > 0) { // leaves glow when the sun is behind them
        float back = saturate(dot(-n, fSunDir) * 0.6 + 0.4) * (0.35 + 0.65 * pow(saturate(dot(-v, fSunDir)), 4));
        light += sun * diffuse * (skin ? float3(0.75, 0.30, 0.18) : float3(1.0, 1.08, 0.45)) * s.translucency * back / PI;
    }

    // Sky and ground
    float3 irradiance = skyIrradiance(n);
    // White towns and bright ground: what the sun throws up to the shady walls. Near the eye the bounced light is calculated and counts instead
    irradiance += fSkyMove.w * (0.5 - 0.5 * n.y) * 0.30 * float3(1.02, 1.0, 0.95) * fSunColour * saturate(fSunDir.y) * (1 - 0.7 * fCloud.x);
    if (s.translucency > 0) irradiance = lerp(irradiance, skyIrradiance(-n), 0.35 * s.translucency) ;
    light += (irradiance / PI * (1 - g.bounce.a) + g.bounce.rgb) * diffuse * rest * multiBounce(ao, diffuse);

    // Reflections
    float3 r = reflect(-v, n);
    r = normalize(lerp(r, n, s.roughness * s.roughness * 0.6));
    float horizon = saturate(1 + 1.2 * dot(r, float3(0, 1, 0)));
    float3 mirror = lerp(environment(r, s.roughness), g.mirror.rgb, g.mirror.a);
    light += mirror * environmentBrdf(f0, nv, s.roughness) * lerp(specularOcclusion(nv, ao, s.roughness), 1, g.mirror.a * 0.7);

    // Headlamps of the car
    if (max(fHeadDir[0].w, fHeadDir[1].w) > 0.5) {
        [unroll] for (int i = 0; i < 2; i++) {
            float3 l;
            float3 e = headLight(i, p, l);
            float c = saturate(dot(n, l));
            light += e * (diffuse * rest / PI * c + lightSpecular(f0, s.roughness, n, v, l) * c);
        }
    }
    // Street lamps and other lamps
    LampList lamps = lampsNear(p);
    [loop] for (uint k = 0; k < lamps.count; k++) {
        Lamp q = lampOf(lamps, k);
        float3 d = q.position - p;
        float r2 = dot(d, d);
        if (r2 < q.range * q.range) {
            float3 l = d / sqrt(r2);
            float window = sq(saturate(1 - sq(r2 / (q.range * q.range)))), spot = smoothstep(q.cone, q.cone + q.softness, dot(-l, q.direction)), c = saturate(dot(n, l));
            light += q.colour * window * spot / max(r2, 0.02) * (diffuse * rest / PI * c + (q.softness < 0.9 ? lightSpecular(f0, s.roughness, n, v, l) * c : 0)); // a shop window is too large for a small bright spot
        }
    }
    return light + s.emission;
}

// ---------------------------------------------------------------- air between the camera and the surface
float fogSlice(float depth) { return saturate(log2(max(depth, 0.5) / 0.5) / log2(60000.0 / 0.5)); }
float fogDepth(float slice) { return 0.5 * exp2(slice * log2(60000.0 / 0.5)); }
float4 airTo(float2 uv, float depth) { return gTexVolume[fTexFog].SampleLevel(sClamp, float3(uv, fogSlice(depth)), 0); } // light added, light left
float3 throughAir(float3 colour, float2 uv, float depth) {
    float4 a = airTo(uv, depth);
    return colour * a.a + a.rgb;
}

#endif

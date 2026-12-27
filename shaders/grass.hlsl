// Blades of grass around the camera, see src/world/GrassSystem.cpp
#include "surface.hlsli"

struct Push { // must match struct GrassDraw in GrassSystem.cpp
    float3 offset;
    uint buffer, first, blades, pieces;
    float reach, wide;
};
ConstantBuffer<Push> push : register(b0);

struct Tuft {
    float3 place, normal, satellite;
    float height, green, random;
};
Tuft loadTuft(uint i) {
    ByteAddressBuffer b = gBuffers[push.buffer];
    uint at = push.first + i * 20;
    uint2 q = b.Load2(at + 12);
    Tuft t;
    t.place = asfloat(b.Load3(at));
    float nx = float(int(q.x << 24) >> 24) / 127, nz = float(int(q.x << 16) >> 24) / 127;
    t.normal = float3(nx, sqrt(max(1 - nx * nx - nz * nz, 0.05)), nz);
    t.height = float((q.x >> 16) & 255) / 255 * 1.2;
    t.green = float(q.x >> 24) / 255;
    t.satellite = float3(q.y & 255, (q.y >> 8) & 255, (q.y >> 16) & 255) / 255;
    t.random = float(q.y >> 24) / 255;
    return t;
}

struct BladeVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float3 ground : GROUND; // normal of the ground
    float3 colour : COLOR;
    float2 up : UP; // 0 at the root, 1 at the tip; -1 .. 1 across the blade
    float4 now : NOW;
    float4 before : BEFORE;
};

float3 windAt(float2 foot, float random, float time) { // direction and strength of the bending
    float speed = fWeather.w;
    float2 to = fWind.xy / max(length(fWind.xy), 1e-4);
    float wave = sin((dot(foot, to) - speed * time * 0.9) * 0.55 + sin(foot.y * 0.31 + foot.x * 0.17) * 1.7), gust = 0.55 + 0.45 * wave * saturate(fWind.z + 0.45);
    float bend = min(0.055 * speed * gust, 0.75), shiver = min(0.012 * speed, 0.10) * sin(time * (6.5 + 3 * random) + random * 40);
    return float3(to * bend + float2(-to.y, to.x) * shiver, 0);
}

float3 bladePoint(float3 root, float3 up, float2 lean, float height, float t) { // a stalk that bends more towards its tip
    float over = length(lean), low = 1 / sqrt(1 + over * over);
    return root + (up * lerp(1, low, t) + float3(lean.x, 0, lean.y) * t * low) * (height * t);
}

BladeVertex vs(uint corner : SV_VertexID, uint number : SV_InstanceID) {
    Tuft g = loadTuft(number);
    uint perBlade = (push.pieces * 2 - 1) * 3, blade = corner / perBlade, c = corner % perBlade, tri = c / 3, k = c % 3;
    // Strip: 0 1 | 2 3 | .. | tip
    uint point_ = tri + ((tri & 1) ? (k == 1 ? 2 : (k == 2 ? 1 : 0)) : k), row = point_ / 2;
    bool tip = point_ >= push.pieces * 2;
    float t = tip ? 1 : float(row) / push.pieces, side = tip ? 0 : ((point_ & 1) ? 1 : -1);

    float3 foot = g.place + push.offset;
    float2 fixed_ = foot.xz + fOrigin.xz;
    float2 seed = g.place.xz + g.random * 53; // does not change when the origin moves
    float4 dice = float4(hash21(seed * 7.1 + blade * 3.7), hash21(seed * 11.3 + blade * 5.9 + 17), hash21(seed * 5.7 + blade * 8.3 + 41), hash21(seed * 9.1 + blade * 2.3 + 73));
    float around = dice.x * 2 * PI + blade * 2.39996, away = sqrt(dice.y) * 0.17;
    float distance = length(foot - vEye);
    float2 spot = float2(cos(around), sin(around)) * away;
    float3 root = foot + float3(spot.x, -(spot.x * g.normal.x + spot.y * g.normal.z) / g.normal.y - 0.012, spot.y);

    // How many blades a tuft shows from here: the last ones shrink before they are left out
    float wanted = distance < 26 ? lerp(14.5, 3.2, saturate(sqrt(max(distance - 4, 0) / 22))) : 3.2, there = saturate(wanted - blade);
    float fade = 1 - smoothstep(push.reach * 0.62, push.reach, distance + (g.random - 0.5) * push.reach * 0.25);
    float height = g.height * (0.55 + 0.65 * dice.z) * there * fade;
    bool stalk = dice.w > 0.90 && g.height > 0.20; // a dry stalk with its ear
    if (stalk) height *= 1.45;
    float width = (stalk ? 0.0014 : 0.0024 + 0.0022 * dice.w) * lerp(0.8, 1.3, saturate(g.height * 2.5)) * sqrt(14.0 / max(min(wanted, 14), 3)) * push.wide;
    width = max(width, vLodScale * distance * 0.42);                              // thinner than a pixel it would sparkle
    width *= smoothstep(0, 0.02, height) * (stalk && t > 0.72 ? 2.6 : 1) * (1 - 0.55 * t * t);

    float turn = dice.z * 2 * PI + around;
    float2 face = float2(cos(turn), sin(turn)), own = float2(-face.y, face.x) * (stalk ? 0.12 : 0.25 + 0.75 * dice.y * dice.x);
    // Pressed down by the car that stands or drives over it
    if (fCarPos.w > 0.5) {
        float3 d = root - fCarPos.xyz, q = float3(dot(d, fCarAxisX.xyz), dot(d, fCarAxisY.xyz), dot(d, fCarAxisZ.xyz));
        float2 out_ = abs(q.xz) - float2(fCarAxisX.w, fCarAxisZ.w);
        float under = 1 - smoothstep(-0.15, 0.15, max(out_.x, out_.y));
        if (abs(q.y) < 2) height = lerp(height, min(height, 0.06), under);
    }
    float3 up = normalize(lerp(g.normal, float3(0, 1, 0), 0.7));
    float stiff = saturate(height * 2.2);
    float2 now = own + windAt(fixed_, dice.w, fTime).xy * stiff, past = own + windAt(fixed_, dice.w, fTime - fDeltaTime).xy * stiff;
    float3 across = float3(face.x, 0, face.y) * (side * width);

    BladeVertex o;
    o.world = bladePoint(root, up, now, height, t) + across;
    float3 along = normalize(bladePoint(root, up, now, 1, t + 0.05) - bladePoint(root, up, now, 1, max(t - 0.05, 0)));
    float3 flat_ = normalize(cross(float3(face.x, 0, face.y), along));
    o.normal = normalize(flat_ + float3(face.x, 0, face.y) * side * 0.55); // round, not flat
    o.ground = g.normal;
    o.up = float2(t, side);
    o.position = mul(vViewProj, float4(o.world, 1));
    o.now = mul(fViewProjPlain, float4(o.world, 1));
    o.before = mul(vPrevViewProj, float4(bladePoint(root, up, past, height, t) + across, 1));

    // The same colours as the ground below, see groundSurface
    float3 s = g.satellite * g.satellite * 0.58;
    float3 dry = fSeason.x * float3(0.115, 0.165, 0.052) + fSeason.y * float3(0.355, 0.275, 0.150) + fSeason.z * float3(0.275, 0.225, 0.125) + fSeason.w * float3(0.105, 0.142, 0.055);
    float3 lush = float3(0.072, 0.118, 0.036), base = lerp(dry, lush, saturate(g.green + (dice.x > 0.86 ? 0.45 : 0)));
    base *= lerp(1, clamp(s * 1.10 / dry, 0.55, 1.5), 0.55 * (1 - g.green));
    base *= 0.78 + 0.5 * dice.y;
    base = lerp(base, base * float3(1.16, 0.98, 0.74), t * 0.5 * (1 - g.green)); // the tips dry first
    if (stalk) base = lerp(base, float3(0.42, 0.33, 0.19), 0.7 * (1 - fSeason.w));
    o.colour = base;
    return o;
}

GBuffer ps(BladeVertex i) {
    Surface s = defaultSurface();
    float3 v = normalize(vEye - i.world), n = normalize(i.normal);
    if (dot(n, v) < 0) n = -n;
    float distance = length(vEye - i.world);
    s.normal = normalize(lerp(n, i.ground, lerp(0.55, 0.96, saturate(distance / 14)))); // a meadow is lit like the ground it grows on
    float straw = saturate((i.colour.r - i.colour.g) / max(i.colour.r, 0.01) * 6), deep = lerp(lerp(0.42, 0.66, straw), 1, smoothstep(0, 0.65, i.up.x)); // light falls through dry grass down to the ground
    s.albedo = i.colour * lerp(deep, 1, saturate(distance / 24)) * (1 - 0.12 * (1 - abs(i.up.y)) * step(distance, 6)) * lerp(1, 0.70, fWeather.x);
    s.occlusion = lerp(lerp(lerp(0.35, 0.62, straw), 1, saturate((distance - 6) / 30)), 1, smoothstep(0, 0.8, i.up.x));
    s.roughness = lerp(0.62, 0.32, 0.8 * fWeather.x);
    s.specular = 0.28;
    s.translucency = 0.55 * smoothstep(0, 0.5, i.up.x);
    s.kind = kFoliage;
    return pack(s, i.now, i.before);
}

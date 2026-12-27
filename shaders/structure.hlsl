// Concrete, steel, glass and cloth: bridges, tunnels, kerbs, guard rails, balconies, awnings
#include "envlight.hlsli"
#include "world.hlsli"

static const int kSteel = 0, kConcrete = 1, kKerb = 2, kTunnel = 3, kPainted = 4, kLamp = 5, kBars = 6, kPanes = 7, kAwning = 8, kBeam = 9, kFarBeam = 10, kDryStone = 11, kStoneWall = 12, kWire = 13, kPath = 14, kEarthPath = 15; // written in src/world/map

float2 wallPlace(float3 p, float3 n) { return abs(n.y) > 0.6 ? p.xz * float2(1, -1) : float2(p.x * -n.z + p.z * n.x, p.y); }

// Share of a pixel that is covered by bars. x: metres, pixel: width of a pixel
float bars(float x, float period, float width, float pixel, out float across) {
    float d = (frac(x / period) - 0.5) * period;
    across = clamp(d / (width * 0.5), -1, 1);
    float sharp = saturate((width * 0.5 - abs(d)) / max(pixel, 1e-4) + 0.5) * saturate(width / max(pixel, 1e-4));
    return lerp(sharp, width / period, smoothstep(0.4, 1.0, pixel / period));
}
// What is there of a railing: 0..1. bend: direction of the surface of the bar at this place, to the right and up
float railing(float2 at, float3 paint, float pixel, out float2 bend) {
    float x, y;
    bend = 0;
    float rails = max(bars(at.y - 0.10 + 0.5, 1.0, 0.030, pixel, y), at.y > 0.955 ? 1 : 0);
    if (paint.r > 0.35) { // tubes along the balcony
        float tubes = bars(at.y - 0.02, 0.19, 0.030, pixel, y), posts = bars(at.x, 1.05, 0.045, pixel, x);
        bend = posts > tubes ? float2(x, 0) : float2(0, y);
        return max(posts, tubes);
    }
    float upright = bars(at.x, 0.115, 0.014, pixel, x), posts = bars(at.x, 1.84, 0.040, pixel, x), all = max(max(upright, posts), rails);
    if (paint.r > 0.08) { // a band of rings in the middle
        float2 c = float2((frac(at.x / 0.23) - 0.5) * 0.23, at.y - 0.62);
        float ring = saturate((0.008 - abs(length(c) - 0.095)) / max(pixel, 1e-4) + 0.5) * saturate(0.016 / max(pixel, 1e-4));
        all = max(all, max(ring, bars(at.y - 0.50 + 0.5, 1.0, 0.016, pixel, y)));
        all = max(all, bars(at.y - 0.74 + 0.5, 1.0, 0.016, pixel, y));
    }
    bend = rails > 0.5 ? float2(0, y) : float2(x, 0);
    return all;
}

GBuffer ps(WorldVertex i) {
    int kind = int(i.uv.z + 0.5);
    float3 eye = normalize(vEye - i.world), n = normalize(i.normal), paint = i.colour.rgb * i.colour.rgb, place = i.world - draw.offset;
    if (dot(n, eye) < 0) n = -n; // thin things are seen from both sides
    float2 at = kind == kTunnel || kind == kBars || kind == kPanes || kind == kAwning || kind == kBeam || kind == kFarBeam || kind == kWire ? i.uv.xy : wallPlace(place, n);
    Spot q = spotOn(at, 0);
    bool bumps = q.pixel < 0.045;
    float4 wide = pattern(q, 13), middle = pattern(q, 3.1);
    float noise = ditherNoise(i.position.xy), wet = fWeather.x;

    Surface o = defaultSurface();
    Layer l;
    l.colour = paint;
    l.roughness = 0.6;
    l.normal = float3(0, 0, 1);
    float strength = 1, fine_ = 1 - smoothstep(0.016, 0.045, q.pixel); // the bumps vanish slowly with the distance
    bool cut = false;
    if (kind == kConcrete) {
        l = lay(T_CONCRETE, T_CONCRETE_N, q, 3.2, bumps);
        l.colour = lerp(lum(l.colour / mean_concrete_a), l.colour / mean_concrete_a, 0.6) * paint * 0.62 * float3(1, 0.985, 0.95);
        float streak = gTex[tex(T_PATTERNS)].SampleGrad(sLinearWrap, float2(at.x, at.y * 0.06) / 1.9, float2(q.dx.x, q.dx.y * 0.06) / 1.9, float2(q.dy.x, q.dy.y * 0.06) / 1.9).r;
        l.colour *= 1 - 0.42 * smoothstep(0.52, 0.85, streak) * (abs(n.y) < 0.6 ? 1 : 0.4);
        l.colour *= 0.80 + 0.35 * wide.g;
        float2 g = abs(frac(at / float2(2.5, 1.25)) - 0.5) * float2(2.5, 1.25); // traces of the boards it was cast in
        float joint = max(smoothstep(1.25 - 0.006 - q.pixel, 1.25 - 0.004, g.x), smoothstep(0.625 - 0.006 - q.pixel, 0.625 - 0.004, g.y)) * saturate(0.008 / q.pixel);
        l.colour *= 1 - 0.35 * joint;
        l.roughness = 0.86;
        o.specular = 0.35;
    } else if (kind == kDryStone || kind == kStoneWall) {
        bool dry = kind == kDryStone;
        l = lay(dry ? T_DRYSTONE : T_STONE, dry ? T_DRYSTONE_N : T_STONE_N, q, dry ? 2.3 : 2.6, bumps);
        float3 mean = dry ? mean_drystone_a : mean_stone_a;
        l.colour = lerp(lum(l.colour) / lum(mean), l.colour / mean, 0.45) * paint * (dry ? 0.86 : 0.80) * (0.78 + 0.42 * wide.g);
        l.colour = lerp(l.colour, float3(0.34, 0.31, 0.20) * (0.6 + 0.6 * middle.a), covers(0.18, middle.g * 0.6 + wide.b * 0.4, 0.3) * 0.5); // lichen
        l.roughness = 0.93;
        strength = 1.7;
        o.specular = 0.3;
    } else if (kind == kPath) { // slabs, or beton
        l = lay(T_PAVING, T_PAVING_N, q, 2.4, bumps);
        l.colour = lerp(lum(l.colour) / lum(mean_paving_a), l.colour / mean_paving_a, 0.5) * paint * 0.66 * (0.8 + 0.35 * wide.g) * (1 - 0.3 * smoothstep(0.35, 0.8, middle.g));
        l.roughness = 0.85;
        o.specular = 0.35;
    } else if (kind == kEarthPath) {
        l = lay(T_GRAVEL, T_GRAVEL_N, q, 2.0, bumps);
        float side = saturate(abs(i.uv.y) - 0.2);
        cut = noise < smoothstep(0.45, 0.95, side + (middle.r - 0.5) * 0.5) * 0.9;
        l.colour *= float3(0.86, 0.80, 0.70) * (0.8 + 0.35 * wide.g);
        l.roughness = 0.95;
    } else if (kind == kWire) { // diamonds of wire
        float2 g = float2(at.x + at.y, at.x - at.y) / 0.085, d = abs(frac(g) - 0.5) * 0.085;
        float w = max(q.pixel, 0.0011), there = saturate((0.0014 + w - (0.0425 - max(d.x, d.y))) / w) * saturate(0.0030 / w);
        cut = max(there, at.y < 0.03 ? 1 : 0) < max(noise, 0.02);
        l.colour = 0.42;
        l.roughness = 0.45;
        o.metal = 0.6;
    } else if (kind == kKerb) {
        l = lay(T_CONCRETE, T_CONCRETE_N, q, 1.6, bumps);
        float x = abs(frac(at.x) - 0.5);
        float joint = smoothstep(0.5 - 0.006 - q.pixel, 0.5 - 0.004, x) * saturate(0.012 / q.pixel);
        l.colour = lerp(lum(l.colour / mean_concrete_a), l.colour / mean_concrete_a, 0.5) * lerp(paint * 0.62, 0.40, 0.4) * (0.75 + 0.4 * middle.r) * (1 - 0.5 * joint);
        l.colour *= lerp(0.62, 1, smoothstep(0.0, 0.07, i.uv.y)); // dirt from the wheels at its foot
        l.roughness = 0.75;
        o.specular = 0.35;
        o.occlusion = lerp(0.6, 1, saturate(i.uv.y / 0.10));
    } else if (kind == kTunnel) { // enamelled panels
        float2 size = float2(1.5, 1.1), g = abs(frac(at / size) - 0.5) * size;
        float joint = max(smoothstep(size.x * 0.5 - 0.012 - q.pixel, size.x * 0.5 - 0.006, g.x), smoothstep(size.y * 0.5 - 0.012 - q.pixel, size.y * 0.5 - 0.006, g.y)) * saturate(0.015 / q.pixel);
        float soot = smoothstep(2.6, 0.0, at.y + middle.r * 0.8) * 0.6 + 0.35 * smoothstep(0.55, 0.8, pattern(q, 6).g);
        l.colour = lerp(0.62, 0.52, hash21(floor(at / size))) * float3(1, 0.99, 0.95) * (1 - 0.7 * joint) * (1 - 0.55 * soot);
        l.roughness = lerp(0.28, 0.6, soot);
        o.occlusion = 0.10; // the sky does not reach the tunnel
        o.shade = 1;
    } else if (kind == kPainted) {
        l = lay(T_PLASTER, T_PLASTER_N, q, 2.0, bumps);
        l.colour = min(paint, 0.78) * lerp(1, l.colour / mean_plaster_a, 0.7) * (0.84 + 0.26 * wide.g) * (1 - 0.30 * smoothstep(0.35, 0.95, middle.g) * (n.y < -0.5 ? 1 : 0.6));
        l.roughness = 0.85;
        o.specular = 0.35;
    } else if (kind == kLamp) {
        o.emission = float3(1.0, 0.72, 0.40) * 5;
        l.colour = 0.6;
    } else if (kind == kBars) {
        float2 bend;
        float there = railing(at, paint, q.pixel, bend);
        cut = there < max(noise, 0.02);
        l.normal = float3(bend * 0.85, sqrt(saturate(1 - 0.72 * dot(bend, bend))));
        l.colour = lerp(paint * (paint.r > 0.08 && paint.r < 0.35 ? float3(0.55, 0.62, 0.75) : 1), float3(0.12, 0.065, 0.040), smoothstep(0.62, 0.85, middle.r) * 0.5);
        l.roughness = 0.45;
    } else if (kind == kPanes) { // tinted glass between posts of steel
        float x;
        float posts = bars(at.x, 1.24, 0.045, q.pixel, x);
        bool metal = posts > 0.5 || at.y > 0.96 || at.y < 0.05;
        cut = !metal && noise < 0.42;
        l.colour = metal ? 0.58 : float3(0.05, 0.075, 0.075);
        l.roughness = metal ? 0.32 : 0.05;
        o.metal = metal ? 1 : 0;
        o.specular = metal ? 0.5 : 0.8;
    } else if (kind == kAwning) {
        bool front = abs(n.y) < 0.12;
        float period = 0.42, w = max(q.pixel / period, 0.001), stripes = frac(dot(paint, float3(91.7, 47.3, 13.1))), f = abs(frac(at.x / period) - 0.5) * 2;
        float light = stripes < 0.7 ? lerp(smoothstep(0.5 - w, 0.5 + w, f), 0.5, smoothstep(0.4, 1.0, w)) : 0; // white stripes
        cut = front && at.y > 0.20 + 0.075 * sqrt(saturate(1 - sq(frac(at.x / 0.21) * 2 - 1))); // scalloped edge
        l.colour = lerp(paint * 0.85, float3(0.66, 0.63, 0.56), light) * (0.72 + 0.35 * wide.g) * (1 - 0.35 * smoothstep(0.5, 0.8, middle.g));
        l.normal = normalize(float3(0.10 * sin(at.x * 5.1 + 2 * wide.r), 0.05 * sin(at.y * 7), 1));
        l.roughness = 0.92;
        o.specular = 0.2;
        o.translucency = 0.35;
    } else { // steel: posts and beams of guard rails, tubes on bridges
        float tilt = 0;
        if (kind == kBeam || kind == kFarBeam) {
            float v = kind == kBeam ? frac(at.y) : frac(clamp(at.y, 0, 3.999)), strip = floor(kind == kBeam ? i.uv.y : at.y), side = fmod(strip, 2) < 0.5 ? 1 : -1;
            float round_ = 1 - smoothstep(0.10, 0.50, abs(v - 0.5)); // the profile is rounded where two strips meet
            if (kind == kBeam) n = normalize(lerp(normalize(float3(n.x, 0, n.z)), n, round_ * 1.1));
            else tilt = -side * 0.62 * round_ * saturate(1.4 - q.pixel / 0.08);
            l.normal = normalize(float3(0, tilt, 1));
            float splice = abs(frac(at.x / 4.0) - 0.5) * 4.0; // joints with bolts
            float2 bolt = float2(abs(abs(splice - 1.88) - 0.055), (abs(v - 0.5)) * 0.10);
            if (q.pixel < 0.012 && splice > 1.7) {
                if (length(bolt) < 0.013) l.normal = normalize(float3(bolt.x * 40, 0, 1));
                if (abs(splice - 1.745) < 0.003) l.colour *= 0.4;
            }
        }
        float rust = smoothstep(0.80, 0.93, middle.r * 0.55 + pattern(q, 0.7).g * 0.45);
        l.colour = float3(0.50, 0.51, 0.52) * (0.72 + 0.35 * middle.g) * (0.85 + 0.25 * wide.r);
        l.colour = lerp(l.colour, float3(0.20, 0.10, 0.055), rust * 0.7);
        l.roughness = lerp(0.46, 0.8, max(rust, smoothstep(0.5, 0.8, middle.g) * 0.4));
        o.metal = 0.75 * (1 - rust) * (1 - 0.35 * middle.g);
    }
    if (cut) discard;

    if (kind != kTunnel && kind != kLamp) {
        l.colour *= lerp(1, kind == kPanes || o.metal > 0.3 ? 0.92 : 0.68, wet);
        l.roughness = lerp(l.roughness, 0.3, wet * 0.6);
    }
    o.albedo = min(l.colour, 0.85);
    l.normal = normalize(float3(l.normal.xy * strength * fine_, l.normal.z));
    float3 along = abs(n.y) > 0.95 ? float3(1, 0, 0) : normalize(float3(-n.z, 0, n.x)), rise = cross(along, n);
    if (rise.y < 0) rise = -rise;
    o.normal = normalize(along * l.normal.x + rise * l.normal.y + n * l.normal.z);
    o.roughness = kind == kPanes || kind == kBars ? l.roughness : filteredRoughness(o.normal, l.roughness);
    return pack(o, i.now, i.before);
}

// In the shadow map railings let the sun through
void psShadow(float4 position : SV_Position, float2 at : PLACE, nointerpolation float2 look : LOOK) {
    float2 bend, w = max(abs(ddx(at)), abs(ddy(at)));
    if (int(look.x + 0.5) == kBars) {
        if (railing(at, look.y, max(w.x, w.y), bend) < 0.4 + 0.2 * ditherNoise(position.xy)) discard;
    } else if (int(look.x + 0.5) == kWire) {
        if (ditherNoise(position.xy) > 0.10) discard;
    } else if (int(look.x + 0.5) == kPanes) {
        if (at.y < 0.96 && at.y > 0.05 && ditherNoise(position.xy) < 0.55) discard;
    }
}
void vsShadow(VertexIn i, out float4 position : SV_Position, out float2 at : PLACE, out nointerpolation float2 look : LOOK) {
    position = mul(vViewProj, float4(i.position + draw.offset, 1));
    at = i.uv0;
    look = float2(i.uv1.x, i.colour.r * i.colour.r);
}

float4 psLit(WorldVertex i) : SV_Target {
    int kind = int(i.uv.z + 0.5);
    float3 n = normalize(i.normal), c = i.colour.rgb * i.colour.rgb * 0.7;
    if (dot(n, vEye - i.world) < 0) n = -n;
    if (kind == kPanes) c = 0.12;
    if (kind == kWire) discard;
    if (kind == kLamp) return float4(float3(1.0, 0.72, 0.40) * 5, 1);
    float2 bend;
    if (kind == kBars && railing(i.uv.xy, c, 0.03, bend) < 0.5) discard;
    return float4(litSurface(min(c, 0.7), n, i.world), 1);
}

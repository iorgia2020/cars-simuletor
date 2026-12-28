// Buildings that can be entered: car dealers and workshops. Light of the sky and of the lamps is stored in every corner (tools/build_places.py)
#include "materials.hlsli"
#include "envlight.hlsli"

struct PlaceDraw { // must match Places::Push
    float3 offset;
    float sine, cosine, lift, liftBefore, lamps; // lift: metres; lamps: share of their light
    uint sign, mode, murals, spare1; // mode: 0 building, 1 thing in a hand, 2 hose, 3 thing that moves: sine, liftBefore, cosine are its way since the last picture
    float4 turn; // 1: quaternion; 2: other end of the hose from the first one, how far it hangs down
};
ConstantBuffer<PlaceDraw> draw : register(b0);

// must match NAMES in tools/build_places.py
enum { kPlaster, kTiles, kConcrete, kPanel, kDark, kSteel, kWood, kGlass, kLamp, kBlue, kRed, kRubber, kLeather, kSign, kYellow, kCloth, kCeiling, kPlant, kLine, kScreen, kChrome, kBrick, kOil, kCard, kWhite, kGold, kBlueLamp, kRedLamp, kCheck, kOrange };
static const float3 kLampLight = float3(1.0, 0.93, 0.84) * 230; // of the stored light
static const float3 kLampLook = float3(1.0, 0.95, 0.88) * 16;

struct VertexIn {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR;
    float2 uv0 : TEXCOORD0;
    float2 uv1 : TEXCOORD1;
};
struct PlacePixel {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float3 own : OWN; // place and direction in the building
    float3 ownNormal : OWNN;
    float2 light : LIGHT; // sky, lamps
    float2 uv : TEXCOORD0;
    nointerpolation uint material : MATERIAL;
    float4 now : NOW;
    float4 before : BEFORE;
};
float3 placed(float3 p) { return float3(p.x * draw.cosine + p.z * draw.sine, p.y, p.z * draw.cosine - p.x * draw.sine); }

float3 turned(float3 v) { return v + 2 * cross(draw.turn.xyz, cross(draw.turn.xyz, v) + draw.turn.w * v); }
void body(VertexIn i, out float3 p, out float3 n) { // place without the lift
    n = octDecode(i.normal);
    if (draw.mode == 0) {
        p = placed(i.position) + draw.offset;
        n = placed(n);
    } else if (draw.mode == 1 || draw.mode == 3) {
        p = turned(i.position) + draw.offset;
        n = turned(n);
    } else { // hangs in a bow between two points
        float t = i.position.x, k = 4 * t * (1 - t);
        float3 way = draw.turn.xyz + float3(0, -draw.turn.w * 4 * (1 - 2 * t), 0), side = normalize(cross(draw.turn.xyz + float3(1e-4, 0, 0), float3(0, 1, 0))), up = normalize(cross(side, way));
        n = side * i.position.y + up * i.position.z;
        p = draw.offset + draw.turn.xyz * t + float3(0, -draw.turn.w * k, 0) + n * 0.0125;
    }
}
PlacePixel vs(VertexIn i) {
    PlacePixel o;
    float3 p, n;
    body(i, p, n);
    o.own = i.position;
    o.ownNormal = octDecode(i.normal);
    o.normal = n;
    if (draw.mode == 3) o.world = p;
    else o.world = p + float3(0, draw.lift, 0);
    o.light = i.colour.rb * i.colour.rb * float2(1, 1.0 / 30);
    o.material = uint(i.colour.g * 255 + 0.5);
    o.uv = i.uv0;
    o.position = mul(vViewProj, float4(o.world, 1));
    o.now = mul(fViewProjPlain, float4(o.world, 1));
    o.before = mul(vPrevViewProj, float4(draw.mode == 3 ? p - float3(draw.sine, draw.liftBefore, draw.cosine) : p + float3(0, draw.liftBefore, 0), 1));
    return o;
}
float4 vsShadow(VertexIn i) : SV_Position {
    float3 p, n;
    body(i, p, n);
    return mul(vViewProj, float4(p + float3(0, draw.mode == 3 ? 0 : draw.lift, 0), 1));
}

float joint(float at, float size, float width, float pixel) { // 1 on the line between two plates
    float d = abs(frac(at / size + 0.5) - 0.5) * size, w = max(width, pixel);
    return saturate((w - d) / w * 1.6) * min(width / w * 1.3, 1);
}
float3 plainColour(uint m) {
    switch (m) {
        case kPlaster: return float3(0.70, 0.69, 0.66);
        case kTiles: return float3(0.46, 0.45, 0.43);
        case kConcrete: return float3(0.30, 0.30, 0.29);
        case kPanel: return float3(0.66, 0.67, 0.68);
        case kDark: return float3(0.022, 0.023, 0.026);
        case kSteel: return float3(0.42, 0.43, 0.44);
        case kWood: return float3(0.30, 0.19, 0.10);
        case kBlue: return float3(0.020, 0.075, 0.24);
        case kRed: return float3(0.33, 0.020, 0.016);
        case kRubber: return float3(0.020, 0.020, 0.021);
        case kLeather: return float3(0.024, 0.022, 0.021);
        case kYellow: return float3(0.62, 0.40, 0.02);
        case kCloth: return float3(0.17, 0.18, 0.20);
        case kCeiling: return float3(0.78, 0.78, 0.76);
        case kPlant: return float3(0.055, 0.14, 0.030);
        case kLine: return float3(0.74, 0.74, 0.72);
        case kChrome: return float3(0.62, 0.62, 0.63);
        case kBrick: return float3(0.52, 0.50, 0.45);
        case kOil: return float3(0.085, 0.088, 0.088);
        case kCard: return float3(0.42, 0.30, 0.17);
        case kGold: return float3(0.95, 0.60, 0.16);
        case kBlueLamp: return float3(0.010, 0.045, 0.55);
        case kRedLamp: return float3(0.55, 0.012, 0.010);
        case kOrange: return float3(0.80, 0.20, 0.010);
        default: return float3(0.76, 0.76, 0.75);
    }
}

// The lamps of the ceiling do not reach the floor below cars and people
float belowThings(float3 p) {
    float light = 1;
    for (int k = 0; k < 12; k++) {
        float4 s = fStands[k];
        if (s.w < -50) continue;
        float3 d = p - s.xyz;
        if (abs(d.y) > 0.5 || dot(d.xz, d.xz) > 14) continue;
        if (s.w > 50) {
            light *= lerp(0.42, 1, smoothstep(0.05, 0.55, length(d.xz)));
        } else {
            float c = cos(s.w), n = sin(s.w);
            float2 q = abs(float2(d.x * c + d.z * n, d.z * c - d.x * n)) - float2(0.72, 1.95);
            float far = length(max(q, 0)) + min(max(q.x, q.y), 0);
            light *= lerp(0.05, 1, smoothstep(-0.30, 0.85, far));
        }
    }
    return light;
}

GBuffer ps(PlacePixel i) {
    Surface s = defaultSurface();
    float3 n = normalize(i.normal), a = abs(i.ownNormal);
    uint m = i.material;
    s.kind = kRoom; // has the light of the room already
    s.albedo = plainColour(m);
    s.normal = n;
    s.roughness = 0.55;
    if (i.ownNormal.y > 0.7 && i.own.y < 0.4) i.light *= belowThings(i.world);
    s.occlusion = i.light.x;
    // place on the surface: metres to the right and up
    float2 at = a.y > 0.7 ? float2(i.own.x, -i.own.z) : (a.x > a.z ? float2(i.own.z, i.own.y) : float2(i.own.x, i.own.y));
    Spot q = spotOn(at, m * 3.7);
    bool upper = a.y > 0.7;
    if (m == kConcrete) { // painted floor of a workshop, worn where people walk and drive
        Layer l = lay(T_CONCRETE, T_CONCRETE_N, q, 3, true);
        float worn = smoothstep(0.35, 0.75, pattern(q, 5).r * 0.6 + pattern(q, 0.9).g * 0.4), dirt = pattern(q, 11).b;
        float3 paint = float3(0.17, 0.20, 0.21) * lerp(0.8, 1.15, lum(l.colour) / lum(mean_concrete_a) * 0.5 + 0.25);
        s.albedo = upper ? lerp(paint, l.colour * 0.75, worn * 0.8) * lerp(0.62, 1.05, dirt) : l.colour;
        s.roughness = upper ? lerp(0.30, 0.75, worn) : 0.85;
        s.normal = bumped(n, i.world, at, l.normal, upper ? 0.35 : 0.8);
    } else if (m == kTiles) {
        float2 plate = float2(1.2, 0.6);
        float line_ = max(joint(at.x, plate.x, 0.0022, q.pixel), joint(at.y, plate.y, 0.0022, q.pixel)), own = hash21(floor(at / plate));
        float cloud = pattern(q, 1.7).r * 0.5 + pattern(q, 0.31).g * 0.5;
        s.albedo *= lerp(0.90, 1.08, own) * lerp(0.86, 1.12, cloud);
        s.albedo = lerp(s.albedo, 0.16, line_);
        s.roughness = lerp(0.10 + 0.08 * pattern(q, 2.3).b, 0.7, line_);
    } else if (m == kPlaster || m == kCeiling) {
        Layer l = lay(T_PLASTER, T_PLASTER_N, q, 2, true);
        s.albedo *= lerp(1, l.colour / mean_plaster_a, 0.25);
        s.normal = bumped(n, i.world, at, l.normal, 0.25);
        s.roughness = 0.9;
        if (m == kCeiling) s.albedo *= 1 - 0.6 * max(joint(at.x, 0.6, 0.006, q.pixel), joint(at.y, 0.6, 0.006, q.pixel));
    } else if (m == kBrick) { // painted blocks, darker below
        float row = floor(i.own.y / 0.2), along = at.x + (fmod(row, 2) == 0 ? 0 : 0.2);
        float line_ = max(joint(along, 0.4, 0.008, q.pixel), joint(i.own.y, 0.2, 0.008, q.pixel));
        s.albedo = (i.own.y < 1.4 ? float3(0.12, 0.19, 0.25) : s.albedo) * lerp(0.88, 1.08, hash21(float2(floor(along / 0.4), row))) * lerp(0.8, 1.05, pattern(q, 3).g);
        s.roughness = i.own.y < 1.4 ? 0.45 : 0.85;
        // Graffiti on three of the walls, see tools/build_murals.py: the wall opposite the doors, the left and the right one
        float2 u = -1;
        if (i.ownNormal.z > 0.9 && i.own.z < -6.2) u = float2((i.own.x + 8.375) / 16.75, 0);
        else if (i.ownNormal.x > 0.9 && i.own.x < -8.2) u = float2((6.375 - i.own.z) / 12.75 * 0.5, 1);
        else if (i.ownNormal.x < -0.9 && i.own.x > 8.2) u = float2((i.own.z + 6.375) / 12.75 * 0.5 + 0.5, 1);
        if (u.x >= 0) {
            float high = saturate((5.2 - i.own.y) / 5.17), top = u.y > 0.5 ? 1216.0 / 2048 : 0, tall = u.y > 0.5 ? 832.0 / 2048 : 1216.0 / 2048;
            float4 paint = gTex[draw.murals].Sample(sAnisoClamp, float2(u.x, top + clamp(high, 0.004, 0.996) * tall));
            float cover = paint.a * (1 - 0.16 * smoothstep(0.62, 0.85, pattern(q, 0.6).g));
            s.albedo = lerp(s.albedo, paint.rgb * 0.92, cover);
            s.roughness = lerp(s.roughness, 0.42, cover);
        }
        s.albedo *= 1 - 0.35 * line_;
    } else if (m == kPanel) {
        s.albedo *= 1 - 0.75 * joint(at.x + 0.3, 1.5, 0.006, q.pixel);
        s.albedo *= lerp(0.90, 1.0, smoothstep(0.2, 0.7, pattern(q, 6).r));
        s.roughness = 0.32;
    } else if (m == kWood) {
        bool tall = a.y < 0.7 && i.own.y > 0.95 && i.own.z < -7;
        Spot w = spotOn((tall ? at.yx : at) * 1.0, 1 + floor(tall ? i.own.x * 10 : 0) * 1.7);
        Layer l = lay(T_WOOD, T_WOOD_N, w, 1.4, true);
        s.albedo = l.colour * float3(1.05, 0.92, 0.78);
        s.normal = bumped(n, i.world, w.at, l.normal, 0.3);
        s.roughness = 0.42;
    } else if (m == kSteel) {
        s.metal = 0.8;
        s.roughness = 0.42 + 0.15 * pattern(q, 0.7).g;
        s.albedo *= lerp(0.8, 1.05, pattern(q, 1.9).r);
    } else if (m == kChrome) {
        s.metal = 1;
        s.roughness = 0.12;
    } else if (m == kBlue || m == kRed || m == kYellow || m == kWhite) { // paint with traces of work
        float scratch = smoothstep(0.72, 0.8, pattern(q, 0.43).g) * smoothstep(0.55, 0.7, pattern(q, 2.1).r);
        s.albedo = lerp(s.albedo, s.albedo * 0.55 + 0.05, scratch * (m == kWhite ? 0.2 : 0.6));
        s.roughness = m == kWhite ? 0.22 : 0.36 + 0.3 * scratch;
    } else if (m == kGold) {
        s.metal = 1;
        s.roughness = 0.20;
    } else if (m == kCheck) {
        float2 c = floor(i.uv * float2(8, 6));
        s.albedo = frac((c.x + c.y) * 0.5) > 0.25 ? 0.74 : 0.02;
        s.roughness = 0.8;
        if (dot(n, fCamera - i.world) < 0) s.normal = -n;
        s.translucency = 0.4;
    } else if (m == kOrange) {
        s.roughness = 0.8;
        s.albedo = abs(i.uv.y - 0.5) < 0.13 ? float3(0.75, 0.75, 0.74) : s.albedo;
        if (dot(n, fCamera - i.world) < 0) s.normal = -n;
        s.translucency = 0.4;
    } else if (m == kDark) {
        s.roughness = 0.38;
    } else if (m == kRubber) {
        s.roughness = 0.82;
        s.albedo *= 1 + 0.6 * pattern(q, 0.6).g;
    } else if (m == kLeather) {
        s.roughness = 0.5;
    } else if (m == kCloth) {
        float2 t = at * 900;
        s.albedo *= 1 + 0.25 * sin(t.x) * sin(t.y) * saturate(1 - q.pixel * 900);
        s.roughness = 0.95;
    } else if (m == kPlant) {
        if (dot(n, fCamera - i.world) < 0) s.normal = -n;
        s.albedo *= 0.75 + 0.6 * pattern(q, 0.4).g;
        s.roughness = 0.5;
        s.translucency = 0.5;
    } else if (m == kOil) {
        s.roughness = 0.18;
        s.albedo *= 0.8;
    } else if (m == kSign || m == kScreen) {
        s.albedo = gTex[draw.sign].Sample(sWrap, i.uv).rgb;
        if (dot(n, fCamera - i.world) < 0) s.albedo = 0.05; // its back
        s.roughness = m == kScreen ? 0.12 : 0.45;
    } else if (m == kLine) {
        s.albedo *= 0.75 + 0.3 * pattern(q, 0.8).g;
    }
    s.emission = s.albedo * (1 - s.metal * 0.7) * i.light.y * kLampLight * draw.lamps;
    if (m == kLamp) s.emission = kLampLook * draw.lamps, s.albedo = 0.8;
    if (m == kGold) s.emission += s.albedo * (0.10 + 0.9 * saturate(1 - fNight));
    if (m == kBlueLamp || m == kRedLamp) s.emission = s.albedo * 900 * draw.lamps, s.roughness = 0.15;
    if (m == kScreen) s.emission += s.albedo * 0.9, s.albedo *= 0.05;
    if (m == kSign && i.own.y > 4.6) s.emission += s.albedo * fNight * 0.35; // the name of the shop is lit at night
    s.roughness = filteredRoughness(s.normal, s.roughness);
    return pack(s, i.now, i.before);
}

float4 psLit(PlacePixel i) : SV_Target {
    if (i.material == kLamp) return float4(kLampLook, 1);
    float3 c = plainColour(i.material);
    return float4(litSurface(c, normalize(i.normal), i.world) * max(i.light.x, 0.15) + c * i.light.y * kLampLight, 1);
}

struct GlassOutput {
    float4 light : SV_Target0;
    float4 through : SV_Target1;
};
GlassOutput psGlass(PlacePixel i) {
    float2 screen = i.position.xy * fRenderSize.zw;
    float3 toEye = fCamera - i.world, n = normalize(i.normal);
    float distance = length(toEye);
    float3 v = toEye / distance;
    // flat panes are never quite flat
    float2 at = abs(i.ownNormal.x) > 0.5 ? i.own.zy : i.own.xy;
    n = normalize(n + 0.0025 * float3(sin(at.x * 2.1 + at.y), 0, sin(at.y * 1.7)));
    if (dot(n, v) < 0) n = -n;
    float nv = saturate(dot(n, v)) + 1e-3, single = 0.04 + 0.96 * pow5(1 - nv), mirrored = 2 * single / (1 + single);
    float3 through = pow(float3(0.90, 0.95, 0.93), 1 / max(nv, 0.25)) * (1 - mirrored);
    bool within = roomShare(fCamera) < 0.99;
    float shadow = sunShadow(i.world, n, ditherNoise2(i.position.xy)) * cloudShadow(i.world);
    float3 light = environment(reflect(-v, n), 0.02) * mirrored * (within ? 0.12 : 1) + fSunColour * shadow * sunSpecular(0.05, 0.03, n, v, fSunDir, fSunSize);
    float4 air = airTo(screen, distance);
    GlassOutput o;
    o.light = float4(min(light * fExposure * air.a, 30000), 1);
    o.through = float4(through, 1);
    return o;
}

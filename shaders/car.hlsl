// The player's car: paint, carbon fibre, leather, lamps, glass
#include "lighting.hlsli"
#include "damage.hlsli"

enum CarMaterial {
#define CAR_MATERIAL(name) M_##name,
#include "carmaterials.inc"
#undef CAR_MATERIAL
    M_COUNT
};
enum CarTexture { C_LEATHER_N, C_GRAIN_N, C_CARBON, C_CARBON_N, C_CLOTH_N, C_CARPET, C_CARPET_N, C_BADGES, C_TYRE, C_TYRE_N, C_TYRE_SIDE_N, C_SYMBOLS, C_DIAL, C_MID, C_SYMBOLS_2 };

cbuffer Car : register(b3) {
    float4x4 cWorld; // object -> world of this part
    float4x4 cPrevWorld;
    float4 cPaint;   // colour, share of metal flakes
    float4 cFlop;    // colour of the flakes at flat angles, roughness of the base
    float4 cSeat;    // leather, 1: dark seams
    float4 cLights;  // day light, low beam, high beam, brake
    float4 cLights2; // rear light, reverse, left indicator, right indicator
    float4 cCabin;   // colour of the light lines, strength of the instrument light
    uint4 cPart;     // x: 0 body, 1 wheel, 2 steering wheel, 3 pointer of a dial; y: camera in the cabin; z: 0 BMW M4, 1 BMW M3 (E46), 2 Skyline GT-R, 3 Smart, 4 Lancer Evolution; w: 1 the car of another player
    float4 cWheel;   // blur by fast turning, glow of the hot disc
    uint4 cTex[4];
    float4 cRim;     // colour, metal
    float4 cRim2;    // rim: roughness, of its clear coat; roughness of the clear coat of the paint; light through the side windows
    float4 cCaliper;
    float4 cTips;    // exhaust: colour, roughness; below 0: burnt titanium
    float4 cKit;     // wider wings: front, rear, m; hood: 0 factory, 1 carbon fibre, 2 with vents, 3 painted with vents; 1: this is the hood
    float4 cKit2;    // wheels: z front, z rear, height; z where the end of the exhaust begins
    float4 cMirror[3]; // middle of the mirrors on the left, inside, on the right, in the car; w: 1 when there is one
    float4 cShell;   // colour of the frame (Smart), share of metal flakes
    float4 cNeon;    // colour of the light tubes; w: how far the loudspeakers swing now, 0..1
    float4 cHole[6]; // cut out of this piece for loudspeakers: middle, radius
};
uint carTexture(int k) { return cTex[k >> 2][k & 3]; }

struct CarVertex {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR; // light from outside (low), material, in the cabin, light from outside (high)
    float2 uv : TEXCOORD0;
    float2 bent : TEXCOORD1; // where the light mostly comes from
};
struct CarPixel {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float3 object : OBJECT;
    float3 shape : SHAPE; // normal of the model
    float3 bent : BENT;
    float4 data : DATA; // light from outside, cabin, uv
    nointerpolation uint material : MATERIAL;
    float4 now : NOW;
    float4 before : BEFORE;
};

// Dents: the cabin is stiff and gives way much less than the metal around it
// Wider wings: the metal around the wheels stands out in a soft bow
float flare(float3 p) {
    float3 q = p - float3(0, cKit2.z + 0.05, p.z < 0 ? cKit2.x : cKit2.y);
    float d = length(q.yz * float2(1, 0.92)), side = smoothstep(0.60, 0.80, abs(p.x)) * smoothstep(0.95, 0.72, p.y);
    return (p.z < 0 ? cKit.x : cKit.y) * side * smoothstep(0.66, 0.38, d) * (p.x < 0 ? -1 : 1);
}
bool flares(CarVertex v) { return cPart.x == 0 && cKit.x > 0 && v.colour.b <= 0.5 && abs(v.position.x) > 0.6; }
float3 flared(float3 p, float3 n) { // direction of the changed surface
    float e = 0.02, h = flare(p);
    float2 slope = float2(flare(p + float3(0, e, 0)) - h, flare(p + float3(0, 0, e)) - h) / e;
    return normalize(float3(n.x, n.y - n.x * slope.x, n.z - n.x * slope.y));
}
float3 dented(CarVertex v) {
    if (flares(v)) v.position.x += flare(v.position);
    if (uint(v.colour.g * 255 + 0.5) == M_CONE) v.position += octDecode(v.bent) * v.uv.x * cNeon.w; // a loudspeaker swings
    if (cPart.x != 0 || cPart.w || fDamage.x < 0.5) return v.position;
    return v.position + dentPush(v.position) * (v.colour.b > 0.5 ? 0.12 : 1);
}

CarPixel vs(CarVertex v) {
    CarPixel o;
    o.object = v.position;
    float3 place = dented(v);
    o.world = mul(cWorld, float4(place, 1)).xyz;
    o.shape = octDecode(v.normal);
    if (flares(v)) o.shape = flared(v.position, o.shape);
    o.normal = mul((float3x3)cWorld, o.shape);
    o.bent = uint(v.colour.g * 255 + 0.5) == M_CONE ? o.normal : mul((float3x3)cWorld, octDecode(v.bent));
    float open = sq(v.colour.r);
    if (cPart.x == 1) { // a turning wheel: its upper half is in the shade of the wing
        float3 up = mul((float3x3)cWorld, float3(0, v.position.yz));
        open = lerp(open, sq(v.colour.a), saturate(up.y / (length(v.position.yz) + 1e-5) * 0.5 + 0.5));
    }
    o.data = float4(open, v.colour.b, v.uv);
    o.material = uint(v.colour.g * 255 + 0.5);
    o.position = mul(vViewProj, float4(o.world, 1));
    o.now = mul(fViewProjPlain, float4(o.world, 1));
    o.before = mul(fPrevViewProj, float4(mul(cPrevWorld, float4(place, 1)).xyz, 1));
    return o;
}
float4 vsShadow(CarVertex v) : SV_Position { return mul(vViewProj, mul(cWorld, float4(dented(v), 1))); }

// Signs lie on the buttons like a print: beside the lines the button shows. Soft edges come from the noise and the anti-aliasing over time
float4 signOf(CarPixel i) { // from 2 on: the second picture, for what stands in the engine bay of the M4
    const bool second = i.data.z > 1.5;
    return gTex[carTexture(second ? C_SYMBOLS_2 : C_SYMBOLS)].Sample(sAnisoClamp, i.data.zw - float2(second ? 2 : 0, 0));
}
void clipSign(CarPixel i) {
    if (i.material == M_SYMBOL) clip(signOf(i).a - 0.03 - 0.94 * ditherNoise(i.position.xy));
    if (cHole[0].w > 0 && i.material != M_CONE && i.material != M_CHROME && i.material != M_RUBBER && i.material != M_NEON && i.material != M_ALU) // sheets and boards in front of a loudspeaker
        for (int k = 0; k < 6; k++) clip(cHole[k].w > 0 ? length(i.object - cHole[k].xyz) - cHole[k].w : 1);
}

// The normals of the dents come from the pixels: finer than the corners of the model
void bend(inout CarPixel i) {
    if (cPart.x != 0 || cPart.w || fDamage.x < 0.5 || i.data.y > 0.5) return;
    i.shape = dentNormal(i.object, normalize(i.shape));
    i.normal = mul((float3x3)cWorld, i.shape);
}

GBuffer psSurface(CarPixel i) {
    clipSign(i);
    bend(i);
    Surface s = defaultSurface();
    s.normal = normalize(i.normal);
    s.roughness = 0.5;
    s.kind = kForward;
    return pack(s, i.now, i.before);
}

// ---------------------------------------------------------------- materials
struct Finish {
    float3 albedo;
    float metal;
    float3 normal; // in the model
    float roughness;
    float specular;
    float coat, coatRoughness; // clear coat on top
    float flakes;
    float3 emission;
    float sheen; // cloth
};

struct Box { // texture lying on the model from three sides
    float3 p, dx, dy, weight;
};
Box boxOf(float3 p, float3 n) {
    Box b;
    b.p = p;
    b.dx = ddx(p);
    b.dy = ddy(p);
    float3 w = n * n;
    w = w * w;
    w = w * w;
    b.weight = w / (w.x + w.y + w.z);
    return b;
}
float4 boxSample(int t, Box b, float repeats) { // repeats per metre
    Texture2D<float4> x = gTex[carTexture(t)];
    return x.SampleGrad(sWrap, b.p.zy * repeats, b.dx.zy * repeats, b.dy.zy * repeats) * b.weight.x + x.SampleGrad(sWrap, b.p.xz * repeats, b.dx.xz * repeats, b.dy.xz * repeats) * b.weight.y +
           x.SampleGrad(sWrap, b.p.xy * repeats, b.dx.xy * repeats, b.dy.xy * repeats) * b.weight.z;
}
float3 boxNormal(int t, Box b, float3 n, float repeats, float strength) {
    Texture2D<float4> x = gTex[carTexture(t)];
    float2 a = x.SampleGrad(sWrap, b.p.zy * repeats, b.dx.zy * repeats, b.dy.zy * repeats).xy * 2 - 1;
    float2 c = x.SampleGrad(sWrap, b.p.xz * repeats, b.dx.xz * repeats, b.dy.xz * repeats).xy * 2 - 1;
    float2 d = x.SampleGrad(sWrap, b.p.xy * repeats, b.dx.xy * repeats, b.dy.xy * repeats).xy * 2 - 1;
    return normalize(n + (float3(0, a.y, a.x) * b.weight.x + float3(c.x, 0, c.y) * b.weight.y + float3(d.x, d.y, 0) * b.weight.z) * strength);
}

// albedo, metal | roughness, reflection, clear coat, its roughness
static const float4 kColour[M_COUNT] = {
    float4(0, 0, 0, 0),             // PAINT, see below
    float4(0.006, 0.006, 0.007, 0), // GLOSS
    float4(0.030, 0.031, 0.034, 0.35), // CARBON
    float4(0.018, 0.018, 0.019, 0), // PLASTIC
    float4(0.012, 0.012, 0.012, 0), // RUBBER
    float4(0.022, 0.022, 0.022, 0), // TYRE
    float4(0.075, 0.077, 0.082, 0.9), // RIM
    float4(0.42, 0.41, 0.40, 1),    // DISC
    float4(0.010, 0.045, 0.24, 0),  // CALIPER
    float4(0.16, 0.155, 0.15, 1),   // EXHAUST
    float4(0.80, 0.80, 0.81, 1),    // CHROME
    float4(0, 0, 0, 0),             // SEAT
    float4(0.016, 0.0155, 0.015, 0), // LEATHER
    float4(0.030, 0.030, 0.032, 0), // CLOTH
    float4(0.020, 0.020, 0.021, 0), // CARPET
    float4(0.016, 0.016, 0.017, 0), // TRIM
    float4(0.50, 0.50, 0.51, 1),    // ALU
    float4(0.020, 0.020, 0.022, 0), // BELT
    float4(0.030, 0.13, 0.36, 0),   // PIPING
    float4(0.62, 0.62, 0.62, 0),    // SYMBOL
    float4(0.50, 0.50, 0.51, 1),    // PEDAL
    float4(0.30, 0.30, 0.31, 0),    // AMBIENT
    float4(0.002, 0.002, 0.002, 0), // SCREEN_DIAL
    float4(0.002, 0.002, 0.002, 0), // SCREEN_MID
    float4(0.5, 0.5, 0.5, 0),       // BADGE
    float4(0.90, 0.92, 0.92, 1),    // MIRROR
    float4(0.70, 0.71, 0.72, 0),    // LED_DAY
    float4(0.45, 0.46, 0.50, 0),    // LED_LOW
    float4(0.45, 0.46, 0.50, 0),    // LED_HIGH
    float4(0.030, 0.031, 0.034, 0.2), // LAMP_INSIDE
    float4(0.26, 0.008, 0.008, 0),  // LAMP_REAR
    float4(0.12, 0.006, 0.006, 0),  // LAMP_THIRD
    float4(0.35, 0.20, 0.08, 0),    // LAMP_TURN
    float4(0.55, 0.55, 0.55, 0),    // LAMP_REVERSE
    float4(0.55, 0.55, 0.55, 0),    // LAMP_PLATE
    float4(0.22, 0.008, 0.008, 0),  // REFLECTOR
    float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0),
    float4(0.006, 0.006, 0.007, 0), // SHELL, see below
    float4(0.020, 0.021, 0.024, 0), // CONE
    float4(0.40, 0.40, 0.41, 0)};   // NEON
static const float4 kFinish[M_COUNT] = {
    float4(0.40, 0.5, 1, 0.045),  float4(0.10, 0.5, 1, 0.05),   float4(0.38, 0.5, 1, 0.05),  float4(0.62, 0.45, 0, 0), float4(0.75, 0.35, 0, 0), float4(0.88, 0.35, 0, 0),
    float4(0.34, 0.5, 0.8, 0.12), float4(0.30, 0.5, 0, 0),      float4(0.30, 0.5, 1, 0.12),  float4(0.24, 0.5, 0, 0),  float4(0.10, 0.5, 0, 0),  float4(0.46, 0.45, 0, 0),
    float4(0.48, 0.45, 0, 0),     float4(0.95, 0.25, 0, 0),     float4(0.97, 0.2, 0, 0),     float4(0.50, 0.45, 0, 0), float4(0.30, 0.5, 0, 0),  float4(0.70, 0.35, 0, 0),
    float4(0.55, 0.45, 0, 0),     float4(0.50, 0.45, 0, 0),     float4(0.36, 0.5, 0, 0),     float4(0.40, 0.5, 0, 0),     float4(0.30, 0.5, 0.35, 0.08), float4(0.30, 0.5, 0.35, 0.08), float4(0.35, 0.5, 1, 0.06),
    float4(0.02, 0.5, 0, 0),      float4(0.25, 0.5, 0, 0),      float4(0.05, 0.6, 1, 0.03),  float4(0.05, 0.6, 1, 0.03), float4(0.35, 0.5, 0, 0), float4(0.20, 0.5, 1, 0.05),
    float4(0.25, 0.5, 1, 0.08),   float4(0.25, 0.5, 1, 0.08),   float4(0.25, 0.5, 1, 0.06),  float4(0.25, 0.5, 1, 0.06), float4(0.20, 0.6, 1, 0.05), float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0), float4(0, 0, 0, 0),
    float4(0.30, 0.5, 1, 0.05),   float4(0.50, 0.5, 0.35, 0.25),  float4(0.20, 0.5, 1, 0.06)};

void tyreFinish(inout Finish f, float3 p, float3 n) {
    float r = length(p.yz);
    float3 around = float3(0, -p.z, p.y) / r, out_ = float3(0, p.y, p.z) / r;
    // The angle has a jump on one side: its derivatives are taken from the position
    float3 dx = ddx(p), dy = ddy(p);
    float angle = atan2(p.z, p.y) / (2 * PI), ax = (p.y * dx.z - p.z * dx.y) / (r * r * 2 * PI), ay = (p.y * dy.z - p.z * dy.y) / (r * r * 2 * PI);
    float tread = smoothstep(0.55, 0.75, abs(dot(n, out_)));
    float2 uv = float2(p.x / 0.27 + 0.5, angle * 16), gx = float2(dx.x / 0.27, ax * 16), gy = float2(dy.x / 0.27, ay * 16);
    float3 a = unpackNormal(gTex[carTexture(C_TYRE_N)].SampleGrad(sWrap, uv, gx, gy));
    float groove = gTex[carTexture(C_TYRE)].SampleGrad(sWrap, uv, gx, gy).r;
    float2 side = cPart.z == 6 ? float2(0.2950, 0.1950) : cPart.z == 0 ? float2(0.2455, 0.0856) : (cPart.z == 1 ? float2(0.2300, 0.0960) : (cPart.z == 2 ? float2(0.2340, 0.0890) : float2(0.2080, 0.0780))); // where the side wall begins, its height
    float rim = side.x, wall = side.y;
    float2 sv = float2(p.x > 0 ? angle : -angle, saturate((r - rim) / wall)), sx = float2(p.x > 0 ? ax : -ax, dot(dx.yz, p.yz) / r / wall), sy = float2(p.x > 0 ? ay : -ay, dot(dy.yz, p.yz) / r / wall);
    float3 b = unpackNormal(gTex[carTexture(C_TYRE_SIDE_N)].SampleGrad(sWrap, sv, sx, sy));
    float sharp = 1 - cWheel.x;
    float3 bumps = lerp((around * (p.x > 0 ? b.x : -b.x) - out_ * b.y) * 1.0, (float3(1, 0, 0) * a.x - around * a.y) * 1.0, tread) * sharp;
    f.normal = normalize(n + bumps);
    f.albedo *= lerp(1.0, lerp(0.75, groove * 1.1, sharp), tread);
    f.roughness = lerp(0.80, 0.93, tread);
}

Finish finishOf(CarPixel i, float3 n, float viewDistance) {
    uint m = i.material;
    float4 a = kColour[m], b = kFinish[m];
    Finish f;
    f.albedo = a.rgb;
    f.metal = a.w;
    f.normal = n;
    f.roughness = b.x;
    f.specular = b.y;
    f.coat = b.z;
    f.coatRoughness = b.w;
    f.flakes = 0;
    f.emission = 0;
    f.sheen = 0;
    float3 p = i.object;
    float2 uv = i.data.zw;
    Box box = boxOf(p, n);
    float close = 1 - smoothstep(3.0, 9.0, viewDistance);
    float vent = 0;
    if (cKit.w > 0.5 && cKit.z > 0.5 && m == M_PAINT && n.y > 0.35) { // another hood
        if (cKit.z < 2.5) m = M_CARBON, f.coat = 1, f.coatRoughness = cRim2.z, f.metal = 0, f.roughness = 0.42, f.specular = 0.5;
        if (cKit.z > 1.5) { // two fields of slots that lead the hot air away
            float2 q = float2(abs(p.x) - 0.33, p.z + 1.36);
            q.x += q.y * 0.18;
            float field = smoothstep(0.004, 0.0, abs(q.x) - 0.105 + max(abs(q.y) - 0.10, 0) * 0.4) * smoothstep(0.004, 0.0, abs(q.y) - 0.135);
            float t = frac((q.y + 0.135) / 0.054);
            vent = field * smoothstep(0.30, 0.36, t) * smoothstep(0.98, 0.92, t);
            float lip = field * smoothstep(0.0, 0.06, t) * smoothstep(0.34, 0.28, t);
            f.normal = normalize(n + lip * float3(0, 0, (t - 0.17) * 2.6));
        }
    }
    if (vent > 0.5) {
        f.albedo = 0.004;
        f.coat = 0;
        f.metal = 0;
        f.specular = 0.1;
        f.roughness = 0.9;
    } else if (m == M_PAINT) {
        f.albedo = cPaint.rgb;
        f.flakes = cPaint.w;
        f.roughness = cFlop.w;
        f.coatRoughness = cRim2.z;
    } else if (m == M_SHELL) {
        f.albedo = cShell.rgb;
        f.flakes = cShell.w;
        f.roughness = 0.38;
        f.coatRoughness = cRim2.z;
    } else if (m == M_CONE) { // pressed paper; the ring around it is rubber, the cap in the middle shines
        f.normal = boxNormal(C_GRAIN_N, box, n, 22, 0.5);
        if (uv.y > 0.5) f.albedo = 0.012, f.roughness = 0.25, f.coat = 1, f.coatRoughness = 0.06;
    } else if (m == M_NEON) {
        f.emission = cNeon.rgb * min(26, 3.0 / fExposure); // at night the eye would see only white
    } else if (m == M_RIM) {
        f.albedo = cRim.rgb;
        f.metal = cRim.w;
        f.roughness = cRim2.x;
        f.coatRoughness = cRim2.y;
    } else if (m == M_CALIPER) {
        f.albedo = cCaliper.rgb;
    } else if (m == M_EXHAUST) {
        f.albedo = cTips.rgb;
        f.roughness = abs(cTips.w);
        if (cTips.w < 0) { // the heat has coloured it: straw, violet, blue towards the end
            float t = saturate((p.z - cKit2.w) / 0.14);
            f.albedo = lerp(lerp(float3(0.42, 0.33, 0.22), float3(0.28, 0.13, 0.30), smoothstep(0.15, 0.55, t)), float3(0.10, 0.17, 0.33), smoothstep(0.50, 0.95, t));
        }
    } else if (m == M_CARBON) { // twill, 2 mm wide bundles under clear coat
        float3 c = boxSample(C_CARBON, box, 28).rgb;
        f.normal = boxNormal(C_CARBON_N, box, n, 28, 0.55);
        f.albedo = c * 1.9 + 0.004;
    } else if (m == M_SEAT || m == M_LEATHER || m == M_PIPING || m == M_AMBIENT) {
        if (m == M_SEAT) f.albedo = cSeat.rgb;
        f.normal = boxNormal(C_LEATHER_N, box, n, 7, m == M_AMBIENT ? 0 : 0.9);
        if (cPart.z != 0) f.roughness = 0.60, f.specular = 0.28; // worn soft leather of the older car
        if (m == M_AMBIENT) f.emission = cCabin.rgb * cCabin.w;
    } else if (m == M_TRIM || m == M_PLASTIC || m == M_BELT) {
        f.normal = boxNormal(C_GRAIN_N, box, n, m == M_BELT ? 30 : 9, 0.8);
        if (cPart.z != 0 && m == M_TRIM && i.data.y > 0.5) f.albedo = 0.013, f.roughness = 0.80, f.specular = 0.26; // soft matt foam of the older car
    } else if (m == M_CLOTH) {
        f.normal = boxNormal(C_CLOTH_N, box, n, 9, 0.8);
        f.sheen = 0.5;
    } else if (m == M_CARPET) {
        f.albedo *= 0.35 + 1.3 * boxSample(C_CARPET, box, 7).r / 0.06 * 0.5;
        f.normal = boxNormal(C_CARPET_N, box, n, 7, 1);
        f.sheen = 0.4;
    } else if (m == M_TYRE) {
        tyreFinish(f, p, n);
    } else if (m == M_DISC) { // turned metal: fine rings
        float r = length(p.yz);
        f.normal = normalize(n + float3(0, p.y, p.z) / r * sin(r * 5200) * 0.05 * close);
        float hole = 0;
        if (cPart.z == 0 && r > 0.1236 && r < 0.195 && cWheel.x < 0.5) { // drilled
            float ring = floor((r - 0.1236) / 0.0119), t = atan2(p.z, p.y) / (2 * PI) * 45 + ring * 0.35;
            float2 q = float2((frac(t) - 0.5) * 2 * PI * r / 45, frac((r - 0.1236) / 0.0119) * 0.0119 - 0.00595);
            hole = smoothstep(0.0040, 0.0030, length(q)) * close;
        }
        f.albedo *= 1 - 0.95 * hole;
        f.metal *= 1 - hole;
        f.emission = float3(1.0, 0.16, 0.02) * cWheel.y;
    } else if (m == M_BADGE) {
        float4 t = gTex[carTexture(C_BADGES)].Sample(sAnisoClamp, uv);
        f.albedo = lerp(kColour[M_GLOSS].rgb, t.rgb, t.a);
        bool plate = uv.y > 0.49;
        f.coat = plate ? 0.4 : 1;
        f.coatRoughness = plate ? 0.25 : 0.06;
        f.emission = plate ? t.rgb * cLights2.x * 0.0006 : 0;
    } else if (m == M_SCREEN_DIAL || m == M_SCREEN_MID) {
        uint t = carTexture(m == M_SCREEN_DIAL ? C_DIAL : C_MID);
        float3 print = t != 0 ? pow(gTex[t].Sample(sAnisoClamp, uv).rgb, 2.2) : 0.004;
        float shape = 1;
        if (cPart.z != 0 && m == M_SCREEN_DIAL) { // real dials of the older car: printed plastic, lit from above and from behind
            float3 v = normalize(fCamera - i.world), up = cPart.x == 3 ? float3(0, 1, 0) : normalize(mul((float3x3)cWorld, float3(0, 1, 0)));
            float3 g = normalize(i.normal), from = normalize(up * 0.8 + v * 0.7);
            shape = 0.12 + 0.95 * sq(saturate(dot(g, from))) + 0.5 * pow(saturate(dot(g, normalize(from + v))), 40);
            f.albedo = print * 0.7 + 0.004;
            f.roughness = 0.6, f.specular = 0.10, f.coat = 0;
            print += 0.0008 * shape;
        }
        if (t != 0) f.emission = print * shape * cSeat.w / fExposure; // drawn by CarScreens in display values; follows the eye like the light sensor of the real one
    } else if (m == M_SYMBOL) {
        float4 print = signOf(i);
        f.albedo = min(print.rgb / max(print.a, 0.12), 1) * 0.85; // around the letters the picture is black
        f.emission = f.albedo * float3(1, 0.93, 0.85) * cCabin.w * 0.08;
        if (cPart.z != 0 && all(fwidth(uv) < 1e-6)) f.emission = 0; // a thread: one colour, not a print that shines
        f.emission *= step(0.5, i.data.y); // nor a badge outside
    } else if (m == M_PEDAL) {
        float rubber = signOf(i).a;
        f.albedo = lerp(f.albedo, 0.014, rubber);
        f.metal = 1 - rubber;
        f.roughness = lerp(0.36, 0.85, rubber);
    } else if (m == M_LED_DAY) {
        float turn = cPart.z != 0 ? 0 : p.x < 0 ? cLights2.z : cLights2.w; // the older car has separate indicators
        f.emission = turn > 0 ? float3(1.0, 0.42, 0.03) * 55 * turn : (turn < 0 ? 0 : float3(0.92, 0.96, 1.0) * 60 * cLights.x);
    } else if (m == M_LED_LOW || m == M_LED_HIGH) {
        f.emission = float3(0.92, 0.96, 1.0) * (m == M_LED_LOW ? cLights.y : cLights.z);
    } else if (m == M_LAMP_REAR) {
        float turn = p.x < 0 ? cLights2.z : cLights2.w, low = cPart.z != 0 ? 0 : smoothstep(0.875, 0.865, p.y) * smoothstep(0.55, 0.60, abs(p.x));
        f.emission = float3(1.0, 0.022, 0.012) * (cLights2.x * 1.6 + cLights.w * 14);
        if (turn > 0) f.emission = lerp(f.emission, float3(1.0, 0.36, 0.02) * 22 * turn, low);
    } else if (m == M_LAMP_THIRD) {
        f.emission = float3(1.0, 0.022, 0.012) * cLights.w * 10;
    } else if (m == M_LAMP_TURN) {
        f.emission = float3(1.0, 0.42, 0.03) * 25 * max(p.x < 0 ? cLights2.z : cLights2.w, 0);
    } else if (m == M_LAMP_REVERSE) {
        f.emission = float3(1, 0.98, 0.94) * 25 * cLights2.y;
    } else if (m == M_LAMP_PLATE) {
        f.emission = float3(1, 0.98, 0.94) * 1.5 * cLights2.x;
    }
    return f;
}

// Little mirrors in the metallic paint: single ones glitter when the car is near
float3 glitter(float3 p, float3 n, float3 v, float3 l, float3 colour, float viewDistance) {
    float size = 0.0011;
    float3 q = floor(p / size);
    float a = hash31(q), b = hash31(q + 17.3), c = hash31(q + 41.7);
    float3 m = normalize(n + (float3(a, b, c) - 0.5) * 0.75);
    float s = pow(saturate(dot(m, normalize(v + l))), 900) * 60;
    return colour * s * step(0.5, hash31(q + 5.1)) * (1 - smoothstep(2.0, 6.0, viewDistance));
}

// Light that has already been thrown around in the cabin: half of it comes from the sunlit ground beside the car
float3 cabinLight() {
    float3 sky = skyIrradiance(float3(0, 1, 0)), ground = (sky + fSunColour * saturate(fSunDir.y)) * float3(0.25, 0.225, 0.185);
    return (sky * 0.30 + ground * 0.8) * 0.20;
}

// What the driver sees in a mirror. They are always turned as the driver needs them: the middle of the glass shows the road behind,
// the outer ones a little to the side, and these are curved, so that they show more
float3 behind(float3 p, float3 v, float x) {
    int k = x < -0.5 ? 0 : (x > 0.5 ? 2 : 1);
    float3 back = fCarAxisZ.xyz, up = fCarAxisY.xyz, right = fCarAxisX.xyz;
    float3x3 axes = float3x3(right, up, back);
    float3 glass = mul((float3x3)cWorld, cMirror[k].xyz) + float3(cWorld._m03, cWorld._m13, cWorld._m23);
    float3 aim = normalize(back + right * (k == 0 ? -0.20 : (k == 2 ? 0.26 : 0)) + up * (k == 1 ? 0.012 : -0.03)), n = normalize(normalize(fCamera - glass) + aim), r = reflect(-v, n);
    if (k != 1) r = normalize(aim + (r - aim) * 1.7);
    float3 q = mul(axes, r); // in the car
    float2 at = float2(-q.x / fMirrorX, q.y / fMirrorY) / max(q.z, 0.05);
    float4 seen = all(abs(at) < 0.995) && q.z > 0 ? gTex[fTexMirror].SampleLevel(sClamp, at * float2(0.5, -0.5) + 0.5, 0) : 0;
    float3 light = lerp(environment(r, 0.0), seen.rgb, saturate(seen.a));
    if (k == 1) { // through the rear window; around it the dark cabin
        float2 t = q.xy / max(q.z, 0.05) - float2(0, -0.035), e = abs(t) - float2(0.34 - 0.5 * max(t.y, 0), 0.125);
        light = lerp(light * 0.80, cabinLight() * 0.10, smoothstep(-0.006, 0.006, max(e.x, e.y)));
    }
    return light * 0.86;
}

struct CarOutput {
    float4 light : SV_Target0;
};

CarOutput ps(CarPixel i) {
    clipSign(i);
    bend(i);
    float2 uv = i.position.xy * fRenderSize.zw;
    float3 p = i.world, toEye = fCamera - p;
    float distance = length(toEye);
    float3 v = toEye / distance, shape = normalize(i.shape), g = normalize(i.normal);
    if (dot(g, v) < 0.0) g = normalize(g - v * (dot(g, v) - 0.01)); // at the silhouette the smooth normal looks away
    Finish f = finishOf(i, shape, distance);
    if (cPart.x == 0 && !cPart.w && fDamage.x > 0.5 && i.data.y < 0.5) {
        if (i.material == M_PAINT || i.material == M_GLOSS || i.material == M_CARBON) { // the paint is off
            float bare = scratched(i.object), metal = smoothstep(0.55, 1, bare) * (i.material == M_PAINT ? 1.0 : 0.0);
            f.albedo = lerp(f.albedo, lerp(float3(0.20, 0.20, 0.19), float3(0.42, 0.41, 0.40), metal), bare * (i.material == M_PAINT ? 1.0 : 0.35));
            f.metal = lerp(f.metal, metal, bare);
            f.roughness = lerp(f.roughness, 0.55, bare);
            f.flakes *= 1 - bare;
            f.coat *= 1 - bare;
        }
        if ((i.object.z < 0 && i.object.y > 0.55 && lampBroken(i.object.x < 0 ? 0 : 1)) || (i.object.z > 1.0 && lampBroken(i.object.x < 0 ? 2 : 3))) {
            f.emission = 0;
            if (i.material == M_LAMP_REAR || i.material == M_LED_DAY) f.albedo *= 0.35, f.roughness = 0.5, f.coat = 0;
        }
    }
    float3 n = normalize(mul((float3x3)cWorld, f.normal));
    if (dot(n, v) < 0.02) n = normalize(n + v * (0.02 - dot(n, v)));
    f.roughness = filteredRoughness(n, f.roughness);
    f.coatRoughness = filteredRoughness(g, f.coatRoughness);
    float nv = saturate(dot(n, v)) + 1e-3, gv = saturate(dot(g, v)) + 1e-3;
    bool cabin = i.data.y > 0.5;

    // How much light comes in from outside, and from where
    float open = saturate(i.data.x) * roomShare(p), screen = gTex[fTexAmbient].Load(int3(i.position.xy, 0)).r;
    float3 bent = normalize(i.bent);
    float ao = open * lerp(1, screen, 0.6), cone = sqrt(saturate(1 - open));

    float2 noise = ditherNoise2(i.position.xy);
    float shadow = sunShadow(p, g, noise) * cloudShadow(p);
    float3 sun = fSunColour * shadow * (cabin ? float3(0.34, 0.36, 0.35) : 1); // glass, and an eye that is used to the dark cabin
    float3 up = float3(0, 1, 0);
    float3 room = cabinLight() + cCabin.rgb * cCabin.w * 0.02;
    float3 irradiance = (cabin ? skyIrradiance(bent) * ao : skyIrradiance(n) * min(ao, 1)) + (cabin ? room * lerp(1, screen, 0.8) : 0);

    irradiance += PI * roomGlow(p, n) * lerp(1, screen, 0.8) * (cabin ? 0.35 : saturate(i.data.x + 0.15));

    float3 light = 0;
    // ---- base
    float3 base = f.albedo, f0 = lerp(0.08 * f.specular, base, f.metal), diffuse = base * (1 - f.metal);
    if (f.flakes > 0) { // aluminium flakes in the paint: bright from above, darker and shifted in colour at flat angles
        float face = pow(nv, 1.4);
        f0 = lerp(cFlop.rgb, base * 1.25, face) * f.flakes;
        diffuse = base * (1 - f.flakes * 0.75);
    }
    float3 r = reflect(-v, n);
    r = normalize(lerp(r, n, f.roughness * f.roughness * 0.6));
    float wide = 0.10 + f.roughness * 0.5;
    float seen = smoothstep(cone - wide, cone + wide * 0.6, dot(r, bent)) * lerp(1, screen, 0.5);
    float3 hidden = cabin ? room / PI : skyIrradiance(-up) / PI * 0.35;
    float3 mirror = lerp(hidden, environment(r, f.roughness), seen) + roomMirror(p, r, f.roughness) * lerp(1, screen, 0.7) * (cabin ? 0.3 : 1);
    float nl = saturate(dot(n, fSunDir));
    float3 h = normalize(v + fSunDir);
    light += irradiance / PI * diffuse * multiBounce(1, diffuse);
    light += mirror * environmentBrdf(f0, nv, f.roughness);
    if (nl > 0) {
        light += sun * (diffuse * burley(nv, nl, saturate(dot(v, h)), f.roughness) * nl + sunSpecular(f0, f.roughness, n, v, fSunDir, fSunSize));
        if (f.flakes > 0) light += sun * nl * glitter(i.object, n, v, fSunDir, f0, distance);
    }
    if (f.sheen > 0) light += (irradiance / PI + sun * nl * 0.3) * f.sheen * 0.04 * pow(saturate(1 - nv), 3); // nv may be a little over 1: below 0 the power is not a number and sparkles white
    // ---- lamps of the street
    LampList lamps = lampsNear(p);
    [loop] for (uint k = 0; k < lamps.count; k++) {
        Lamp q = lampOf(lamps, k);
        float3 d = q.position - p;
        float r2 = dot(d, d);
        if (r2 < q.range * q.range) {
            float3 l = d / sqrt(r2);
            float window = sq(saturate(1 - sq(r2 / (q.range * q.range)))), spot = smoothstep(q.cone, q.cone + q.softness, dot(-l, q.direction)), c = saturate(dot(n, l));
            float way = cabin ? smoothstep(cone - 0.25, cone + 0.25, dot(l, bent)) * 0.75 : 1;
            float3 e = q.colour * window * spot * way / max(r2, 0.02);
            light += e * (diffuse / PI * c + lightSpecular(f0, f.roughness, n, v, l) * c + (f.coat > 0 ? f.coat * lightSpecular(0.04, 0.10, g, v, l) * saturate(dot(g, l)) : 0));
        }
    }
    light += f.emission * (i.material == M_LED_LOW || i.material == M_LED_HIGH ? 4 + 900 * pow(saturate(dot(v, -normalize(mul((float3x3)cWorld, float3(0, 0.02, 1))))), 60) : 1);
    if (i.material == M_MIRROR && fTexMirror != 0xFFFFFFFF && !cPart.w) light = behind(p, v, i.object.x);
    light = max(light, 0); // also catches what is not a number
    // ---- clear coat
    if (f.coat > 0) {
        float fresnelCoat = (0.04 + 0.96 * pow5(saturate(1 - gv))) * f.coat;
        float3 c = reflect(-v, g);
        float seenCoat = smoothstep(cone - 0.14, cone + 0.08, dot(c, bent)) * lerp(1, screen, 0.35);
        float3 coat = (lerp(hidden, environment(c, f.coatRoughness), seenCoat) + roomMirror(p, c, f.coatRoughness) * lerp(1, screen, 0.7) * (cabin ? 0.3 : 1)) * fresnelCoat;
        if (dot(g, fSunDir) > 0) coat += sun * sunSpecular(0.04, f.coatRoughness, g, v, fSunDir, fSunSize) * f.coat;
        light = light * (1 - fresnelCoat) + coat;
    }
    CarOutput o;
    o.light = float4(min(throughAir(light * fExposure, uv, distance), 30000), 1);
    return o;
}

// ---------------------------------------------------------------- windows and lamp covers
struct GlassOutput {
    float4 light : SV_Target0;
    float4 through : SV_Target1;
};
GlassOutput psGlass(CarPixel i) {
    float2 uv = i.position.xy * fRenderSize.zw;
    float3 p = i.world, toEye = fCamera - p;
    float distance = length(toEye);
    uint m = i.material;
    float crack = 0;
    if (fDamage.x > 0.5 && !cPart.w) {
        if (m == M_WINDSCREEN || m == M_WINDOW) {
            uint pane = m == M_WINDSCREEN ? 0 : (i.object.z > 0.5 && abs(i.shape.x) < 0.60 ? 1 : (i.object.x < 0 ? 2 : 3)), state = glassState(pane);
            if (state) crack = paneCracks(pane, i.object, cPart.z);
            if (state == 2) { // fallen out, a few splinters stick in the frame
                float edge = 0.5 + 0.5 * sin(i.object.z * 31 + i.object.x * 23) * sin(i.object.z * 13 - i.object.y * 17);
                clip((pane < 2 ? 0.5 : 0.985) + 0.06 * edge - (pane < 2 ? 1.0 : i.object.y));
            }
        } else if ((m == M_HEADGLASS && i.object.z < -0.8 && lampBroken(i.object.x < 0 ? 0 : 1)) || (m == M_REARGLASS && lampBroken(i.object.x < 0 ? 2 : 3))) {
            float2 q = i.object.xy * 26 + i.object.z * 9;
            clip(sin(q.x + sin(q.y * 1.7)) * sin(q.y * 1.3 + sin(q.x * 0.8)) - 0.05); // holes in the cover
            crack = 0.15;
        }
        bend(i);
    }
    float3 v = toEye / distance, g = normalize(i.normal);
    float gv = saturate(dot(g, v)) + 1e-3;
    float single = 0.04 + 0.96 * pow5(1 - gv), mirrored = 2 * single / (1 + single); // both faces of the sheet
    float3 tint = m == M_WINDSCREEN ? float3(0.80, 0.87, 0.82) : (m == M_WINDOW ? float3(0.68, 0.75, 0.70) : (m == M_HEADGLASS ? 0.94 : (cPart.z >= 4 ? 0.90 : float3(0.30, 0.07, 0.07))));
    if (m == M_WINDOW) tint *= cRim2.w;
    float inside = sqrt(1 - sq(1 - gv * gv > 0 ? sqrt(1 - gv * gv) / 1.52 : 0)); // cosine in the glass
    float3 through = pow(tint, 1 / max(inside, 0.3) * 0.8) * (1 - mirrored);
    float3 r = reflect(-v, g), light;
    float3 up = float3(0, 1, 0);
    if (i.data.y > 0.5) { // seen from the cabin: only the dark cabin is mirrored
        light = cabinLight() * 0.4 / PI * mirrored;
    } else {
        light = (environment(r, 0.0) * roomShare(p) + roomMirror(p, r, 0.02)) * mirrored;
        float shadow = sunShadow(p, g, ditherNoise2(i.position.xy)) * cloudShadow(p);
        light += fSunColour * shadow * sunSpecular(0.05, 0.03, g, v, fSunDir, fSunSize);
    }
    if (crack > 0) { // broken edges scatter the light
        light = lerp(light, (skyIrradiance(g) + fSunColour * saturate(dot(g, fSunDir)) * 0.6) / PI * 0.55 * (i.data.y > 0.5 ? 0.7 : 1), crack * 0.85);
        through *= 1 - crack * 0.8;
    }
    float4 air = airTo(uv, distance);
    GlassOutput o;
    o.light = float4(min(light * fExposure * air.a, 30000), 1);
    o.through = float4(through, 1);
    return o;
}

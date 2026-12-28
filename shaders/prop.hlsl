// Street furniture, signs with names, and the cars of other people
#include "envlight.hlsli"
#include "damage.hlsli"

struct PropDraw { // must match struct DrawConstants in src/world/PropSystem.cpp
    uint lists, objects, first, squares; // buffers; places in the lists of this frame
    uint signs, letters, table, flags;   // textures; materials of the cars; 1: a car
    float3 offset;                       // of a square, for the boards that belong to it
    float signalTime;
    float3 wheels; // front axle z, rear axle z, height
    float side;
};
ConstantBuffer<PropDraw> prop : register(b0);

// Materials, the numbers of tools/build_props.py
static const uint kSteel = 0, kPaint = 1, kConcrete = 2, kWood = 3, kPane = 4, kLamp = 5, kSignal = 6, kSign = 7, kSpeed = 8, kCurve = 9, kFan = 10, kAbsorber = 11, kDarkGlass = 12, kBoard = 13,
                  kLitBoard = 14, kLed = 15, kOwn = 16, kBlade = 17, kBar = 18, kLane = 19, kCar = 64;
// Kinds of tools/build_traffic.py
static const uint kCarPaint = 0, kCarSolid = 1, kCarTextured = 2, kCarGlass = 3, kCarLens = 4, kCarPlate = 5, kCarLamp = 6;

struct VertexIn {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 colour : COLOR; // props: paint; cars: light that reaches the place, number of the wheel
    float2 uv0 : TEXCOORD0;
    float2 uv1 : TEXCOORD1; // material, one more number
};
struct PropVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float3 colour : COLOR;
    float4 uv : TEXCOORD0;                     // uv, one more number, height above the foot
    nointerpolation uint material : MATERIAL;
    nointerpolation float4 own : OWN;          // numbers of the object: colour of a car, speed on a sign ...
    nointerpolation float random : RANDOM;
    float4 now : NOW;
    float4 before : BEFORE;
    nointerpolation float lamps : LAMPS; // bits: head, tail, brake, left, right
    float side : SIDE;                   // place across the car
    float4 object : OBJECT;              // place in the model; 1: the player's car, which has dents
    float along : ALONG;                 // metres behind the rear axle; negative: before the front axle; 0 between them
};

struct Thing {
    float4 r0, r1, r2, own; // rows of the matrix
    float3 place;           // of its square
    float4 b0, b1, b2, state; // moving cars: rows of the last frame; turn of the wheels, steering, lamps, steering wheel
    float mine;                  // 1: the player's car
    float4 doors, hinges, hood; // open 0..1: front left, front right, rear left, rear right; how far out and where the doors turn; hood: open, height, place, w: the boot is open
    float4 boot; // its hinge: height or how far out, place, angle, 1: at the side
    float4 travel, centre, axis; // movement of the wheels against the body; the steering wheel
};
Thing loadThing(uint number) {
    ByteAddressBuffer lists = gBuffers[prop.lists], all = gBuffers[prop.objects];
    uint e = lists.Load(prop.first + number * 4), at = (e & 0xFFFFF) * 64;
    Thing t;
    t.r0 = asfloat(all.Load4(at));
    t.r1 = asfloat(all.Load4(at + 16));
    t.r2 = asfloat(all.Load4(at + 32));
    t.own = asfloat(all.Load4(at + 48));
    t.place = asfloat(lists.Load3(prop.squares + (e >> 20) * 16));
    t.b0 = t.b1 = t.b2 = t.state = t.travel = t.centre = t.axis = 0;
    t.mine = 0;
    t.doors = t.hinges = t.hood = t.boot = 0;
    if (prop.flags & 2) {
        t.b0 = asfloat(all.Load4(at + 64));
        t.b1 = asfloat(all.Load4(at + 80));
        t.b2 = asfloat(all.Load4(at + 96));
        t.state = asfloat(all.Load4(at + 112));
        t.travel = asfloat(all.Load4(at + 128));
        t.centre = asfloat(all.Load4(at + 144));
        t.axis = asfloat(all.Load4(at + 160));
        t.mine = asfloat(all.Load(at + 176));
        t.doors = asfloat(all.Load4(at + 192));
        t.hinges = asfloat(all.Load4(at + 208));
        t.hood = asfloat(all.Load4(at + 224));
        t.boot = asfloat(all.Load4(at + 240));
    }
    return t;
}
float3 rotated(Thing t, float3 v) { return float3(dot(t.r0.xyz, v), dot(t.r1.xyz, v), dot(t.r2.xyz, v)); }
float randomOf(Thing t) { return (prop.flags & 2) ? t.own.w : frac(sin(dot(float2(t.r0.w, t.r2.w), float2(12.9898, 78.233))) * 43758.547); }

// Wheels of a car: turned around the axle, the front ones also to the side
float3 around(float3 v, float3 axis, float a) { return v * cos(a) + cross(axis, v) * sin(a) + axis * (dot(axis, v) * (1 - cos(a))); }
// Doors and hood: numbers and angles of tools/traffic_lids.py. 12: parts that show only when something is open
bool ofBody(float number) { int w = int(number * 255 + 0.5); return w == 0 || w > 5; }
float openShare(Thing t, float3 p) {
    float cabin = max(max(t.doors.x, t.doors.y), max(t.doors.z, t.doors.w));
    return p.z < t.hood.z ? t.hood.x : (p.z > t.boot.y - (t.boot.w > 0.5 ? 0.8f : 0.05f) ? t.hood.w : max(cabin, t.hood.w * 0.5f));
}
void turnLid(inout float3 p, inout float3 n, float number, Thing t) {
    int w = int(number * 255 + 0.5);
    if (w < 6) return;
    if (w == 12) {
        if (t.hood.x + t.hood.w + dot(t.doors, 1) <= 0) p = float3(0, 0.6, 0);
        return;
    }
    if (w == 8) {
        float3 c = float3(0, t.hood.y, t.hood.z);
        float a = t.hood.x * t.hood.x * (3 - 2 * t.hood.x) * 0.95;
        p = around(p - c, float3(1, 0, 0), a) + c;
        n = around(n, float3(1, 0, 0), a);
        return;
    }
    if (w == 11 || w == 13) {
        float a = t.hood.w * t.hood.w * (3 - 2 * t.hood.w) * t.boot.z, side = w == 13 ? -1.0f : 1.0f;
        bool door = t.boot.w > 0.5;
        float3 c = door ? float3(t.boot.x * side, 0, t.boot.y) : float3(0, t.boot.x, t.boot.y), axis = door ? float3(0, 1, 0) : float3(1, 0, 0);
        a *= door ? side : 1.0f;
        p = around(p - c, axis, a) + c;
        n = around(n, axis, a);
        return;
    }
    bool left = w == 6 || w == 9, rear = w > 8;
    float v = rear ? (left ? t.doors.z : t.doors.w) : (left ? t.doors.x : t.doors.y), a = v * v * (3 - 2 * v) * (rear ? 1.02 : 1.10) * (left ? -1 : 1);
    float2 h = rear ? t.hinges.zw : t.hinges.xy;
    float3 c = float3(left ? -h.x : h.x, 0, h.y);
    p = around(p - c, float3(0, 1, 0), a) + c;
    n = around(n, float3(0, 1, 0), a);
}
void turnWheel(inout float3 p, inout float3 n, float number, float random, Thing t) {
    int w = int(number * 255 + 0.5);
    if (w == 0 || w > 5) return;
    if (w == 5) { // the steering wheel
        if (dot(t.axis.xyz, t.axis.xyz) > 0.5) {
            p = around(p - t.centre.xyz, t.axis.xyz, -t.state.w) + t.centre.xyz;
            n = around(n, t.axis.xyz, -t.state.w);
        }
        return;
    }
    float3 c = float3((w & 1) ? -prop.side : prop.side, prop.wheels.z, w < 3 ? prop.wheels.x : prop.wheels.y);
    float spin = random * 6.2831853 + float(w) * 1.7, steer = w < 3 && frac(random * 7.3) > 0.55 ? (frac(random * 31.7) - 0.5) * 0.7 : 0;
    if (prop.flags & 2) {
        spin = t.state.x;
        steer = w < 3 ? t.state.y : 0;
    }
    float cs = cos(spin), sn = sin(spin), ct = cos(steer), st = -sin(steer); // steer: positive to the right, the car looks to -z
    float3 q = p - c;
    q.yz = float2(q.y * cs - q.z * sn, q.y * sn + q.z * cs);
    n.yz = float2(n.y * cs - n.z * sn, n.y * sn + n.z * cs);
    q.xz = float2(q.x * ct + q.z * st, -q.x * st + q.z * ct);
    n.xz = float2(n.x * ct + n.z * st, -n.x * st + n.z * ct);
    p = q + c;
    p.y += w == 1 ? t.travel.x : (w == 2 ? t.travel.y : (w == 3 ? t.travel.z : t.travel.w));
}

void turnBlades(inout float3 p, inout float3 n, float random) { // of a wind turbine, around the hub 78 m above the ground
    float a = -fTime * (1.1 + 0.3 * random) - random * 6.2831853, cs = cos(a), sn = sin(a);
    p.y -= 78;
    p.xy = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
    n.xy = float2(n.x * cs - n.y * sn, n.x * sn + n.y * cs);
    p.y += 78;
}

// The bar of a toll station: as long as the lane needs, and it opens for the car of the player. own: length, middle of the lane
void turnBar(inout float3 p, inout float3 n, Thing t) {
    float3 car = fCarPos.xyz - (float3(t.r0.w, t.r1.w, t.r2.w) + t.place);
    float2 at = float2(dot(car, float3(t.r0.x, t.r1.x, t.r2.x)), dot(car, float3(t.r0.z, t.r1.z, t.r2.z))); // cars come from +z
    float near = saturate(3.2 - abs(at.x - t.own.y)) * smoothstep(13.0, 6.5, at.y) * smoothstep(-7.0, -4.0, at.y) * (fCarPos.w > 0.5 ? 1.0 : 0.0) * (abs(car.y) < 4 ? 1.0 : 0.0);
    float a = near * 1.46, cs = cos(a), sn = sin(a);
    float2 q = float2(p.x * t.own.x, p.y - 0.92);
    p.xy = float2(q.x * cs - q.y * sn, q.x * sn + q.y * cs + 0.92);
    n.xy = float2(n.x * cs - n.y * sn, n.x * sn + n.y * cs);
}

PropVertex finish(float3 world, float3 normal, VertexIn i, float4 own, float random, float height) {
    PropVertex v;
    v.world = world;
    v.normal = normal;
    v.colour = i.colour.rgb * i.colour.rgb;
    v.uv = float4(i.uv0, i.uv1.y, height);
    v.material = uint(i.uv1.x + 0.5);
    v.own = own;
    v.random = random;
    v.position = mul(vViewProj, float4(world, 1));
    v.now = mul(fViewProjPlain, float4(world, 1));
    v.before = mul(vPrevViewProj, float4(world, 1));
    v.lamps = 0;
    v.side = 0;
    v.along = 0;
    v.object = 0;
    return v;
}
// The cabin gives way less than the metal around it
float insideShare(float3 p) { return lerp(1, 0.15, smoothstep(0.80, 0.62, abs(p.x)) * smoothstep(prop.wheels.x + 0.55, prop.wheels.x + 0.85, p.z) * smoothstep(prop.wheels.y + 0.35, prop.wheels.y, p.z)); }

PropVertex vs(VertexIn i, uint number : SV_InstanceID) {
    Thing t = loadThing(number);
    float3 p = i.position, n = octDecode(i.normal);
    float random = randomOf(t);
    if (prop.flags & 1) turnWheel(p, n, i.colour.a, random, t);
    bool dents = t.mine > 0.5 && fDamage.x > 0.5 && ofBody(i.colour.a); // not the wheels
    if (dents) p += dentPush(p) * insideShare(p);
    if (prop.flags & 1) turnLid(p, n, i.colour.a, t);
    if (i.uv1.x > 16.5 && i.uv1.x < 17.5) turnBlades(p, n, random);
    if (i.uv1.x > 17.5 && i.uv1.x < 18.5) turnBar(p, n, t);
    PropVertex v = finish(float3(dot(t.r0, float4(p, 1)), dot(t.r1, float4(p, 1)), dot(t.r2, float4(p, 1))) + t.place, normalize(rotated(t, n)), i, t.own, random, i.position.y);
    if (prop.flags & 2) {
        v.before = mul(vPrevViewProj, float4(dot(t.b0, float4(p, 1)), dot(t.b1, float4(p, 1)), dot(t.b2, float4(p, 1)), 1));
        v.lamps = t.state.z;
        uint part = uint(i.colour.a * 255 + 0.5);
        if (part == 12 || ((part == 11 || part == 13) && octDecode(i.normal).z < 0.02f)) v.lamps += 64; // what lies behind a lid is no lamp
        v.object = float4(i.position, dents ? 1 : 0);
    }
    if (prop.flags & 1) {
        v.colour.r = lerp(v.colour.r, v.colour.g, openShare(t, i.position));
        v.side = i.position.x;
        v.along = max(i.position.z - prop.wheels.y, 0) + min(i.position.z - prop.wheels.x, 0);
    }
    return v;
}
PropVertex vsFixed(VertexIn i) { return finish(i.position + prop.offset, octDecode(i.normal), i, 0, 0.5, 2); }

float4 vsShadow(VertexIn i, uint number : SV_InstanceID) : SV_Position {
    Thing t = loadThing(number);
    float3 q = i.position, n = 0;
    if (i.uv1.x > 16.5 && i.uv1.x < 17.5) turnBlades(q, n, randomOf(t));
    if (i.uv1.x > 17.5 && i.uv1.x < 18.5) turnBar(q, n, t);
    if (t.mine > 0.5 && fDamage.x > 0.5 && ofBody(i.colour.a)) q += dentPush(q) * insideShare(q);
    if (prop.flags & 1) turnLid(q, n, i.colour.a, t);
    float4 p = float4(q, 1);
    return mul(vViewProj, float4(float3(dot(t.r0, p), dot(t.r1, p), dot(t.r2, p)) + t.place, 1));
}
float4 vsFixedShadow(VertexIn i) : SV_Position { return mul(vViewProj, float4(i.position + prop.offset, 1)); }

// ---------------------------------------------------------------- materials
struct CarMaterial {
    uint kind, lamp, colour, normal, surface;
    float3 paint;
    float roughness, metal;
};
CarMaterial carMaterial(uint number) {
    ByteAddressBuffer b = gBuffers[prop.lists];
    uint at = prop.table + number * 48;
    uint4 a = b.Load4(at), c = b.Load4(at + 16);
    uint2 d = b.Load2(at + 32);
    CarMaterial m;
    m.kind = a.x;
    m.lamp = a.y;
    m.colour = a.z;
    m.normal = a.w;
    m.surface = c.x;
    m.paint = asfloat(c.yzw);
    m.roughness = asfloat(d.x);
    m.metal = asfloat(d.y);
    return m;
}

float3 signPicture(float2 uv, uint cell) { // one of the 8 x 8 pictures
    float2 q = (float2(cell % 8, cell / 8) + clamp(uv, 0.004, 0.996)) / 8;
    return gTex[prop.signs].SampleGrad(sAnisoClamp, q, ddx(uv) / 8, ddy(uv) / 8).rgb;
}

// Foil of tiny glass balls or prisms: sends the light of the headlamps back to where it comes from
float3 backToDriver(float3 p, float3 n, float3 colour, float strength) {
    float3 light = 0;
    [unroll] for (int k = 0; k < 2; k++) {
        float3 l, e = headLight(k, p, l);
        float cosine = dot(l, normalize(fCamera - p)), angle = acos(clamp(cosine, -1, 1)) * 57.3;
        light += e * saturate(dot(n, l) * 3) * strength / (1 + sq(angle / 1.1));
    }
    return light * colour;
}

// State of a traffic light: 0 red, 1 yellow, 2 green
uint signalNow(float way) {
    float t = fmod(prop.signalTime + (way > 0.5 ? 0.0 : 20.0), 40.0);
    return t < 16 ? 2 : (t < 19 ? 1 : 0);
}

Surface propSurface(PropVertex i) {
    Surface s = defaultSurface();
    float3 n = normalize(i.normal), local = i.world + fOrigin;
    float2 uv = i.uv.xy;
    float pixel = max(length(ddx(uv)), length(ddy(uv))), height = i.uv.w, number = i.uv.z;
    uint m = i.material;
    float noise = valueNoise(float2(local.x + local.z, local.y) * 5.0 + i.random * 50), fine = valueNoise(float2(local.x - local.z, local.y * 0.6) * 38.0);
    float foot = saturate(1 - height / 0.45) * (0.35 + 0.65 * noise); // splashes of dirt
    s.normal = n;
    s.albedo = i.colour;
    if (m == kSteel) { // galvanised
        s.albedo *= 0.62 + 0.30 * noise + 0.16 * fine;
        s.roughness = 0.42 + 0.22 * fine;
        s.metal = 0.45;
        s.albedo = lerp(s.albedo, float3(0.16, 0.075, 0.035), saturate(foot * 1.4 - 0.75) * 0.8); // rust at the foot
    } else if (m == kConcrete) {
        s.albedo *= 0.75 + 0.35 * noise + 0.12 * fine;
        s.roughness = 0.9;
    } else if (m == kWood) {
        float grain = valueNoise(float2(uv.x * 3.0, uv.y * 160.0) + i.random * 40);
        s.albedo *= 0.55 + 0.75 * grain * (0.6 + 0.4 * noise);
        s.albedo = lerp(s.albedo, float3(0.22, 0.19, 0.16) * (0.7 + 0.5 * grain), 0.35 * noise * i.random * 1.6); // grey from the sun
        s.roughness = 0.62;
    } else if (m == kLamp) {
        s.roughness = 0.22;
        s.emission = fNight * (number > 0.5 ? float3(2.4, 1.1, 0.35) * 0.25 : float3(1.0, 0.80, 0.55) * 26.0);
        if (number > 1.5) s.emission = fNight * float3(1, 0.93, 0.78) * 400 * smoothstep(0.93, 0.965, frac(fTime / 6 + i.random)); // lighthouse
    } else if (m == kSignal) {
        uint k = uint(number + 0.5);
        float3 light = k == 0 ? float3(1.0, 0.035, 0.015) : (k == 1 ? float3(1.0, 0.42, 0.012) : float3(0.03, 1.0, 0.45));
        s.albedo = light * 0.045 + 0.004;
        s.roughness = 0.16;
        float2 cells = frac(uv * float2(46, 62)) - 0.5; // single diodes
        float dots = lerp(0.55 + 0.9 * smoothstep(0.42, 0.12, length(cells)), 0.92, saturate(pixel * 70 - 0.2));
        if (signalNow(i.own.x) == k) s.emission = light * lerp(15.0, 3.0, fNight) * dots * saturate(dot(n, normalize(fCamera - i.world)) * 1.6 + 0.1);
    } else if (m == kSign || m == kSpeed || m == kCurve) {
        uint cell = m == kSign ? uint(number + 0.5) : (m == kSpeed ? 16 + uint(clamp(i.own.x / 10 - 0.5, 0.0, 12.0)) : (i.own.x > 0 ? 1 : 2));
        float3 c = signPicture(uv, cell);
        s.emission = backToDriver(i.world, n, c, 60);
        if (cell == 12 || cell == 13) s.emission = c * fNight * 0.35; // poster with light behind it
        s.albedo = lerp(c, luminance(c), 0.10 * i.random) * 0.88;
        s.albedo = lerp(s.albedo, float3(0.26, 0.23, 0.19), 0.10 * noise);
        s.roughness = 0.38;
    } else if (m == kBoard) {
        s.emission = backToDriver(i.world, n, s.albedo, 60);
        s.albedo *= 0.92 + 0.10 * noise;
        s.roughness = 0.38;
    } else if (m == kLitBoard) {
        s.roughness = 0.30;
        s.emission = s.albedo * fNight * 0.30;
    } else if (m == kLed) {
        float2 cells = frac(uv * 55) - 0.5;
        float dots = lerp(smoothstep(0.40, 0.18, length(cells)), 0.38, saturate(pixel * 60 - 0.2));
        s.emission = i.colour * dots * lerp(9.0, 2.2, fNight);
        s.albedo = 0.02;
        s.roughness = 0.3;
    } else if (m == kLane) { // green arrow: open, red cross: closed
        float2 q = uv * 2 - 1, c = abs(float2(q.x + q.y, q.x - q.y)) * 0.7071;
        float cross_ = max(min(c.x, c.y) - 0.13, max(c.x, c.y) - 0.92), arrow = min(max(abs(q.x) - 0.13, abs(q.y + 0.1) - 0.65), max(abs(abs(q.x) + q.y - 0.72) * 0.7071 - 0.14, 0.02 - q.y));
        bool closed = i.own.x > 0.5;
        float shape = saturate(0.5 - (closed ? cross_ : arrow) / max(pixel * 2, 0.01)), dots = lerp(smoothstep(0.46, 0.20, length(frac(uv * 24) - 0.5)), 0.42, saturate(pixel * 36 - 0.2));
        s.emission = (closed ? float3(1.0, 0.03, 0.015) : float3(0.03, 1.0, 0.25)) * shape * dots * lerp(16.0, 3.0, fNight);
        s.albedo = 0.015;
        s.roughness = 0.35;
    } else if (m == kDarkGlass) {
        s.roughness = 0.06;
        s.specular = 0.6;
    } else if (m == kAbsorber) { // collector of a water heater: dark fins below glass
        float stripe = abs(frac(uv.x * 8) - 0.5) * 2, k = smoothstep(0.90, 0.96, stripe) * saturate(1 - pixel * 22);
        s.albedo = lerp(float3(0.010, 0.014, 0.030), 0.10, k);
        s.roughness = 0.05;
        s.glint = true;
    } else if (m == kFan) { // grille of an air conditioner
        float2 q = float2(uv.x * 0.79, uv.y * 0.55), c = q - float2(0.285, 0.275);
        float r = length(c), w = max(pixel * 0.6, 1e-4);
        float rings = saturate((0.0022 - abs(frac(r / 0.0165 + 0.5) - 0.5) * 0.0165) / w + 0.5), open = saturate((0.232 - r) / w + 0.5);
        rings = lerp(rings, 0.27, saturate(w * 60 - 0.2));
        float rays = saturate((0.0028 - abs(frac(atan2(c.y, c.x) / 6.2831853 * 6) - 0.5) / 6 * 6.2831853 * r) / w + 0.5), hub = saturate((0.036 - r) / w + 0.5);
        float solid = max(max(rings, rays), hub);
        float3 behind = lerp(0.006, 0.030, saturate(sin(atan2(c.y, c.x) * 3 + r * 9 + i.random * 6) * 2)); // blades
        s.albedo = lerp(i.colour, lerp(behind, i.colour * 0.92, solid), open);
        s.occlusion = lerp(1, lerp(0.35, 1, solid), open);
        if (q.x > 0.56) s.albedo *= 0.55 + 0.45 * smoothstep(0.2, 0.5, abs(frac(q.y / 0.03) - 0.5) * 2 + pixel * 20); // slits of the cover
        s.roughness = 0.5;
    } else { // paint
        if (m == kBar) s.emission = backToDriver(i.world, n, s.albedo, 40);
        if (m == kOwn) s.albedo = i.own.rgb;
        s.albedo *= 0.93 + 0.12 * noise;
        s.roughness = clamp(number + 0.10 * (noise - 0.5), 0.05, 1);
    }
    if (m <= kConcrete || m == kFan) s.albedo = lerp(s.albedo, float3(0.20, 0.165, 0.125), saturate(foot * 0.55 + 0.10 * noise * saturate(n.y)));
    if (m == kFan || m == kPaint) s.albedo *= 1 - 0.22 * saturate(valueNoise(float2((local.x + local.z) * 14, local.y * 0.7)) * 1.6 - 0.8) * (1 - abs(n.y)); // streaks
    return s;
}

// Black parts of some models that are lamps on the real car: distance from the middle from, to, height from, to. Number of the car in prop.flags, see PropSystem.cpp
static const float4 kRearLamp[5] = {float4(9, 9, 9, 9), float4(0.40, 0.94, 0.80, 1.02), float4(0.50, 0.75, 0.64, 0.84), float4(0.73, 0.77, 0.82, 1.02), float4(0.62, 0.72, 0.71, 1.11)};
static const float4 kFrontLamp[5] = {float4(9, 9, 9, 9), float4(0.50, 0.92, 0.66, 0.84), float4(0.52, 0.75, 0.59, 0.81), float4(0.32, 0.52, 0.90, 1.10), float4(9, 9, 9, 9)};
int hiddenLamp(PropVertex i) { // 1 front, 2 rear, 0 none
    if (uint(i.lamps + 0.5) & 64) return 0;
    uint car = (prop.flags >> 4) & 7;
    float x = abs(i.side), y = i.uv.w;
    float4 r = kRearLamp[car], f = kFrontLamp[car];
    if (i.along > 0.28 && x > r.x && x < r.y && y > r.z && y < r.w) return 2;
    if (i.along < -0.13 && x > f.x && x < f.y && y > f.z && y < f.w) return 1;
    return 0;
}

// Lamps of cars whose model has no part for them: red and clear glass at the corners of the car
float3 cornerLamps(PropVertex i, float3 colour, uint on) {
    float corner = smoothstep(0.34, 0.42, abs(i.side)) * smoothstep(0.50, 0.56, i.uv.w) * (1 - smoothstep(1.25, 1.35, i.uv.w));
    if (corner <= 0) return 0;
    float red = saturate((colour.r - 2.0 * max(colour.g, colour.b)) * 12), outer = smoothstep(0.52, 0.62, abs(i.side)), blink = (i.side < 0 ? (on & 8) : (on & 16)) ? outer : 0;
    if (i.along > 0.35) return corner * red * (float3(1.0, 0.02, 0.008) * ((on & 2 ? 0.2f : 0.0f) + (on & 4 ? 2.2f : 0.0f)) + float3(1.0, 0.30, 0.01) * 4 * blink);
    return 0;
}

Surface carSurface(PropVertex i) {
    Surface s = defaultSurface();
    CarMaterial m = carMaterial(i.material - kCar);
    float3 n = normalize(i.normal), eye = normalize(vEye - i.world), local = i.world + fOrigin;
    float2 uv = i.uv.xy;
    float dust = 0.25 + 0.75 * frac(i.random * 53.7), noise = valueNoise(float2(local.x * 1.3 + local.z, local.y * 2.1 - local.z * 0.7) * 2.6);
    dust *= dust;
    s.occlusion = i.colour.r;
    s.roughness = m.roughness;
    s.metal = m.metal;
    s.albedo = m.paint;
    if (m.kind == kCarSolid && (prop.flags & 0x70)) {
        int lamp = hiddenLamp(i);
        if (lamp) {
            m.kind = kCarLamp;
            m.lamp = uint(lamp);
            m.colour = m.normal = m.surface = 0xFFFFFFFF;
            m.metal = lamp == 1 ? 0.6 : 0;
            m.roughness = 0.12;
            s.metal = m.metal;
            s.roughness = m.roughness;
            s.albedo = lamp == 1 ? float3(0.45, 0.46, 0.48) : float3(0.20, 0.010, 0.010);
        }
    }
    if (m.kind == kCarPaint) {
        s.albedo = i.own.rgb;
        float shine = luminance(s.albedo) < 0.6 && s.albedo.r < s.albedo.b * 2.2 + 0.05 ? 1 : 0; // aluminium flakes in grey, blue and silver paint
        float nv = saturate(dot(n, eye));
        s.albedo *= lerp(1, 0.62 + 0.85 * nv * nv, shine);
        s.specular = 0.55;
        s.roughness = 0.09 + 0.16 * dust * noise;
        if (m.colour != 0xFFFFFFFF && gTex[NonUniformResourceIndex(m.colour)].Sample(sWrap, uv).r < 0.5) {
            s.albedo = 0.020;
            s.roughness = 0.45;
        }
    } else if (m.kind == kCarTextured || m.kind == kCarLamp) {
        if (m.colour != 0xFFFFFFFF) s.albedo *= gTex[NonUniformResourceIndex(m.colour)].Sample(sWrap, uv).rgb;
        if (m.normal != 0xFFFFFFFF) n = bumped(n, i.world, uv, unpackNormal(gTex[NonUniformResourceIndex(m.normal)].Sample(sWrap, uv)), 0.8);
        if (m.surface != 0xFFFFFFFF) {
            float3 t = gTex[NonUniformResourceIndex(m.surface)].Sample(sWrap, uv).rgb;
            s.occlusion *= lerp(1, t.r, 0.7);
            s.roughness = max(t.g, 0.08);
            s.metal = t.b;
        } else if (m.metal > 0) { // photograph of a wheel: bright parts are metal
            s.metal = m.metal * saturate(luminance(s.albedo) * 5);
        }
    } else if (m.kind == kCarPlate) {
        uint k = uint(i.random * 19.99);
        float2 q = (float2(k / 5, 4 + (k % 5 + clamp(uv.y, 0.01, 0.99)) / 5) + float2(clamp(uv.x, 0.004, 0.996), 0)) / 8;
        s.albedo = gTex[prop.signs].SampleGrad(sAnisoClamp, q, ddx(uv) * float2(1, 0.2) / 8, ddy(uv) * float2(1, 0.2) / 8).rgb * 0.9;
        s.emission = backToDriver(i.world, n, s.albedo, 25) + s.albedo / PI * skyIrradiance(n) * 0.45 * i.colour.r; // the foil sends more of the light back than plain paint
        s.roughness = 0.35;
    } else if (m.kind == kCarGlass || m.kind == kCarLens) { // far away: a dark cabin behind glass
        s.albedo = 0.012;
        s.roughness = 0.05;
        s.specular = 0.5;
        s.occlusion = 1;
        s.metal = 0;
        s.glint = true;
    }
    if (m.kind == kCarLamp && m.lamp == 2) s.emission = backToDriver(i.world, n, float3(0.8, 0.02, 0.01), 6); // reflectors
    if (m.kind == kCarLamp && i.lamps > 0.5) { // lamps that are on
        uint on = uint(i.lamps + 0.5);
        float outer = smoothstep(0.52, 0.62, abs(i.side)), blink = (i.side < 0 ? (on & 8) : (on & 16)) ? outer : 0;
        if (m.lamp == 2) s.emission += float3(1.0, 0.02, 0.008) * ((on & 2 ? 0.18f : 0.0f) + (on & 4 ? 2.2f : 0.0f)) * (0.4 + s.albedo.r) + float3(1.0, 0.30, 0.01) * 5 * blink;
        else s.emission += float3(1.0, 0.96, 0.88) * (on & 1 ? 14.0f : 0.0f) * (0.25 + luminance(s.albedo)) + float3(1.0, 0.33, 0.01) * 5 * blink;
    }
    if (i.lamps > 0.5 && (m.kind == kCarTextured || m.kind == kCarSolid)) s.emission += cornerLamps(i, s.albedo, uint(i.lamps + 0.5));
    // The driver looks at the cabin: light that was thrown around in it, half of it from the sunlit ground beside the car
    float close = 1 - smoothstep(1.3, 1.7, length(vEye - i.world));
    if (close > 0 && m.kind != kCarPaint) {
        if (m.metal < 0.5) s.roughness = lerp(s.roughness, max(s.roughness, 0.62), close); // plastic and cloth of a cabin do not shine
        if (m.kind == kCarTextured && m.lamp == 3) s.emission += s.albedo * 0.20 * close / fExposure; // screens and signs of the cabin
        if (m.kind == kCarSolid && m.metal < 0.5 && m.roughness > 0.54) { // grain of leather and plastic, threads of cloth
            float3 q = i.object.xyz, way = abs(n);
            float2 g = way.y > max(way.x, way.z) ? q.xz : (way.x > way.z ? q.zy : q.xy);
            float cloth = step(0.70, m.roughness), many = cloth > 0.5 ? 420.0 : 620.0;
            float fade = saturate(1.6 - 2.2 * max(length(fwidth(g)) * many, 0.0)) * close;
            float weave = sin(g.x * many * 6.2832 * 0.5) * sin(g.y * many * 6.2832 * 0.5) * 0.5 + 0.5;
            s.albedo *= 1 + (lerp(valueNoise(g * many), weave, cloth) - 0.5) * lerp(0.35, 0.55, cloth) * fade;
        }
        float3 sky = skyIrradiance(float3(0, 1, 0)), ground = (sky + fSunColour * saturate(fSunDir.y)) * float3(0.25, 0.225, 0.185);
        s.emission += (s.albedo + 0.012) / PI * (sky * 0.30 + ground * 0.8) * 0.42 * (0.75 + 0.25 * n.y) * close;
    }
    // Dust of the street: on top, and thrown up behind the wheels
    float low = saturate(1 - i.uv.w / 0.55), film = dust * (0.16 * saturate(n.y) * (0.4 + 0.6 * noise) + 0.45 * low * low * noise);
    s.albedo = lerp(s.albedo, float3(0.24, 0.20, 0.155), film * i.colour.r);
    s.metal *= 1 - film;
    s.roughness = lerp(s.roughness, 0.85, film);
    if (i.object.w > 0.5) {
        if (m.kind == kCarPaint) {
            float bare = scratched(i.object.xyz), metal = smoothstep(0.55, 1, bare);
            s.albedo = lerp(s.albedo, lerp(float3(0.20, 0.20, 0.19), float3(0.42, 0.41, 0.40), metal), bare);
            s.metal = lerp(s.metal, metal, bare);
            s.roughness = lerp(s.roughness, 0.55, bare);
        }
        if ((i.along < -0.2 && lampBroken(i.side < 0 ? 0 : 1)) || (i.along > 0.3 && lampBroken(i.side < 0 ? 2 : 3))) {
            s.emission = 0;
            if (m.kind == kCarLamp) s.albedo *= 0.4;
        }
    }
    s.normal = n;
    return s;
}

GBuffer ps(PropVertex i, bool front : SV_IsFrontFace) {
    Surface s = defaultSurface();
    if (i.material >= kCar) {
        if (i.object.w > 0.5) {
            float3x3 axes = float3x3(fCarAxisX.xyz, fCarAxisY.xyz, fCarAxisZ.xyz);
            i.normal = mul(dentNormal(i.object.xyz, normalize(mul(axes, i.normal))), axes);
        }
        if (!front) i.normal = -i.normal;
        s = carSurface(i);
        if (!front && carMaterial(i.material - kCar).kind == kCarPaint) { // the body seen from the cabin: grey lining of the posts and the roof
            s.albedo = float3(0.085, 0.084, 0.082);
            s.roughness = 0.9;
            s.specular = 0.3;
            s.metal = 0;
            float close = 1 - smoothstep(1.3, 1.7, length(vEye - i.world));
            float3 sky = skyIrradiance(float3(0, 1, 0)), ground = (sky + fSunColour * saturate(fSunDir.y)) * float3(0.25, 0.225, 0.185);
            s.emission = (s.albedo + 0.012) / PI * (sky * 0.30 + ground * 0.8) * 0.42 * (0.75 + 0.25 * s.normal.y) * close;
        }
    }
    else s = propSurface(i);
    // Rain: darker where water soaks in, everything smoother
    float wet = fWeather.x * saturate(s.normal.y + 0.7);
    s.albedo *= lerp(1, 0.72, wet * saturate(s.roughness * 1.6 - 0.3));
    s.roughness = filteredRoughness(s.normal, lerp(s.roughness, s.roughness * 0.45, wet));
    return pack(s, i.now, i.before);
}

float4 psLit(PropVertex i) : SV_Target0 { // in reflections
    float3 n = normalize(i.normal), albedo = i.colour;
    SimpleLight light = simpleLight(n, i.world);
    if (i.material >= kCar) {
        CarMaterial m = carMaterial(i.material - kCar);
        albedo = m.kind == kCarPaint ? i.own.rgb : (m.kind == kCarSolid ? m.paint : float3(0.02, 0.022, 0.024));
    } else if (i.material == kOwn) {
        albedo = i.own.rgb;
    }
    return float4(lit(albedo, light), 1);
}

// ---------------------------------------------------------------- letters
struct LetterVertex {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 ink : COLOR;
    nointerpolation float glow : GLOW; // 0 foil that sends light back, 1 lit from behind at night, 2 diodes
};
LetterVertex vsLetter(VertexIn i) {
    LetterVertex v;
    v.world = i.position + prop.offset;
    v.normal = octDecode(i.normal);
    v.position = mul(vViewProj, float4(v.world, 1));
    v.uv = i.uv0;
    v.glow = i.uv1.x;
    v.ink = i.colour.rgb * i.colour.rgb;
    return v;
}
struct LetterOutput {
    float4 albedo : SV_Target0;
    float4 normal : SV_Target1;
    float4 material : SV_Target2;
    float2 velocity : SV_Target3;
    float4 emission : SV_Target4;
};
LetterOutput psLetter(LetterVertex i) {
    float d = gTex[prop.letters].Sample(sAnisoClamp, i.uv).r - 0.5;
    float2 size = 1024.0 * float2(length(float2(ddx(i.uv.x), ddy(i.uv.x))), length(float2(ddx(i.uv.y), ddy(i.uv.y)))); // texels of a pixel
    float edge = max(max(size.x, size.y) / 14.0, 0.02); // the distance grows by 1 over 14 texels
    LetterOutput o = (LetterOutput)0;
    float3 own = i.glow > 1.5 ? i.ink * lerp(6.0, 1.6, fNight) : i.ink * fNight * 0.42;
    if (i.glow < 0.5) own = backToDriver(i.world, normalize(i.normal), i.ink, 60);
    float cover = saturate(d / edge + 0.5);
    o.albedo = float4(i.ink, cover);
    o.emission = float4(own * fExposure, cover);
    return o;
}

// ---------------------------------------------------------------- glass
struct GlassOutput {
    float4 light : SV_Target0;
    float4 through : SV_Target1;
};
GlassOutput psGlass(PropVertex i) {
    float2 screen = i.position.xy * fRenderSize.zw;
    float3 p = i.world, toEye = fCamera - p, n = normalize(i.normal);
    float distance = length(toEye);
    float3 v = toEye / distance, tint = float3(0.86, 0.93, 0.89);
    bool fromCabin = i.material >= kCar && dot(n, v) < 0;
    if (dot(n, v) < 0) n = -n;
    float nv = saturate(dot(n, v)) + 1e-3, single = 0.04 + 0.96 * pow5(1 - nv), mirrored = 2 * single / (1 + single), dirt = 0.05;
    if (i.material >= kCar) {
        CarMaterial m = carMaterial(i.material - kCar);
        tint = m.paint;
        if (m.kind == kCarLens) mirrored = single;
        dirt = 0.02 + 0.06 * frac(i.random * 53.7);
    }
    float crack = 0;
    if (i.object.w > 0.5) {
        float3 shape = mul(float3x3(fCarAxisX.xyz, fCarAxisY.xyz, fCarAxisZ.xyz), normalize(i.normal));
        bool lens = carMaterial(i.material - kCar).kind == kCarLens;
        if (lens && ((i.along < 0 && lampBroken(i.side < 0 ? 0 : 1)) || (i.along > 0 && lampBroken(i.side < 0 ? 2 : 3)))) {
            float2 q = i.object.xy * 26 + i.object.z * 9;
            clip(sin(q.x + sin(q.y * 1.7)) * sin(q.y * 1.3 + sin(q.x * 0.8)) - 0.05);
        } else if (!lens) {
            uint pane = abs(shape.x) > 0.75 ? (i.side < 0 ? 2 : 3) : (i.object.z < 0.4 ? 0 : 1), state = glassState(pane);
            if (state) crack = paneCracks(pane, i.object.xyz, 0);
            if (state == 2) clip(i.colour.r * 0 - 1);
        }
    }
    float inside = sqrt(1 - (1 - nv * nv) / 2.31);
    float3 through = pow(tint, 1 / inside) * (1 - mirrored);
    float shadow = sunShadow(p, n, ditherNoise2(i.position.xy)) * cloudShadow(p);
    float3 light = (environment(reflect(-v, n), 0.02) * roomShare(p) + roomMirror(p, reflect(-v, n), 0.02)) * mirrored + fSunColour * shadow * sunSpecular(0.05, 0.03, n, v, fSunDir, fSunSize);
    if (fromCabin) light = skyIrradiance(float3(0, 1, 0)) * 0.012 * mirrored; // the dark cabin is mirrored
    if (i.material >= kCar && i.lamps > 0.5 && carMaterial(i.material - kCar).kind == kCarLens && !fromCabin) { // light behind the glass of a lamp
        uint on = uint(i.lamps + 0.5);
        float outer = smoothstep(0.52, 0.62, abs(i.side)), blink = (i.side < 0 ? (on & 8) : (on & 16)) ? outer : 0;
        float3 amber = float3(1.0, 0.31, 0.01) * 0.5 * blink;
        if (i.along > 0.3) light += float3(1.0, 0.02, 0.008) * ((on & 2 ? 0.012f : 0.0f) + (on & 4 ? 0.22f : 0.0f)) * smoothstep(0.34, 0.42, abs(i.side)) + amber;
        else if (i.along < -0.2) light += float3(1.0, 0.96, 0.88) * (on & 1 ? 0.8f : 0.0f) * smoothstep(0.4, 1.0, nv) + amber;
    }
    // Dust on the glass
    float3 lit = (skyIrradiance(n) + fSunColour * shadow * saturate(dot(n, fSunDir))) * float3(0.24, 0.21, 0.17) / PI;
    light = lerp(light, lit, dirt);
    through *= 1 - dirt;
    light = lerp(light, lit * 2.2, crack * 0.85);
    through *= 1 - crack * 0.8;
    float4 air = airTo(screen, distance);
    GlassOutput o;
    o.light = float4(min(light * fExposure * air.a, 30000), 1);
    o.through = float4(through, 1);
    return o;
}

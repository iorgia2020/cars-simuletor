// Shared by all shaders: resources, constants of the frame, small helpers.
// World space: metres, x east, y up, z south, relative to a movable origin near the camera.
#ifndef COMMON_HLSLI
#define COMMON_HLSLI

Texture2D<float4> gTex[] : register(t0, space1);
Texture2DArray<float4> gTexArray[] : register(t0, space2);
Texture3D<float4> gTexVolume[] : register(t0, space3);
TextureCube<float4> gTexCube[] : register(t0, space4);
ByteAddressBuffer gBuffers[] : register(t0, space5);
Texture2D<uint4> gTexUint[] : register(t0, space6);
Texture2DArray<uint4> gTexArrayUint[] : register(t0, space7);

RWTexture2D<float4> gRwTex[] : register(u0, space1);
RWTexture2DArray<float4> gRwTexArray[] : register(u0, space2);
RWTexture3D<float4> gRwVolume[] : register(u0, space3);
RWByteAddressBuffer gRwBuffers[] : register(u0, space4);
RWTexture2D<float> gRwTexFloat[] : register(u0, space5);

SamplerState sWrap : register(s0);        // anisotropic
SamplerState sClamp : register(s1);       // trilinear
SamplerState sPoint : register(s2);
SamplerState sLinearWrap : register(s3);
SamplerComparisonState sShadow : register(s4);
SamplerState sAnisoClamp : register(s5);
SamplerState sPointWrap : register(s6);

static const float PI = 3.14159265358979;

cbuffer Frame : register(b1) {
    float4x4 fViewProj;      // with the sub-pixel shift of temporal anti-aliasing
    float4x4 fInvViewProj;   // of fViewProj
    float4x4 fViewProjPlain; // without the shift
    float4x4 fPrevViewProj;  // last frame, without the shift
    float4x4 fView;
    float4x4 fCascade[4]; // world -> shadow map uv and depth
    float4 fCascadeSize;  // width of one shadow texel in metres
    float4 fCascadeRange; // depth range of the shadow maps in metres
    float3 fCamera;
    float fTime;
    float3 fPrevCamera;
    float fDeltaTime;
    float3 fSunDir; // towards the light: the sun, at night the moon
    float fSunSize; // angular radius
    float3 fSunColour; // illuminance on a surface facing the light, thousand lux
    float fNight;      // 0 day, 1 night: lamps are on
    float3 fTrueSunDir;
    float fExposure; // all light written to the picture is multiplied with it
    float4 fRenderSize; // width, height and their inverses
    float4 fOutputSize;
    float2 fJitter; // in clip space
    float2 fPrevJitter;
    float4 fProjection; // tan of half the field of view (x, y), near plane, frame number
    float3 fOrigin;     // position of the origin inside an 8192 m square: patterns on the ground stay in place
    float fPrevExposure;
    float4 fWeather;  // wetness, rain, puddles, wind speed
    float4 fWind;     // direction x z, gust, fog density
    float4 fCloud;    // cover, density, shadow strength, height
    float4 fSeason;   // spring, summer, autumn, winter
    float4 fCarPos;   // centre of the player's car, 1 when there is one
    float4 fCarAxisX; // half length in w
    float4 fCarAxisY;
    float4 fCarAxisZ;
    uint fTexTransmittance, fTexMultiScatter, fTexSkyView, fTexShadow;
    uint fTexEnvironment, fBufIrradiance, fTexDepth, fTexDepthPyramid;
    uint fTexAmbient, fTexReflection, fTexFog, fTexPrevColour;
    uint fTexNoise, fTexBlueNoise, fTexCloudShape, fTexCloudDetail;
    uint fTexCloud, fTexSmudge, fDebugView, fQuality; // fQuality: bit 0 contact shadows, bits 4-7 shadow samples
    float4 fHead[2];    // headlamps: position, intensity
    float4 fHeadDir[2]; // direction, 0 off 1 low beam 2 high beam
    uint fBufLights, fLightCount, fTexAerial;
    float fEnvLevels; // number of the roughest level of the environment picture
    float4 fPyramid; // depth pyramid: part of it that is used (x, y), size of its first level
    float4 fSkyMove; // clouds: place of the origin and drift by the wind in metres, 0 to 32768; light of a town at night, 0 to 1; 1 on the white islands
    float4 fHaze; // aerosol: density at sea level per metre, scale height, direction dependence, share of light that is absorbed
    float4x4 fCarShadow; // shadow map 4 holds only the player's car
    float4 fCarShadowSize; // width of a texel, depth range, 1 when it is there
    float4 fDamage;        // of the player's car: number of dents, panes, broken lamps
    float4 fDents[24];     // see damage.hlsli
    float4 fRoom, fRoomAxis; // a building that can be entered: middle, half width; sine, cosine, half depth, share of the sky behind its front
    float4 fStands[12];      // what stands on its floor: place; w: heading of a car, 100: a person, -100: nothing
    uint fTexMirror;         // what lies behind the car, for its mirrors; 0xFFFFFFFF: nothing
    float fMirrorX, fMirrorY, fMirrorPad; // tan of half the field of view of this picture
};

cbuffer View : register(b2) {
    float4x4 vViewProj;
    float4x4 vPrevViewProj;
    float3 vEye;
    float vLodScale;
    uint vPass, vPad0, vPad1, vPad2; // 0 main picture, 1 shadow, 2 environment
};

float sq(float x) { return x * x; }

// Share of the sky that things in a building get (cars, people); 1 outside
float roomShare(float3 p) {
    if (fRoom.w <= 0) return 1;
    float3 d = p - fRoom.xyz;
    float2 q = float2(d.x * fRoomAxis.y - d.z * fRoomAxis.x, d.x * fRoomAxis.x + d.z * fRoomAxis.y);
    if (abs(q.x) > fRoom.w || abs(q.y) > fRoomAxis.z || d.y < -0.5 || d.y > 5) return 1;
    return lerp(fRoomAxis.w * 0.35, fRoomAxis.w, smoothstep(-fRoomAxis.z, fRoomAxis.z, q.y));
}
// Light that walls, floor and ceiling of this building send to cars and people; nothing outside. n: where it comes from
float3 roomGlow(float3 p, float3 n) { return roomShare(p) < 0.995 ? float3(1.0, 0.94, 0.86) * (0.62 + 0.55 * max(n.y, 0) + 0.10 * max(-n.y, 0)) : 0; }
// What a shining surface in this building sees in direction r: walls, and the lines of light below the ceiling
float3 roomMirror(float3 p, float3 r, float rough) {
    float share = roomShare(p);
    if (share > 0.995) return 0;
    float3 light = float3(1.0, 0.94, 0.86) * (r.y > 0 ? 0.62 + 0.25 * r.y : 0.62 + 0.30 * r.y);
    if (r.y > 0.05) {
        float t = max(4.25 - (p.y - fRoom.y), 0.2) / r.y;
        float3 d = p + r * t - fRoom.xyz;
        float2 q = float2(d.x * fRoomAxis.y - d.z * fRoomAxis.x, d.x * fRoomAxis.x + d.z * fRoomAxis.y);
        if (abs(q.x) < fRoom.w && abs(q.y) < fRoomAxis.z) {
            float wide = 0.05 + t * rough * 0.45, off = abs(frac(q.x / 3.9 + 0.5) - 0.5) * 3.9;
            light += float3(1.0, 0.95, 0.88) * 13 * (0.05 / wide) * exp(-off * off / (wide * wide));
        }
    }
    return light;
}
float2 sq(float2 x) { return x * x; }
float3 sq(float3 x) { return x * x; }
float pow5(float x) { float y = x * x; return y * y * x; }
float luminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float remap(float v, float a, float b, float c, float d) { return c + saturate((v - a) / (b - a)) * (d - c); }

// ---------------------------------------------------------------- packing
float2 octEncode(float3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 s = float2(n.x >= 0 ? 1 : -1, n.y >= 0 ? 1 : -1);
    return n.z >= 0 ? n.xy : (1 - abs(n.yx)) * s;
}
float3 octDecode(float2 e) {
    float3 n = float3(e, 1 - abs(e.x) - abs(e.y));
    float t = saturate(-n.z);
    n.xy += float2(n.x >= 0 ? -t : t, n.y >= 0 ? -t : t);
    return normalize(n);
}
float3 unpackNormal(float4 t) { // two-channel or three-channel normal map
    float3 n;
    n.xy = t.xy * 2 - 1;
    n.z = sqrt(saturate(1 - dot(n.xy, n.xy)));
    return n;
}
void basis(float3 n, out float3 t, out float3 b) {
    float s = n.z >= 0 ? 1.0 : -1.0;
    float a = -1 / (s + n.z), c = n.x * n.y * a;
    t = float3(1 + s * n.x * n.x * a, s * c, -s * n.x);
    b = float3(c, s + n.y * n.y * a, -n.y);
}

// ---------------------------------------------------------------- depth and positions
float linearDepth(float d) { return fProjection.z / max(d, 1e-7); } // distance along the view direction
float3 worldFromDepth(float2 uv, float d) {
    float4 p = mul(fInvViewProj, float4(uv.x * 2 - 1, 1 - uv.y * 2, max(d, 1e-7), 1));
    return p.xyz / p.w;
}
float3 rayFromUv(float2 uv) { // normalised direction through a pixel
    float4 p = mul(fInvViewProj, float4(uv.x * 2 - 1, 1 - uv.y * 2, 0.01, 1));
    return normalize(p.xyz / p.w - fCamera);
}
float2 uvFromClip(float4 c) { return c.xy / c.w * float2(0.5, -0.5) + 0.5; }

// ---------------------------------------------------------------- noise
uint hashUint(uint a) {
    a ^= a >> 16;
    a *= 0x7feb352du;
    a ^= a >> 15;
    a *= 0x846ca68bu;
    return a ^ (a >> 16);
}
float hash21(float2 p) {
    p = frac(p * float2(0.1031, 0.1030));
    p += dot(p, p.yx + 33.33);
    return frac((p.x + p.y) * p.x * 7.13);
}
float hash31(float3 p) {
    p = frac(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}
float2 hash22(float2 p) {
    float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yzx + 33.33);
    return frac((q.xx + q.yz) * q.zy);
}
float valueNoise(float2 p) {
    float2 i = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(hash21(i), hash21(i + float2(1, 0)), f.x), lerp(hash21(i + float2(0, 1)), hash21(i + float2(1, 1)), f.x), f.y);
}
float fbm(float2 p, int octaves) {
    float s = 0, a = 0.5;
    for (int i = 0; i < octaves; i++) {
        s += a * valueNoise(p);
        p = mul(float2x2(1.6, 1.2, -1.2, 1.6), p) + 17.3;
        a *= 0.5;
    }
    return s;
}
// How much of a cloud is above a place, 0 to 1. Used by the clouds and by their shadows
float cloudAmount(float2 world) {
    float2 q = (world + fSkyMove.xy) / 8192;
    float2 near = gTex[fTexNoise].SampleLevel(sLinearWrap, q, 0).rg;
    float d = near.g * 0.46 + near.r * 0.30 + gTex[fTexNoise].SampleLevel(sLinearWrap, q / 4 + 0.31, 0).g * 0.42 - 0.09;
    return smoothstep(0.93 - fCloud.x * 0.88 - 0.05, 0.93 - fCloud.x * 0.88 + 0.24, d);
}
// Interleaved gradient noise, different in every frame: temporal anti-aliasing averages it away
float ditherNoise(float2 pixel) { return frac(52.9829189 * frac(dot(pixel + 5.588238 * fmod(fProjection.w, 64), float2(0.06711056, 0.00583715)))); }
float2 ditherNoise2(float2 pixel) {
    float4 b = gTex[fTexBlueNoise].Load(int3(uint2(pixel) & 127, 0));
    float k = fmod(fProjection.w, 64);
    return frac(b.xy + k * float2(0.7548776662, 0.5698402910));
}

#endif

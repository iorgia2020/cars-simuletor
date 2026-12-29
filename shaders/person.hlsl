// People: every corner follows up to four bones
#include "surface.hlsli"

cbuffer Person : register(b3) { // must match PeopleRenderer::bind
    float4 pBone[192];   // rows of a 3 x 4 matrix for every bone
    float4 pBefore[192]; // in the last frame
    uint4 pTex;          // colour, bumps, part: 0 clothes, 1 head, 2 hair; number of the bone of the head
    float4 pLook;        // light of the sky, 1: without a head
    float4 pTint;        // of the clothes
};
struct PersonVertex {
    float3 position : POSITION;
    float2 normal : NORMAL;
    float4 weight : COLOR;
    float2 uv : TEXCOORD0;
    float2 bones : TEXCOORD1; // three numbers of bones in one, the fourth and the part
};
struct PersonPixel {
    float4 position : SV_Position;
    float3 world : WORLD;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float4 now : NOW;
    float4 before : BEFORE;
};

struct Skin {
    float3 position, before, normal;
    float head;
};
Skin skinned(PersonVertex v) {
    uint a = uint(v.bones.x + 0.5), b = uint(v.bones.y + 0.5);
    uint4 bone = uint4(a & 63, (a >> 6) & 63, a >> 12, b & 63);
    float4 p = float4(v.position, 1), w = v.weight / max(dot(v.weight, 1), 1e-4);
    float3 n = octDecode(v.normal);
    Skin s;
    s.position = s.before = s.normal = 0;
    s.head = 0;
    for (int k = 0; k < 4; k++) {
        uint q = bone[k] * 3;
        s.position += w[k] * float3(dot(pBone[q], p), dot(pBone[q + 1], p), dot(pBone[q + 2], p));
        s.before += w[k] * float3(dot(pBefore[q], p), dot(pBefore[q + 1], p), dot(pBefore[q + 2], p));
        s.normal += w[k] * float3(dot(pBone[q].xyz, n), dot(pBone[q + 1].xyz, n), dot(pBone[q + 2].xyz, n));
        s.head += bone[k] == pTex.w ? w[k] : 0;
    }
    s.normal = normalize(s.normal);
    return s;
}

PersonPixel vs(PersonVertex v) {
    Skin s = skinned(v);
    PersonPixel o;
    o.world = s.position;
    o.normal = s.normal;
    o.uv = v.uv;
    o.position = mul(vViewProj, float4(s.position, 1));
    if (pLook.y > 0.5 && s.head > 0.02) o.position = float4(0, 0, -1, 0); // nothing of the own head
    o.now = mul(fViewProjPlain, float4(s.position, 1));
    o.before = mul(fPrevViewProj, float4(s.before, 1));
    return o;
}
float4 vsShadow(PersonVertex v) : SV_Position { return mul(vViewProj, float4(skinned(v).position, 1)); }

GBuffer ps(PersonPixel i, bool front : SV_IsFrontFace) {
    float4 c = gTex[pTex.x].Sample(sWrap, i.uv);
    Surface s = defaultSurface();
    float3 n = normalize(i.normal) * (front ? 1 : -1);
    if (pTex.z == 2) { // hair: thin sheets with holes; soft edges come from the anti-aliasing over time
        clip(c.a - 0.15 - 0.70 * ditherNoise(i.position.xy));
        s.albedo = c.rgb;
        s.normal = n;
        s.roughness = 0.55;
        s.translucency = 0.15;
    } else {
        float3 t = unpackNormal(gTex[pTex.y].Sample(sWrap, i.uv));
        s.normal = bumped(n, i.world, i.uv, t, 1);
        s.albedo = c.rgb;
        // Skin shines a little and lets some light through; cloth does not
        float warm = saturate((c.r - c.b) * 3.5) * step(c.b, c.g) * smoothstep(0.03, 0.12, c.r);
        float skin = pTex.z == 1 ? warm : 0;
        if (pTex.z == 0) s.albedo = min(s.albedo * lerp(pTint.rgb, 1, warm * 0.85), 0.85); // hands keep their colour
        s.roughness = lerp(0.84, 0.48, skin);
        s.translucency = 0.10 * skin;
        s.specular = lerp(0.35, 0.45, skin);
    }
    s.occlusion = pLook.x;
    s.roughness = filteredRoughness(s.normal, s.roughness);
    return pack(s, i.now, i.before);
}

// Menu, instruments and text: boxes, rings, lines, letters and pictures with smooth edges
#include "common.hlsli"

struct Push {
    float2 scale; // 2 / size of the picture
    uint atlas;   // letters
    uint spare;
};
ConstantBuffer<Push> push : register(b0);

struct UiVertex {
    float2 position : POSITION; // pixels
    float2 uv : TEXCOORD0;      // place in the texture, or pixels from the middle of the shape
    float4 colour : COLOR;
    float4 shape : TEXCOORD1;
    uint kind : TEXCOORD2;      // low 4 bits: what it is, the rest: number of the texture
};
struct UiPixel {
    float4 position : SV_Position;
    float2 uv : UV;
    float4 colour : COLOUR;
    nointerpolation float4 shape : SHAPE;
    nointerpolation uint kind : KIND;
};

UiPixel vs(UiVertex v) {
    UiPixel o;
    o.position = float4(v.position.x * push.scale.x - 1, 1 - v.position.y * push.scale.y, 0, 1);
    o.uv = v.uv;
    o.colour = v.colour;
    o.shape = v.shape;
    o.kind = v.kind;
    return o;
}

float boxDistance(float2 p, float2 half_, float radius) {
    float2 q = abs(p) - half_ + radius;
    return length(max(q, 0)) + min(max(q.x, q.y), 0) - radius;
}

float4 ps(UiPixel i) : SV_Target0 {
    uint kind = i.kind & 15, texture_ = i.kind >> 4;
    float2 p = i.uv;
    float4 s = i.shape, c = i.colour;
    float a = 1;
    if (kind == 0) { // letter
        a = gTex[push.atlas].SampleLevel(sPoint, p, 0).r;
    } else if (kind == 1) { // box: half size, radius, softness of the edge
        float d = boxDistance(p, s.xy, s.z);
        a = s.w > 1 ? smoothstep(1, 0, d / s.w * 0.5 + 0.5) : saturate(0.5 - d);
    } else if (kind == 2) { // frame: half size, radius, thickness
        float d = boxDistance(p, s.xy, s.z);
        a = saturate(0.5 - d) * saturate(d + s.w + 0.5);
    } else if (kind == 3) { // part of a ring: radius of the middle, half thickness, middle angle clockwise from the top, half of its angle
        float sn = sin(s.z), cs = cos(s.z);
        float2 q = float2(p.x, -p.y);
        q = float2(abs(q.x * cs - q.y * sn), q.x * sn + q.y * cs);
        float ring = abs(length(q) - s.x) - s.y, end = q.x * cos(s.w) - q.y * sin(s.w);
        a = saturate(0.5 - max(ring, s.w > 3.14 ? -10 : end));
    } else if (kind == 4) { // picture, rounded: half size, radius; the place in the shape comes from the uv
        c *= gTex[NonUniformResourceIndex(texture_)].SampleLevel(sClamp, p, 0);
        a = 1;
    } else if (kind == 5) { // line with round ends: half length, half thickness
        float2 q = float2(max(abs(p.x) - s.x, 0), p.y);
        a = saturate(0.5 - (length(q) - s.y));
    }
    return float4(c.rgb, c.a * a);
}

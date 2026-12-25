// Depth in smaller and smaller sizes: x the nearest, y the farthest point of every block. Reflections and hidden object removal use it.
#include "common.hlsli"

struct Push {
    uint source, target;
    uint2 size; // of the source
    uint first;
};
ConstantBuffer<Push> push : register(b0);

[numthreads(8, 8, 1)]
void cs(uint3 id : SV_DispatchThreadID) {
    int2 p = id.xy * 2, last = int2(push.size) - 1;
    float4 a, b;
    for (int k = 0; k < 4; k++) {
        int2 q = min(p + int2(k & 1, k >> 1), last);
        float2 d = push.first ? gTex[push.source].Load(int3(q, 0)).rr : gTex[push.source].Load(int3(q, 0)).rg;
        a[k] = d.x;
        b[k] = d.y;
    }
    gRwTex[push.target][id.xy] = float4(max(max(a.x, a.y), max(a.z, a.w)), min(min(b.x, b.y), min(b.z, b.w)), 0, 0);
}

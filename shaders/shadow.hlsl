// Depth pictures as the sun sees them
#include "world.hlsli"

float4 vs(VertexIn i) : SV_Position { return mul(vViewProj, float4(i.position + draw.offset, 1)); }

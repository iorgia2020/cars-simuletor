// Map squares: ground, roads, painted lines
#include "ground.hlsli"
#include "world.hlsli"

WorldVertex vs(VertexIn i) { return worldVertex(i); }

GBuffer psGround(WorldVertex i) { return pack(groundSurface(i), i.now, i.before); }

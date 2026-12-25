// One square of the map as the graphics card has it. Five sizes: 256, 512, 1024, 4096 and 16384 m, the farther the coarser.
#pragma once
#include "physics/PhysicsWorld.h"
#include "render/GeometryPool.h"
#include "world/map/CellBuilder.h"
#include <memory>
#include <vector>

namespace gcs {

constexpr int kDetailLevels = 5;
constexpr int kCellSize[kDetailLevels] = {256, 512, 1024, 4096, 16384};

enum class Layer { Ground, Road, Mark, Wall, Roof, Detail, Rail, Water, Sign, Letter, Count }; // the first ones up to Water come from the map builder
constexpr int kLayers = int(Layer::Count);

struct InstanceChunk { // up to 64 neighbouring objects of one kind
    Vec3 centre;       // relative to the corner of the square
    float radius = 0;
    uint32_t first = 0, count = 0;
};
struct InstanceGroup {
    int kind = 0, variant = 0; // variant: which of several plants of the same kind
    uint32_t first = kNone, count = 0;
    bool pictures = false; // for tests: near ones are drawn as if they were far away
    std::vector<InstanceChunk> chunks;
    std::vector<float> data; // 16 numbers per object; near squares keep them to choose the level of detail of every single object
};

struct MeshData { // on the way from the worker thread to the graphics card
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Vec3 lo, hi;
};

struct GroundPicture; // see TerrainSystem

struct WorldCell {
    int level = 0, column = 0, row = 0;
    double x = 0, z = 0; // north-west corner
    float size = 0;
    MeshRange mesh[kLayers];
    Vec3 lo[kLayers], hi[kLayers]; // bounds relative to the corner
    std::vector<InstanceGroup> groups;
    std::shared_ptr<GroundPicture> picture;
    std::shared_ptr<gr::Cell2> source; // level 0 only: heights, road surface and collision shapes
    std::shared_ptr<PhysicsWorld::Shape> landShape, structureShape; // level 0 only: what a car can drive on or hit
    std::vector<uint8_t> land;         // level 0 only: kinds of land every 8 m, 32 x 32
    std::vector<float> lamps;          // street lamps: x, y, z of the light and the size of the lamp
    std::vector<float> windows;        // lit shop windows: x, y, z, direction

    MeshData data[kLayers];
};

} // namespace gcs

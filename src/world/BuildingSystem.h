// Everything built by people that is part of the squares of the map: houses, churches, halls, bridges, tunnels, kerbs, guard rails, balconies.
// Windows, doors and shops have no geometry of their own: shaders/wall.hlsl finds them, with their depth, for every pixel.
#pragma once
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "world/TerrainSystem.h"
#include "world/VegetationSystem.h"
#include "world/WorldCell.h"
#include <vector>

namespace gcs {

class BuildingSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines);
    void beginDrawing(Pass pass, Layer layer);
    void draw(GeometryPool& pool, const WorldCell& cell, Layer layer, Vec3 offset);
    // Far houses: a box with a roof for each
    void drawFar(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics);

private:
    enum { kWalls, kRoofs, kStructures, kRails, kKinds };
    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    int m_pipeline[3][kKinds] = {}; // by Pass
    int m_blocks[3] = {};
};

} // namespace gcs

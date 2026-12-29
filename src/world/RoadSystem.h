// Roads: drawing, the road graph, checks of the network
#pragma once
#include "render/GraphicsPipeline.h"
#include "world/MapFile.h"
#include "world/TerrainSystem.h"
#include "world/WorldCell.h"

namespace gcs {

struct RoadPoint {
    float height = 0; // of the road there // a place on a road
    bool found = false;
    uint32_t edge = 0;
    float distance = 0; // from the wanted point to the middle of the road
    double x = 0, z = 0;
    Vec3 direction; // along the road
    float halfWidth = 0;
    float lane = 0, laneBack = 0; // middle of the right lane, to the right of the middle of the road; for the other direction
    bool oneWay = false, tunnel = false, bridge = false;
    std::string name;
};

struct NetworkReport { // connectivity of the road network
    uint32_t junctions = 0, roads = 0, groups = 0;
    double kilometres = 0, connectedKilometres = 0; // in the largest group of roads that are joined to each other
    uint32_t deadEnds = 0, brokenLinks = 0, crossings = 0;
};

class RoadSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, MapFile& map);
    void beginDrawing(Pass pass, Layer layer);
    void draw(GeometryPool& pool, const WorldCell& cell, Layer layer, Vec3 offset);

    RoadPoint nearest(double x, double z, float radius) const;
    NetworkReport validate() const;

private:
    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    MapFile* m_map = nullptr;
    int m_road = 0, m_mark = 0, m_roadEnvironment = 0;
};

} // namespace gcs

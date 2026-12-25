// The sea around Greece and the lakes. Drawn after the light, so that the sea floor shows through.
#pragma once
#include "assets/AssetManager.h"
#include "render/GraphicsPipeline.h"
#include "world/WorldCell.h"

namespace gcs {

class WaterSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets);
    void drawSea(float wind); // wind in m/s
    void beginLakes();
    void drawLake(GeometryPool& pool, const WorldCell& cell, Vec3 offset, float wind);

private:
    struct Push { // must match shaders/water.hlsl
        Vec3 offset;
        uint32_t waves = 0;
        float inland = 0, wind = 1, spare[2] = {};
    };
    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    const Texture* m_waves = nullptr;
    int m_sea = 0, m_lake = 0;
};

} // namespace gcs

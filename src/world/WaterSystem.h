// The sea around Greece and the lakes. Drawn after the light, so that the sea floor shows through.
#pragma once
#include "assets/AssetManager.h"
#include "render/GraphicsPipeline.h"
#include "world/WorldCell.h"

namespace gcs {

class WaterSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets);
    // Dry land around the camera, squares of 8 m: roads that go down below the level of the sea stay dry
    struct DryLand { // must match shaders/water.hlsl
        static constexpr int kSide = 256;
        static constexpr float kStep = 8;
        Vec4 place; // corner against the origin of the picture, size of a square; w 1: known
        uint32_t bits[kSide * kSide / 32] = {};
    };
    void drawSea(float wind, const DryLand& dry); // wind in m/s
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

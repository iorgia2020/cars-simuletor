// Single blades of grass around the camera. The ground is divided into tiles of 8 m; when the camera comes near, the processor
// plants tufts on them (where the land is grass, not on roads, pavements, houses, rock), the graphics card draws the blades.
#pragma once
#include "render/GraphicsPipeline.h"
#include "world/TerrainSystem.h"
#include <functional>
#include <vector>

namespace gcs {

struct WorldStatistics;

class GrassSystem {
public:
    static constexpr float kTile = 8;
    static constexpr int kTufts = 896; // of a tile, at most

    void init(Device& device, GraphicsPipeline& pipelines);
    void destroy();
    void setQuality(float detail) { m_reach = detail < 0.45f ? 0.0f : clamp(26.0f + 26.0f * detail, 0.0f, 72.0f), m_dense = clamp(0.45f + 0.5f * detail, 0.5f, 1.35f); } // the same number as for the trees
    // Main picture only. cell: the finest square of the map there, or nothing
    void draw(const ViewConstants& view, DVec3 origin, const std::function<const WorldCell*(int, int)>& cell, WorldStatistics& statistics);

private:
    struct Tuft { // must match loadTuft in shaders/grass.hlsl
        float x, y, z;       // relative to the corner of the tile, height above the sea
        int8_t nx, nz;       // slope
        uint8_t height;      // 0 .. 1.2 m
        uint8_t green;       // watered or shaded: green also in summer
        uint8_t r, g, b;     // of the satellite picture
        uint8_t random;
    };
    static_assert(sizeof(Tuft) == 20);
    struct Tile {
        int a = INT32_MAX, b = 0;
        int count = 0;
        float low = 0, high = 0;
        const WorldCell* from = nullptr; // it is planted again when the square is another one
    };
    void plant(Tile& t, const WorldCell& cell, std::vector<Tuft>& out) const;

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    Buffer m_buffer;
    std::vector<Tile> m_tiles;
    int m_side = 0; // the tiles around the camera: the place of a tile in the list is its number modulo this
    float m_reach = 52, m_dense = 0.95f;
    int m_pipeline = 0;
};

} // namespace gcs

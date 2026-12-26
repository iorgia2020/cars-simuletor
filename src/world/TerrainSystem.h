// The ground: satellite colours, kinds of land, drawing, heights
#pragma once
#include "render/Device.h"
#include "render/GraphicsPipeline.h"
#include "world/MapFile.h"
#include "world/WorldCell.h"
#include <map>

namespace gcs {

struct GroundPicture { // colours (and kinds of land) of one square, shared by all map squares inside
    std::vector<uint8_t> colour; // rgba, first size
    std::vector<uint8_t> land;   // 128 x 128, near squares only
    uint32_t size = 0;           // pixels
    static constexpr int kTint = 128;
    std::vector<uint8_t> tint;   // near squares: the same colours for the processor, 128 x 128 x rgb, for the grass
    bool nearby = false;
    uint32_t colourSlice = kNone, landSlice = kNone;
};

struct DrawPush { // must match struct Draw in shaders/world.hlsli
    Vec3 offset;
    uint32_t flags = 0;
    Vec4 tile;
    uint32_t texColour = 0, sliceColour = 0, texClass = 0, sliceClass = 0;
    float bias = 0, border = 0, spare[2] = {};
};
static_assert(sizeof(DrawPush) == 64, "must match struct Draw");

enum class Pass { Main, Shadow, Environment };

class TerrainSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, MapFile& map);
    void destroy();
    // Worker thread: the picture a square needs
    std::shared_ptr<GroundPicture> makePicture(int level, int column, int row);
    void upload(GroundPicture& picture); // main thread
    void release(GroundPicture& picture);
    void beginDrawing(Pass pass);
    void draw(GeometryPool& pool, const WorldCell& cell, Vec3 offset);

private:
    struct Pool {
        Texture texture;
        std::vector<uint32_t> free;
    };
    std::vector<uint8_t> farPicture(int column, int row, int squares) const; // from the picture of the whole region, 16 pixels per square

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    MapFile* m_map = nullptr;
    int m_pipeline[3] = {};
    Pool m_near, m_far, m_land;
    std::vector<uint8_t> m_farRgb;
    int m_farWidth = 0, m_farHeight = 0;
};

} // namespace gcs

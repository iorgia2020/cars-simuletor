// Trees, bushes, vines, reeds and rocks of the map, made by tools/build_plants.py from real models.
// Near plants have wood and leaves. Their leaves are sorted so that any first part of them covers the whole crown: the farther
// away, the fewer and larger leaves are drawn, without a visible step. Far plants are pictures taken from 24 sides.
#pragma once
#include "assets/AssetManager.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "world/TerrainSystem.h"
#include "world/WorldCell.h"
#include <memory>
#include <string>
#include <vector>

namespace gcs {

class OcclusionMap;
struct WorldStatistics;

struct SquareInView { // a square of the map with its place relative to the origin
    const WorldCell* cell = nullptr;
    Vec3 offset;
    float distance = 0;
};

class VegetationSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets);
    void destroy();
    void setQuality(float detail) { m_detail = detail; } // 1: a leaf triangle for every third pixel of the crown
    void beginFrame(GeometryPool& geometry); // the first time the models go to the graphics card
    void draw(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics);

    static bool isPlant(int kind);
    // Which of several plants of the same kind an object of the map is; a: its first random number, 0..1
    int variant(int kind, float a) const;

private:
    static constexpr int kWoodLevels = 4, kLeafSteps = 12;
    struct Entry { // must match loadEntry in shaders/plant.hlsl
        uint32_t object; // 20 bits number of the object, 12 bits its square
        uint32_t state;  // 16 bits share of the leaves, 8 bits how much of the near model is left while it melts into the picture
    };
    struct Species {
        std::string name;
        int kind = 0;
        bool model = false; // without: only seen from far away
        std::unique_ptr<Model> source; // until it is on the graphics card
        MeshRange wood[kWoodLevels], leaves, fruit;
        const Texture *leaf = nullptr, *bark = nullptr, *barkNormal = nullptr, *far = nullptr, *farNormal = nullptr;
        Vec3 middle; // of the pictures
        float half = 1, height = 1, width = 1;
        float soft = 0.5f, roughness = 0.5f, larger = 2, reach = 1, layers = 1; // layers: of leaves over each other; reach: largest distance of a leaf corner from the point it hangs from
        bool bare = false;                                         // no leaves in winter
        std::vector<Entry> list[kWoodLevels + kLeafSteps + 2];      // this pass: wood, leaves by share, fruit, pictures
    };
    enum { kLeafLists = kWoodLevels, kFruitList = kWoodLevels + kLeafSteps, kFarList };

    const Texture* textureIfThere(AssetManager& assets, const std::string& name);
    void gather(Species& s, const InstanceGroup& g, uint32_t square, Vec3 offset, Pass pass, const ViewConstants& view, const Frustum& frustum, const OcclusionMap* hidden);

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    FrameBuffer m_lists;
    std::vector<Species> m_species;
    std::vector<std::vector<int>> m_ofKind; // numbers in m_species
    float m_detail = 1;
    int m_wood[2] = {}, m_leaves[2] = {}, m_far[3] = {}; // by Pass; the reflections only show the pictures
    int m_farFlat = 0;                                    // for coarse shadow maps
};

} // namespace gcs

// Real buildings and sights with their own measured model: the Parliament, the Parthenon, the windmills of Mykonos ...
// Made by tools/build_landmarks.py: game/data/map/landmarks.bin. Three grades of detail, loaded when one comes near.
#pragma once
#include "core/Jobs.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "world/MapFile.h"
#include "world/TerrainSystem.h"
#include "world/WorldCell.h"
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace gcs {

class OcclusionMap;

class Landmarks {
public:
    ~Landmarks() { close(); }
    void init(Device& device, GraphicsPipeline& pipelines, Jobs& jobs, MapFile& map); // tells the map where no other house may stand: before the first square is built
    void close();
    void update(DVec3 centre, GeometryPool& geometry); // every frame: loads what comes near, forgets what is far away
    void draw(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry, const OcclusionMap* hidden, int& calls, uint64_t& triangles) const;
    void addSolids(const WorldCell& cell, std::vector<Vec3>& corners) const; // walls that stop cars, for this square; any thread
    size_t count() const { return m_places.size(); }

private:
    static constexpr int kGrades = 3;
    struct Block {
        uint32_t at = 0, size = 0, raw = 0;
    };
    struct Ready { // made by a worker
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };
    struct Grade {
        int state = 0; // 0 not here, 1 on its way, 2 here
        std::shared_ptr<Ready> data;
        MeshRange mesh;
    };
    struct Mark {
        std::string name;
        double x = 0, z = 0;
        float y = 0, scale = 0;
        Vec3 lo, hi;
        Block block[kGrades + 1]; // the last one: corners of the triangles that stop a car
        Grade grade[kGrades];
        float away = 1e9f; // metres from the player to its border
    };
    bool read(const Block& b, Bytes& out) const;

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    Jobs* m_jobs = nullptr;
    std::vector<Mark> m_places;
    std::vector<int> m_near;
    void* m_file = nullptr;
    uint64_t m_start = 0;
    mutable std::mutex m_mutex; // of the file
    std::mutex m_doneMutex;
    std::vector<std::tuple<int, int, std::shared_ptr<Ready>>> m_done;
    int m_pipeline[3] = {}, m_running = 0, m_turn = 0;
};

} // namespace gcs

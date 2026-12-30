// The whole map: loads squares around the player on worker threads, removes far ones, draws what is visible
#pragma once
#include <utility>
#include "assets/AssetManager.h"
#include "core/Jobs.h"
#include "render/GeometryPool.h"
#include "render/LightingSystem.h"
#include "world/BuildingSystem.h"
#include "world/GrassSystem.h"
#include "world/MapFile.h"
#include "world/Landmarks.h"
#include "world/Places.h"
#include "world/PropSystem.h"
#include "world/RoadSystem.h"
#include "world/TerrainSystem.h"
#include "world/VegetationSystem.h"
#include "world/WaterSystem.h"
#include "world/WorldCell.h"
#include "world/WorldMaterials.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace gcs {

struct SurfacePoint { // what lies under a point
    double height = 0;
    Vec3 normal{0, 1, 0};
    float toRoad = 1e4f; // distance to the edge of the road, negative on it
    int material = 0;    // on a road: 0 asphalt, 1 stones, 2 dirt
    bool loaded = false;
};

struct Surroundings { // what can be heard around a place
    float sea = 1e4f; // distance to the sea, m; not exact beyond 300 m
    float trees = 0, town = 0; // 0..1
    float tunnel = 0;
};

struct WorldStatistics {
    int squares = 0, waiting = 0, drawnSquares = 0, drawnObjects = 0, drawCalls = 0, hiddenSquares = 0;
    uint64_t triangles = 0;
};

class OcclusionMap;

class WorldManager {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, Jobs& jobs, MapFile& map);
    void destroy();
    void setViewDistance(float quality); // 0.3 .. 2
    void setPlantDetail(float quality) { m_plants.setQuality(quality), m_grass.setQuality(quality); }
    void setPropDetail(float quality) { m_props.setQuality(quality); }

    // Every frame: which squares are needed around the point. budget: bytes that may be sent to the graphics card
    void update(DVec3 centre, Vec3 velocity, uint64_t budget);
    int bareFrames() { return std::exchange(m_bare, 0); }
    float loaded() const { return m_wanted ? float(m_ready) / float(m_wanted) : 0.0f; } // 1: everything around the player is there

    void beginFrame();
    void draw(Pass pass, const ViewConstants& view, DVec3 origin, const OcclusionMap* hidden);

    // For tests: objects of the given kinds (100 * variant + kind, + 500: as its picture for far away) in a row on the ground, wherever they are planted on the map
    void exhibit(DVec3 first, Vec3 step, const std::vector<int>& kinds);
    void showOnlyExhibits(bool on) { m_onlyExhibits = on; }
    void hideLayers(uint32_t bits) { m_hiddenLayers = bits; } // bit: number of the layer; kFarHouses: the boxes far away, kPlants: all plants, kProps: lamps, signs, cars ..., kGrass
    enum : uint32_t { kFarHouses = 16, kPlants = 17, kProps = 18, kGrass = 19 };

    void drawWater(const ViewConstants& view, DVec3 origin, float wind); // after the light
    void setMoving(const std::vector<MovingCar>* cars) { m_props.setMoving(cars); } // the traffic
    void setPlayer(const MovingCar* car) { m_props.setPlayer(car); }
    const std::vector<TrafficModel>& carModels() const { return m_props.cars(); }
    void drawGlass(DVec3 origin); // of cars, bus stops ...: after the light
    void setTime(double seconds) { m_props.setTime(seconds); } // of the traffic lights

    SurfacePoint surface(double x, double z) const;
    std::shared_ptr<WorldCell> nearCell(int column, int row) const; // level 0, for collisions
    Surroundings surroundings(DVec3 place) const; // reads the map: some times per second, not in every frame
    bool isWhite(DVec3 p) const; // on an island of whitewashed towns, the Cyclades
    struct Found {
        DVec3 place;
        float yaw; // of its z axis
        std::string name;
    };
    std::vector<Found> findObjects(int kind, DVec3 near) const; // loaded objects of one kind, the nearest first; 100 + kind of a sign: boards with names
    void collectLamps(DVec3 centre, DVec3 origin, float radius, std::vector<Lamp>& out) const;

    GeometryPool& geometry() { return m_geometry; }
    MapFile& map() { return *m_map; }
    struct LowRoad {
        double x, z;
        float height, shore; // m; to the sea, below 0: in it
        uint32_t road;
    };
    std::vector<LowRoad> lowRoads(double x, double z, float radius) const; // that go below the level of the sea, for tests
    TerrainSystem& terrain() { return m_terrain; }
    RoadSystem& roads() { return m_roads; }
    Places& places() { return m_places; }
    const Places& places() const { return m_places; }
    const WorldStatistics& statistics() const { return m_statistics; }

private:
    using Key = uint64_t;
    struct Slot {
        std::shared_ptr<WorldCell> cell;
        int state = 0; // 1 is being built, 2 is ready to be drawn
        int seen = 0;
    };
    struct Wish {
        float priority;
        int level, column, row;
    };
    static Key key(int level, int column, int row) {
        return Key(level) << 56 | Key(uint32_t(column + 0x800000)) << 28 | Key(uint32_t(row + 0x800000));
    }
    float distance(int level, int column, int row) const;
    bool cover(int level, int column, int row);
    void show(int level, int column, int row);
    float share(int level, int column, int row) const;
    float finer(int level, int column, int row) const;
    void request(int level, int column, int row);
    void build(WorldCell& cell); // worker thread
    bool upload(WorldCell& cell);
    void remove(WorldCell& cell);

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    Jobs* m_jobs = nullptr;
    MapFile* m_map = nullptr;
    WorldMaterials m_materials;
    TerrainSystem m_terrain;
    RoadSystem m_roads;
    WaterSystem m_water;
    struct DryAround {
        double x = 0, z = 0; // middle
        WaterSystem::DryLand land;
    };
    std::shared_ptr<DryAround> m_dry, m_dryNext;
    std::mutex m_dryMutex;
    std::atomic<bool> m_dryWorks{false};
    VegetationSystem m_plants;
    GrassSystem m_grass;
    BuildingSystem m_buildings;
    PropSystem m_props;
    Places m_places;
    Landmarks m_landmarks;
    GeometryPool m_geometry;
    InstancePool m_instances;

    std::unordered_map<Key, Slot> m_slots;
    std::unordered_map<Key, bool> m_covered;
    std::vector<Wish> m_wishes;
    std::vector<std::shared_ptr<WorldCell>> m_shown;
    std::shared_ptr<WorldCell> m_exhibition;
    bool m_onlyExhibits = false;
    uint32_t m_hiddenLayers = 0;
    std::mutex m_doneMutex;
    std::vector<std::shared_ptr<WorldCell>> m_done;    // built, not yet on the graphics card
    std::vector<std::shared_ptr<WorldCell>> m_waiting; // the same, sorted by distance
    std::mutex m_pictureMutex;
    std::unordered_map<Key, std::weak_ptr<GroundPicture>> m_pictures;
    DVec3 m_centre;
    bool m_fineHere = false;
    int m_bare = 0; // frames in which the player stood on a coarse square
    int m_turn = 0, m_wanted = 0, m_ready = 0, m_running = 0;
    float m_reach[kDetailLevels] = {}, m_viewDistance = 90000;
    WorldStatistics m_statistics;
};

} // namespace gcs

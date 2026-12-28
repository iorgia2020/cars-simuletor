// Buildings that can be entered: car dealers and workshops at real places of the map (src/world/map/Venues.cpp).
// Models with walls, furniture and baked light: tools/build_places.py
#pragma once
#include "assets/AssetManager.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "render/LightingSystem.h"
#include "world/MapFile.h"
#include "world/TerrainSystem.h"
#include "world/WorldCell.h"
#include <map>
#include <string>
#include <vector>

namespace gcs {

enum class VenueKind { Dealer = 1, Workshop = 2 };

struct VenueSpot { // a marked place in a building
    DVec3 place;
    float heading = 0; // where a person or a car there looks
};

class Places {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, MapFile& map); // reads venues.bin into the map: before the first square is built
    void upload(GeometryPool& geometry);
    void addSolids(const WorldCell& cell, std::vector<Vec3>& corners) const; // walls and furniture of the buildings of this square

    void update(DVec3 centre, float dt); // every frame: which ones are near
    void draw(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry) const;
    void drawGlass(DVec3 origin, GeometryPool& geometry) const;
    void collectLamps(DVec3 centre, DVec3 origin, std::vector<Lamp>& out) const;
    void room(DVec3 centre, DVec3 origin, Vec4& room, Vec4& axis) const; // the building around the camera, for the light inside

    const gr::Venue* nearest(VenueKind kind, DVec3 from) const; // null: none in Greece
    bool nearestFuel(DVec3 from, DVec3& at) const; // petrol station with room for its pumps
    struct Station {
        float x, z, y, yaw;
    };
    const std::vector<Station>& stations() const { return m_stations; }
    const gr::Venue* inside(DVec3 place, float margin = 0) const; // of the near ones: in the building; margin: metres around it
    const gr::Venue* on(DVec3 place) const;                       // of the near ones: on the lot
    VenueSpot spot(const gr::Venue& v, const char* name) const;
    Vec3 local(const gr::Venue& v, DVec3 place) const; // x to the right when one stands before the building, z towards the road
    DVec3 world(const gr::Venue& v, Vec3 local) const;
    const std::vector<const gr::Venue*>& near() const { return m_near; }

    // Petrol pump: the nozzle in a hand and its hose, for this frame
    void nozzle(DVec3 place, Quat rotation, DVec3 pump);
    void noNozzle() { m_tools.clear(); }
    enum class Thing { Coin, Camera, GateSpeed, GateDrift, Bar, BarLeft, BarRight, Count }; // must match THINGS in tools/build_places.py
    struct Shown {
        Thing thing;
        DVec3 place;
        Quat rotation;
        float light = 0; // of its lamps, 0..1
        Vec3 step;       // its way since the last picture
    };
    std::vector<Shown> things; // of this frame

    // The car lift of a workshop, 0 down .. 1 up
    static constexpr float kLift = 1.65f;
    void lift(const gr::Venue* v, float height) { m_liftOf = v, m_wanted = height; }
    float lifted(const gr::Venue& v) const { return &v == m_liftOf ? m_height : 0; }

private:
    struct Mesh {
        MeshRange solid, glass;
    };
    struct Kind {
        Mesh body, lift;
        std::unique_ptr<Model> source;
        std::map<std::string, std::pair<Vec3, float>> marks;
        std::vector<std::pair<Vec3, Vec3>> blocks;
        Vec3 lo, hi;
    };
    struct Push { // must match struct PlaceDraw in shaders/place.hlsl
        Vec3 offset;
        float sine = 0, cosine = 1, lift = 0, liftBefore = 0, lamps = 1;
        uint32_t sign = 0, mode = 0, spare[2] = {};
        Vec4 turn;
    };
    void each(DVec3 origin, const Frustum& frustum, bool glass, GeometryPool& geometry) const;
    const Kind& kind(const gr::Venue& v) const { return m_kinds[v.kind == 1 ? 0 : 1]; }

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    MapFile* m_map = nullptr;
    const Texture *m_sign = nullptr, *m_murals = nullptr;
    Kind m_kinds[2];
    std::vector<const gr::Venue*> m_near;
    std::vector<Station> m_stations; // of all Greece: tools/road_inspector.cpp -p
    const gr::Venue* m_liftOf = nullptr;
    float m_wanted = 0, m_height = 0, m_before = 0;
    int m_solid[3] = {}, m_glass = 0;
    struct Tool {
        DVec3 place;
        Vec4 turn;
        bool hose;
    };
    std::vector<Tool> m_tools;
    std::unique_ptr<Model> m_toolSource;
    MeshRange m_nozzle, m_hose, m_thing[size_t(Thing::Count)];
    std::unique_ptr<Model> m_thingSource;
};

} // namespace gcs

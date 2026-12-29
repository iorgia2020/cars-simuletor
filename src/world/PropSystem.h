// Everything that stands along the streets: lamps, traffic lights, signs, bus stops, water heaters, petrol stations, and the cars of other people.
// Models: tools/build_props.py and tools/build_traffic.py. Boards with names: SignBoards
#pragma once
#include "assets/AssetManager.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "world/SignBoards.h"
#include "world/TerrainSystem.h"
#include "world/VegetationSystem.h"
#include "world/WorldCell.h"
#include <string>
#include <vector>

namespace gcs {

class OcclusionMap;
struct WorldStatistics;

struct TrafficModel { // one of the real cars on the streets
    std::string name;
    float often = 1;        // how often it is seen
    Vec3 front, rear;       // centre of the right wheels
    float radius = 0.31f;   // of the wheels
    Vec3 lo, hi;            // bounds
    Vec3 eye;               // of the driver
    float hinge[10] = {};   // how far out and where the front doors turn, the rear doors; height and place of the hinge of the hood; of the boot: height or how far out, place, angle, 1: at the side. 0: it does not open
    bool opens() const { return hinge[1] != 0 || hinge[0] != 0; }
    bool rearDoors() const { return hinge[2] != 0; }
    bool boot() const { return hinge[8] != 0; }
    Vec3 steer, axis;       // steering wheel: middle and direction of its shaft; axis 0: it does not turn
};

struct MovingCar { // for the picture; made by the traffic
    int model = -1;
    DVec3 position, before; // of the origin of the model; now and in the last frame
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, beforeX, beforeY, beforeZ;
    Vec3 paint;
    float random = 0, spin = 0, steer = 0;
    float head = 0, tail = 0, brake = 0, left = 0, right = 0; // lamps, 0..1
    float travel[4] = {};  // of the wheels against the body, up
    float steering = 0;    // of the steering wheel, radians
    float open[6] = {};    // doors front left, front right, rear left, rear right, hood, boot; 0..1
    uint32_t who = 0;      // of the car, always the same; 0: nobody sits in it
    int driver = -1;       // this person, -1: anybody
    bool uniform = false;  // police
    bool onlyReflected = false; // another model of it stands in the picture itself
};

class PropSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets);
    void destroy();
    void setQuality(float detail) { m_detail = detail; }
    void beginFrame(GeometryPool& geometry);

    static bool isProp(int kind);
    static bool isParked(int kind); // a car
    int variant(int kind, const float* object) const; // which car stands there. object: the 16 numbers of the map
    // What a car can hit, as triangles: three corners each
    void addSolids(const InstanceGroup& group, std::vector<Vec3>& corners) const;

    void setMoving(const std::vector<MovingCar>* cars) { m_moving = cars; }
    void setPlayer(const MovingCar* car) { m_player = car; } // one more of them, none: the player's car is drawn by CarRenderer
    void drawMoving(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics); // after draw()
    void draw(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics);
    void drawGlass(GeometryPool& geometry, InstancePool& objects); // what the last main pass has found, after the lighting

    void beginSigns(Pass pass, Layer layer);
    void drawSigns(GeometryPool& pool, const WorldCell& cell, Layer layer, Vec3 offset);

    const SignFont& font() const { return m_font; }
    const std::vector<TrafficModel>& cars() const { return m_cars; }
    // Phase of all traffic lights, seconds. 0 red, 1 yellow, 2 green; way: 1 when the road runs from north to south, else 0
    static constexpr double kSignalCycle = 40;
    static int signal(double time, float way);
    void setTime(double time) { m_signalTime = float(std::fmod(time, kSignalCycle)); }

private:
    static constexpr int kLevels = 4;
    struct Thing { // one model
        MeshRange mesh[kLevels], glass[kLevels];
        int levels = 0, car = -1;
        Vec3 middle;
        float radius = 1, height = 1, wide = 1;
        std::vector<uint32_t> list[kLevels]; // this pass: 20 bits number of the object, 12 bits its square
    };
    struct Material { // must match carMaterial in shaders/prop.hlsl
        uint32_t kind, lamp, colour, normal, surface;
        Vec3 paint;
        float roughness, metal, spare[2];
    };
    struct Seen { // glass to draw later
        const Thing* thing;
        int level;
        uint32_t first, count, squares;
        bool moving = false;
    };
    Thing* thing(int kind, int variant);
    void gather(Thing& t, const InstanceGroup& g, uint32_t square, Vec3 offset, Pass pass, const ViewConstants& view, const Frustum& frustum, const OcclusionMap* hidden);
    struct DrawConstants;
    DrawConstants constants(const Thing* t, uint32_t objects) const;

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    FrameBuffer m_lists;
    std::vector<Thing> m_things; // by kind of the map, then the cars
    std::vector<TrafficModel> m_cars;
    std::unique_ptr<Model> m_propSource, m_carSource; // until they are on the graphics card
    struct MaterialSource {
        uint32_t kind, lamp;
        const Texture* textures[3];
        Vec3 colour;
        float roughness, metal;
    };
    std::vector<MaterialSource> m_materials;
    const Texture *m_signs = nullptr, *m_letters = nullptr;
    SignFont m_font;
    std::vector<Seen> m_seen;
    const std::vector<MovingCar>* m_moving = nullptr;
    const MovingCar* m_player = nullptr;
    uint32_t m_movingAt = kNone; // their numbers in this frame's lists
    DVec3 m_movingOrigin;
    uint32_t m_table = 0; // place of the materials in this frame's lists
    bool m_nearest = false; // the finest model: only that one has doors that open
    float m_detail = 1, m_signalTime = 0, m_oftenAll = 0;
    int m_solid[3] = {}, m_boards[3] = {}, m_glass = 0, m_lettering = 0; // by Pass
    int m_driving = 0; // moving cars: their inner side is seen from the cabin
};

} // namespace gcs

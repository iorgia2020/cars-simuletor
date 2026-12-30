// Draws the player's car: body, cabin, glass, wheels, steering wheel, lamps, instruments
#pragma once
#include "assets/AssetManager.h"
#include "garage/CarTuning.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include "vehicle/CarWreckage.h"
#include <string>

namespace gcs {

struct CarPaint {
    const char* name; // as in the price list
    Vec3 colour;      // linear light
    float flakes;     // share of aluminium flakes, 0 for plain colours
    Vec3 flop;        // colour of the flakes at flat angles
    float roughness;
};
const std::vector<CarPaint>& carPaints(const std::string& car); // of the cars with a detailed model
struct CarLeather {
    const char* name;
    Vec3 colour;
};
const std::vector<CarLeather>& carLeathers(const std::string& car);

struct CarOpen { // what stands open, 0 closed .. 1 as far as it goes
    float door[2] = {0, 0}, hood = 0, trunk = 0;
    float rear[2] = {0, 0}; // doors of the back seats
};

struct CarLamps { // 0 off, 1 on; indicators: 0 not used, -1 dark half of the blinking, 1 bright half
    float day = 1, low = 0, high = 0, brake = 0, rear = 0, reverse = 0, left = 0, right = 0;
    float cabin = 0; // light lines and buttons at night
    float screens = 0.35f;
};

struct CarPose { // written by the physics, read by the drawing
    DVec3 position; // of the origin of the model: on the ground, half way between the axles
    Quat rotation;
    struct Wheel {
        Vec3 centre; // in the car
        float steer = 0, camber = 0, spin = 0, speed = 0; // radians, radians per second
        float discHeat = 0;                               // 0 cold .. 1 glowing
    } wheel[4]; // front left, front right, rear left, rear right
    float steering = 0; // angle of the steering wheel, positive to the right
};

class CarRenderer {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry, const std::string& car);
    void initDials(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry); // instead of init(): the instruments of all cars that have no detailed model
    bool showDials(const std::string& car); // of which car; false: it has none
    const std::string& car() const { return m_car; }
    bool canOpen(CarPiece piece) const { return m_hinge[int(piece)].there; }
    void setOpen(const CarOpen& o) { m_open = o; }
    void destroy() { m_parts.clear(); }
    void reduce(); // after init(): makes the coarser meshes, on several threads
    void upload(); // once, inside a frame

    void setPaint(int paint, int leather);
    void setTuning(const CarTuning& t) { m_tuning = t; }
    void setDamage(const CarDamage& d) { m_damage = d.state(), m_broken = d.any(); }
    void setLoose(const std::vector<LoosePart>& parts) { m_loose = &parts; } // stays valid
    void size(CarPiece piece, Vec3& middle, Vec3& half) const { middle = m_middleOf[int(piece)], half = m_halfOf[int(piece)]; }
    void setScreens(uint32_t dial, uint32_t middle) { m_dial = dial, m_middle = middle; } // numbers of their textures
    void setBeat(float seconds, float bass) { m_seconds = seconds, m_bass = bass; } // for the light tubes and the loudspeakers: bass of the music now, 0..1
    void setNeedles(const float (&angles)[8]) { std::copy(angles, angles + 8, m_needle); } // in the order of data/cars/dials.ini: radians from the top, clockwise
    void setDistance(float metres) { m_level = metres < 14 ? 0 : (metres < 38 ? 1 : 2); } // from the camera: how fine it is drawn
    size_t triangles(int level) const; // of the whole car
    void update(const CarPose& pose, const CarLamps& lamps, bool cut);
    // The same model for the cars of other players: put on their state, draw, take back the own one
    struct State {
        CarTuning tuning;
        CarDamage::State damage;
        bool broken = false, stranger = true; // stranger: the dents of the player's car are not on it
        const std::vector<LoosePart>* loose = nullptr;
        CarOpen open, openBefore;
        CarPose pose, before;
        CarLamps lamps;
        int paint = 0, leather = 0, level = 2;
        float bass = 0;
    };
    State state() const { return {m_tuning, m_damage, m_broken, m_stranger, m_loose, m_open, m_openBefore, m_pose, m_before, m_lamps, m_paint, m_leather, m_level, m_bass}; }
    void setState(const State& s);
    void drawSurfaces(DVec3 origin);
    void drawShadow(DVec3 origin);
    void drawLit(DVec3 origin);
    void drawGlass(DVec3 origin);

    Vec3 marker(const std::string& name) const; // places on the model: eye, lamps, exhausts
    const std::vector<Vec3>& pipes() const { return m_pipes; } // ends of the exhaust as from the factory
    Vec3 markerDirection(const std::string& name) const;
    Vec3 wheelCentre(int w) const { return m_wheelCentre[w]; }

private:
    enum class Kind { Body, Glass, Steering, Wheel, Needle };
    struct Part {
        Kind kind = Kind::Body;
        int wheel = 0;
        Tune place = Tune::Count; // drawn only with this option of this place
        int option = 0; // -1: with any but the first
        CarPiece piece = CarPiece::Body;
        bool second = false; // hangs on the second hinge of the hood or of the boot (Smart: cover of the engine, lower flap)
        int set = -1; // belongs to the instruments of this car
        bool inner = false;            // the back of the metal, only seen when something is broken
        std::vector<uint32_t> indices; // empty: all of the source
        std::vector<Vertex> vertices;  // empty: those of the source
        const ModelPart* source = nullptr;
        MeshRange mesh, less[2]; // less: with fewer triangles, for a distance and for shadows
        std::vector<Vertex> lessVertices[2];
        std::vector<uint32_t> lessIndices[2];
        Vec3 pivot;
        Mat4 now, before; // in the car, or for the wheels too
    };
    struct Constants { // must match cbuffer Car in shaders/car.hlsl
        Mat4 world, previous;
        Vec4 paint, flop, seat, lights, lights2, cabin;
        uint32_t part[4]; // part[2]: m_kind
        Vec4 wheel;
        uint32_t textures[16];
        Vec4 rim, rim2, caliper, tips, kit, kit2;
        Vec4 mirror[3]; // middle of the glass on the left, inside, on the right; in the car
        Vec4 shell, neon; // colour of the frame, flakes; colour of the light tubes, how far the loudspeakers swing now
        Vec4 hole[6];     // cut out for loudspeakers: middle, radius
    };
    struct Hole {
        Tune place = Tune::Count;
        int option = 0;
        CarPiece piece = CarPiece::Body;
        Vec4 at;
    };
    bool mounted(Tune place, int option) const { return place == Tune::Count || (option < 0 ? m_tuning[place] > 0 : m_tuning[place] == option); }
    bool drawn(const Part& p, bool glass) const { return (p.kind == Kind::Glass) == glass && mounted(p.place, p.option) && (!p.inner || m_broken) && p.set == m_set && !(p.place == Tune::BootSound && m_open.hood > 0.05f); } // the boxes come out to get at the engine below them
    void drawAll(int pipe, bool glass, DVec3 origin, int level);
    int m_level = 0;
    Vec4 m_mirror[3];
    void bind(const Part& p, const Mat4& world, const Mat4& previous);
    void extras(const std::string& folder);
    void named(const ModelPart& s); // a model that already comes in pieces
    void pipes(GraphicsPipeline& pipelines);
    void cut(const Part& whole); // the body: into its pieces
    void frame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const;
    Mat4 hanging(CarPiece piece, const CarOpen& open, bool second = false) const;
    Mat4 local(const Part& p, const CarPose& pose, const CarOpen& open, bool earlier = false) const;

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    GeometryPool* m_geometry = nullptr;
    Model m_model, m_extra;
    CarTuning m_tuning;
    CarDamage::State m_damage;
    bool m_broken = false, m_pieces = false; // pieces: doors, hood and so on are parts of the model
    std::string m_car;
    int m_kind = 0; // its place in CarCatalogue::kDetailed
    float m_pipeZ = 2.2f;
    std::vector<Vec3> m_pipes;
    struct Hinge {
        bool there = false;
        Vec3 at, axis;
        float most = 0; // radians
    } m_hinge[kPieces], m_hinge2[kPieces];
    std::vector<Hole> m_holes;
    float m_seconds = 0, m_bass = 0;
    CarOpen m_open, m_openBefore;
    const std::vector<LoosePart>* m_loose = nullptr;
    Vec3 m_middleOf[kPieces], m_halfOf[kPieces];
    std::vector<Part> m_parts;
    Vec3 m_wheelCentre[4], m_axis{0, 0.38f, 0.92f};
    std::vector<const Texture*> m_textures;
    const Texture* m_signs2 = nullptr;
    CarPose m_pose, m_before;
    CarLamps m_lamps;
    int m_paint = 0, m_leather = 0;
    uint32_t m_dial = 0, m_middle = 0;
    float m_needle[8] = {}, m_needleBefore[8] = {};
    int m_set = -1; // of the instruments
    std::vector<std::string> m_sets;
    std::vector<Vec3> m_setAxis;
    Vec3 m_dialAxis{0, 0, 1};
    bool m_first = true, m_uploaded = false, m_stranger = false;
    int m_surfacePipe = 0, m_shadowPipe = 0, m_litPipe = 0, m_glassPipe = 0;
};

} // namespace gcs

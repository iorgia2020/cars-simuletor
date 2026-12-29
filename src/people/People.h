// People: skeletons, movements and how they are drawn. The data comes from tools/build_people.py
#pragma once
#include "assets/AssetManager.h"
#include "people/Face.h"
#include "render/GeometryPool.h"
#include "render/GraphicsPipeline.h"
#include <array>
#include <map>
#include <string>
#include <vector>

namespace gcs {

constexpr int kMostBones = 64;

struct Pose { // turns of the bones against the bone above them
    Vec3 root;             // of the hips, in the space of the person: feet at 0, looks along -z
    Quat turn[kMostBones];
};
struct Placed { // the same in the space of the person
    Vec3 at[kMostBones];
    Quat turn[kMostBones];
};
enum class Limb { LeftArm, RightArm, LeftLeg, RightLeg };

struct Rim { // of a steering wheel, as a ring with round section
    Vec3 centre, axis{0, 0.42f, 0.90f}; // towards the driver
    float radius = 0.182f, tube = 0.0165f; // to the middle of the section; half of its thickness
};

// Where a hand is while the wheel is turned by so many radians (positive to the right): it goes with the rim as far as an arm can,
// then lets go and takes it again further back. The hands do this in turn, one of them always holds. Returns the angle for hold()
float handPlace(bool left, float steering, float& loose);

class PeopleData {
public:
    void load(); // ends the program when the file is missing
    struct Person {
        std::string name;
        Vec3 rest[kMostBones];
        Vec3 pivot[kFaceParts]; // of the parts of the face, in the pose of the model
        Mat4 inverse[kMostBones];
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        uint32_t counts[3] = {}; // indices: body, head, hair and glasses
        float size = 1;          // height of the hips against the person who made the movements
    };
    struct Move {
        std::string name;
        int pictures = 0;
        float seconds = 1, speed = 0; // m/s when it goes forward
        bool loop = false;
        std::vector<Vec3> root;
        std::vector<Quat> turn;
    };
    int person(const std::string& name) const;
    int move(const std::string& name) const; // ends the program when there is none
    const Person& person(int i) const { return m_people[size_t(i)]; }
    const Move& move(int i) const { return m_moves[size_t(i)]; }
    int people() const { return int(m_people.size()); }
    int bone(const char* name) const;
    int bones() const { return m_bones; }

    void sample(int move, float seconds, Pose& out) const; // goes round when the movement does
    static void blend(Pose& a, const Pose& b, float t, int bones); // into a
    void place(int person, const Pose& p, Placed& out) const;
    // Bends an arm or a leg until hand or foot is at the target; pole: where elbow or knee points. weight 0..1
    void reach(int person, Pose& p, Limb limb, Vec3 target, Vec3 pole, float weight) const;
    void turnTo(int person, Pose& p, int bone, Quat world, float weight) const; // direction of one bone in the space of the person
    void curl(Pose& p, bool left, float angle) const; // the fingers
    void takeArm(Pose& to, const Pose& from, float weight) const; // the right arm and a part of the head from another movement
    // The hand closes around the rim: palm outside, fingers behind it until they touch, the thumb on the side of the driver.
    // angle: of the place on the rim, 0 at the right, counted upwards (Grip.cpp)
    // loose: 0 holds, 1 is on its way to another place
    void hold(int person, Pose& p, bool left, const Rim& rim, float angle, float loose = 0) const;

private:
    int m_bones = 0;
    int m_parent[kMostBones] = {};
    std::string m_name[kMostBones];
    bool m_rightArm[kMostBones] = {};
    std::vector<Person> m_people;
    std::vector<Move> m_moves;
};

bool isWoman(const PeopleData& data, int person);

struct PersonView { // one person in the picture
    int model = 0;
    DVec3 position;
    Quat rotation;
    Pose pose;
    float light = 1;       // share of the light of the sky, less in a car
    bool headless = false; // seen from its own eyes
    Vec3 tint{1, 1, 1};    // of the clothes
    Face face;
    bool phone = false;    // in the right hand
    float tall = 1;        // not everybody has the same height
};

class PeopleRenderer {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry, const PeopleData& data);
    void begin(bool cut); // of a frame
    void add(uint32_t number, const PersonView& v); // number: always the same one for the same person
    void upload();        // once, inside a frame
    void draw(DVec3 origin, const Frustum* frustum = nullptr);
    void drawShadow(DVec3 origin);

private:
    struct Seen {
        PersonView view;
        Mat4 now[kMostBones], before[kMostBones]; // in the space of the person
        DVec3 positionBefore;
        Quat rotationBefore;
        uint64_t frame = 0;
    };
    void bind(const Seen& s, DVec3 origin, int part);
    MeshRange range(const Seen& s, DVec3 origin, int part, bool shadow) const; // fewer triangles far away. part -1: all of them
    static constexpr int kLess = 2;
    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    GeometryPool* m_geometry = nullptr;
    const PeopleData* m_data = nullptr;
    std::vector<MeshRange> m_mesh, m_phone;
    MeshRange makePhone(int person) const;
    struct Part {
        uint32_t first = 0, count = 0; // indices
    };
    std::vector<std::array<Part, 3 * (kLess + 1)>> m_parts; // of every person: body, head, hair, as they are and with fewer triangles
    std::vector<const Texture*> m_textures; // five for each person: body, its bumps, head, its bumps, hair
    std::map<uint32_t, Seen> m_seen;
    uint64_t m_frame = 0;
    bool m_cut = true, m_uploaded = false;
    int m_solid = 0, m_shadow = 0, m_head = 0;
};

} // namespace gcs

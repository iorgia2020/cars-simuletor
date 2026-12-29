// The player as a person: sits at the steering wheel, gets out, walks, works on the car, gets in again
#pragma once
#include "people/Bystander.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

struct CarPlaces { // where a person sits and stands, in the space of the car
    Vec3 eye{-0.36f, 1.13f, 0.36f};
    Vec3 foot{0.115f, -0.695f, -0.660f}; // ankle over the accelerator, from the eye
    Rim rim; // of the steering wheel
    float half = 0.93f, front = -2.28f, rear = 2.38f, height = 1.39f;
    Vec3 wheel[4];
};

struct WalkInput {
    Vec2 move;         // x right, y forward, -1..1, seen from the camera
    bool run = false;
    Vec2 look;         // radians since the last frame
    float zoom = 0;
};

class OnFoot {
public:
    enum class Stage { Seated, Leaving, Walking, Entering, Working };
    void init(const PeopleData& data);
    void choose(int person) { m_person = person; }
    Stage stage() const { return m_stage; }
    bool outside() const { return m_stage != Stage::Seated; } // the camera follows the person
    bool walking() const { return m_stage == Stage::Walking; }

    // side: -1 through the left door, 1 the right one, 0: where there is room. False: there is no room
    bool leave(VehicleSystem& car, const CarPlaces& places, int side = 0);
    void enter(VehicleSystem& car, const CarPlaces& places);
    void reset(VehicleSystem& car); // back in the seat at once
    void hurry() { m_t = m_stage == Stage::Leaving ? 1.0f : 0.0f, m_open.door[m_side > 0] = 1; } // leaving and entering while the picture is dark: this car's doors do not open
    void put(VehicleSystem& car, DVec3 feet, float heading); // on foot at this place at once
    // Works at a place until rest() is called. how: "crouch", "bend", "stand", "table"
    void work(const std::string& how, DVec3 feet, float heading);
    void rest();
    bool busy() const { return m_stage == Stage::Working && m_workTime > m_workIntro; } // the hands are at the car
    void talk(bool on) { m_talk = on; }
    void watch(const DVec3* eyes) { m_watch = eyes ? *eyes : DVec3{}, m_watches = eyes != nullptr; } // looks there with head and eyes
    void carry(bool on, const DVec3* target = nullptr) { m_carries = on, m_reaches = target != nullptr, m_hand = target ? *target : DVec3{}; } // a tool in the right hand

    void update(VehicleSystem& car, const CarPlaces& places, const WalkInput& in, float dt);
    void camera(Camera& out, const VehicleSystem& car, const WorldManager& map, bool cut, float dt);
    bool view(PersonView& out, const VehicleSystem& car) const; // false: nobody is seen
    void turnCamera(float yaw) { m_yaw = yaw; }

    CarOpen want;                                   // doors, hood, trunk: what the player chose
    const CarOpen& open() const { return m_open; }  // how far they are now
    float doorSide() const { return float(m_side); }

    DVec3 feet() const { return m_feet; }
    float heading() const { return m_heading; }
    float speed() const { return m_speed; }
    Vec3 inCar(const VehicleSystem& car) const; // feet in the space of the car
    int steps = 0; // that touched the ground since the start, for the sound
    bool onRoof = false;

private:
    void driving(const VehicleSystem& car, const CarPlaces& places, Pose& out) const; // in the space of the car
    void between(const VehicleSystem& car, const CarPlaces& places, float t, Pose& out) const; // 0 in the seat .. 1 beside the car
    Vec3 spot(const CarPlaces& places, int side) const { return {float(side) * (places.half + 0.46f), 0, places.eye.z - 0.02f}; }
    void fade() { m_from = m_pose, m_fade = 1; }

    const PeopleData* m_data = nullptr;
    int m_person = 0, m_head = 0;
    Stage m_stage = Stage::Seated;
    int m_side = -1;
    float m_t = 0, m_time = 0; // 0 in the seat .. 1 beside the car
    CarOpen m_open;
    float m_closeWait = 0;
    bool m_closeDoor = false;
    DVec3 m_feet, m_start;
    float m_heading = 0, m_startHeading = 0, m_ground = 0; // ground: height at the spot beside the car, in the car
    float m_speed = 0, m_phase = 0, m_lookWait = 9, m_lookTime = -1;
    float m_yaw = 0, m_pitch = -0.12f, m_distance = 3.0f, m_far = 3.0f;
    DVec3 m_eye;
    std::string m_how;
    float m_workTime = 0, m_workIntro = 0;
    bool m_workEnd = false, m_talk = false;
    float m_outro = 0;
    Pose m_pose, m_from; // in the space of the person, or of the car while in it
    float m_fade = 0;
    bool m_carries = false, m_reaches = false;
    LivingFace m_face{77};
    HeadTurn m_turnHead;
    DVec3 m_watch;
    bool m_watches = false;
    DVec3 m_hand;
    int m_idle = 0, m_look = 0, m_walk = 0, m_run = 0, m_sit = 0, m_stand = 0, m_crouchIn = 0, m_crouch = 0, m_crouchOut = 0, m_mid = 0, m_table = 0, m_talking = 0;
};

} // namespace gcs

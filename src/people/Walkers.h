// People on the pavements: they walk along the houses and round the corners, cross where nobody comes, stand and talk, look at cars, jump aside
#pragma once
#include "people/Bystander.h"
#include "people/Talk.h"
#include "traffic/RoadLanes.h"

namespace gcs {

class Walkers {
public:
    struct Around { // what they see
        const RoadLanes* net = nullptr;
        DVec3 eye;                     // of the picture
        Vec3 look;
        float many = 0;                // 0 .. 1
        bool jump = false;             // the player is somewhere else now
        DVec3 car;                     // of the player
        Vec3 carForward, carVelocity;
        float carHalf = 2.3f, carWide = 0.95f;
        bool drives = false, fine = false; // the player sits in it; it is worth a look
        DVec3 feet;                    // of the player on foot
        bool horn = false;
        std::vector<std::pair<DVec3, Vec3>> cars;     // other cars and their speed
        std::function<bool(DVec3&)> ground;           // puts a place on the ground; false: there is none
        std::function<bool(DVec3, Vec3)> blocked;     // something stands on this way
        std::function<void(uint32_t, bool, Moment)> says; // number, woman, what
    };
    void init(const PeopleData& data) { m_data = &data; }
    void clear() { m_all.clear(); }
    void update(const Around& a, float dt);
    struct Walker {
        uint32_t number = 0;
        Bystander body;
        int road = -1;
        bool left = false, back = false; // side of the drawn road; walks against its direction
        float s = 0, off = 0, tall = 1, pace = 1.3f;
        uint32_t partner = 0;            // walks or stands with this one
        bool leads = true, stands = false, greeted = false, crossing = false, phones = false, texts = false;
        float wait = 0, fright = 0, said = 0, admire = 0;
    };
    const std::vector<Walker>& all() const { return m_all; }
    Bystander* find(uint32_t number);
    std::vector<DVec3> onRoad() const; // those who cross: the cars wait for them
    std::string check(const Around& a) const; // for tests

private:
    struct Strip {
        DVec3 place;
        Vec3 along;
        float room = 0; // width of the pavement
    };
    static bool strip(const RoadLanes& net, int road, bool left, float s, float off, Strip& out);
    bool enter(const Around& a, bool anywhere);
    void plan(Walker& w, const Around& a);
    Walker* partnerOf(const Walker& w);
    const PeopleData* m_data = nullptr;
    std::vector<Walker> m_all;
    const void* m_net = nullptr;
    size_t m_netRoads = 0;
    double m_netX = 0;
    DVec3 m_nearEye;
    std::vector<std::pair<int, float>> m_near; // roads around the eye, and the sum of their weights
    Random m_random{90210};
    uint32_t m_number = 0;
    float m_wait = 0, m_quiet = 0;
};

float peopleOfHour(float hour); // share of the people of midday

} // namespace gcs

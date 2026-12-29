// The people in the cars around: every car has its own driver, some have passengers. They steer, brake, look into the mirrors and at the player
#pragma once
#include "people/Bystander.h"
#include "people/Seated.h"
#include "world/PropSystem.h"
#include <map>

namespace gcs {

const std::vector<int>& everydayPeople(const PeopleData& data); // models without the player's own and without work clothes
bool isWoman(const PeopleData& data, int person);
Vec3 clothes(uint32_t dice);                                     // another tint for everybody

class Occupants {
public:
    void init(const PeopleData& data, const std::vector<TrafficModel>& models);
    void clear() { m_cars.clear(); }
    // eye: of the picture; player: where the player is. Only cars near enough to look into
    void update(const std::vector<MovingCar>& cars, DVec3 eye, DVec3 player, float dt);
    void away(uint32_t who, bool out) { m_out[who] = out; } // the driver has got out
    int driver(uint32_t who, int special = -1) const;       // which person sits there
    template <class F> void each(F f) const {               // number, view
        for (const auto& [who, c] : m_cars)
            for (size_t i = 0; i < c.seats.size(); i++)
                if (c.shown && !(i == 0 && gone(who))) f(who * 4 + uint32_t(i) + 0x10000000u, c.seats[i].view);
    }
    int count() const; // people in the picture
    static constexpr float kFar = 42;

private:
    bool gone(uint32_t who) const {
        const auto i = m_out.find(who);
        return i != m_out.end() && i->second;
    }
    struct Seat {
        Vec3 eye;
        PersonView view;
        LivingFace face;
        HeadTurn head;
        float time = 0, look = 0, tall = 1;
        int aim = 0; // 0 ahead, 1 left mirror, 2 right mirror, 3 the one above, 4 the player, 5 neighbour, 6 out of the window
    };
    struct Car {
        std::vector<Seat> seats; // the first one drives
        CarPlaces places;
        Driving driving;
        Vec3 forward, velocity;
        float speed = 0;
        bool shown = false, fresh = true;
        uint64_t frame = 0;
    };
    const PeopleData* m_data = nullptr;
    const std::vector<TrafficModel>* m_models = nullptr;
    std::map<uint32_t, Car> m_cars;
    std::map<uint32_t, bool> m_out;
    Random m_random{4711};
    uint64_t m_frame = 0;
};

} // namespace gcs

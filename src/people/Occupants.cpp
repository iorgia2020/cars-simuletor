#include "people/Occupants.h"
#include <algorithm>
#include <iterator>

namespace gcs {

const std::vector<int>& everydayPeople(const PeopleData& data) {
    static std::vector<int> list;
    if (list.empty())
        for (const char* n : {"woman", "dealer", "saleswoman", "brother", "master", "tasos", "leonidas", "rea", "sofia", "eleni", "marina", "katerina", "anna", "petros", "thanasis", "sam", "kostas", "giannis", "erik", "alexis"}) list.push_back(data.person(n));
    return list;
}
bool isWoman(const PeopleData& data, int person) {
    const std::string& n = data.person(person).name;
    for (const char* w : {"woman", "saleswoman", "rea", "sofia", "eleni", "marina", "katerina", "anna"})
        if (n == w) return true;
    return false;
}
Vec3 clothes(uint32_t dice) { // multiplies the colour of the cloth: skin and hair stay
    static const Vec3 tints[] = {{1, 1, 1}, {1, 1, 1}, {0.55f, 0.65f, 0.95f}, {1.15f, 0.55f, 0.50f}, {0.60f, 0.95f, 0.65f}, {1.35f, 1.30f, 1.20f}, {0.50f, 0.50f, 0.52f}, {1.25f, 1.05f, 0.70f}, {0.80f, 0.62f, 0.95f}, {0.55f, 0.90f, 1.0f}};
    return tints[hash32(dice * 31u + 5u) % std::size(tints)];
}

void Occupants::init(const PeopleData& data, const std::vector<TrafficModel>& models) { m_data = &data, m_models = &models; }

int Occupants::driver(uint32_t who, int special) const {
    if (special >= 0) return special;
    const auto& list = everydayPeople(*m_data);
    return list[hash32(who * 7919u + 13u) % list.size()];
}

int Occupants::count() const {
    int n = 0;
    each([&](uint32_t, const PersonView&) { n++; });
    return n;
}

void Occupants::update(const std::vector<MovingCar>& cars, DVec3 eye, DVec3 player, float dt) {
    static const Rim rims[] = {
#include "world/SteeringRims.inc"
    };
    m_frame++;
    std::vector<std::pair<float, const MovingCar*>> near;
    for (const MovingCar& c : cars) {
        const float d = length(c.position - eye);
        if (c.who && c.model >= 0 && d < kFar) near.push_back({d, &c});
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (near.size() > 12) near.resize(12);
    for (const auto& [far, m] : near) {
        Car& c = m_cars[m->who];
        const TrafficModel& t = (*m_models)[size_t(m->model)];
        const Quat q = fromAxes(m->x, m->y, m->z);
        c.frame = m_frame;
        c.shown = true;
        if (c.seats.empty()) {
            const uint32_t dice = hash32(m->who * 2654435761u);
            c.places.eye = t.eye;
            if (size_t(m->model) < std::size(rims)) c.places.rim = rims[m->model];
            auto seat = [&](Vec3 e, int person, uint32_t k) {
                Seat s;
                s.eye = e;
                s.view.model = person;
                s.view.tint = m->uniform ? Vec3{1, 1, 1} : clothes(dice + k * 77);
                s.view.light = 0.34f;
                s.face = LivingFace(dice + k);
                s.time = float((dice >> 3) % 100) * 0.11f + float(k) * 2;
                c.seats.push_back(s);
            };
            const auto& list = everydayPeople(*m_data);
            const int officer = m->uniform ? m_data->person("officer") : -1;
            seat(t.eye, driver(m->who, m->uniform ? officer : m->driver), 0);
            const Vec3 beside{-t.eye.x, t.eye.y, t.eye.z};
            const bool work = m->driver >= 0 && !m->uniform; // a rival drives alone
            if (!work && (m->uniform || dice % 100 < 34)) seat(beside, m->uniform ? m_data->person("kostas") : list[hash32(dice + 5) % list.size()], 1);
            if (!work && !m->uniform && t.rearDoors() && dice % 100 < 13) seat({t.eye.x * 0.95f, t.eye.y - 0.01f, t.eye.z + 0.84f}, list[hash32(dice + 6) % list.size()], 2);
            if (!work && !m->uniform && t.rearDoors() && dice % 100 < 7) seat({-t.eye.x * 0.95f, t.eye.y - 0.01f, t.eye.z + 0.84f}, list[hash32(dice + 7) % list.size()], 3);
        }
        // What the car does to them
        const Vec3 forward = m->z * -1.0f, moved = Vec3(m->position - m->before);
        const float speed = dot(moved, forward) / std::max(dt, 1e-3f);
        const bool jump = c.fresh || length(moved) > 6;
        const float yaw = jump ? 0 : (c.forward.x * forward.z - c.forward.z * forward.x) / std::max(dt, 1e-3f), push = jump ? 0 : (speed - c.speed) / std::max(dt, 1e-3f);
        c.driving.sway = damp(c.driving.sway, clamp(yaw * speed * 0.017f, -0.11f, 0.11f), 0.22f, dt);
        c.driving.nod = damp(c.driving.nod, clamp(push * 0.010f, -0.09f, 0.05f), 0.18f, dt);
        c.driving.steering = damp(c.driving.steering, m->steering, 0.05f, dt);
        c.driving.brake = damp(c.driving.brake, m->brake > 0.5f ? 1.0f : 0.0f, 0.06f, dt), c.driving.gas = damp(c.driving.gas, m->brake > 0.5f ? 0.0f : 0.4f, 0.15f, dt);
        c.forward = forward, c.speed = speed, c.fresh = false;
        const Vec3 toPlayer = rotate(conjugate(q), Vec3(player + Vec3{0, 1.2f, 0} - m->position));
        const float playerFar = length(toPlayer);
        for (size_t i = 0; i < c.seats.size(); i++) {
            Seat& s = c.seats[i];
            s.time += dt;
            if (i == 0) sitAtWheel(*m_data, s.view.model, c.places, c.driving, s.time, s.view.pose);
            else sitBeside(*m_data, s.view.model, s.eye, c.driving, s.time, s.view.pose);
            s.view.position = m->position, s.view.rotation = q;
            // Eyes: mostly on the road, for moments in the mirrors, at the neighbour, at the player beside them
            s.look -= dt;
            if (s.look <= 0) {
                const float u = m_random.unit();
                const bool slow = std::fabs(speed) < 2;
                if (i == 0) {
                    s.aim = playerFar < 12 && u < (slow ? 0.55f : 0.16f) ? 4 : (u < 0.30f ? 1 + int(m_random.next() % 3) : (c.seats.size() > 1 && u < (slow ? 0.60f : 0.38f) ? 5 : 0));
                    s.look = s.aim == 0 ? m_random.range(1.5f, 5) : (s.aim < 4 ? m_random.range(0.4f, 0.9f) : m_random.range(0.8f, slow ? 2.6f : 1.1f));
                } else {
                    s.aim = playerFar < 14 && u < 0.3f ? 4 : (u < 0.55f ? 6 : (u < 0.75f ? 5 : 0));
                    s.look = m_random.range(1.2f, 4.5f);
                }
            }
            const float side = s.eye.x < 0 ? -1.0f : 1.0f;
            Vec3 at = s.eye + Vec3{c.driving.steering * 1.6f, -0.6f, -22};
            if (s.aim == 1) at = s.eye + Vec3{-0.55f, -0.16f, -0.62f};
            if (s.aim == 2) at = s.eye + Vec3{1.25f, -0.16f, -0.62f};
            if (s.aim == 3) at = s.eye + Vec3{0.36f, 0.14f, -0.50f};
            if (s.aim == 4) at = toPlayer;
            if (s.aim == 5) at = i == 0 ? Vec3{-s.eye.x, s.eye.y, s.eye.z} : Vec3{c.places.eye.x, c.places.eye.y, c.places.eye.z};
            if (s.aim == 6) at = s.eye + Vec3{side * 6, -0.8f, -3.5f};
            const DVec3 world = m->position + rotate(q, at);
            s.head.update(*m_data, s.view.model, s.view.pose, m->position, q, &world, s.face, false, {}, 0.05f, dt, nullptr);
            s.view.face = s.face.face();
        }
    }
    std::erase_if(m_cars, [&](const auto& c) { return c.second.frame + 200 < m_frame; });
    for (auto& [who, c] : m_cars)
        if (c.frame != m_frame) c.shown = false, c.fresh = true;
}

} // namespace gcs

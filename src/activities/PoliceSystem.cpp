#include "activities/PoliceSystem.h"
#include "core/Log.h"
#include "physics/PhysicsWorld.h"
#include "world/WorldManager.h"

namespace gcs {

namespace {
constexpr float kStep = 2, kLong = 900; // m
constexpr float kTop[4] = {0, 47, 57, 67};          // m/s of the patrol cars by heat
constexpr float kPower[4] = {0, 95, 130, 175};      // W/kg
constexpr float kCourage[4] = {0, 6.4f, 7.4f, 8.4f}; // m/s2 in bends
} // namespace

void PoliceSystem::clear() {
    if (m_physics)
        for (Patrol& p : m_patrols)
            if (p.body != UINT32_MAX) m_physics->removeVehicle(p.body);
    m_patrols.clear(), m_drawn.clear(), m_beacons.clear(), m_trail.clear();
    m_state = State::Quiet;
    m_heat = 0, m_attention = m_losing = m_catching = m_time = m_after = 0, m_nearest = 1e9f, m_end = 0;
}

bool PoliceSystem::at(float s, DVec3& p, Vec3& along) const {
    if (m_trail.size() < 3) return false;
    const float first = m_trail.front().s;
    const float q = clamp((s - first) / kStep, 0, float(m_trail.size()) - 2.001f);
    const size_t i = size_t(q);
    const float t = q - float(i);
    const Point &a = m_trail[i], &b = m_trail[i + 1];
    p = {a.at.x + (b.at.x - a.at.x) * double(t), a.at.y + (b.at.y - a.at.y) * double(t), a.at.z + (b.at.z - a.at.z) * double(t)};
    const Point &c = m_trail[i > 1 ? i - 2 : 0], &d = m_trail[std::min(i + 3, m_trail.size() - 1)];
    along = normalize(Vec3(d.at - c.at));
    return true;
}
float PoliceSystem::bend(float s) const {
    DVec3 p;
    Vec3 a, b;
    if (!at(s - 5, p, a) || !at(s + 5, p, b)) return 0;
    return std::fabs(std::atan2(a.x * b.z - a.z * b.x, a.x * b.x + a.z * b.z)) / 10;
}

void PoliceSystem::begin(int heat, const Now& now) {
    if (m_model < 0) { // white, with a light on the roof
        const auto& models = m_world->carModels();
        for (size_t i = 0; i < models.size(); i++)
            if (models[i].name == "Seat Leon") m_model = int(i);
        if (m_model < 0) m_model = 0;
    }
    m_heat = std::clamp(heat, 1, 3);
    m_state = State::Hunt;
    m_losing = m_catching = m_time = m_after = 0;
    began = true;
    for (int i = int(m_patrols.size()); i < m_heat; i++) {
        Patrol p;
        p.s = std::max(m_end - 130 - 16 * float(i), m_trail.empty() ? 0 : m_trail.front().s + 2);
        p.v = std::max(std::fabs(now.speed) * 1.08f, 14.0f);
        p.shown.model = -1;
        p.shown.random = 0.31f + 0.17f * float(i);
        m_patrols.push_back(p);
    }
    log::info("police: %d cars, trail %.0f m", m_heat, m_trail.empty() ? 0.0 : double(m_end - m_trail.front().s));
}

void PoliceSystem::drive(Patrol& p, size_t number, const Now& now, float dt) {
    const float gap = m_end - p.s, own = std::fabs(now.speed);
    const float keep = 7.5f + 9.0f * float(number);
    const float top = clamp(now.top * (0.90f + 0.04f * float(m_heat)), 36, kTop[m_heat]);
    float wish = top;
    // In a sharp bend that comes quickly they sometimes go too wide. So a slow car can lose them in narrow streets
    p.missed = std::max(p.missed - dt, 0.0f);
    if (p.s > p.looked + 24) {
        p.looked = p.s;
        DVec3 q;
        Vec3 a, b;
        if (p.v > 9 && at(p.s, q, a) && at(p.s + 24, q, b) && dot(a, b) < 0.55f && gap > 12) {
            const float luck = float(hash32(uint32_t(int(p.s)) * 2654435761u ^ uint32_t(number)) & 1023) / 1023;
            if (luck < 0.62f - 0.12f * float(m_heat)) p.missed = 1.6f + 1.6f * luck;
        }
    }
    if (p.missed > 0) wish = std::min(wish, 2.5f);
    for (float ahead = 0; ahead < 10 + p.v * 1.6f && ahead < gap; ahead += 7) { // bends in front
        const float most = std::sqrt(kCourage[m_heat] * (now.wet ? 0.8f : 1.0f) / std::max(bend(p.s + ahead), 1e-4f));
        wish = std::min(wish, std::sqrt(sqr(most) + 2 * 6.5f * ahead));
    }
    wish = std::min(wish, std::max(own + (gap - keep) * 0.55f, 0.0f));
    if (m_state != State::Hunt) wish = std::min(wish, m_state == State::Caught ? 6.0f * saturate((gap - keep) / 6) : std::max(p.v - 4 * dt - 0.02f, 0.0f));
    const float before = p.v;
    if (wish > p.v) p.v = std::min(p.v + std::min(7.0f, kPower[m_heat] / std::max(p.v, 6.0f)) * (1 - saturate(p.v / top) * 0.4f) * dt, wish);
    else p.v = std::max(p.v - 8.5f * dt, wish);
    p.a = damp(p.a, (p.v - before) / dt, 0.1f, dt);
    p.s = std::min(p.s + p.v * dt, m_end - 5.2f);
    const float beside = m_heat > 1 ? (number & 1 ? 1.1f : -0.9f) : 0.0f;
    p.side = damp(p.side, beside * saturate(p.v / 8), 0.6f, dt);
}

void PoliceSystem::settle(Patrol& p, PhysicsWorld& physics, float dt) {
    const TrafficModel& m = m_world->carModels()[size_t(m_model)];
    DVec3 middle;
    Vec3 along;
    if (!at(p.s, middle, along)) return;
    const Vec3 right = normalize(Vec3{-along.z, 0, along.x});
    const float yaw = std::atan2(along.x, -along.z), old = p.yaw;
    p.yaw = p.placed ? p.yaw + wrapAngle(yaw - p.yaw) * (1 - std::exp(-dt * 9)) : yaw;
    DVec3 place = middle + right * p.side;
    // The ground below it: the trail knows the height of the player's car
    const GroundHit h = physics.ray({place.x, place.y + 1.3, place.z}, {0, -3.2f, 0}, false);
    if (h.hit && h.distance > 0.4f && p.body == UINT32_MAX) place.y += double(1.3f - h.distance);
    place.y = p.placed && std::fabs(place.y - p.position.y) < 3 ? p.position.y + (place.y - p.position.y) * double(1 - std::exp2(-dt / 0.03f)) : place.y;
    const Vec3 f = normalize(Vec3{std::sin(p.yaw), along.y, -std::cos(p.yaw)});
    p.forward = p.placed ? normalize(lerp(p.forward, f, 1 - std::exp(-dt * 12))) : f;
    p.up = normalize(cross(cross(p.forward, {0, 1, 0}), p.forward));
    p.position = place;
    const float turning = wrapAngle(p.yaw - old) / std::max(dt, 1e-4f), base = m.rear.z - m.front.z;
    p.steer = damp(p.steer, p.v > 1 && p.placed ? clamp(std::atan(turning * base / p.v), -0.5f, 0.5f) : 0, 0.08f, dt);
    p.lean = damp(p.lean, p.placed ? clamp(turning * p.v * 0.0045f, -0.05f, 0.05f) : 0, 0.12f, dt);
    p.spin = std::fmod(p.spin - p.v * dt / m.radius, 2 * kPi);
    p.placed = true;
}

void PoliceSystem::update(const Now& now, PhysicsWorld& physics, float dt) {
    m_physics = &physics;
    if (!(dt > 0)) return;
    dt = std::min(dt, 0.1f);
    m_clock += dt;
    m_drawn.clear(), m_beacons.clear();
    // The trail
    if (m_trail.empty()) m_trail.push_back({now.place, m_end});
    for (int k = 0; k < 40; k++) {
        const Vec3 d = now.place - m_trail.back().at;
        const float l = std::hypot(d.x, d.z);
        if (l > 60) return clear(); // the player is somewhere else
        if (l < kStep) break;
        m_end += kStep;
        m_trail.push_back({m_trail.back().at + d * (kStep / l), m_end});
    }
    while (m_trail.size() > size_t(kLong / kStep)) m_trail.pop_front();

    const float kmh = std::fabs(now.speed) * 3.6f, over = kmh - now.limit;
    if (m_state == State::Quiet) {
        m_rest = std::max(m_rest - dt, 0.0f);
        if (!now.allowed) m_attention = std::max(m_attention - dt * 0.05f, 0.0f);
        else if (over > 45 && m_rest <= 0) m_attention += dt * clamp((over - 30) / 2600, 0.004f, 0.045f);
        else m_attention = std::max(m_attention - dt * 0.012f, 0.0f);
        if (now.allowed && now.hit > 5 && kmh > 25) m_attention += 0.22f;
        if (m_attention >= 1 && now.allowed && m_trail.size() > 80 && kmh > 30) {
            m_attention = 0;
            begin(over > 110 ? 2 : 1, now);
        }
        return;
    }
    m_time += dt;
    m_nearest = 1e9f;
    for (size_t i = 0; i < m_patrols.size(); i++) {
        Patrol& p = m_patrols[i];
        const TrafficModel& m = m_world->carModels()[size_t(m_model)];
        if (p.body != UINT32_MAX && !p.free && physics.vehicleWasHit(p.body)) p.free = true, p.away = 0, physics.letGo(p.body);
        if (p.free) { // an ordinary body until it can go on
            const PhysicsWorld::Motion q = physics.vehicle(p.body);
            p.forward = rotate(q.rotation, {0, 0, -1}), p.up = rotate(q.rotation, {0, 1, 0});
            p.position = q.position - rotate(q.rotation, physics.vehicleCentre(p.body));
            p.v = std::max(dot(q.velocity, p.forward), 0.0f);
            p.spin = std::fmod(p.spin - p.v * dt / m.radius, 2 * kPi);
            p.away += dt;
            if (p.away > 1.3f && p.up.y > 0.8f && length(q.spin) < 1.5f) { // back on the trail, at the nearest point that is behind the player
                float best = 1e9f, s = p.s;
                for (const Point& t : m_trail)
                    if (const float d = length(Vec3(t.at - p.position)); d < best && t.s < m_end - 6) best = d, s = t.s;
                if (best < 9) {
                    physics.removeVehicle(p.body), p.body = UINT32_MAX, p.free = false;
                    p.s = s, p.yaw = std::atan2(p.forward.x, -p.forward.z);
                    const Vec3 d = p.position - m_trail[size_t(clamp((s - m_trail.front().s) / kStep, 0, float(m_trail.size() - 1)))].at;
                    DVec3 q2;
                    Vec3 along;
                    if (at(s, q2, along)) p.side = clamp(dot(d, normalize(Vec3{-along.z, 0, along.x})), -6, 6);
                }
            }
        } else {
            if (p.s < m_trail.front().s + 1) p.s = m_trail.front().s + 1; // left far behind
            drive(p, i, now, dt);
            settle(p, physics, dt);
        }
        const float distance = length(Vec3(p.position - now.place));
        if (!(distance == distance) || !p.placed) continue;
        m_nearest = std::min(m_nearest, distance);
        if (!p.free) {
            if (p.body == UINT32_MAX && distance < 60 && distance > 5.4f) p.body = physics.addVehicle(m.lo, m.hi, m.front, m.rear, m.radius);
            if (p.body != UINT32_MAX && distance > 85) physics.removeVehicle(p.body), p.body = UINT32_MAX;
            if (p.body != UINT32_MAX) {
                const Vec3 z = -p.forward, x = normalize(cross(p.up, z)), y = cross(z, x);
                physics.guideVehicle(p.body, p.position, fromAxes(x, y, z), p.forward * p.v);
            }
        }
        MovingCar& o = p.shown;
        const bool first = o.model < 0;
        o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
        o.model = m_model, o.position = p.position;
        Vec3 z = -p.forward, x = normalize(cross(p.up, z)), y = normalize(cross(z, x) + x * p.lean);
        x = normalize(cross(y, z));
        o.x = x, o.y = y, o.z = z;
        if (first) o.before = o.position, o.beforeX = x, o.beforeY = y, o.beforeZ = z;
        o.paint = {0.74f, 0.75f, 0.76f};
        o.spin = p.spin, o.steer = p.steer;
        o.head = 1, o.tail = 1, o.brake = p.a < -0.8f || p.v < 0.05f ? 1.0f : 0.0f;
        o.steering = damp(o.steering, clamp(p.steer * 13, -7.0f, 7.0f), 0.05f, dt);
        o.who = 0x03000001u + uint32_t(&p - m_patrols.data()), o.uniform = true;
        m_drawn.push_back(o);
        const float t = std::fmod(m_clock * 2.4f + 0.37f * float(i), 1.0f);
        const bool lit = m_state != State::Lost;
        auto blink = [&](float at_) { const float q = std::fmod(t + at_, 1.0f); return lit && (q < 0.10f || (q > 0.16f && q < 0.26f)) ? 1.0f : 0.0f; };
        m_beacons.push_back({p.position + y * m.hi.y + z * (m.lo.z * 0.5f + m.hi.z * 0.5f + 0.10f), fromAxes(x, y, z), blink(0), blink(0.5f)});
    }
    if (m_state == State::Hunt) {
        if (!now.allowed) { // a race begins, the player gets out ...
            m_state = State::Lost, m_after = 0;
            return;
        }
        m_losing = m_nearest > 105 + 22 * float(m_heat) ? m_losing + (m_time > 10 ? dt / 12 : 0.0f) : std::max(m_losing - dt / 5, 0.0f);
        m_catching = m_nearest < 15 && std::fabs(now.speed) < 1.6f && m_time > 2 ? m_catching + dt / 2.6f : std::max(m_catching - dt / 1.5f, 0.0f);
        if ((m_heat == 1 && m_time > 45 && kmh > 60) || (m_heat == 2 && m_time > 100 && kmh > 60)) {
            const float t = m_time;
            begin(m_heat + 1, now);
            began = false, more = true, m_time = t;
        }
        if (m_losing >= 1) m_state = State::Lost, m_after = 0, escaped = true, m_rest = 60;
        else if (m_catching >= 1) m_state = State::Caught, m_after = 0, caught = true, m_rest = 60;
    } else {
        m_after += dt;
        if ((m_after > 4 && m_nearest > 130) || (m_after > 25 && m_nearest > 60)) {
            const float rest = m_rest;
            clear();
            m_rest = rest;
        }
    }
}

std::vector<PoliceSystem::Heard> PoliceSystem::heard() const {
    std::vector<Heard> h;
    for (const Patrol& p : m_patrols)
        if (p.placed) h.push_back({p.position, p.forward * p.v, p.v, m_state == State::Hunt});
    return h;
}

} // namespace gcs

#include "vehicle/CarDamage.h"
#include "core/Log.h"
#include <algorithm>
#include <cstdio>

namespace gcs {

void CarDamage::hit(Vec3 place, Vec3 across, Vec3 way, float speed, const Body& body) {
    if (speed < 2.2f) return;
    m_body = body;
    // The energy of the hit goes into the metal: the depth grows a little slower than the speed
    float depth = std::min(0.0135f * std::pow(speed - 1.6f, 1.12f), 0.42f);
    way.y *= 0.4f;
    if (length(way) < 0.1f) return;
    way = normalize(way);
    const float wide = length(across);
    const int more = wide > 0.75f ? 2 : (wide > 0.25f ? 1 : 0); // a wall leaves a row of dents
    depth *= 1 - 0.08f * float(more);
    for (int k = -more; k <= more; k++) add(place + (more ? across * (0.92f * float(k) / float(more)) : Vec3{}), way, depth * (k ? 0.93f : 1.0f));
    m_number++;
    judge();
}

void CarDamage::add(Vec3 place, Vec3 way, float depth) {
    // On the skin of the car, not on the simple shape for the collisions
    place.x = clamp(place.x, -m_body.half, m_body.half);
    place.z = clamp(place.z, m_body.front, m_body.rear);
    place.y = clamp(place.y, 0.35f, m_body.height);
    for (Dent& o : m_dents) // the same place again: deeper
        if (length(o.place - place) < 0.28f && dot(normalize(o.push), way) > 0.6f) {
            const float now = length(o.push), sum = std::min(std::sqrt(now * now + depth * depth) + 0.10f * std::min(now, depth), 0.45f);
            o.push = normalize(o.push + way * depth) * sum;
            o.radius = std::max(o.radius, 0.26f + sum * 1.5f);
            return;
        }
    if (m_dents.size() == kMost) { // the smallest one is forgotten
        auto least = std::min_element(m_dents.begin(), m_dents.end(), [](const Dent& a, const Dent& b) { return length(a.push) < length(b.push); });
        if (length(least->push) >= depth) return;
        m_dents.erase(least);
    }
    m_dents.push_back({place, way * depth, 0.26f + depth * 1.5f});
}

float CarDamage::near(Vec3 p, float reach) const {
    float sum = 0;
    for (const Dent& d : m_dents) sum += sqr(length(d.push) * (1 - smoothstep(reach * 0.35f, reach, length(d.place - p))));
    return std::sqrt(sum);
}

void CarDamage::judge() {
    const float front = m_body.front, rear = m_body.rear, half = m_body.half;
    State s;
    auto step = [](float v, float a, float b) { return v > b ? 2 : (v > a ? 1 : 0); };
    const float nose = near({0, 0.5f, front}, 1.15f), tail = near({0, 0.5f, rear}, 1.15f);
    const float noseLeft = near({-half * 0.75f, 0.5f, front + 0.15f}, 0.95f), noseRight = near({half * 0.75f, 0.5f, front + 0.15f}, 0.95f);
    const float tailLeft = near({-half * 0.75f, 0.6f, rear - 0.1f}, 0.95f), tailRight = near({half * 0.75f, 0.6f, rear - 0.1f}, 0.95f);
    s.piece[size_t(CarPiece::FrontBumper)] = step(std::max({nose, noseLeft, noseRight}), 0.10f, 0.215f);
    s.piece[size_t(CarPiece::RearBumper)] = step(std::max({tail, tailLeft, tailRight}), 0.10f, 0.215f);
    s.piece[size_t(CarPiece::MirrorLeft)] = step(near({-half - 0.05f, 0.95f, -0.45f}, 0.95f), 0.05f, 0.075f);
    s.piece[size_t(CarPiece::MirrorRight)] = step(near({half + 0.05f, 0.95f, -0.45f}, 0.95f), 0.05f, 0.075f);
    s.hood = 0.13f * smoothstep(0.07f, 0.36f, std::max(nose, (noseLeft + noseRight) * 0.5f));
    s.trunk = 0.16f * smoothstep(0.09f, 0.36f, std::max(tail, (tailLeft + tailRight) * 0.5f));
    s.leanFront = noseLeft >= noseRight ? 1.0f : -1.0f;
    s.leanRear = tailLeft >= tailRight ? 1.0f : -1.0f;
    s.lamp = {noseLeft > 0.055f, noseRight > 0.055f, tailLeft > 0.06f, tailRight > 0.06f};
    const float left = near({-half, 0.8f, 0.1f}, 1.25f), right = near({half, 0.8f, 0.1f}, 1.25f);
    s.glass[Windscreen] = std::max(nose - 0.16f, near({0, 1.1f, -0.5f}, 1.0f)) > 0.06f ? 1 : 0; // laminated: it cracks, but it stays
    s.glass[BackWindow] = step(std::max(tail - 0.12f, near({0, 1.2f, 1.6f}, 0.9f)), 0.05f, 0.14f);
    s.glass[SideLeft] = step(left, 0.08f, 0.13f);
    s.glass[SideRight] = step(right, 0.08f, 0.13f);
    const float zf = front + 0.85f, zr = rear - 0.95f;
    const Vec3 hub[4] = {{-half, 0.34f, zf}, {half, 0.34f, zf}, {-half, 0.34f, zr}, {half, 0.34f, zr}};
    for (size_t i = 0; i < 4; i++) s.wheel[i] = smoothstep(0.06f, 0.36f, near(hub[i], 1.0f));
    s.radiator = smoothstep(0.13f, 0.30f, nose);
    s.engine = smoothstep(0.18f, 0.60f, nose);
    for (size_t i = 0; i < 4; i++) s.wheel[i] = std::max(s.wheel[i] - m_mended[i], 0.0f);
    s.engine = std::max(s.engine - m_mended[4], 0.0f);
    s.radiator = std::max(s.radiator - m_mended[5], 0.0f);
    m_state = s;
}

void CarDamage::mendWheel(int w) {
    m_mended[size_t(w)] += m_state.wheel[size_t(w)] * 0.92f; // the axle behind it is still a little bent
    m_number++;
    judge();
}
void CarDamage::mendEngine() {
    m_mended[4] += m_state.engine * 0.75f;
    m_number++;
    judge();
}
void CarDamage::mendRadiator() {
    m_mended[5] += m_state.radiator * 0.90f;
    m_number++;
    judge();
}

void CarDamage::load(const Ini& f, const std::string& section) {
    *this = CarDamage();
    m_body = {clamp(f.number(section, "front", -2.28f), -4, -1), clamp(f.number(section, "rear", 2.38f), 1, 4), clamp(f.number(section, "half", 0.93f), 0.5f, 1.4f), clamp(f.number(section, "height", 1.39f), 0.8f, 3)};
    for (size_t i = 0; i < kMost; i++) {
        const std::string name = "dent" + std::to_string(i);
        if (!f.has(section, name)) break;
        Dent d;
        if (std::sscanf(f.text(section, name).c_str(), "%f %f %f %f %f %f %f", &d.place.x, &d.place.y, &d.place.z, &d.push.x, &d.push.y, &d.push.z, &d.radius) != 7) break;
        const float depth = length(d.push);
        if (!(depth > 0.001f) || !(depth < 0.5f) || !(length(d.place) < 6) || !(d.radius > 0.1f) || !(d.radius < 1.2f)) continue; // a damaged file
        m_dents.push_back(d);
    }
    for (size_t i = 0; i < m_mended.size(); i++) m_mended[i] = clamp(f.number(section, "mended" + std::to_string(i), 0), 0, 1);
    m_number = unsigned(m_dents.size());
    if (any()) judge();
}

void CarDamage::save(Ini& f, const std::string& section) const {
    if (!any()) return;
    f.set(section, "front", m_body.front), f.set(section, "rear", m_body.rear), f.set(section, "half", m_body.half), f.set(section, "height", m_body.height);
    for (size_t i = 0; i < m_mended.size(); i++)
        if (m_mended[i] > 0) f.set(section, "mended" + std::to_string(i), m_mended[i]);
    for (size_t i = 0; i < m_dents.size(); i++) {
        const Dent& d = m_dents[i];
        f.set(section, "dent" + std::to_string(i), format("%.3f %.3f %.3f %.4f %.4f %.4f %.3f", double(d.place.x), double(d.place.y), double(d.place.z), double(d.push.x), double(d.push.y), double(d.push.z), double(d.radius)));
    }
}

} // namespace gcs

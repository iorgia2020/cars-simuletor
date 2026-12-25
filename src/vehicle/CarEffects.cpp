#include "vehicle/CarEffects.h"

namespace gcs {

void CarEffects::reset() {
    for (int i = 0; i < 4; i++) m_mist[i] = m_smoke[i] = m_dust[i] = m_heat[i] = 0;
    m_steam = 0;
}

int CarEffects::due(float& rest, float perSecond, float dt) {
    rest += perSecond * dt;
    int n = int(rest);
    rest -= float(n);
    return std::min(n, 6);
}

void CarEffects::update(const VehicleSystem& car, const WeatherView& weather, float temperature, ParticleSystem& out, float dt) {
    const VehiclePhysics& p = car.physics();
    const CarPose& pose = car.pose();
    Vec3 forward = rotate(pose.rotation, {0, 0, -1}), right = rotate(pose.rotation, {1, 0, 0}), up = rotate(pose.rotation, {0, 1, 0}), v = p.velocity();
    float speed = length(v);
    Random& r = m_random;
    auto spread = [&](float a) { return right * r.range(-a, a) + up * r.range(0, a) + forward * r.range(-a, a); };
    for (int i = 0; i < 4; i++) {
        const WheelState& w = p.wheel(i);
        const TyreData& t = p.data().axle[i / 2].tyre;
        Vec3 side = rotate(axisAngle(up, -w.steer), right);
        if (!w.contact.touches || w.load < 200) {
            out.trace(i, {}, {}, 0, 0);
            m_heat[i] = damp(m_heat[i], 0, 0.5f, dt);
            continue;
        }
        DVec3 place = w.contact.point;
        Ground g = w.contact.ground;
        bool hard = g == Ground::Asphalt || g == Ground::OldAsphalt || g == Ground::Stones || g == Ground::Pavement;
        float wet = std::max(weather.wetness * (weather.wetness > 0.15f ? 1.0f : 0.0f), saturate(w.contact.water * 120));

        // Water that the tread throws up behind the wheel
        if (hard && wet > 0.1f && speed > 6) {
            float share = wet * smoothstep(6, 32, speed);
            for (int n = due(m_mist[i], 14 + 62 * share, dt); n > 0; n--) {
                Particle q;
                q.position = place + forward * r.range(-0.45f, -0.20f) + side * r.range(-0.13f, 0.13f) + up * r.range(0.03f, 0.20f);
                q.velocity = v * r.range(0.30f, 0.62f) + up * (speed * r.range(0.02f, 0.085f)) + spread(speed * 0.035f);
                q.size = r.range(0.07f, 0.16f);
                q.growth = 0.55f + speed * 0.045f;
                q.life = r.range(0.45f, 0.95f) + speed * 0.012f;
                q.alpha = 0.055f + 0.15f * share;
                q.colour = {0.80f, 0.82f, 0.84f};
                q.drag = 2.6f;
                q.lift = -1.2f;
                q.turn = r.unit(), q.seed = r.unit();
                out.add(q);
            }
        }
        // Rubber gets hot and burns
        float work = hard ? std::max(w.slide - 1.8f, 0.0f) * std::min(w.load, 9000.0f) * 1e-4f * (1 - saturate(wet * 1.6f)) : 0;
        m_heat[i] = damp(m_heat[i], saturate(work * 0.30f), work * 0.30f > m_heat[i] ? 0.12f : 0.35f, dt);
        if (m_heat[i] > 0.10f) {
            for (int n = due(m_smoke[i], 10 + 75 * m_heat[i], dt); n > 0; n--) {
                Particle q;
                q.position = place + forward * r.range(-0.25f, 0.05f) + side * r.range(-0.12f, 0.12f) + up * r.range(0.02f, 0.12f);
                q.velocity = v * r.range(0.15f, 0.40f) + up * r.range(0.3f, 1.3f) + spread(0.7f);
                q.size = r.range(0.12f, 0.24f);
                q.growth = r.range(0.9f, 1.7f);
                q.life = r.range(1.0f, 2.6f);
                q.alpha = 0.07f + 0.27f * m_heat[i];
                q.colour = {0.83f, 0.83f, 0.85f};
                q.drag = 1.8f;
                q.lift = 0.45f;
                q.turn = r.unit(), q.seed = r.unit();
                out.add(q);
            }
        }
        // Dust of dry ground
        bool loose = !hard && g != Ground::Water;
        float dry = 1 - saturate(wet * 2.5f);
        if (loose && dry > 0 && (speed > 2 || w.slide > 1)) {
            float strength = saturate(speed / 22 + w.slide / 9) * dry * (g == Ground::Grass ? 0.35f : (g == Ground::Hard ? 0.7f : 1.0f));
            for (int n = due(m_dust[i], 6 + 48 * strength, dt); n > 0; n--) {
                Particle q;
                q.position = place + forward * r.range(-0.35f, -0.05f) + side * r.range(-0.15f, 0.15f) + up * r.range(0.02f, 0.15f);
                q.velocity = v * r.range(0.15f, 0.45f) + up * r.range(0.3f, 1.2f + speed * 0.03f) + spread(0.8f);
                q.size = r.range(0.14f, 0.26f);
                q.growth = 0.8f + speed * 0.05f;
                q.life = r.range(1.0f, 2.8f);
                q.alpha = 0.10f + 0.28f * strength;
                q.colour = g == Ground::Sand ? Vec3{0.62f, 0.52f, 0.36f} : (g == Ground::Dirt ? Vec3{0.52f, 0.43f, 0.31f} : Vec3{0.46f, 0.37f, 0.25f});
                q.drag = 1.5f;
                q.lift = 0.10f;
                q.turn = r.unit(), q.seed = r.unit();
                out.add(q);
            }
        }
        float rubber = hard ? smoothstep(1.2f, 5.0f, w.slide) * saturate(w.load / 5200) * (1 - 0.85f * saturate(wet * 2)) : 0;
        out.trace(i, place, side, t.width * 0.86f, rubber);
    }

    // Steam of the exhaust on cold days; more of it while the engine is cold
    const Engine& e = p.engine();
    if (e.running()) m_cold = damp(m_cold, 0, 90, dt);
    float air = smoothstep(15, 4, temperature);
    if (e.running() && air > 0.05f && speed < 14) {
        for (int n = due(m_steam, 18 + 30 * saturate(e.airFlow() * 4), dt); n > 0; n--) {
            Particle q;
            bool outer = r.unit() > 0.5f, right_ = r.unit() > 0.5f;
            Vec3 pipe{(outer ? 0.62f : 0.50f) * (right_ ? 1.0f : -1.0f), 0.33f, 2.30f};
            q.position = pose.position + rotate(pose.rotation, pipe);
            q.velocity = v + forward * -r.range(0.7f, 1.8f + 8 * saturate(e.airFlow() * 3)) + spread(0.12f);
            q.size = r.range(0.035f, 0.06f);
            q.growth = 0.42f;
            q.life = r.range(0.5f, 1.1f) + m_cold * 0.8f;
            q.alpha = air * (0.05f + 0.09f * m_cold);
            q.colour = {0.9f, 0.9f, 0.92f};
            q.drag = 2.2f;
            q.lift = 0.5f;
            q.turn = r.unit(), q.seed = r.unit();
            out.add(q);
        }
    }
}

} // namespace gcs

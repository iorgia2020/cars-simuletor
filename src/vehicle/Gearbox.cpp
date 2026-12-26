#include "vehicle/Gearbox.h"

namespace gcs {

void GearboxData::read(const Ini& f) {
    const char* s = "gearbox";
    gears = f.needAll(s, "gears", 1);
    reverse = f.need(s, "reverse");
    final = f.need(s, "final");
    efficiency = f.need(s, "efficiency");
    fixed = f.flag(s, "fixed", false);
    if (fixed) {
        converter = 0;
        inertia = f.need(s, "inertia");
        return;
    }
    shiftTime = f.need(s, "shift_time");
    converter = f.need(s, "converter");
    converterGain = f.need(s, "converter_gain");
    inertia = f.need(s, "inertia");
}

void Gearbox::reset() {
    m_selector = Selector::Park;
    m_gear = m_shift = 0;
    m_time = m_hold = m_lock = m_capacity = m_cut = m_blip = 0;
    m_since = 10;
}

void Gearbox::engage(int gear) {
    m_selector = Selector::Drive;
    m_gear = std::clamp(gear, 1, gears());
    m_shift = 0;
    m_cut = m_blip = 0;
}

float Gearbox::ratio(int gear) const {
    if (gear == 0) return 0;
    if (gear < 0) return -m_d.reverse * m_d.final;
    return m_d.gears[size_t(std::min(gear, gears()) - 1)] * m_d.final;
}

bool Gearbox::select(Selector s, float speed) {
    if (s == m_selector) return true;
    if (s == Selector::Park && std::fabs(speed) > 1.0f) return false;
    if (s == Selector::Reverse && speed > 1.5f) return false;
    if (s == Selector::Drive && speed < -1.5f) return false;
    m_selector = s;
    m_shift = 0;
    m_lock = 0;
    m_since = 0;
    m_hold = 0;
    m_gear = s == Selector::Reverse ? -1 : (s == Selector::Drive ? 1 : 0);
    return true;
}

void Gearbox::converter(float engine, float input, float& pump, float& turbine) const {
    pump = turbine = 0;
    auto flow = [](float ratio) { return ratio < 0.7f ? 1.0f : std::max(1 - sqr((ratio - 0.7f) / 0.3f), 0.0f); };
    if (engine >= input) {
        float ratio = engine > 1 ? input / engine : 1, gain = std::max(1.0f, m_d.converterGain - (m_d.converterGain - 1) * std::max(ratio, 0.0f) / 0.85f);
        pump = m_d.converter * engine * engine * flow(ratio);
        turbine = pump * gain;
    } else if (input > 1) { // the car pushes the engine
        pump = turbine = -0.6f * m_d.converter * input * input * flow(std::max(engine, 0.0f) / input);
    }
}

void Gearbox::change(int gear, const GearboxInput& in) {
    m_shift = gear > m_gear ? 1 : -1;
    m_gear = gear;
    m_time = 0;
    m_since = 0;
    float quick = in.programme >= 2 ? 0.8f : (in.programme == 1 ? 1.0f : 1.6f);
    m_length = m_d.shiftTime * quick * (m_shift > 0 ? lerp(1.7f, 1.0f, smoothstep(0.2f, 0.7f, in.pedal)) : 1.0f);
}

void Gearbox::control(const GearboxInput& in, float dt) {
    m_refused = false;
    m_since += dt;
    m_hold = std::max(m_hold - dt, 0.0f);
    float falling = (m_lastPedal - in.pedal) / dt;
    m_lastPedal = in.pedal;
    if (falling > 2.5f && in.programme > 0) m_calm = 1.6f; // foot off the pedal quickly: a bend comes, keep the gear
    if (std::fabs(in.sideways) > 4.5f || (in.brake > 0.05f && in.programme > 0)) m_calm = std::max(m_calm, 0.7f);
    m_calm = std::max(m_calm - dt, 0.0f);

    const float toRpm = 30 / kPi;
    if (m_selector == Selector::Drive && m_shift == 0) {
        auto rpmIn = [&](int g) { return std::max(in.outputSpeed, 0.0f) * ratio(g) * toRpm; };
        float limit = in.engineLimit * toRpm, p = saturate(in.pedal);
        bool paddles = in.manual || m_hold > 0;
        if (in.up || in.down) {
            int g = m_gear + (in.up ? 1 : -1);
            bool possible = g >= 1 && g <= gears() && rpmIn(g) < limit - 120 && (in.down || rpmIn(g) > 850);
            if (possible) change(g, in);
            else m_refused = true;
            if (!in.manual) m_hold = 7;
        } else if (paddles) {
            if (m_gear > 1 && rpmIn(m_gear) < 950) change(m_gear - 1, in);
        } else {
            static const float ups[3][5] = {{1750, 2050, 3000, 4900, 6950}, {2300, 2900, 4200, 6200, 7050}, {3600, 4300, 5600, 6800, 7080}};
            static const float downs[3][5] = {{1050, 1200, 1450, 2100, 3500}, {1350, 1600, 2050, 3000, 4100}, {2200, 2500, 3100, 3900, 4500}};
            auto look = [&](const float* t) {
                float x = p * 4;
                int i = std::min(int(x), 3);
                return lerp(t[i], t[i + 1], x - float(i));
            };
            int prog = std::clamp(in.programme, 0, 2);
            float scale = limit / 7200; // the tables are for an engine that turns up to 7200
            float up = std::min(look(ups[prog]) * scale, limit - 130), down = look(downs[prog]) * scale;
            if (in.brake > 0.15f && prog > 0) down = std::max(down, (prog == 2 ? 3400.0f : 2500.0f) * scale); // engine braking, ready for the way out of the bend
            float now = rpmIn(m_gear), engine = in.engineSpeed * toRpm;
            bool top = m_gear < gears();
            if (top && ((now > up && m_calm <= 0) || engine > limit - 90 || now > limit - 130) && m_since > 0.28f && !(in.slipping && now < limit - 200)) {
                if (rpmIn(m_gear + 1) > 900) change(m_gear + 1, in);
            } else if (m_gear > 1 && now < down && m_since > (in.pedal > 0.6f ? 0.18f : 0.45f)) {
                int g = m_gear - 1;
                while (g > 1 && in.pedal > 0.8f && rpmIn(g) < down * 0.98f && rpmIn(g - 1) < up * 0.93f) g--; // over several gears at once
                if (rpmIn(g) < up * 0.95f) change(g, in);
            }
        }
    }

    // The clutches
    float input = in.outputSpeed * ratio(), slip = in.engineSpeed - input, capacity = 1000;
    m_cut = 0;
    m_blip = 0;
    if (m_gear == 0) {
        m_capacity = 0;
        m_lock = 0;
        m_shift = 0;
        return;
    }
    if (m_d.fixed) {
        m_capacity = 6000;
        m_lock = 1;
        return;
    }
    if (m_shift != 0) {
        m_time += dt;
        float t = m_time / m_length;
        if (m_shift > 0) {
            // The new clutch takes over and pulls the engine down to the new speed, the engine gives less torque meanwhile
            float pull = in.engineInertia * std::max(slip, 0.0f) / std::max((1.05f - t) * m_length, 0.02f), carry = std::max(in.engineTorque, 0.0f);
            m_cut = carry > 1 ? std::min(pull / carry, 0.92f) : 0;
            m_capacity = clamp(carry * (1 - m_cut) + pull, 40, capacity);
            if (std::fabs(slip) < 5 || t > 2.2f) m_shift = 0;
        } else {
            // Open, the engine revs up to the new speed by itself, then close
            m_blip = std::min(input, in.engineLimit - 10);
            m_capacity = 45;
            if (slip > -7 || m_time > 0.30f) {
                m_shift = 0;
                m_since = std::max(m_since - 0.05f, 0.0f);
            }
        }
        if (m_shift == 0) m_lock = 1;
    } else {
        // The lock-up clutch bridges the converter soon after the start
        float rpm = input * toRpm;
        bool close = m_gear > 0 && rpm > (m_lock > 0 ? 980.0f : 1350.0f) && (in.engineSpeed * 0.80f < input || rpm > 2400);
        m_lock = close ? std::min(m_lock + dt / 0.22f, 1.0f) : std::max(m_lock - dt / 0.10f, 0.0f);
        m_capacity = capacity * m_lock * m_lock;
    }
}

} // namespace gcs

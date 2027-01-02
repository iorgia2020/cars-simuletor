#include "vehicle/Engine.h"

namespace gcs {

void EngineData::read(const Ini& f) {
    const char* s = "engine";
    displacement = f.need(s, "displacement") * 0.001f;
    idle = f.need(s, "idle");
    limit = f.need(s, "limit");
    inertia = f.need(s, "inertia");
    torque = f.need(s, "torque");
    power = f.need(s, "power") * 1000;
    electric = f.flag(s, "electric", false);
    recovery = f.number(s, "recovery", 0);
    if (electric) return;
    air = f.need(s, "air");
    fillingRpm = f.numbers(s, "filling_rpm");
    filling = f.needAll(s, "filling", std::max<size_t>(fillingRpm.size(), 2));
    std::vector<float> d = f.needAll(s, "drag", 2);
    dragConstant = d[0];
    dragPerRpm = d[1];
    boost = f.need(s, "boost");
    turboEnergy = f.need(s, "turbo_energy");
    turbine = f.need(s, "turbine");
    pops = int(f.number(s, "pops", 0));
}

void Engine::init(const EngineData& d) {
    m_d = d;
    reset(false);
}

void Engine::reset(bool running) {
    m_running = m_awake = running;
    m_cranking = m_cut = false;
    speed = running && !m_d.electric ? m_d.idle * kPi / 30 : 0;
    m_torque = m_turboPressure = m_energy = m_plate = m_load = m_airFlow = m_idleSum = m_blowOff = 0;
    m_pressure = 1;
    m_gate = 1;
}

void Engine::start() {
    if (m_running || m_cranking) return;
    if (m_d.electric) {
        m_running = true;
        return;
    }
    m_cranking = true;
    m_crankTime = 0;
}

float Engine::filling(float rpm) const {
    const auto &x = m_d.fillingRpm, &y = m_d.filling;
    if (rpm <= x.front()) return y.front();
    for (size_t i = 1; i < x.size(); i++)
        if (rpm < x[i]) return lerp(y[i - 1], y[i], (rpm - x[i - 1]) / (x[i] - x[i - 1]));
    return y.back();
}

float Engine::fullTorque(float rpm) const { return std::min(m_d.torque, m_d.power / std::max(rpm * kPi / 30, 10.0f)); }

void Engine::motor(float pedal, float most, float allowed, float dt) {
    float n = rpm(), full = fullTorque(n) * saturate((m_d.limit - n) / 200), p = clamp(pedal, 0, 1), target = 0;
    if (m_running) {
        target = std::min(p * (0.5f + 0.5f * p) * full, most) * allowed;
        if (p < 0.02f) target = -std::min(m_d.recovery, fullTorque(n)) * smoothstep(4, 40, speed);
    }
    m_torque = m_demand = damp(m_torque, target, 0.018f, dt);
    m_load = saturate(std::fabs(m_torque) / m_d.torque);
    m_plate = p;
    float power = m_torque * speed;
    fuelUsed += (power > 0 ? power / 0.90f : power * 0.70f) * dt / 3.6e6f + (m_running ? 0.6f / 3600 * dt : 0.0f); // 600 W for everything else
}

void Engine::control(float pedal, float most, float allowed, float shiftCut, float blip, float dt) {
    if (m_d.electric) return motor(pedal, most, allowed, dt);
    float n = rpm(), fill = filling(n), drag_ = drag(n);

    if (m_cranking) {
        m_crankTime += dt;
        if (m_crankTime > 0.55f && n > 180) {
            m_cranking = false;
            m_running = true;
            m_awake = false;
            m_idleSum = 55;
        }
    }
    if (n > 500) m_awake = true;
    if (m_running && n < (m_awake ? 260 : 120)) m_running = false; // stalled

    // What the control unit wants: torque at the crankshaft
    float full = fullTorque(n), wanted = 0;
    if (m_running) {
        float p = clamp(pedal, 0, 1), map = p * (0.55f + 0.45f * p); // the first half of the pedal is finer
        if (m_d.response > 0) map = lerp(map, std::pow(p, 0.55f), m_d.response);
        if (m_d.response < 0) map = lerp(map, p * p, -m_d.response);
        map = lerp(map, std::pow(p, 0.75f), smoothstep(0.75f, 1.0f, p));
        wanted = map * full;
        if (blip > 0) wanted = std::max(wanted, clamp((blip - speed) * 6.0f, 0, full * 0.85f));
        // Idle: hold the speed against the drag of the engine and the converter
        float idle = m_d.idle * (1 + 0.62f * cold) * kPi / 30, error = idle - speed;
        if (n < m_d.idle * (1 + 0.62f * cold) + 350) {
            const float large = std::max(1.0f, m_d.torque / 1200); // the engine of a lorry needs more to turn its converter
            m_idleSum = clamp(m_idleSum + error * 9.0f * large * dt, -25, 110 * large);
            wanted = std::max(wanted, clamp(m_idleSum + error * 3.2f * large, -drag_, 190 * large));
        } else {
            m_idleSum = damp(m_idleSum, 10, 0.3f, dt);
        }
        if (wanted > 0) wanted = std::min(wanted, most) * allowed;
    }
    // No fuel when the driver lets the car roll in gear, and above the speed limit
    if (n > m_d.limit) m_cut = true;
    else if (pedal < 0.01f && blip <= 0 && n > m_d.idle + 500) m_cut = true;
    else if (n < m_d.limit - 90 && (pedal >= 0.01f || blip > 0 || n < m_d.idle + 380)) m_cut = false;
    bool fuel = m_running && !m_cut;

    // Air pressure that is needed for this torque, and what the turbochargers have ready
    float perBar = m_d.air * fill, needed = fuel ? (std::max(wanted, -drag_) + drag_) / perBar : 0.16f; // bar, absolute
    const float mechanical = m_d.superBoost(n);
    needed = clamp(needed, 0.10f, 1 + m_d.boost + mechanical);
    float ready = 1 + m_turboPressure + mechanical, target = std::min(needed, ready * 0.985f);
    float before = m_pressure;
    m_pressure = damp(m_pressure, target, target > m_pressure ? 0.022f : 0.014f, dt); // filling the intake
    m_plate = damp(m_plate, clamp(needed >= ready * 0.985f ? 1.0f : sqr(target / ready), 0.02f, 1), 0.02f, dt);
    if (before > 1.25f && target < 1.1f && m_turboPressure > 0.25f) { // the plate closes against the boost: the valve lets the air off
        m_blowOff += (before - m_pressure);
    }

    // Air flow and exhaust gas
    const float R = 287, outside = 293, afterCooler = 273 + 38 + 9 * std::max(m_turboPressure, 0.0f);
    m_airFlow = n / 120 * m_d.displacement * fill * (m_pressure * 1e5f) / (R * afterCooler);
    float hot = fuel ? 880 + 370 * saturate(m_pressure / 2.4f) + 0.012f * n : 480;
    m_heat = damp(m_heat, hot, 0.12f, dt);
    float gas = m_airFlow * (fuel ? 1.075f : 1.0f);
    if (fuel) fuelUsed += m_airFlow / (13.6f) * (1 + m_d.mixture) * dt;

    // Turbochargers: power of the turbines against power of the compressors
    auto rise = [](float bar) { return std::pow(1 + std::max(bar, 0.0f), 0.2857f) - 1; };
    float largest = rise(m_d.boost + 0.05f);
    m_turboPressure = std::pow(1 + std::max(m_energy / m_d.turboEnergy, 0.0f) * largest, 3.5f) - 1;
    float compressor = m_airFlow * 1005 * outside / 0.72f * rise(m_turboPressure);
    auto turbine = [&](float flow) {
        float ratio = std::sqrt(1 + sqr(flow * std::sqrt(m_heat) / (m_d.turbine * 101.3f)));
        return flow * 1150 * m_heat * 0.68f * (1 - std::pow(ratio, -0.2481f));
    };
    // The wastegate lets exhaust gas pass the turbines when the wanted boost is there. A little boost is kept in reserve.
    float reserve = clamp(needed - 1 - mechanical + 0.06f, 0, m_d.boost), energyWanted = m_d.turboEnergy * rise(reserve) / largest;
    float powerWanted = std::max(compressor + m_energy * 0.25f + (energyWanted - m_energy) / 0.07f, 0.0f);
    float low = 0, high = gas;
    if (turbine(gas) > powerWanted) {
        for (int i = 0; i < 10; i++) {
            float mid = (low + high) * 0.5f;
            (turbine(mid) > powerWanted ? high : low) = mid;
        }
    }
    float through = high, open = gas > 1e-5f ? 1 - through / gas : 1;
    m_gate = damp(m_gate, open, 0.025f, dt);
    m_energy = std::max(m_energy + (turbine(gas * (1 - m_gate)) - compressor - m_energy * 0.25f) * dt, 0.0f); // 0.25/s: bearings, air that goes round

    // Torque
    float gross = fuel ? m_pressure * perBar : 0;
    float vacuum = std::max(1 - m_pressure, 0.0f) * 100000 * m_d.displacement / (4 * kPi); // sucking against the closed plate
    m_torque = gross - drag_ - (fuel ? 0 : vacuum * 0.6f);
    m_torque -= mechanical * m_airFlow * 60; // the belt of the supercharger
    m_torque = std::min(m_torque, full + 1);
    m_demand = m_torque;
    if (m_torque > 0) m_torque *= 1 - clamp(shiftCut, 0, 1);
    if (!m_running) m_torque = -drag_ * saturate(speed * 0.2f) - speed * 0.4f;
    if (m_cranking) m_torque = clamp((27 - speed) * 14, -60, 230) - drag_ * 0.5f;
    m_load = m_running ? saturate((m_torque + drag_) / (m_d.torque + drag_)) : 0;
}

} // namespace gcs

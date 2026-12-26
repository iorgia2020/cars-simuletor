#include "audio/EngineSound.h"
#include "core/Files.h"
#include <cstring>

namespace gcs {

constexpr float kLoudest = 0.18f; // effective value at full load and 7300 rpm; leaves room for the peaks

bool EngineSound::load(const std::string& folder, std::string& error) {
    Bytes b;
    std::string path = folder + "engine.cycles";
    if (!files::read(path, b)) {
        error = path + " is missing";
        return false;
    }
    struct Head { char name[4]; uint32_t rate, parts, cycles, samples; } h{};
    if (b.size() >= sizeof h) std::memcpy(&h, b.data(), sizeof h);
    if (std::memcmp(h.name, "GCSC", 4) != 0 || h.rate != uint32_t(kSoundRate) || b.size() != sizeof h + size_t(h.parts) * 12 + size_t(h.cycles) * 24 + size_t(h.samples) * 2) {
        error = path + " is damaged";
        return false;
    }
    const uint8_t* q = b.data() + sizeof h;
    m_parts.resize(h.parts);
    for (Part& p : m_parts) {
        uint32_t v[3];
        std::memcpy(v, q, 12);
        q += 12;
        p.kind = int(v[0]), p.first = int(v[1]), p.count = int(v[2]);
        if (p.kind >= Kinds || p.count < 3 || size_t(p.first) + size_t(p.count) > h.cycles) return error = path + " is damaged", false;
    }
    m_cycles.resize(h.cycles);
    for (Cycle& c : m_cycles) {
        float v[2];
        std::memcpy(&c.begin, q, 16);
        std::memcpy(v, q + 16, 8);
        q += 24;
        c.rpm = v[0];
        c.gain = 1 / std::max(v[1], 1e-5f);
        if (!(c.begin >= 0 && c.end > c.begin && c.end < double(h.samples) - 3)) return error = path + " is damaged", false;
    }
    auto samples = std::make_shared<std::vector<float>>(h.samples);
    for (float& v : *samples) {
        int16_t i;
        std::memcpy(&i, q, 2);
        q += 2;
        v = float(i) / 32768.0f;
    }
    m_x = samples;
    for (int k = 0; k < Kinds; k++) m_lowest[k] = 1e9f, m_highest[k] = 0;
    for (Part& p : m_parts) {
        p.lo = 1e9f, p.hi = 0;
        for (int i = p.first; i < p.first + p.count - 1; i++) p.lo = std::min(p.lo, m_cycles[size_t(i)].rpm), p.hi = std::max(p.hi, m_cycles[size_t(i)].rpm);
        m_lowest[p.kind] = std::min(m_lowest[p.kind], p.lo);
        m_highest[p.kind] = std::max(m_highest[p.kind], p.hi);
    }
    for (int k = 0; k < Kinds; k++)
        if (m_highest[k] == 0) return error = path + " is damaged", false;
    return m_starter.load(folder + "starter.wav", error) && m_pop[0].load(folder + "pop_1.wav", error) && m_pop[1].load(folder + "pop_2.wav", error);
}

void EngineSound::reset() {
    for (auto& kind : m_track)
        for (Track& t : kind) t = Track();
    m_loud = m_heat = m_valveLevel = 0;
    m_wasCranking = false;
}

inline float EngineSound::read(int cycle, float phase) const {
    const Cycle& c = m_cycles[size_t(cycle)];
    double at = c.begin + (c.end - c.begin) * double(phase);
    int i = int(at);
    float t = float(at - i);
    const float* x = &(*m_x)[size_t(std::max(i - 1, 0))];
    return (x[1] + 0.5f * t * (x[2] - x[0] + t * (2 * x[0] - 5 * x[1] + 4 * x[2] - x[3] + t * (3 * (x[1] - x[2]) + x[3] - x[0])))) * c.gain;
}

// How far the recorded engine speed may be from the simulated one (natural logarithm). The part from 2100 rpm upwards is the
// longest one, so low speeds use it too instead of repeating a few cycles
static float widest(float rpm) { return rpm < 2300 ? lerp(0.40f, 0.13f, smoothstep(1500, 2300, rpm)) : lerp(0.13f, 0.055f, smoothstep(2300, 3600, rpm)); }

void EngineSound::choose(Track& t, int kind, float rpm, int avoid) {
    rpm = clamp(rpm, m_lowest[kind], m_highest[kind]);
    float range = widest(rpm) * 0.92f;
    int best = -1, bestPart = 0;
    float least = 1e9f;
    for (size_t k = 0; k < m_parts.size(); k++) {
        const Part& p = m_parts[k];
        if (p.kind != kind) continue;
        int last = p.first + p.count - 3; // the last cycle is needed to leave the part
        auto fits = [&](int c) { return kind == Idle || std::fabs(std::log(m_cycles[size_t(c)].rpm / rpm)) < range; };
        int a = p.first, z;
        while (a <= last && !fits(a)) a++;
        if (a > last) continue;
        for (z = a; z < last && fits(z + 1);) z++;
        int run = z - a; // cycles until the speed is too far away again
        for (int tries = 0; tries < 2; tries++) {
            int c = a + int(m_random.unit() * float(run) * 0.45f);
            float cost = 9.0f / float(z - c + 3) + 0.35f * m_random.unit();
            if (avoid >= 0 && std::abs(c - avoid) < 14) cost += 0.8f - 0.055f * float(std::abs(c - avoid));
            if (t.now >= 0 && std::abs(c - t.now) < 5) cost += 0.6f;
            if (cost < least) least = cost, best = c, bestPart = int(k);
        }
    }
    if (best < 0) { // between two parts: the nearest cycle
        for (size_t k = 0; k < m_parts.size(); k++) {
            const Part& p = m_parts[k];
            for (int c = p.first; p.kind == kind && c <= p.first + p.count - 3; c++) {
                float cost = std::fabs(std::log(m_cycles[size_t(c)].rpm / rpm));
                if (cost < least) least = cost, best = c, bestPart = int(k);
            }
        }
        if (best < 0) return;
    }
    if (t.now >= 0) {
        t.old = t.now;
        t.mix = 0;
    } else {
        t.old = -1;
        t.mix = 1;
    }
    t.now = best;
    t.part = bestPart;
    t.held = 0;
}

void EngineSound::pop(float gain, float speed, float hz) {
    Voice& v = m_pops[m_nextPop = (m_nextPop + 1) % 4];
    v.start(m_pop[m_random.next() & 1], speed);
    v.level(gain);
    v.dull(hz);
}

void EngineSound::blowOff(float bar) {
    if (bar < 0.04f) return;
    m_valveLevel = std::max(m_valveLevel, std::min(bar, 1.6f));
    if (voice.openValve) m_valveLevel = std::min(m_valveLevel * 1.4f, 2.0f);
    if (m_valveTime > 0.08f) m_valveTime = 0;
}

void EngineSound::shift(float load, float rpm, int programme) {
    if (load > 0.55f && rpm > 3500 && programme > 0) pop(fromDb((programme == 2 ? -9.0f : -15.0f) + 1.5f * float(system)) * load, m_random.range(0.55f, 0.75f), 2600);
}

void EngineSound::render(const EngineState& a, const EngineState& b, int programme, float* exhaust, float* bay, int n) {
    if (m_cycles.empty()) return;
    const float seconds = float(n) / kSoundRate;
    // The engine speed is never perfectly even at idle
    m_wanderTo += (m_random.white() * 0.010f - m_wanderTo) * seconds * 9;
    m_wander += (m_wanderTo - m_wander) * std::min(seconds * 14, 1.0f);
    float rpmA = a.rpm * (1 + m_wander), rpmB = b.rpm * (1 + m_wander), rpm = std::max(rpmB, 1.0f);
    bool turning = rpm > 60 && (b.running || b.rpm > 90);

    // ---- which recordings are heard
    float load = b.load;
    m_pull += (smoothstep(0.03f, 0.26f, load) - m_pull) * std::min(seconds / 0.007f, 1.0f);
    float idle = smoothstep(1500, 850, rpm) * (1 - 0.6f * m_pull * smoothstep(750, 1200, rpm));
    float wanted[Kinds] = {idle, (1 - idle) * m_pull, (1 - idle) * (1 - m_pull)};
    float sum = std::sqrt(sqr(wanted[0]) + sqr(wanted[1]) + sqr(wanted[2]) + 1.0f * (wanted[0] * wanted[1] + wanted[1] * wanted[2] + wanted[0] * wanted[2]));

    // ---- loudness in decibels under the loudest
    static const float speeds[9] = {500, 1000, 1700, 2500, 3500, 4500, 5500, 6500, 7300};
    static const float loud[9] = {-17.5f, -14.5f, -11.5f, -8.8f, -5.8f, -3.2f, -1.4f, -0.3f, 0};
    int k = 0;
    while (k < 7 && rpm > speeds[k + 1]) k++;
    float full = lerp(loud[k], loud[k + 1], saturate((rpm - speeds[k]) / (speeds[k + 1] - speeds[k])));
    float pulling = full - 7.5f * std::pow(1 - saturate(load), 1.4f), coasting = full - 10.5f, idling = -19.5f;
    static const float flap[3] = {-3.5f, 0, 1.5f}; // the exhaust flaps open in the sport programmes
    float db = lerp(lerp(coasting, pulling, m_pull) + (flap[std::clamp(programme, 0, 2)] + 1.8f * float(system)) * (1 - saturate(load) * 0.6f), idling, idle);
    db += 2.4f * b.cold * idle;
    float level = b.running ? fromDb(db) : fromDb(-30) * smoothstep(90, 400, rpm);
    float follow = std::min(seconds / (level > m_loud ? 0.006f : 0.010f), 1.0f);
    m_loud += (level - m_loud) * follow;
    for (int i = 0; i < Kinds; i++) m_gain[i].to(turning && sum > 1e-4f ? wanted[i] / sum * m_loud : 0, n);

    // ---- colour: a closed throttle and the comfort programme sound darker
    float open = saturate(m_pull * (0.35f + 0.65f * load) + (programme == 2 ? 0.25f : (programme == 1 ? 0.12f : 0.0f)) + 0.09f * float(system));
    m_bright += (open - m_bright) * std::min(seconds / 0.015f, 1.0f);
    m_tone.set((lerp(1500, 9500, m_bright * m_bright) + rpm * 0.12f) * (voice.diesel ? 0.45f : 1.0f), 0.6f);
    m_bayHigh.set(210);
    m_bayLow.set(2600 + 2200 * m_bright, 0.7f);
    m_tick.set(4200, 1.1f);

    // ---- places in the recording
    for (int kind = 0; kind < Kinds; kind++) {
        for (int i = 0; i < 2; i++) {
            Track& t = m_track[kind][i];
            int other = m_track[kind][1 - i].now;
            if (t.now < 0) {
                choose(t, kind, rpm, other);
                t.mix = 1;
                t.old = -1;
            } else if (t.old < 0) {
                const Part& p = m_parts[size_t(t.part)];
                float real = clamp(rpm, m_lowest[kind], m_highest[kind]), range = kind == Idle ? 9.0f : widest(real);
                float off = std::fabs(std::log(m_cycles[size_t(t.now)].rpm / real));
                bool end = t.now >= p.first + p.count - 2;
                bool bored = kind == Idle && t.held > 9 && m_random.unit() < 0.04f;
                if (end || bored || (off > range && (t.held > 1 || off > range * 1.6f))) choose(t, kind, rpm, other);
            }
            t.step = 1 / std::max(std::min(120 / rpm, 0.055f) * kSoundRate, 60.0f); // crossfade: one cycle, not longer than 55 ms
        }
    }

    // ---- the voice of this engine: how evenly it fires, the resonances of its pipes and body
    static const float even[8] = {1, 1, 1, 1, 1, 1, 1, 1}, three[8] = {1.16f, 0.88f, 0.98f, 1.16f, 0.88f, 0.98f, 1, 1}, four[8] = {1.13f, 0.90f, 1.05f, 0.93f, 1.13f, 0.90f, 1.05f, 0.93f},
                       cross[8] = {1.34f, 0.70f, 1.12f, 0.62f, 1.28f, 0.92f, 0.74f, 1.20f}; // a V8 fires unevenly into its two pipes
    const float* pattern = voice.cylinders == 3 ? three : (voice.cylinders == 4 ? four : (voice.cylinders >= 8 ? cross : even));
    const int fires = voice.cylinders >= 8 ? 8 : (voice.cylinders == 3 ? 3 : (voice.cylinders == 4 ? 4 : 6));
    const float other = 1 - voice.recorded, own = float(voice.seed % 97) / 97, own2 = float(voice.seed / 97 % 89) / 89;
    const float size = std::sqrt(3.0f / clamp(voice.litres, 0.8f, 7.0f)); // small engines sound higher and thinner
    const float bodyGain = (voice.diesel ? 1.25f : (voice.cylinders >= 8 ? 0.95f : 0.40f + 0.30f * own)) * other, chestGain = (0.35f + 0.55f * own2) * other, nasalGain = (voice.diesel ? 0.05f : 0.20f + 0.75f * own) * other * smoothstep(1500, 4200, rpm);
    m_body.set((voice.cylinders >= 8 ? 84.0f : 112.0f) * size * (0.92f + 0.18f * own), 1.6f);
    m_chest.set(265 * size * (0.85f + 0.34f * own2), 1.8f);
    m_nasal.set((760 + 620 * own) * std::sqrt(size), 2.2f);
    m_thin.set(26 + 74 * std::max(size - 1, 0.0f) * other, 0.7f);
    m_clatter.set(voice.diesel ? 1900.0f : 3300.0f, 0.8f);
    const float clatter = (voice.diesel ? fromDb(3) * (1 - 0.35f * load) : fromDb(-36) * other) * (b.running ? 1.0f : 0.0f) * (1 + 0.9f * b.cold), voiceLoud = 1 / (1 + 0.28f * (bodyGain + chestGain) + 0.15f * nasalGain);
    const float uneven = (voice.cylinders >= 8 ? 1.0f : 0.75f) * std::max(other, 0.12f) * (1 - 0.45f * smoothstep(3500, 7000, rpm));

    // ---- the engine itself
    float ticks = b.running ? fromDb(-31) * (1 - 0.8f * smoothstep(1500, 4500, rpm)) : 0;
    double phase = m_phase;
    for (int s = 0; s < n; s++) {
        float speed = lerp(rpmA, rpmB, float(s) / float(n));
        double before = phase;
        phase += double(std::max(speed, 0.0f)) / (120.0 * double(kSoundRate));
        int sixth = int(before * 6);
        if (phase >= 1) {
            phase -= 1;
            for (auto& kind : m_track)
                for (Track& t : kind) {
                    if (t.now >= 0) t.now++, t.held++;
                    if (t.old >= 0) t.old++;
                }
        }
        if (int(phase * 6) != sixth) {
            m_tickEnergy = m_random.range(0.5f, 1.0f); // an injector opens
            m_fire = (m_fire + 1) % fires;
            m_rough = m_random.white() * 0.07f * other;
        }
        m_punch += (1 + (pattern[m_fire] - 1) * uneven + m_rough - m_punch) * 0.012f;
        float v = 0, f = float(phase);
        for (int kind = 0; kind < Kinds; kind++) {
            float g = m_gain[kind].next();
            for (Track& t : m_track[kind]) {
                if (t.old >= 0) {
                    t.mix += t.step;
                    if (t.mix >= 1) t.mix = 1, t.old = -1;
                }
                if (g < 1e-5f || t.now < 0) continue;
                float y = read(t.now, f);
                if (t.old >= 0) { // the two places are similar, not equal: between adding amplitudes and adding energies
                    float o = 1 - t.mix;
                    y = (y * t.mix + read(t.old, f) * o) / std::sqrt(sqr(t.mix) + sqr(o) + 1.2f * t.mix * o);
                }
                v += y * g * 0.57f * kLoudest; // two tracks that are partly equal
            }
        }
        v *= m_punch;
        if (other > 0.01f) v = m_thin.high(v + m_body.pass(v) * bodyGain + m_chest.pass(v) * chestGain + m_nasal.pass(v) * nasalGain) * voiceLoud;
        exhaust[s] += m_tone.low(v);
        if (clatter > 1e-4f) bay[s] += m_clatter.pass(m_random.white()) * m_tickEnergy * (voice.diesel ? 1.0f : m_tickEnergy) * clatter; // hard combustion of a diesel
        m_tickEnergy *= 0.985f;
        bay[s] += m_bayLow.low(m_bayHigh.high(v)) * 0.42f + m_tick.pass(m_random.white()) * m_tickEnergy * ticks;
    }
    m_phase = phase;
    m_shownRpm = m_cycles[size_t(std::max(m_track[m_pull > 0.5f ? Pull : Coast][0].now, 0))].rpm;

    // ---- turbochargers: tone of the blades, a faint tone of the shaft and the rush of the air
    float turbo = lerp(a.turbo, b.turbo, 0.5f), flow = saturate(b.air / 0.42f);
    if (turbo > 0.02f) {
        const float wheel_ = voice.big > 0 ? 0.62f : 0.86f + 0.16f / std::max(voice.litres / 3, 0.4f); // a large wheel turns slower
        float blade = 14800 * wheel_ * std::min(turbo, 1.15f), shaft = 2470 * wheel_ * std::min(turbo, 1.15f);
        float tone = fromDb(-41 + 10 * voice.big + (voice.openValve ? 3.0f : 0.0f)) * smoothstep(0.12f, 0.8f, turbo) * (0.35f + 0.65f * saturate(b.boost)), rush = fromDb(-30) * flow * smoothstep(0.1f, 1.0f, turbo);
        m_whistle.set(std::min(blade, 16000.0f), 9);
        m_whoosh.set(1300 + 3600 * turbo, 0.9f);
        for (int s = 0; s < n; s++) {
            m_blade += double(blade / kSoundRate);
            m_shaft += double(shaft / kSoundRate);
            float white = m_random.white();
            bay[s] += (std::sin(float(m_blade - std::floor(m_blade)) * 2 * kPi) * 0.5f + m_whistle.pass(white) * 1.6f + std::sin(float(m_shaft - std::floor(m_shaft)) * 2 * kPi) * 0.7f) * tone + m_whoosh.pass(white) * rush;
        }
        if (m_blade > 1e6) m_blade -= std::floor(m_blade);
        if (m_shaft > 1e6) m_shaft -= std::floor(m_shaft);
    }

    // ---- supercharger: its lobes push the air in time with the crankshaft
    if (voice.super > 0.05f && b.running) {
        const float real = rpm * 6 / float(std::max(voice.cylinders, 1)), hz = real / 60 * 2.35f * 4, g = fromDb(-19.5f) * smoothstep(900, 5200, real) * (0.25f + 0.75f * load);
        m_belt.set(std::min(hz * 3, 9000.0f), 4);
        for (int s = 0; s < n; s++) {
            m_lobes += double(hz / kSoundRate);
            const float p = float(m_lobes - std::floor(m_lobes)) * 2 * kPi;
            bay[s] += (std::sin(p) * 0.55f + std::sin(2 * p + 0.6f) * 0.42f + std::sin(3 * p + 1.1f) * 0.22f + m_belt.pass(m_random.white()) * 0.5f) * g;
        }
        if (m_lobes > 1e6) m_lobes -= std::floor(m_lobes);
    }

    // ---- the bypass valve lets the pressure back into the intake when the throttle closes
    if (m_valveLevel > 1e-3f) {
        float t = m_valveTime, open2 = smoothstep(0, 0.018f, t);
        m_valve.set(lerp(voice.openValve ? 4200.0f : 2900.0f, voice.openValve ? 1500.0f : 900.0f, saturate(t / 0.32f)), 1.3f);
        float g = fromDb(voice.openValve ? -8.5f : -17.0f) * m_valveLevel * open2;
        for (int s = 0; s < n; s++) {
            m_valvePhase += 31.0f / kSoundRate;
            if (m_valvePhase > 1) m_valvePhase -= 1;
            float flutter = 1 - (voice.big > 0 ? 0.85f : 0.45f) * saturate(t * 5) * (0.5f + 0.5f * std::sin(m_valvePhase * 2 * kPi));
            bay[s] += m_valve.pass(m_random.white()) * g * flutter;
        }
        m_valveTime += seconds;
        m_valveLevel *= std::exp(-seconds / 0.13f);
    } else {
        m_valveLevel = 0;
        m_valveTime = 1;
    }

    // ---- crackling: after full load the closed throttle leaves some petrol that burns in the hot exhaust
    m_heat = std::max(m_heat - seconds / 1.1f, 0.0f);
    if (m_lastLoad > 0.5f && b.load < 0.12f && b.pedal < 0.1f && rpm > 2600) m_heat = std::max(m_heat, saturate((rpm - 2200) / 3000));
    m_lastLoad = std::max(b.load, m_lastLoad - seconds * 4);
    if (b.load > 0.2f) m_heat = 0;
    if ((programme > 0 || voice.pops) && !voice.diesel && m_heat > 0.02f && b.running) {
        float often = ((programme == 2 ? 15.0f : (programme == 1 ? 6.0f : 0.0f)) + 11.0f * float(voice.pops)) * (1 + 0.5f * float(system)) * m_heat;
        if (m_random.unit() < often * seconds) pop(fromDb(m_random.range(-27, (programme == 2 ? -12.0f : -18.0f) + 2.6f * float(voice.pops))), m_random.range(0.7f, 1.35f), m_random.range(1800, 5200));
    }
    for (Voice& v : m_pops) v.add(exhaust, n);

    // ---- starter motor
    if (b.cranking && !m_wasCranking) {
        m_start.start(m_starter);
        m_start.level(fromDb(-15));
    }
    if (!b.cranking && m_wasCranking) m_start.stop(0.12f);
    m_wasCranking = b.cranking;
    m_start.add(bay, n);
}

} // namespace gcs

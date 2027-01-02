#include "audio/EngineSound.h"
#include "core/Files.h"
#include <algorithm>
#include <cstring>

namespace gcs {

void ownVoice(EngineVoice& v, const std::string& id) {
    if (id == "bmw_m4_competition_2022") { // S58 with an open exhaust: deep, hard, with bangs at every gear
        v.recorded = 0.85f, v.raw = 0.72f, v.pipe = 4.3f, v.rasp = 0.50f, v.grit = 0.35f, v.metal = 0.75f, v.metalHz = 640, v.pops = std::max(v.pops, 1), v.whistle = -1;
    } else if (id == "bmw_m3_e46_2003") { // S54: no turbocharger, high and metallic up to 8000 rpm
        v.recorded = 0.55f, v.raw = 0.62f, v.pipe = 3.6f, v.rasp = 1.0f, v.grit = 0.30f, v.beat = 0.10f, v.metal = 0.85f, v.metalHz = 1850, v.pops = std::max(v.pops, 1);
    } else if (id == "nissan_skyline_gtr_r34_1999") { // RB26: hoarse howl, two whistling turbochargers
        v.recorded = 0.30f, v.seed = 7850, v.howl = 0.8f, v.raw = 0.50f, v.pipe = 4.0f, v.rasp = 0.75f, v.grit = 0.45f, v.beat = 0.12f, v.metal = 0.45f, v.metalHz = 1050, v.whistle = 6;
    } else if (id == "mitsubishi_lancer_evo_ix_2006") { // 4G63: deep, uneven and rough, bangs of the anti-lag
        v.seed = 4663, v.raw = 0.86f, v.pipe = 4.4f, v.rasp = 0.40f, v.grit = 0.60f, v.beat = 0.55f, v.metal = 0.9f, v.metalHz = 390, v.pops = std::max(v.pops, 2), v.whistle = 0, v.antiLag = true;
    } else if (id == "toyota_supra_a80_1997") { // 2JZ with anti-lag: full and smooth, then a volley of bangs
        v.recorded = 0.35f, v.seed = 2997, v.howl = 0, v.raw = 0.90f, v.pipe = 4.8f, v.rasp = 0.25f, v.grit = 0.30f, v.beat = 0.08f, v.metal = 1.1f, v.metalHz = 300, v.pops = std::max(v.pops, 3), v.whistle = 0, v.antiLag = true;
    } else if (id == "scania_r730_2014") { // DC16: eight large cylinders at few revolutions, uneven and dark, a loud turbocharger
        v.recorded = 0, v.seed = 16400, v.howl = 0, v.raw = 0.95f, v.pipe = 5.6f, v.rasp = 0.18f, v.grit = 0.75f, v.beat = 0.70f, v.metal = 0.55f, v.metalHz = 210, v.whistle = 3;
    }
}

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
    auto pops = std::make_shared<std::vector<Clip>>(26);
    for (size_t k = 0; k < pops->size(); k++)
        if (!(*pops)[k].load(folder + "pop_" + std::to_string(k + 1) + ".wav", error)) return false;
    m_pop = pops;
    return m_starter.load(folder + "starter.wav", error);
}

void EngineSound::reset() {
    for (auto& kind : m_track)
        for (Track& t : kind) t = Track();
    m_loud = m_heat = m_hot = m_blow = 0;
    m_closed = false;
    m_untilPop = 0, m_volley = 0;
    std::memset(m_tail, 0, sizeof m_tail);
    m_pipe.fill(0);
    m_long = m_short = m_next = m_reach = 0, m_power = 1, m_wait = -1;
    m_end.z = m_wind.z = 0;
    for (OnePole& p : m_tailLow) p.z = 0;
    m_turbo.reset();
    m_wasCranking = false;
}

inline float EngineSound::read(int cycle, float phase) const {
    const Cycle& c = m_cycles[std::min(size_t(cycle), m_cycles.size() - 1)];
    double at = c.begin + (c.end - c.begin) * double(phase);
    int i = std::clamp(int(at), 1, int(m_x->size()) - 3);
    float t = float(at - i);
    const float* x = &(*m_x)[size_t(i - 1)];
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

void EngineSound::pop(float gain, float speed, float hz, float hard) {
    if (!m_pop) return;
    popped++;
    const int count = int(m_pop->size());
    int k = 0;
    for (int tries = 0; tries < 6; tries++) {
        k = std::clamp(int(float(count) * saturate(hard + m_random.white() * 0.22f)), 0, count - 1);
        if (std::find(std::begin(m_lastPop), std::end(m_lastPop), k) == std::end(m_lastPop)) break;
    }
    m_lastPop[m_nextPop & 3] = k;
    Voice& v = m_pops[m_nextPop = (m_nextPop + 1) % int(std::size(m_pops))];
    v.start((*m_pop)[size_t(k)], speed);
    v.level(gain);
    v.dull(hz);
}

void EngineSound::bang(float strength) { // a flame: the hardest of the recordings, and its deep push
    const float db = lerp(-3.0f, 2.0f, saturate(strength));
    pop(fromDb(db), m_random.range(0.82f, 1.0f), 16000, 0.88f);
    pop(fromDb(db - 1), m_random.range(0.42f, 0.52f), 420, 0.8f); // felt in the stomach
    m_untilPop = std::max(m_untilPop, m_random.range(0.03f, 0.07f));
    m_volley = std::max(m_volley, 2 + int(m_random.unit() * 4)); // what is left crackles behind it
}

void EngineSound::blowOff(float bar) { m_turbo.blowOff(bar, m_rpm, voice); }

void EngineSound::shift(float load, float rpm, int programme) {
    if (load > 0.55f && rpm > 3500 && programme > 0) pop(fromDb((programme == 2 ? -9.0f : -15.0f) + 1.5f * float(system)) * load, m_random.range(0.72f, 0.9f), 6000, 0.7f);
}

float EngineSound::pipe(float amount, float load) {
    if (m_wait >= 0 && m_wait-- == 0) m_long += m_next, m_short += m_next;
    const float slow = lerp(0.9930f, 0.9870f, load), fast = lerp(0.955f, 0.86f, load); // under load the valves let the pressure out at once
    m_long *= slow, m_short *= fast;
    const float push = m_long - m_short, gas = m_wind.low(m_random.white()) * voice.grit * push * 2.2f;
    const int size = int(m_pipe.size());
    const float along = clamp(voice.pipe * 2 / 520 * kSoundRate, 200.0f, float(size - 200)); // samples there and back in hot gas
    auto at = [&](float back) {
        float p = float(m_pipeAt) - back;
        if (p < 0) p += float(size);
        const int i = int(p);
        const float t = p - float(i);
        return m_pipe[size_t(i % size)] * (1 - t) + m_pipe[size_t((i + 1) % size)] * t;
    };
    const float back = m_end.low(at(along));
    m_pipe[size_t(m_pipeAt)] = clamp(push + gas - 0.46f * back, -6.0f, 6.0f);
    // High pressure runs faster than low pressure: on the way to the end the waves grow steep, as in a trumpet
    const float half = along * 0.5f, reach = clamp(at(half), -2.5f, 2.5f);
    m_reach += (reach - m_reach) * 0.5f;
    float v = at(half - clamp(m_reach * voice.rasp * (4 + 15 * load), -45.0f, 45.0f));
    m_pipeAt = (m_pipeAt + 1) % size;
    v = m_deep.high(v); // no even pressure
    const float edge = m_metalHigh.high(v);
    v += edge * (1.3f * voice.rasp - 0.15f) + m_metal.pass(edge) * voice.metal * 2.4f;
    m_power += (v * v - m_power) * 0.0004f;
    return v / std::sqrt(m_power + 1e-4f) * amount;
}

void EngineSound::render(const EngineState& a, const EngineState& b, int programme, float* exhaust, float* bay, int n, float* air, float* cracks) {
    if (m_cycles.empty()) return;
    if (!std::isfinite(a.rpm + b.rpm + a.load + b.load + b.pedal + b.cold + a.air + b.air) || std::fabs(a.rpm) + std::fabs(b.rpm) > 60000) return reset(); // silence instead of a place outside of the recording
    if (!std::isfinite(m_phase + double(m_wander + m_pull + m_loud + m_punch))) m_phase = 0, m_wander = m_wanderTo = m_pull = m_loud = 0, m_punch = 1, reset();
    m_rpm = b.rpm;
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
    float bodyGain = (voice.diesel ? 1.25f : (voice.cylinders >= 8 ? 0.95f : 0.40f + 0.30f * own)) * other, chestGain = (0.35f + 0.55f * own2) * other, nasalGain = (voice.diesel ? 0.05f : 0.20f + 0.75f * own) * other * smoothstep(1500, 4200, rpm);
    nasalGain += 1.5f * voice.howl, chestGain *= 1 - 0.6f * voice.howl, bodyGain *= 1 - 0.4f * voice.howl;
    m_body.set((voice.cylinders >= 8 ? 84.0f : 112.0f) * size * (0.92f + 0.18f * own), 1.6f);
    m_chest.set(265 * size * (0.85f + 0.34f * own2), 1.8f);
    m_nasal.set((760 + 620 * own) * std::sqrt(size) * (1 + 0.20f * voice.howl), 2.2f);
    m_thin.set(26 + 74 * std::max(size - 1, 0.0f) * other, 0.7f);
    m_clatter.set(voice.diesel ? 1900.0f : 3300.0f, 0.8f);
    const float clatter = (voice.diesel ? fromDb(3) * (1 - 0.35f * load) : fromDb(-36) * other) * (b.running ? 1.0f : 0.0f) * (1 + 0.9f * b.cold), voiceLoud = 1 / (1 + 0.28f * (bodyGain + chestGain) + 0.15f * nasalGain);
    const float uneven = (voice.cylinders >= 8 ? 1.0f : 0.75f) * std::max(other, 0.12f) * (1 - 0.45f * smoothstep(3500, 7000, rpm));

    m_deep.set(34, 0.7f);
    m_metalHigh.set(420, 0.6f);
    m_metal.set(voice.metalHz * (0.92f + 0.16f * saturate(rpm / 8000)), 1.5f);
    m_end.set(900), m_wind.set(5200);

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
            if (voice.raw > 0) { // on the way through a manifold with pipes of different length; a closed throttle misses some explosions
                static const float late[8] = {0, 0.8f, 0.25f, 1, 0.1f, 0.65f, 0.4f, 0.9f};
                m_wait = int(late[m_fire] * voice.beat * 0.22f * 20 / std::max(speed, 300.0f) * kSoundRate);
                m_next = (1 + (pattern[m_fire] - 1) * (0.4f + 1.6f * voice.beat)) * (1 + m_random.white() * lerp(0.34f, 0.07f, load));
            }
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
        if (voice.raw > 0) v = (v * std::sqrt(1 - voice.raw) + pipe(std::sqrt(voice.raw) * m_loud * kLoudest * 0.62f, load) * m_punch) * 1.08f;
        exhaust[s] += m_tone.low(v);
        if (clatter > 1e-4f) bay[s] += m_clatter.pass(m_random.white()) * m_tickEnergy * (voice.diesel ? 1.0f : m_tickEnergy) * clatter; // hard combustion of a diesel
        m_tickEnergy *= 0.985f;
        bay[s] += m_bayLow.low(m_bayHigh.high(v)) * 0.42f + m_tick.pass(m_random.white()) * m_tickEnergy * ticks;
    }
    m_phase = phase;
    m_shownRpm = m_cycles[size_t(std::max(m_track[m_pull > 0.5f ? Pull : Coast][0].now, 0))].rpm;

    // ---- turbochargers, blow-off valve: in the engine compartment or, for the player's car, apart from it
    m_turbo.render(a, b, voice, air ? air : bay, n);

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

    // ---- crackling: after full load the closed throttle leaves some petrol that burns in the hot exhaust
    const float rich = float(voice.pops);
    if (b.load > 0.45f && b.pedal > 0.3f && rpm > 2000) m_hot = std::min(m_hot + seconds * 2.2f, 1.0f);
    else m_hot = std::max(m_hot - seconds / 5, 0.0f);
    m_heat = std::max(m_heat - seconds / ((1.1f + 0.30f * rich) * (voice.antiLag ? 1.5f : 1.0f)), 0.0f);
    const bool closed = b.pedal < 0.1f;
    if (closed && !m_closed && rpm > 2600 - 300 * rich) m_heat = std::max(m_heat, std::min(m_hot * 1.6f, 1.0f) * saturate((rpm - 2200 + 400 * rich) / 3000)); // however slowly the pressure of the turbochargers falls
    m_closed = closed;
    if (b.pedal > 0.2f) m_heat = 0;
    m_untilPop = std::max(m_untilPop - seconds, -0.05f);
    if ((programme > 0 || voice.pops) && !voice.diesel && m_heat > 0.02f && b.running && b.load < 0.35f && m_untilPop <= 0) {
        // Volleys of explosions with pauses between them, each one when a cylinder pushes its petrol out. Most are small, a few are hard
        const float often = ((programme == 2 ? 15.0f : (programme == 1 ? 6.0f : 0.0f)) + 8.0f * rich) * (1 + 0.5f * float(system)) * (0.35f + 0.65f * m_heat);
        const float top = (programme == 2 ? -3.5f : (programme == 1 ? -8.5f : -11.0f)) + 3.2f * rich, luck = m_random.unit(), hard = luck * luck * luck; // seldom near 1
        const float weight = clamp(std::sqrt(std::max(voice.litres, 0.5f) / 3.0f), 0.75f, 1.35f); // large engines bang deeper
        if (m_untilPop > -0.04f || m_volley > 0) pop(fromDb(top - 12 * (1 - hard) * m_random.range(0.55f, 1.0f)), m_random.range(0.88f, 1.16f) / weight, lerp(5500, 17000, std::max(hard, 0.35f * rich)), 0.15f + 0.75f * hard + 0.06f * rich);
        if (m_volley > 0) m_volley--;
        else m_volley = 2 + int(m_random.unit() * (2.5f + 2.0f * rich));
        const float turn = 120 / std::max(rpm, 600.0f) / float(fires); // s between two cylinders
        const float gap = m_volley > 0 ? m_random.range(0.016f, 0.075f) : m_random.range(0.09f, voice.antiLag ? 0.19f : 0.34f);
        m_untilPop = std::max(std::round(gap * clamp(15.0f / often, 0.50f, 2.2f) / turn), 1.0f) * turn;
    }
    if (m_heat <= 0.02f && m_volley > 0 && m_untilPop < -0.04f) m_volley = 0;
    float blow[64] = {};
    for (Voice& v : m_pops) v.add(blow, n);
    static const int back[3] = {1789, 3433, 5779}; // samples: 6, 12 and 20 m there and back
    for (OnePole& p : m_tailLow) p.set(1900);
    for (int i = 0; i < n; i++) { // pressed together only at the very top: the sharp edge of an explosion is what makes it real
        const float dry = blow[i];
        float wall = 0;
        for (int k = 0; k < 3; k++) {
            float& cell = m_tail[k][(m_tailAt + 6144 - back[k]) % 6144];
            const float q = m_tailLow[k].low(cell);
            m_tail[k][m_tailAt] = dry + q * 0.42f;
            wall += q * (k == 1 ? -0.15f : 0.15f);
        }
        m_tailAt = (m_tailAt + 1) % 6144;
        const float raw = 1.25f * dry + wall, size = std::fabs(raw), x = size < 0.6f ? raw : std::copysign(0.6f + 0.55f * std::tanh((size - 0.6f) / 0.55f), raw);
        m_blow = std::max(m_blow * 0.9996f, std::min(std::fabs(x), 1.0f));
        exhaust[i] *= 1 - 0.45f * m_blow, bay[i] *= 1 - 0.30f * m_blow;
        (cracks ? cracks : exhaust)[i] += x;
    }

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

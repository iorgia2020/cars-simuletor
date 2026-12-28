#include "audio/OtherSound.h"
#include <cstring>

namespace gcs {

namespace {
constexpr float kGears[6] = {0.17f, 0.28f, 0.41f, 0.57f, 0.77f, 1.0f}; // top speed of each gear, as a part of that of the car
}

bool OtherSound::Clips::load(const std::string& f, std::string& e) { return road.load(f + "road_outside.wav", e) && wet.load(f + "road_wet.wav", e) && horn.load(f + "horn.wav", e); }

void OtherSound::init(const EngineSound& engine, const Clips& clips, int number) {
    m_engine = engine; // the recording itself is shared
    m_clips = &clips;
    m_start = 0.11f + 0.23f * float(number);
}

void OtherSound::take(const AudioScene::Other& c) {
    m_number = c.number;
    m_speed = c.speed;
    m_push = 0;
    m_gear = 0;
    const float top = std::max(c.top, 20.0f), limit = c.hard ? 5600.0f : 2700.0f;
    while (m_gear < 5 && 6500 * m_speed / (top * kGears[m_gear]) > limit) m_gear++;
    m_rpm = std::max(6500 * m_speed / (top * kGears[m_gear]), 800.0f);
    m_clutch = 0;
    m_engine.reset();
    m_before = EngineState();
    m_before.rpm = m_rpm;
    m_before.running = true;
    m_honks = false;
    m_hornVoice.stop();
}

void OtherSound::render(float* out, int n, const AudioScene& s, const AudioScene::Other& car) {
    std::memset(out, 0, sizeof(float) * size_t(n));
    if (!m_clips) return;
    AudioScene::Other c = car; // a number that is none would stay in every sound after it, and lead out of the recordings
    auto sane = [](float v, float lo, float hi, float instead) { return std::isfinite(v) ? clamp(v, lo, hi) : instead; };
    c.speed = sane(c.speed, 0, 150, 0), c.closing = sane(c.closing, -150, 150, 0), c.top = sane(c.top, 10, 150, 50);
    if (!std::isfinite(c.place.x + c.place.y + c.place.z)) c.number = 0;
    const float seconds = float(n) / kSoundRate;
    const bool same = c.number == m_number;
    const float wanted = same && c.number && s.drives ? 1.0f : 0.0f, from = m_gain;
    if (from < 1e-3f && wanted == 0) {
        m_gain = 0;
        if (c.number && s.drives) take(c); // is heard from the next block on
        return;
    }
    m_gain += clamp(wanted - m_gain, -seconds / 0.03f, seconds / 0.12f);
    if (same) m_place = c.place;

    // ---- what the driver does, seen from the speed of the car
    const float speed = same ? c.speed : m_speed, top = std::max(c.top, 20.0f);
    const float change = (speed - m_speed) * std::min(seconds / 0.12f, 1.0f);
    m_speed += change;
    m_push += (clamp(change / seconds, -12, 12) - m_push) * std::min(seconds / 0.20f, 1.0f);
    float load = 0.08f + 0.5f * sqr(m_speed / top) + m_push / (c.hard ? 4.5f : 2.4f);
    load = m_push < -0.5f ? 0 : saturate(load);
    auto turns = [&](int gear) { return 6500 * m_speed / (top * kGears[gear]); };
    m_clutch = std::max(m_clutch - seconds, 0.0f);
    if (m_clutch <= 0) {
        const float up = c.hard ? 6150.0f : 2350 + 1500 * load, down = c.hard ? 3300.0f : 1300 + 500 * load;
        if (m_gear < 5 && turns(m_gear) > up) m_gear++, m_clutch = c.hard ? 0.12f : 0.30f, m_engine.shift(load, m_rpm, c.hard ? 2 : 0);
        else if (m_gear > 0 && turns(m_gear) < down && turns(m_gear - 1) < up * 0.95f) m_gear--, m_clutch = 0.25f;
    }
    if (m_clutch > 0) load *= 0.15f;
    const float goal = std::max(turns(m_gear), 780 + (m_speed < 4 ? 900 * load : 0));
    m_rpm += (goal - m_rpm) * std::min(seconds / (m_clutch > 0 ? 0.09f : 0.04f), 1.0f);

    // ---- engine; what comes nearer sounds higher
    m_tone += (343 / (343 - clamp(c.closing, -90, 90)) - m_tone) * std::min(seconds / 0.05f, 1.0f);
    float sound[kSoundBlock] = {}, road[kSoundBlock] = {};
    if (c.cylinders > 0) {
        float bay[kSoundBlock] = {}, exhaust[kSoundBlock] = {};
        EngineState now;
        EngineVoice& v = m_engine.voice; // every car has its own
        v = EngineVoice();
        v.cylinders = c.cylinders, v.litres = c.cylinders >= 8 ? 4.4f : (c.cylinders == 6 ? 3.0f : 1.0f + 0.12f * float(c.number * 7 % 9)), v.recorded = c.cylinders == 6 ? 0.6f : 0.0f, v.seed = c.number * 2654435761u >> 7;
        now.rpm = m_rpm * float(c.cylinders) / 6 * m_tone; // the recording is a six cylinder
        now.load = now.pedal = load;
        now.air = 0.05f + 0.2f * load;
        now.running = true;
        for (int k = 0; k < n; k += 60) {
            const int m = std::min(60, n - k);
            EngineState a = m_before, b = now;
            a.rpm = lerp(m_before.rpm, now.rpm, float(k) / float(n)), b.rpm = lerp(m_before.rpm, now.rpm, float(k + m) / float(n));
            m_engine.render(a, b, c.hard ? 2 : 0, exhaust + k, bay + k, m);
        }
        m_before = now;
        const float loud = s.volume.engine * (c.hard ? 1.35f : 0.95f);
        for (int i = 0; i < n; i++) sound[i] = (exhaust[i] * 0.85f + bay[i] * 0.45f) * loud;
    }
    // ---- tyres
    auto start = [&](Voice& v, const Clip& clip, float at) { if (!v.playing()) v.start(clip, 1, double(at)); };
    start(m_roll, m_clips->road, m_start);
    start(m_splash, m_clips->wet, m_start * 0.8f);
    const float wet = saturate(s.wetness * 1.2f), rolling = std::pow(m_speed / 27.8f, 1.6f);
    m_roll.speed((0.82f + 0.30f * saturate(m_speed / 60)) * m_tone);
    m_roll.level(fromDb(-3) * rolling * (1 - 0.3f * wet));
    m_splash.speed((0.9f + 0.2f * saturate(m_speed / 40)) * m_tone);
    m_splash.level(fromDb(0.5f) * rolling * wet);
    m_roll.add(road, n);
    m_splash.add(road, n);
    // ---- horn
    const bool honks = same && c.horn;
    if (honks && !m_honks) {
        m_hornVoice.start(m_clips->horn, 0.90f + 0.2f * (m_start - std::floor(m_start)));
        m_hornVoice.level(fromDb(-5));
    } else if (!honks && m_honks) {
        m_hornVoice.release();
    }
    m_honks = honks;
    m_hornVoice.add(road, n, 0.004f);

    // ---- siren of the police: two tones, from a horn loudspeaker
    const float loudSiren = same && c.siren ? 1.0f : 0.0f;
    if (loudSiren > 0 || m_sirenLevel > 1e-3f)
        for (int i = 0; i < n; i++) {
            m_sirenLevel += (loudSiren - m_sirenLevel) * 0.0008f;
            m_sirenTime += 1 / kSoundRate;
            if (m_sirenTime > 1.1f) m_sirenTime -= 1.1f;
            m_sirenTone += ((m_sirenTime < 0.55f ? 466.0f : 622.0f) - m_sirenTone) * 0.0012f;
            m_sirenPhase += m_sirenTone * m_tone / kSoundRate;
            m_sirenPhase -= std::floor(m_sirenPhase);
            const float a = m_sirenPhase * 2 * kPi;
            road[i] += (std::sin(a) + 0.42f * std::sin(3 * a) + 0.24f * std::sin(5 * a) + 0.16f * std::sin(2 * a) + 0.10f * std::sin(7 * a)) * 0.30f * m_sirenLevel;
        }

    // ---- the air takes the high tones away, the cabin most of the rest
    m_in += ((s.inside ? 1.0f : 0.0f) - m_in) * std::min(seconds / 0.04f, 1.0f);
    m_air.set(17000 / (1 + length(m_place) / 55), 0.6f);
    m_walls.set(850, 0.6f);
    for (int i = 0; i < n; i++) {
        const float x = m_air.low(sound[i] + road[i] * s.volume.car) * lerp(from, m_gain, float(i) / float(n));
        out[i] = x * (1 - m_in) + (m_walls.low(x) * 0.42f + x * 0.03f) * m_in;
    }
}

} // namespace gcs

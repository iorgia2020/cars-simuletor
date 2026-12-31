#include "audio/TurboSound.h"
#include "audio/EngineSound.h"

namespace gcs {

void TurboSound::blowOff(float bar, float rpm, const EngineVoice& voice) {
    if (bar < 0.05f || voice.turbo < 0.05f) return;
    bar = std::min(bar, 1.8f);
    const float loud = (voice.openValve ? fromDb(-1.5f) : fromDb(-9.0f)) * std::pow(bar, 0.7f);
    if (m_ventTime > 0.45f) { // the pressure of one closing arrives in several pieces
        m_ventTime = 0, m_fall = 0;
        m_vent = loud;
        m_ventLong = (voice.openValve ? 0.15f : 0.085f) + (voice.openValve ? 0.14f : 0.05f) * bar;
        m_ventTone = 0.9f * m_speed;
    } else if (m_ventTime < 0.03f) m_vent = std::max(m_vent, loud);
    if (voice.big > 0 && m_flutterTime > 0.7f) { // at low engine speed the air goes back through the large wheel, at high speed the valve takes most of it
        m_flutter = fromDb(1.0f) * std::pow(bar, 0.6f) * lerp(1.0f, 0.38f, smoothstep(3000, 5400, rpm));
        m_flutterTime = 0, m_beat = 0, m_beatGain = 1;
    }
}

void TurboSound::render(const EngineState& a, const EngineState& b, const EngineVoice& voice, float* out, int n) {
    if (voice.turbo < 0.05f) return;
    const float seconds = float(n) / kSoundRate, wanted = std::min(lerp(a.turbo, b.turbo, 0.5f), 1.2f);
    m_speed += (wanted - m_speed) * std::min(seconds / 0.012f, 1.0f);
    m_load += (b.load - m_load) * std::min(seconds / 0.03f, 1.0f);
    const float speed = m_speed, flow = saturate(b.air / 0.36f), boost = saturate(b.boost / std::max(voice.turbo, 0.3f));

    // ---- the whistle: small wheels sing high, a large one deeper and louder. Two turbochargers never turn equally fast
    const int wheels = voice.big > 0 || voice.cylinders < 6 ? 1 : 2;
    const float top = voice.big > 0 ? 4300.0f : 6100.0f * std::pow(2.0f / clamp(voice.litres / float(wheels), 1.0f, 4.0f), 0.28f);
    const float loud = fromDb(-24.5f + voice.whistle + 6.0f * voice.big + (voice.openValve && voice.big <= 0 ? 3.0f : 0.0f)) * smoothstep(0.10f, 0.85f, speed) * (0.22f + 0.78f * std::max(m_load, boost * 0.6f)) / std::sqrt(float(wheels));
    if (loud > 1e-5f)
        for (int w = 0; w < wheels; w++) {
            Wheel& q = m_wheel[w];
            q.drift += (m_random.white() - q.drift) * std::min(seconds * 55, 1.0f);
            q.shimmer += (m_random.white() - q.shimmer) * std::min(seconds * 28, 1.0f);
            const float hz = top * (0.13f + 0.87f * std::pow(speed, 1.15f)) * (1 + 0.010f * q.drift + (w ? 0.021f : 0.0f)), gain = loud * (1 + 0.8f * q.shimmer);
            q.breath.set(hz, 7);
            for (int s = 0; s < n; s++) {
                q.phase += double(hz / kSoundRate);
                const float p = float(q.phase - std::floor(q.phase)) * 2 * kPi;
                out[s] += (std::sin(p) * 0.62f + std::sin(2 * p + 0.7f) * 0.16f * smoothstep(0.5f, 1.0f, speed) + q.breath.pass(m_random.white()) * 1.9f) * gain;
            }
            if (q.phase > 1e6) q.phase -= std::floor(q.phase);
        }

    // ---- the air that is drawn in: a deep breath of the intake and a hiss that rises with the wheels
    const float rush = fromDb(-22.0f + 3.0f * voice.big) * std::pow(flow, 0.8f) * smoothstep(0.08f, 0.9f, speed) * (0.25f + 0.75f * m_load);
    if (rush > 1e-5f) {
        m_intake.set(480 + 760 * speed, 1.5f);
        m_rush.set(1900 + 3300 * speed, 0.9f);
        for (int s = 0; s < n; s++) {
            const float x = m_random.white();
            out[s] += (m_intake.pass(x) * 1.5f + m_rush.pass(x) * 0.75f) * rush;
        }
    }

    // ---- the wastegate trembles while it holds the pressure
    const float gate = (voice.openValve ? fromDb(-27) : fromDb(-37)) * smoothstep(0.93f, 1.0f, speed) * smoothstep(0.6f, 0.9f, m_load);
    if (gate > 1e-5f) {
        m_gate.set(820, 1.6f);
        for (int s = 0; s < n; s++) {
            m_chatter += (41 + 4 * m_wheel[0].drift) / kSoundRate;
            m_chatter -= std::floor(m_chatter);
            out[s] += m_gate.pass(m_random.white()) * std::exp(-m_chatter * 4.5f) * gate * 2;
        }
    }

    // ---- blow-off valve: a hard "tsch", then the air rushes out while the pressure and the pitch fall
    m_ventTime += seconds;
    if (m_load > 0.45f && m_ventTime > 0.05f) m_vent *= std::exp(-seconds / 0.02f), m_flutter *= std::exp(-seconds / 0.03f); // the valve shuts when the throttle opens again
    if (m_vent > 1e-4f) {
        const float t = m_ventTime, open = 1 - std::exp(-t / 0.004f), sink = std::exp(-t / (m_ventLong * 0.9f));
        const float centre = voice.openValve ? lerp(1500.0f, 5600.0f, sink) : lerp(900.0f, 3000.0f, sink);
        const float body = m_vent * open * std::exp(-t / m_ventLong), snap = m_vent * open * std::exp(-t / 0.022f), tone = m_vent * 0.20f * smoothstep(0, 0.03f, t) * std::exp(-t / (m_ventLong * 1.3f)) * (voice.openValve ? 1.0f : 0.5f);
        const float hz = std::max(top * m_ventTone * std::exp(-t / 0.42f), 300.0f);
        m_ventLow.set(centre * 0.36f, 1.4f);
        m_ventHigh.set(centre, 1.1f);
        m_hiss.set(6500, 0.8f);
        for (int s = 0; s < n; s++) {
            const float x = m_random.white();
            m_fall += double(hz / kSoundRate);
            out[s] += (m_ventHigh.pass(x) * 1.15f + m_ventLow.pass(x) * 0.95f) * body + m_hiss.high(x) * snap * 0.55f + std::sin(float(m_fall - std::floor(m_fall)) * 2 * kPi) * tone;
        }
        if (t > m_ventLong * 9) m_vent = 0;
    }

    // ---- flutter: "stu-tu-tu-tu", the puffs come slower and softer
    m_flutterTime += seconds;
    if (m_flutter > 1e-4f) {
        const float t = m_flutterTime, rate = lerp(15.0f, 27.0f, std::exp(-t / 0.33f)), level = m_flutter * std::exp(-t / 0.30f);
        m_puff.set(950 + 750 * std::exp(-t / 0.3f), 1.7f);
        m_puffHigh.set(3300, 1.2f);
        for (int s = 0; s < n; s++) {
            m_beat += rate / kSoundRate;
            if (m_beat >= 1) m_beat -= 1, m_beatGain = m_random.range(0.75f, 1.1f), m_thump = 0;
            const float x = m_random.white(), e = (1 - std::exp(-m_beat * 40)) * std::exp(-m_beat * 5.0f) * m_beatGain * level;
            m_thump += double((230 + 330 * std::exp(-m_beat * 9)) / kSoundRate);
            out[s] += (m_puff.pass(x) * 2.0f + m_puffHigh.pass(x) * 0.7f + std::sin(float(m_thump - std::floor(m_thump)) * 2 * kPi) * 0.35f) * e;
        }
        if (t > 2) m_flutter = 0;
    }
}

} // namespace gcs

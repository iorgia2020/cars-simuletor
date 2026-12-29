#include "audio/HandSound.h"

namespace gcs {

void HandSound::knock(float late, float tone, float toneLevel, float toneFall, float noise, float noiseLevel, float noiseFall, float side) {
    Knock& k = m_knocks[m_next = (m_next + 1) % 10];
    k = Knock();
    k.time = -late;
    k.tone = tone, k.toneLevel = toneLevel, k.toneFall = toneFall;
    k.noise = noise, k.noiseLevel = noiseLevel, k.noiseFall = noiseFall;
    k.side = side;
    k.filter.set(noise, 1.1f);
}

void HandSound::render(float* left, float* right, int n, const AudioScene& s, float volume) {
    const float seconds = float(n) / kSoundRate;
    // Steps: heel, then the ball of the foot; soft ground swallows the high tones
    if (m_steps < 0 || s.steps < m_steps) m_steps = s.steps;
    if (s.steps > m_steps) {
        m_steps = s.steps;
        m_side = -m_side;
        const float loud = (s.running ? 1.5f : 1.0f) * m_random.range(0.8f, 1.15f), soft = s.softGround ? 1.0f : 0.0f, hall = s.hall ? 1.25f : 1.0f;
        knock(0, m_random.range(78, 96), 0.095f * loud * (1 - 0.4f * soft), 0.028f, lerp(m_random.range(1500, 2100), 700, soft), 0.135f * loud * hall * (1 - 0.3f * soft), lerp(0.012f, 0.030f, soft), 0.18f * m_side);
        knock(s.running ? 0.035f : 0.075f, 120, 0.014f * loud, 0.02f, lerp(m_random.range(2600, 3600), 1100, soft), 0.070f * loud * hall, lerp(0.020f, 0.055f, soft), 0.18f * m_side);
    }
    // Somebody else walks there
    if (m_theirs < 0 || s.theirSteps < m_theirs) m_theirs = s.theirSteps;
    if (s.theirSteps > m_theirs) {
        m_theirs = s.theirSteps;
        const float far = std::max(length(s.theirPlace), 1.5f), loud = 2.2f / far * (s.hall ? 1.3f : 1.0f) * m_random.range(0.8f, 1.1f);
        const Vec3 right = normalize(cross(s.forward, s.up));
        const float side = clamp(dot(s.theirPlace, right) / far, -1, 1) * 0.8f;
        if (far < 25) {
            knock(0, m_random.range(74, 92), 0.075f * loud, 0.028f, m_random.range(1400, 1900), 0.115f * loud, 0.012f, side);
            knock(0.080f, 120, 0.010f * loud, 0.02f, m_random.range(2400, 3300), 0.055f * loud, 0.020f, side);
        }
    }
    // Doors, hood, boot
    if (m_opened < 0) m_opened = s.opened, m_shut = s.shut;
    if (s.opened > m_opened) {
        knock(0, 310, 0.05f, 0.012f, 2900, 0.16f, 0.006f, 0);
        knock(0.045f, 190, 0.06f, 0.020f, 1700, 0.10f, 0.012f, 0);
    }
    if (s.shut > m_shut) {
        knock(0, 62, 0.30f, 0.060f, 420, 0.25f, 0.035f, 0);
        knock(0.012f, 128, 0.16f, 0.040f, 1500, 0.12f, 0.018f, 0);
    }
    m_opened = s.opened, m_shut = s.shut;
    // Tools: a ratchet in short pulls
    if (s.tools) {
        m_burst -= seconds;
        if (m_burst < -0.45f) m_burst = m_random.range(0.35f, 0.8f);
        m_click -= seconds;
        if (m_burst > 0 && m_click <= 0) {
            m_click = 0.052f;
            knock(0, 900, 0.012f, 0.006f, m_random.range(3800, 4600), 0.070f, 0.0045f, 0.1f);
        }
    }
    const float g = volume;
    for (Knock& k : m_knocks) {
        if (k.time > 0.6f) continue;
        for (int i = 0; i < n; i++) {
            k.time += 1 / kSoundRate;
            if (k.time < 0) continue;
            const float start = std::min(k.time / 0.0012f, 1.0f);
            k.phase += k.tone * (1 + 0.5f * std::exp(-k.time / 0.012f)) / kSoundRate;
            const float v = (std::sin(k.phase * 2 * kPi) * k.toneLevel * std::exp(-k.time / k.toneFall) + k.filter.pass(m_random.white()) * k.noiseLevel * 2.2f * std::exp(-k.time / k.noiseFall)) * start * g;
            left[i] += v * (1 - k.side), right[i] += v * (1 + k.side);
        }
    }
    // Petrol runs: motor of the pump, rush in the hose. Lift: electric motor and oil
    const float pump = m_pump, lift = m_lift;
    m_pump += ((s.pump ? 1.0f : 0.0f) - m_pump) * std::min(seconds / 0.12f, 1.0f);
    m_lift += (s.lift - m_lift) * std::min(seconds / 0.18f, 1.0f);
    if (m_pump > 1e-3f || m_lift > 1e-3f) {
        m_flow.set(1150, 0.8f);
        m_motor.set(620, 0.9f);
        for (int i = 0; i < n; i++) {
            const float t = float(i) / float(n), a = lerp(pump, m_pump, t), b = lerp(lift, m_lift, t);
            for (int k = 0; k < 3; k++) m_phase[k] += (k == 0 ? 50.0 : (k == 1 ? 148.5 : 297.0)) / double(kSoundRate), m_phase[k] -= std::floor(m_phase[k]);
            const float hum = std::sin(float(m_phase[0]) * 2 * kPi) * 0.5f + std::sin(float(m_phase[0]) * 4 * kPi) * 0.7f, saw = float(m_phase[1]) * 2 - 1;
            const float v = a * (hum * 0.018f + m_flow.pass(m_random.white()) * 0.050f) + b * (m_motor.low(saw) * 0.060f + std::sin(float(m_phase[2]) * 2 * kPi) * 0.018f + hum * 0.02f);
            left[i] += v * g, right[i] += v * g;
        }
    }
}

} // namespace gcs

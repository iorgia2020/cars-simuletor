#include "audio/TalkSound.h"

namespace gcs {

void TalkSound::render(float* mono, float (*both)[kSoundBlock], int n, const AudioScene::Talk& t, float quiet) {
    const bool other = t.number != m_number;
    if (other && m_gain < 0.01f) { // the one before has become silent
        m_number = t.number, m_speech = t.speech, m_at = 0;
        m_low = m_high = m_wall = Filter();
    }
    if (!m_speech) {
        m_gain = m_loud = 0;
        return;
    }
    const bool wait = other || t.hold;
    const float to = wait ? 0.0f : t.level * quiet, k = 1 - std::exp(-1 / (0.008f * kSoundRate));
    const bool phone = t.way == AudioScene::Talk::Phone;
    m_low.set(phone ? 3300.0f : 20000.0f, 0.8f), m_high.set(phone ? 380.0f : 40.0f, 0.8f), m_wall.set(t.dull ? 950.0f : 20000.0f);
    float top = 0;
    const std::vector<float>& x = m_speech->x;
    for (int i = 0; i < n; i++) {
        m_gain += (to - m_gain) * k;
        float v = 0;
        if (m_gain > 0.004f || !wait) v = m_at < x.size() ? x[m_at++] : 0; // on hold nothing is lost
        top = std::max(top, std::fabs(v));
        if (phone) v = std::tanh(m_low.low(m_high.high(v)) * 2.2f) * 0.75f;
        if (t.dull) v = m_wall.low(v) * 0.7f;
        v *= m_gain;
        if (t.way == AudioScene::Talk::World) mono[i] += v;
        else both[0][i] += v, both[1][i] += v;
    }
    m_loud = std::max(top > 0.02f ? 1.0f : 0.0f, m_loud - float(n) / (0.45f * kSoundRate));
    if (m_at >= x.size() && m_loud <= 0) m_speech = nullptr;
}

} // namespace gcs

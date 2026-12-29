#include "audio/CarMusic.h"

namespace gcs {

void CarMusic::render(SoundBuses& out, int n, const AudioScene& s) {
    const AudioScene::Music& q = s.music;
    const float seconds = float(n) / kSoundRate;
    const int wanted = q.on ? q.song : -1;
    if (wanted != m_wanted && m_gain < 0.02f) m_box.play(m_wanted = wanted); // the old song goes out first
    const float to = wanted == m_wanted && m_wanted >= 0 ? 1.0f : 0.0f;
    m_gain += (to - m_gain) * std::min(seconds / (to > 0 ? 0.02f : 0.05f), 1.0f);
    if (m_wanted < 0) {
        m_gain = 0;
        return;
    }
    float left[kSoundBlock], right[kSoundBlock];
    m_box.render(left, right, n);
    if (q.score) {
        const float loud = q.level * m_gain * s.quiet * 0.55f;
        for (int i = 0; i < n; i++) out.menu[0][i] += left[i] * loud, out.menu[1][i] += right[i] * loud;
        return;
    }
    m_in += ((s.inside ? 1.0f : 0.0f) - m_in) * std::min(seconds / 0.08f, 1.0f);
    // Small loudspeakers have no deep notes; a woofer has more of them than the record
    for (Filter& f : m_deep) f.set(q.deep, 0.75f);
    for (OnePole& f : m_body) f.set(85);
    for (Filter& f : m_wall) f.set(q.open > 0.05f ? 2600.0f : 260.0f, 0.6f);
    m_street.set(140);
    const float more = 0.55f * q.punch, level = q.level * m_gain * s.quiet;
    const float cabin = level * 0.58f * (0.75f + 0.25f * q.inside) * m_in;
    const float leak = level * q.inside * (0.035f + 0.60f * saturate(q.open)) * (1 - m_in);   // through the sheet metal and open doors
    const float street = level * q.outside * 1.15f * (1 - 0.80f * m_in);                      // of the loudspeakers outside
    for (int i = 0; i < n; i++) {
        float x[2] = {left[i], right[i]};
        for (int k = 0; k < 2; k++) {
            x[k] = m_deep[k].high(x[k]);
            x[k] += m_body[k].low(x[k]) * more;
            x[k] = x[k] / (1 + 0.25f * std::fabs(x[k])); // the amplifier gives way softly
        }
        out.cabin[0][i] += x[0] * cabin, out.cabin[1][i] += x[1] * cabin;
        const float mono = (x[0] + x[1]) * 0.5f, dull = m_wall[1].low(m_wall[0].low(mono)) * leak, far = mono * street;
        out.front[i] += dull * 0.4f + far * 0.62f, out.rear[i] += dull * 0.8f + far * 0.55f;
        const float boom = m_street.low(mono) * street * m_in * 0.5f; // the boot is felt in the seat
        out.cabin[0][i] += boom, out.cabin[1][i] += boom;
    }
}

} // namespace gcs

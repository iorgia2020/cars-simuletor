#include "audio/WorldSound.h"

namespace gcs {

bool WorldSound::load(const std::string& f, std::string& e) {
    return m_cicadas.load(f + "cicadas.wav", e) && m_crickets.load(f + "crickets.wav", e) && m_birds.load(f + "birds.wav", e) && m_waves.load(f + "waves.wav", e) && m_rain.load(f + "rain_outside.wav", e) &&
           m_wind.load(f + "wind_inside.wav", e) && m_thunder[0].load(f + "thunder_1.wav", e) && m_thunder[1].load(f + "thunder_2.wav", e) && m_far.load(f + "thunder_far.wav", e);
}

void WorldSound::thunder(float distance) {
    Voice& v = m_thunderVoice[m_next ^= 1];
    bool near = distance < 2800;
    const Clip& c = near ? m_thunder[m_random.next() & 1] : m_far;
    v.start(c, m_random.range(0.88f, 1.08f) * (near ? lerp(1.0f, 0.85f, saturate(distance / 2800)) : 0.95f));
    v.level(fromDb(near ? lerp(-3, -13, saturate(distance / 2800)) : lerp(-13, -24, saturate((distance - 2800) / 4000))));
    v.dull(lerp(11000, 500, std::pow(saturate(distance / 5000), 0.45f))); // the air swallows the high tones
}

void WorldSound::render(SoundBuses& out, int n, const AudioScene& s) {
    const float seconds = float(n) / kSoundRate;
    if (!m_started) {
        m_started = true;
        m_in = s.inside ? 1.0f : 0.0f;
        m_cicadasVoice.start(m_cicadas, 1, m_random.unit());
        m_cricketsVoice.start(m_crickets, 1, m_random.unit());
        m_birdsVoice.start(m_birds, 1, m_random.unit());
        m_wavesVoice.start(m_waves, 1, m_random.unit());
        m_rainVoice.start(m_rain, 1, m_random.unit());
        m_windVoice.start(m_wind, 1, m_random.unit());
    }
    m_time += seconds;
    m_in += ((s.inside ? 1.0f : 0.0f) - m_in) * std::min(seconds / 0.05f, 1.0f);

    float day = smoothstep(-0.05f, 0.12f, s.sun), night = 1 - smoothstep(-0.12f, 0.02f, s.sun), dry = 1 - saturate(s.rain * 5), green = (0.35f + 0.65f * s.trees) * (1 - 0.75f * s.town);
    // Cicadas sing from June to September when it is warm; crickets at night; birds in the cooler part of the year and in the morning
    float heat = smoothstep(21, 27, s.temperature), summer = saturate(s.season.y * 1.4f + 0.15f * s.season.x + 0.2f * s.season.z);
    float level[6];
    level[0] = fromDb(-12) * day * dry * heat * summer * green;
    level[1] = fromDb(-16) * night * dry * smoothstep(12, 18, s.temperature) * saturate(summer + 0.5f * s.season.x + 0.5f * s.season.z) * (0.4f + 0.6f * green);
    float morning = smoothstep(4.8f, 6, s.hour) * (1 - smoothstep(8.5f, 11, s.hour));
    level[2] = fromDb(-15) * day * dry * std::max(1 - heat * summer, morning) * (0.35f + 0.65f * green) * (1 - 0.5f * s.season.w);
    level[3] = fromDb(-7) * std::pow(1 / (1 + std::max(s.sea, 0.0f) / 28), 1.15f) * smoothstep(420, 180, s.sea) * lerp(0.55f, 1.6f, saturate(s.wind / 12)) * (1 - s.tunnel);
    level[4] = fromDb(-5) * std::pow(saturate(s.rain), 0.7f) * (1 - s.tunnel);
    m_gust += (s.gust + 0.35f * std::sin(m_time * 1.13f) * std::sin(m_time * 0.47f + 0.6f) - m_gust) * std::min(seconds / 0.7f, 1.0f);
    float blow = std::max(s.wind * (0.55f + 0.75f * m_gust), 0.0f);
    level[5] = fromDb(-34) * std::pow(blow, 1.45f) * (1 - s.tunnel);

    // Through closed windows: quieter and without the high tones
    float through = s.volume.world * s.quiet * lerp(1.0f, fromDb(-13), m_in);
    Voice* voices[5] = {&m_cicadasVoice, &m_cricketsVoice, &m_birdsVoice, &m_wavesVoice, &m_rainVoice};
    float *l = out.world[0], *r = out.world[1];
    for (int i = 0; i < 5; i++) {
        float g = level[i] * through * (i == 4 ? lerp(1.0f, 0.35f, m_in) : 1.0f); // inside, the roof is louder than the rain outside
        m_level[i] += (g - m_level[i]) * std::min(seconds / 0.25f, 1.0f);
        voices[i]->level(m_level[i]);
        if (m_level[i] > 3e-5f) voices[i]->add(l, r, n, 0.05f);
    }
    float wind[2][kSoundBlock] = {};
    m_windVoice.level(level[5] * through);
    m_windVoice.add(wind[0], wind[1], n, 0.2f);
    for (int side = 0; side < 2; side++) {
        float* o = out.world[side];
        m_breeze[side].set(260 + 90 * blow * (0.6f + 0.4f * m_gust), 0.8f);
        for (int i = 0; i < n; i++) o[i] += m_breeze[side].pass(wind[side][i]) * 1.8f;
        m_cut[side].set(lerp(19000, 1500, std::sqrt(m_in)));
        if (m_in > 0.01f)
            for (int i = 0; i < n; i++) o[i] = m_cut[side].low(o[i]) * (1 - 0.12f) + o[i] * 0.12f;
    }
    m_hands.render(l, r, n, s, s.volume.world * s.quiet * lerp(1.0f, 0.5f, m_in));
    float bang[2][kSoundBlock] = {};
    for (Voice& v : m_thunderVoice) v.add(bang[0], bang[1], n);
    float loud = s.volume.world * s.quiet * lerp(1.0f, fromDb(-6), m_in);
    for (int i = 0; i < n; i++) l[i] += bang[0][i] * loud, r[i] += bang[1][i] * loud;
}

} // namespace gcs

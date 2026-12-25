#include "weather/WeatherSystem.h"

namespace gcs {

const WeatherSystem::Kind& WeatherSystem::kind(Weather w) {
    static const Kind list[int(Weather::Count)] = {
        // cover density shadow wind rain  fog   haze
        {0.06f, 0.8f, 0.30f, 2.5f, 0.00f, 0.00f, 0.8f}, // clear
        {0.30f, 1.0f, 0.55f, 3.5f, 0.00f, 0.00f, 1.0f}, // few clouds
        {0.58f, 1.1f, 0.75f, 5.0f, 0.00f, 0.00f, 1.3f}, // cloudy
        {0.92f, 1.3f, 0.95f, 4.0f, 0.00f, 0.05f, 1.8f}, // overcast
        {0.94f, 1.3f, 0.96f, 3.5f, 0.22f, 0.12f, 2.4f}, // drizzle
        {0.97f, 1.5f, 0.97f, 6.5f, 0.62f, 0.18f, 2.8f}, // rain
        {1.00f, 1.9f, 0.99f, 13.f, 1.00f, 0.25f, 3.2f}, // storm
        {0.75f, 1.0f, 0.85f, 1.0f, 0.00f, 1.00f, 4.0f}, // fog
    };
    return list[int(w)];
}

void WeatherSystem::set(Weather w, bool atOnce) {
    m_weather = w;
    m_frozen = false;
    if (!atOnce) return;
    const Kind& k = kind(w);
    m_now.cloudCover = k.cover;
    m_now.cloudDensity = k.density;
    m_now.cloudShadow = k.shadow;
    m_now.wind = k.wind;
    m_now.rain = k.rain;
    m_now.fog = k.fog;
    m_haze = k.haze;
    m_now.wetness = k.rain > 0 ? std::min(0.55f + k.rain * 0.6f, 1.0f) : 0;
    m_now.puddles = k.rain > 0 ? smoothstep(0.1f, 0.9f, k.rain) : 0;
}

void WeatherSystem::setDay(int day) { // Attica: green from the first rain in November until May, dry in summer
    static const float middle[4] = {110, 213, 296, 25}; // spring, summer, autumn, winter
    float w[4], sum = 0;
    for (int i = 0; i < 4; i++) {
        float d = std::fabs(float(day) - middle[i]);
        d = std::min(d, 365 - d);
        w[i] = smoothstep(92, 20, d);
        sum += w[i];
    }
    m_now.season = {w[0] / sum, w[1] / sum, w[2] / sum, w[3] / sum};
}

void WeatherSystem::update(float dt, float sunHeight) {
    m_time += dt;
    m_flash = damp(m_flash, 0, 0.05f, dt);
    if (m_frozen) return;
    const Kind& k = kind(m_weather);
    auto go = [&](float& v, float target, float seconds) { v = damp(v, target, seconds * 0.5f, dt); };
    go(m_now.cloudCover, k.cover, 25);
    go(m_now.cloudDensity, k.density, 25);
    go(m_now.cloudShadow, k.shadow, 20);
    go(m_now.wind, k.wind, 15);
    go(m_now.fog, k.fog, 30);
    go(m_haze, k.haze, 30);
    // It rains only when the clouds are there
    float rain = k.rain * smoothstep(0.55f, 0.85f, m_now.cloudCover);
    go(m_now.rain, rain, rain > m_now.rain ? 12.0f : 6.0f);
    if (m_now.rain < 0.004f && k.rain == 0) m_now.rain = 0;
    m_now.gust = 0.5f + 0.5f * std::sin(m_time * 0.37f) * std::sin(m_time * 0.83f + 1.3f);
    // Water on the road: comes in a minute, dries in some minutes, faster in the sun and with wind
    float wet = m_now.rain, dry = (0.0022f + 0.0045f * saturate(sunHeight) * (1 - m_now.cloudCover * 0.8f) + m_now.wind * 0.00018f) * (1 - saturate(wet * 4));
    m_now.wetness = saturate(m_now.wetness + dt * (wet * 0.030f - dry));
    m_now.puddles = saturate(m_now.puddles + dt * ((m_now.wetness > 0.7f ? wet * 0.012f : 0) - dry * 0.45f));

    // Lightning, only in a storm
    if (m_now.rain > 0.8f) {
        m_nextFlash -= dt;
        if (m_nextFlash < 0) {
            Random r{m_seed += 7919};
            m_flash = r.range(0.5f, 1.0f);
            m_nextFlash = r.range(5, 22);
            m_thunderAt = r.range(500, 6000);
            m_thunderIn = m_thunderAt / 340;
        }
    }
    if (m_thunderIn > 0) m_thunderIn -= dt;
}

bool WeatherSystem::takeThunder(float& distance) {
    if (m_thunderAt <= 0 || m_thunderIn > 0) return false;
    distance = m_thunderAt;
    m_thunderAt = 0;
    return true;
}

float WeatherSystem::temperature(float hour, int day) const { // average values of Attica: 10 degrees in January, 29 in July
    float season = std::cos((float(day) - 208) / 365 * 2 * kPi), daily = std::cos((hour - 15) / 24 * 2 * kPi);
    return 19 + 9.2f * season + (3.2f + 1.4f * season) * daily * (1 - 0.6f * m_now.cloudCover) - 4.0f * m_now.rain;
}

} // namespace gcs

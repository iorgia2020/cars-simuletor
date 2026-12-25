// Weather that changes slowly: clouds, wind, rain, fog, and how wet the road is afterwards
#pragma once
#include "render/Renderer.h"

namespace gcs {

enum class Weather { Clear, FewClouds, Cloudy, Overcast, Drizzle, Rain, Storm, Fog, Count };

class WeatherSystem {
public:
    void set(Weather w, bool atOnce);
    Weather weather() const { return m_weather; }
    void update(float dt, float sunHeight); // sunHeight: the sun dries the road
    const WeatherView& view() const { return m_now; }
    WeatherView& edit() { return m_now; }   // for tests: also stops the changes until set() is called
    void freeze(bool on) { m_frozen = on; }
    void setHaze(float h) { m_haze = h; }
    void setDay(int dayOfYear);             // colours of the plants
    float temperature(float hour, int dayOfYear) const; // degrees, of the air near the coast of Attica
    float thunder() const { return m_flash; }           // brightness of a lightning now
    bool takeThunder(float& distance);                  // a thunder that starts now, metres away

private:
    struct Kind {
        float cover, density, shadow, wind, rain, fog, haze;
    };
    static const Kind& kind(Weather w);
    Weather m_weather = Weather::FewClouds;
    WeatherView m_now;
    float m_time = 0, m_haze = 1, m_flash = 0, m_nextFlash = 6, m_thunderIn = -1, m_thunderAt = 0;
    bool m_frozen = false;
    uint32_t m_seed = 1;

public:
    float haze() const { return m_haze; }
};

} // namespace gcs

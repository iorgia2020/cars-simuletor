// Surroundings: cicadas and crickets of Greece, birds, sea, wind, rain, thunder
#pragma once
#include "audio/AudioScene.h"
#include "audio/Clip.h"
#include "audio/HandSound.h"

namespace gcs {

class WorldSound {
public:
    bool load(const std::string& folder, std::string& error);
    void render(SoundBuses& out, int n, const AudioScene& scene);
    void thunder(float distance); // metres

private:
    Clip m_cicadas, m_crickets, m_birds, m_waves, m_rain, m_wind, m_thunder[2], m_far;
    Voice m_cicadasVoice, m_cricketsVoice, m_birdsVoice, m_wavesVoice, m_rainVoice, m_windVoice, m_thunderVoice[2];
    Filter m_cut[2], m_breeze[2];
    float m_in = 0, m_gust = 0.5f, m_time = 0, m_level[6] = {};
    int m_next = 0;
    bool m_started = false;
    HandSound m_hands;
    Noise m_random{33};
};

} // namespace gcs

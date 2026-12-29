// What a person does: steps, doors, the petrol pump, the car lift, tools. Calculated, not recorded
#pragma once
#include "audio/AudioScene.h"
#include "audio/Dsp.h"

namespace gcs {

class HandSound {
public:
    void render(float* left, float* right, int n, const AudioScene& s, float volume);

private:
    struct Knock { // a short noise with a low tone
        float time = 1e3f, late = 0;
        float tone = 90, toneLevel = 0, toneFall = 0.05f;
        float noise = 1500, noiseLevel = 0, noiseFall = 0.03f;
        float side = 0, phase = 0;
        Filter filter;
    };
    void knock(float late, float tone, float toneLevel, float toneFall, float noise, float noiseLevel, float noiseFall, float side);
    Knock m_knocks[10];
    int m_next = 0, m_steps = -1, m_opened = -1, m_shut = -1, m_theirs = -1;
    float m_side = 1, m_pump = 0, m_lift = 0, m_click = 0, m_burst = 0;
    double m_phase[3] = {};
    Filter m_flow, m_motor, m_valve;
    Noise m_random{31};
};

} // namespace gcs

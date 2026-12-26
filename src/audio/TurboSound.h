// Turbochargers as they are heard: the whistle of the compressor wheels that climbs with their speed, the rush of the air into the intake,
// the blow-off valve, the flutter of a large wheel when the throttle closes, the chatter of the wastegate. Everything is calculated.
#pragma once
#include "audio/AudioScene.h"
#include "audio/Dsp.h"

namespace gcs {

struct EngineState;

class TurboSound {
public:
    void reset() { *this = TurboSound(); }
    void blowOff(float bar, float rpm, const EngineVoice& voice); // the throttle has closed against this pressure
    void render(const EngineState& a, const EngineState& b, const EngineVoice& voice, float* out, int n); // adds n samples, up to 64

private:
    struct Wheel { // one turbocharger
        double phase = 0;
        float drift = 0, shimmer = 0;
        Filter breath;
    } m_wheel[2];
    Filter m_intake, m_rush, m_ventLow, m_ventHigh, m_hiss, m_puff, m_puffHigh, m_gate;
    float m_speed = 0, m_load = 0;
    float m_vent = 0, m_ventTime = 9, m_ventLong = 0.1f, m_ventTone = 0; // blow-off: level, seconds since it opened, how long it lasts, pitch at the start
    double m_fall = 0;
    float m_flutter = 0, m_flutterTime = 9, m_beat = 0, m_beatGain = 1;
    double m_thump = 0;
    float m_chatter = 0;
    Noise m_random{77};
};

} // namespace gcs

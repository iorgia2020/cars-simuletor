// Somebody who speaks: in the world, over a telephone or beside the picture
#pragma once
#include "audio/AudioScene.h"
#include "audio/Dsp.h"

namespace gcs {

class TalkSound {
public:
    // mono: comes from the place of the speaker; both: straight to the ears
    void render(float* mono, float (*both)[kSoundBlock], int n, const AudioScene::Talk& t, float quiet);
    float heard() const { return m_gain * m_loud; } // the rest becomes a little quieter

private:
    SpeechPtr m_speech;
    uint32_t m_number = 0;
    size_t m_at = 0;
    float m_gain = 0, m_loud = 0, m_away = 0;
    Filter m_low, m_high, m_wall;
};

} // namespace gcs

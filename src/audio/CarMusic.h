// The music as it is heard: through the loudspeakers of the car, in the cabin and in the street
#pragma once
#include "audio/AudioScene.h"
#include "audio/MusicBox.h"

namespace gcs {

class CarMusic {
public:
    void render(SoundBuses& out, int n, const AudioScene& scene);
    float beat() const { return m_box.bass() * m_gain; }
    const float (&bands() const)[8] { return m_box.bands(); }

private:
    MusicBox m_box;
    int m_wanted = -1;
    float m_gain = 0, m_in = 0, m_press = 1;
    Filter m_deep[2], m_wall[2], m_wall2;
    OnePole m_body[2], m_street;
};

} // namespace gcs

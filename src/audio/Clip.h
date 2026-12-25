// A recorded sound in memory, and a voice that plays it
#pragma once
#include "audio/Dsp.h"
#include <string>
#include <vector>

namespace gcs {

struct Clip { // one channel, 48000 samples per second
    std::vector<float> x;
    int loopBegin = 0, loopEnd = 0; // loopEnd 0: is played once
    bool load(const std::string& path, std::string& error); // wave file, 16 bit
    explicit operator bool() const { return x.size() > 8; }
};

class Voice {
public:
    void start(const Clip& clip, float speed = 1, double from = 0);
    void stop(float seconds = 0.02f) { m_wanted = 0, m_fade = seconds, m_end = true; }
    void release(); // leaves the repeated part and plays the end of the sound
    bool playing() const { return m_clip != nullptr; }
    bool ending() const { return m_end || !m_loop; }
    void level(float gain) { // short sounds begin at once, repeated ones fade in
        if (!m_end) m_wanted = gain;
        if (m_fresh && !m_loop) m_gain = gain;
        m_fresh = false;
    }
    void speed(float s) { m_speed = s; }
    void dull(float hz) { m_low.set(hz), m_filtered = hz < 19000; } // low-pass
    // Adds n samples to out. fade: time in seconds to reach a new level
    void add(float* out, int n, float fade = 0.03f);
    // The same sound twice from different places, for a wide sound on two loudspeakers
    void add(float* left, float* right, int n, float fade = 0.03f);

private:
    bool step(double& at, bool loop) const;
    float read(double at) const;
    const Clip* m_clip = nullptr;
    double m_at = 0, m_other = 0, m_before = 0;
    int m_cross = 0; // samples until the place before the jump is no longer heard
    float m_speed = 1, m_gain = 0, m_wanted = 0, m_fade = 0.03f;
    bool m_loop = false, m_end = false, m_filtered = false, m_fresh = false;
    Filter m_low, m_lowRight;
};

} // namespace gcs

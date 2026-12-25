// Small building blocks for sound: filters, noise, decibels
#pragma once
#include "core/Math.h"

namespace gcs {

constexpr float kSoundRate = 48000;

inline float fromDb(float db) { return std::pow(10.0f, db * 0.05f); }
inline float toDb(float v) { return 20 * std::log10(std::max(v, 1e-9f)); }

struct OnePole { // 6 dB per octave
    float a = 1, z = 0;
    void set(float hz) { a = 1 - std::exp(-2 * kPi * std::min(hz, 20000.0f) / kSoundRate); }
    float low(float x) { return z += (x - z) * a; }
    float high(float x) { return x - low(x); }
};

struct Filter { // state variable filter, 12 dB per octave; the frequency may change at any time
    float g = 0, k = 1.4f, a1 = 1, a2 = 0, a3 = 0, s1 = 0, s2 = 0, band = 0, bottom = 0;
    void set(float hz, float q = 0.7f) {
        g = std::tan(kPi * clamp(hz, 5, 21000) / kSoundRate);
        k = 1 / q;
        a1 = 1 / (1 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void run(float x) {
        float v3 = x - s2;
        band = a1 * s1 + a2 * v3;
        bottom = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * band - s1;
        s2 = 2 * bottom - s2;
    }
    float low(float x) { return run(x), bottom; }
    float pass(float x) { return run(x), band * k; } // 1 at the middle frequency
    float high(float x) { return run(x), x - k * band - bottom; }
};

struct Noise {
    uint32_t s = 0x9E3779B9u;
    explicit Noise(uint32_t seed = 1) : s(seed * 2654435761u | 1) {}
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        return s ^= s << 5;
    }
    float white() { return float(int32_t(next())) * (1.0f / 2147483648.0f); } // -1..1
    float unit() { return float(next()) * (1.0f / 4294967296.0f); }           // 0..1
    float range(float a, float b) { return a + (b - a) * unit(); }
};

struct Ramp { // a value that goes to its target without a step
    float now = 0, step = 0;
    void to(float target, int samples) { step = (target - now) / float(samples); }
    float next() { return now += step; }
};

} // namespace gcs

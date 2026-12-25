#include "audio/Clip.h"
#include "core/Files.h"
#include <cstring>

namespace gcs {

constexpr int kReleaseCross = 240;

bool Clip::load(const std::string& path, std::string& error) {
    Bytes b;
    if (!files::read(path, b)) {
        error = path + " is missing";
        return false;
    }
    auto word = [&](size_t p) { uint32_t v = 0; if (p + 4 <= b.size()) std::memcpy(&v, &b[p], 4); return v; };
    auto half = [&](size_t p) { uint16_t v = 0; if (p + 2 <= b.size()) std::memcpy(&v, &b[p], 2); return v; };
    bool good = b.size() > 44 && std::memcmp(b.data(), "RIFF", 4) == 0 && std::memcmp(&b[8], "WAVE", 4) == 0, format = false;
    x.clear();
    loopBegin = loopEnd = 0;
    for (size_t p = 12; good && p + 8 <= b.size();) {
        size_t size = word(p + 4), at = p + 8;
        if (size > b.size() - at) size = b.size() - at;
        if (std::memcmp(&b[p], "fmt ", 4) == 0) {
            format = half(at) == 1 && half(at + 2) == 1 && word(at + 4) == uint32_t(kSoundRate) && half(at + 14) == 16;
        } else if (std::memcmp(&b[p], "smpl", 4) == 0 && size >= 60 && word(at + 28) > 0) {
            loopBegin = int(word(at + 44));
            loopEnd = int(word(at + 48)) + 1;
        } else if (std::memcmp(&b[p], "data", 4) == 0) {
            x.resize(size / 2);
            for (size_t i = 0; i < x.size(); i++) x[i] = float(int16_t(half(at + i * 2))) / 32768.0f;
        }
        p = at + size + (size & 1);
    }
    good = good && format && x.size() > 8 && loopBegin >= 0 && loopEnd <= int(x.size()) && (loopEnd == 0 || loopEnd - loopBegin > 100);
    if (!good) {
        x.clear();
        error = path + " is damaged";
    }
    return good;
}

void Voice::start(const Clip& clip, float speed, double from) {
    if (!clip) return;
    m_clip = &clip;
    m_speed = speed;
    m_loop = clip.loopEnd > 0;
    double length = double(m_loop ? clip.loopEnd : int(clip.x.size()));
    m_at = clamp(float(from), 0, 1) * length;
    m_other = m_loop ? clip.loopBegin + std::fmod(m_at - clip.loopBegin + length * 0.431 + (length - clip.loopBegin), length - clip.loopBegin) : m_at;
    m_gain = m_loop ? 0.0f : 1.0f;
    m_wanted = 1;
    m_fresh = true;
    m_cross = 0;
    m_end = false;
    m_filtered = false;
}

void Voice::release() {
    if (!m_clip || !m_loop) return;
    // Continue near the end of the repeated part, where the wave looks the same as now
    const std::vector<float>& x = m_clip->x;
    const int wide = 480;
    int here = std::min(int(m_at), m_clip->loopEnd - wide), from = std::max(m_clip->loopEnd - 2400, 0), best = m_clip->loopEnd - wide;
    float most = -1e9f;
    for (int c = from; here >= 0 && c + wide <= m_clip->loopEnd; c++) {
        float sum = 0;
        for (int i = 0; i < wide; i += 2) sum += x[size_t(here + i)] * x[size_t(c + i)];
        if (sum > most) most = sum, best = c;
    }
    m_before = here;
    m_at = best;
    m_cross = kReleaseCross;
    m_loop = false;
}

bool Voice::step(double& at, bool loop) const {
    at += double(m_speed);
    if (loop) {
        if (at >= m_clip->loopEnd) at -= m_clip->loopEnd - m_clip->loopBegin;
        return true;
    }
    return at < double(m_clip->x.size()) - 3;
}

float Voice::read(double at) const {
    const std::vector<float>& x = m_clip->x;
    int i = int(at), n = int(x.size());
    float t = float(at - i);
    auto next = [&](int k) { // the sample after the end of the repeated part is its begin
        if (m_loop && k >= m_clip->loopEnd) k -= m_clip->loopEnd - m_clip->loopBegin;
        return x[size_t(std::clamp(k, 0, n - 1))];
    };
    float a = i > 0 ? x[size_t(i - 1)] : 0, b = x[size_t(i)], c = next(i + 1), d = next(i + 2);
    return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

void Voice::add(float* out, int n, float fade) {
    if (!m_clip) return;
    float seconds = m_end ? m_fade : fade, k = 1 - std::exp(-1 / (std::max(seconds, 0.0005f) * 0.35f * kSoundRate));
    for (int i = 0; i < n; i++) {
        m_gain += (m_wanted - m_gain) * k;
        float v = read(m_at) * m_gain;
        if (m_cross > 0) {
            float t = float(m_cross--) / float(kReleaseCross);
            v += (read(m_before) * m_gain - v) * t;
            m_before += double(m_speed);
        }
        out[i] += m_filtered ? m_low.low(v) : v;
        if (!step(m_at, m_loop)) {
            m_clip = nullptr;
            return;
        }
    }
    if (m_end && m_gain < 1e-4f) m_clip = nullptr;
}

void Voice::add(float* left, float* right, int n, float fade) {
    if (!m_clip) return;
    float seconds = m_end ? m_fade : fade, k = 1 - std::exp(-1 / (std::max(seconds, 0.0005f) * 0.35f * kSoundRate));
    if (m_filtered) m_lowRight.g = m_low.g, m_lowRight.k = m_low.k, m_lowRight.a1 = m_low.a1, m_lowRight.a2 = m_low.a2, m_lowRight.a3 = m_low.a3;
    for (int i = 0; i < n; i++) {
        m_gain += (m_wanted - m_gain) * k;
        float l = read(m_at) * m_gain, r = m_loop ? read(m_other) * m_gain : l;
        left[i] += m_filtered ? m_low.low(l) : l;
        right[i] += m_filtered ? m_lowRight.low(r) : r;
        if (m_loop) step(m_other, true);
        if (!step(m_at, m_loop)) {
            m_clip = nullptr;
            return;
        }
    }
    if (m_end && m_gain < 1e-4f) m_clip = nullptr;
}

} // namespace gcs

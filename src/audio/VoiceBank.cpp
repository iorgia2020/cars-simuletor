#include "audio/VoiceBank.h"
#include "audio/Dsp.h"
#include "core/Files.h"
#include "core/Log.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <opus.h>

namespace gcs {

namespace {
constexpr int kRate = 48000, kStep = kRate / 100, kSkip = 312; // samples that the encoder puts before the sound

// How far the mouth is open follows from the loudness, its shape from the pitch of the vowel: "o" and "u" are dark, "e" and "i" bright
void shape(Speech& s) {
    const size_t n = s.x.size() / kStep;
    s.mouth.resize(n);
    Filter low, mid;
    low.set(700), mid.set(2600);
    std::vector<float> loud(n), dark(n), bright(n);
    for (size_t k = 0; k < n; k++) {
        double a = 0, b = 0, c = 0;
        for (int i = 0; i < kStep; i++) {
            const float v = s.x[k * kStep + size_t(i)], l = low.low(v), m = mid.low(v);
            a += double(v * v), b += double(l * l), c += double((m - l) * (m - l));
        }
        loud[k] = float(std::sqrt(a / kStep)), dark[k] = float(std::sqrt(b / kStep)), bright[k] = float(std::sqrt(c / kStep));
    }
    std::vector<float> order = loud;
    std::sort(order.begin(), order.end());
    const float top = std::max(n ? order[n * 95 / 100] : 0.0f, 0.01f);
    for (size_t k = 0; k < n; k++) {
        float v = 0, d = 0, b = 0;
        for (int q = -1; q <= 1; q++) {
            const size_t i = size_t(std::clamp(int(k) + q, 0, int(n) - 1));
            v += loud[i] / 3, d += dark[i], b += bright[i];
        }
        const float voiced = std::max(d + b, 1e-5f);
        s.mouth[k].open = std::pow(std::clamp((v / top - 0.05f) * 1.05f, 0.0f, 1.0f), 0.75f) * std::clamp(0.45f + 0.75f * b / voiced, 0.0f, 1.0f);
        s.mouth[k].wide = std::clamp((b / voiced - 0.34f) * 3.2f, -1.0f, 1.0f) * std::clamp(v / top * 3, 0.0f, 1.0f);
    }
}
} // namespace

Speech::Mouth Speech::at(float t) const {
    const float p = t * 100;
    if (p < 0 || p + 1 >= float(mouth.size())) return {};
    const size_t i = size_t(p);
    const float f = p - float(i);
    const Mouth &a = mouth[i], &b = mouth[i + 1];
    return {a.open + (b.open - a.open) * f, a.wide + (b.wide - a.wide) * f};
}

uint64_t VoiceBank::key(const std::string& voice, const std::string& text) {
    uint64_t h = 14695981039346656037ull;
    for (const std::string* s : {&voice, &text}) {
        for (const char c : *s) h = (h ^ uint8_t(c)) * 1099511628211ull;
        h = (h ^ 0xFF) * 1099511628211ull;
    }
    return h;
}

bool VoiceBank::load(const std::string& path) {
    m_lines.clear();
    if (!files::read(path, m_data) || m_data.size() < 12 || std::memcmp(m_data.data(), "GCVO", 4) != 0) return m_data.clear(), false;
    uint32_t n = 0;
    std::memcpy(&n, m_data.data() + 8, 4);
    if (12 + size_t(n) * 20 > m_data.size()) return m_data.clear(), false;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t k;
        Line l;
        const uint8_t* p = m_data.data() + 12 + size_t(i) * 20;
        std::memcpy(&k, p, 8), std::memcpy(&l.offset, p + 8, 4), std::memcpy(&l.bytes, p + 12, 4), std::memcpy(&l.samples, p + 16, 4);
        if (size_t(l.offset) + l.bytes <= m_data.size() && l.samples < kRate * 60u) m_lines[k] = l;
    }
    return true;
}

SpeechPtr VoiceBank::get(const std::string& voice, const std::string& text) const {
    const auto it = m_lines.find(key(voice, text));
    if (it == m_lines.end()) return nullptr;
    const Line& l = it->second;
    int error = 0;
    OpusDecoder* d = opus_decoder_create(kRate, 1, &error);
    if (!d) return nullptr;
    auto s = std::make_shared<Speech>();
    s->x.reserve(l.samples + 8192);
    std::vector<float> block(5760);
    const uint8_t *p = m_data.data() + l.offset, *end = p + l.bytes;
    while (p + 2 <= end) { // packets: length and content
        const int bytes = p[0] | p[1] << 8;
        p += 2;
        if (p + bytes > end) break;
        const int got = opus_decode_float(d, p, bytes, block.data(), int(block.size()), 0);
        p += bytes;
        if (got < 0) {
            log::warn("voice: a packet is damaged (%s)", opus_strerror(got));
            break;
        }
        s->x.insert(s->x.end(), block.begin(), block.begin() + got);
    }
    opus_decoder_destroy(d);
    s->x.erase(s->x.begin(), s->x.begin() + ptrdiff_t(std::min<size_t>(kSkip, s->x.size())));
    if (s->x.size() > l.samples) s->x.resize(l.samples);
    shape(*s);
    return s;
}

} // namespace gcs

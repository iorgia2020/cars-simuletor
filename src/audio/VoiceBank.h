// Spoken lines: compressed with Opus in one file per language, made by tools/build_voices.py. The mouth of the speaker follows the sound
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gcs {

struct Speech {
    std::vector<float> x; // 48000 samples per second, one channel
    struct Mouth {
        float open = 0, wide = 0; // 0 .. 1, -1 round .. 1 broad
    };
    std::vector<Mouth> mouth; // 100 per second
    float seconds() const { return float(x.size()) / 48000.0f; }
    Mouth at(float seconds) const;
};
using SpeechPtr = std::shared_ptr<const Speech>;

class VoiceBank {
public:
    bool load(const std::string& path); // false: there are no voices of this language
    static uint64_t key(const std::string& voice, const std::string& text);
    bool has(const std::string& voice, const std::string& text) const { return m_lines.count(key(voice, text)) != 0; }
    SpeechPtr get(const std::string& voice, const std::string& text) const; // nullptr: nobody has spoken it
    size_t size() const { return m_lines.size(); }

private:
    struct Line {
        uint32_t offset, bytes, samples;
    };
    std::unordered_map<uint64_t, Line> m_lines;
    std::vector<uint8_t> m_data;
};

} // namespace gcs

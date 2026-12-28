// The sound of another car that drives past: engine with gears, tyres on a dry or wet road, horn. The pitch changes as it comes and goes.
#pragma once
#include "audio/AudioScene.h"
#include "audio/EngineSound.h"

namespace gcs {

class OtherSound {
public:
    struct Clips { // the same for all cars
        Clip road, wet, horn;
        bool load(const std::string& folder, std::string& error);
    };
    void init(const EngineSound& engine, const Clips& clips, int number);
    // Fills out with n samples (one block)
    void render(float* out, int n, const AudioScene& scene, const AudioScene::Other& car);
    Vec3 place() const { return m_place; }
    float rpm() const { return m_rpm; }   // tests
    int gear() const { return m_gear + 1; }

private:
    void take(const AudioScene::Other& car);
    EngineSound m_engine;
    const Clips* m_clips = nullptr;
    Voice m_roll, m_splash, m_hornVoice;
    Filter m_air, m_walls;
    EngineState m_before;
    uint32_t m_number = 0;
    Vec3 m_place{0, 0, 1000};
    float m_gain = 0, m_speed = 0, m_push = 0, m_rpm = 800, m_in = 0, m_start = 0, m_clutch = 0, m_tone = 1;
    float m_sirenTime = 0, m_sirenPhase = 0, m_sirenLevel = 0, m_sirenTone = 660;
    int m_gear = 0;
    bool m_honks = false;
};

} // namespace gcs

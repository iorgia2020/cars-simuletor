// Everything the car makes audible: engine, tyres, road, wind, horn, indicators, collisions
#pragma once
#include "audio/AudioScene.h"
#include "audio/EngineSound.h"
#include "vehicle/CarStep.h"

namespace gcs {

class CarSound {
public:
    bool load(const std::string& folder, std::string& error);
    void add(const std::vector<CarStep>& steps) { m_steps.insert(m_steps.end(), steps.begin(), steps.end()); }
    // film: the steps arrive exactly in time
    void render(SoundBuses& out, int n, const AudioScene& scene, bool film);
    void hit(float speed, bool rear); // m/s
    void scrape(float speed) { m_scraping = std::max(m_scraping, speed); }
    void reset(); // the car was put to another place

    const EngineSound& engine() const { return m_engine; }

private:
    CarStep at(double place) const;
    void body(SoundBuses& out, int n, const AudioScene& s, const CarStep& c);
    void thump(SoundBuses& out, const float* thud, int n, float gain);

    std::vector<CarStep> m_steps;
    double m_place = 0;   // in m_steps
    float m_rate = 1, m_leastAhead = 1e9f, m_watch = 0;
    CarStep m_last;
    EngineSound m_engine;
    Clip m_roadInside, m_windInside, m_roadOutside, m_roadWet, m_gravel, m_squeal, m_scrape, m_horn, m_hornAir, m_hornTune, m_on, m_off, m_crash[3], m_rainInside, m_rainHood;
    Voice m_rollInside, m_wind, m_roof, m_hood, m_hornVoice, m_click, m_hits[3], m_scrapeVoice;
    struct Wheel {
        Voice roll, wet, loose, squeal;
        float mean = 4000, last = 0, slide = 0;
    } m_wheel[4];
    int m_bangs = -1;
    Filter m_cutCrack;
    float m_gain = 0, m_in = 0, m_scraping = 0, m_scrapeLevel = 0, m_shake = 0;
    bool m_lit = false, m_hornOn = false, m_shifting = false, m_heard = false;
    Filter m_cutFront, m_cutRear, m_cutWheel[4], m_cutLoud, m_speaker, m_speakerHigh, m_cutAir, m_springs, m_slow;
    Noise m_random{21};
    int m_nextHit = 0;
};

} // namespace gcs

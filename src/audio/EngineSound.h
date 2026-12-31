// The sound of the engine. The recording of a real six cylinder with two turbochargers is cut into engine cycles (two turns of
// the crankshaft); they are played in time with the simulated crankshaft, so pitch, firing order and gear changes are exact.
// Turbochargers (TurboSound), injectors and the crackling of the exhaust are calculated from the simulated engine.
#pragma once
#include "audio/AudioScene.h"
#include "audio/Clip.h"
#include "audio/TurboSound.h"
#include <array>
#include <atomic>
#include <memory>

namespace gcs {

void ownVoice(EngineVoice& v, const std::string& id); // the sound a certain car is known for; other cars stay as they are

struct EngineState { // of one moment
    float rpm = 0, load = 0, pedal = 0;
    float turbo = 0;     // speed of the turbochargers, 1 at full boost
    float boost = 0;     // bar in the intake, negative: vacuum
    float air = 0;       // kg/s
    float cold = 0;      // 1 just after the start in the morning
    bool running = false, cranking = false;
};

class EngineSound {
public:
    bool load(const std::string& folder, std::string& error);
    void reset();
    // Adds n samples (up to 64) between two moments: exhaust at the back of the car, bay: engine compartment
    void render(const EngineState& a, const EngineState& b, int programme, float* exhaust, float* bay, int n, float* air = nullptr, float* cracks = nullptr); // air: the turbochargers alone; without it they are in the bay. cracks: the pops alone; without it they are in the exhaust
    EngineVoice voice;       // may change at any time
    int system = 0;          // the exhaust: 0 as from the factory, 1 sports, 2 titanium: louder, brighter, crackles more
    void blowOff(float bar); // boost pressure that is let off
    void bang(float strength); // a flame leaves the exhaust
    static inline std::atomic<int> popped{0}; // tests: pops and bangs of all engines so far
    void shift(float load, float rpm, int programme); // gear change under load
    float speedOfCycle() const { return m_shownRpm; } // tests: recorded engine speed that is heard now

private:
    enum Kind { Idle, Pull, Coast, Kinds };
    struct Cycle {
        double begin, end;
        float rpm, gain;
    };
    struct Part {
        int kind, first, count;
        float lo, hi;
    };
    struct Track { // plays through the recording, jumps to a better place when the speed no longer fits
        int now = -1, old = -1, part = 0;
        float mix = 1, step = 0;
        int held = 0; // cycles since the last jump
    };
    void choose(Track& t, int kind, float rpm, int avoid);
    float read(int cycle, float phase) const;

    std::shared_ptr<const std::vector<float>> m_x; // shared by all engines
    std::vector<Cycle> m_cycles;
    std::vector<Part> m_parts;
    float m_lowest[Kinds] = {}, m_highest[Kinds] = {};
    Track m_track[Kinds][2];
    double m_phase = 0; // of the crankshaft, in cycles, 0..1
    float m_pull = 0, m_loud = 0, m_bright = 1, m_wander = 0, m_wanderTo = 0, m_shownRpm = 0;
    Ramp m_gain[Kinds];
    Noise m_random{7};
    Filter m_tone, m_bayLow, m_bayHigh, m_tick;
    TurboSound m_turbo;
    float m_rpm = 0;
    float m_tickEnergy = 0;
    Clip m_starter;
    std::shared_ptr<const std::vector<Clip>> m_pop; // recorded pops and bangs, from the softest to the hardest; shared by all engines
    int m_lastPop[4] = {-1, -1, -1, -1};            // not the same one again
    float m_untilPop = 0;                           // s until the next explosion
    int m_volley = 0;                               // explosions that still follow close behind each other
    float m_tail[3][6144] = {};                     // houses, walls and road throw the bang back
    int m_tailAt = 0;
    OnePole m_tailLow[3];
    Voice m_start, m_pops[16];
    int m_nextPop = 0;
    bool m_wasCranking = false;
    float m_heat = 0;     // petrol that burns in the exhaust after the throttle was closed
    float m_hot = 0;      // the exhaust after some time under load, 0..1
    bool m_closed = false; // the throttle
    void pop(float gain, float speed, float hz, float hard = 0.5f); // hard: which of the recordings, 0 soft .. 1 hard
    int m_fire = 0;       // number of the explosion in the engine's own cycle
    float m_punch = 1, m_rough = 0;
    Filter m_body, m_chest, m_nasal, m_thin, m_clatter, m_belt;
    double m_lobes = 0;
    float pipe(float amount, float load); // one sample of the calculated exhaust, about as loud as the recording
    std::array<float, 4096> m_pipe{};
    int m_pipeAt = 0, m_wait = -1;
    float m_long = 0, m_short = 0, m_next = 0, m_power = 1, m_reach = 0;
    OnePole m_end, m_wind;
    Filter m_metal, m_metalHigh, m_deep;
    float m_blow = 0; // loudness of the pops now: the engine steps back behind them
};

} // namespace gcs

// The music in the car: six songs of our own. There are no recordings: drums, basses, plucked strings and synthesizers are made while they play
#pragma once
#include "audio/Dsp.h"
#include <vector>

namespace gcs {

struct SongName { const char *greek, *english; };
constexpr int kSongs = 6, kStoryCalm = 6, kStoryDark = 7, kAllSongs = 8; // the last two only for the scenes of the story
const SongName& songName(int k);

class MusicBox {
public:
    MusicBox();
    void play(int song); // from the beginning; -1: silence
    int song() const { return m_song; }
    // n samples for the left and the right ear, about -1..1
    void render(float* left, float* right, int n);
    float bass() const { return m_bassLevel; }    // 0..1, jumps up with every beat of the drum
    const float (&bands() const)[8] { return m_band; } // 0..1, from low to high: for the display and the lights
    bool sounds() const { return m_song >= 0; }

private:
    struct Tone { int note = 0, length = 0; }; // length in steps
    struct Song {
        float bpm = 120;
        int steps = 16;  // in a bar
        float swing = 0; // of every second step
        std::vector<std::vector<int>> chords; // of every bar: midi notes
        std::vector<Tone> lead, second, bass; // one entry for every step, note 0: nothing new begins
        std::vector<const char*> drums;       // rows for kick, snare, clap, hat, open hat, dum, tek; one letter for every step
        int leadSound = 0, padSound = 0, bassSound = 0;
        float room = 0.2f, echo = 0.3f, gain = 1; // gain: all songs equally loud
    };
    static const std::vector<Song>& songs();
    void step(); // begins what stands at this place of the song

    struct Kick { float phase = 0, t = 9, f0 = 190, f1 = 47, decay = 6, drive = 1.6f; } m_kick;
    struct Hit { float t = 9, level = 0; } m_snare, m_clap, m_hat, m_open, m_dum, m_tek;
    struct String { // a plucked string: a loop of the length of its wave
        std::vector<float> line;
        size_t at = 0;
        float period = 100, low = 0, damp = 0.5f, gain = 0, pan = 0, keep = 0.996f;
        bool on = false;
    } m_string[12];
    int m_nextString = 0;
    struct Synth {
        float f = 0, wanted = 0, phase[5] = {}, t = 9, hold = 0, level = 0, pan = 0;
        Filter filter;
    } m_lead, m_second, m_bass;
    float m_padPhase[4][5] = {}, m_padNote[4] = {};
    Filter m_padLeft, m_padRight, m_hatHigh, m_clapBand, m_snareBand, m_tekBand;
    int m_tremolo = 0, m_tremoloNote = 0; // the plectrum goes on for long notes
    float m_tremoloTime = 0;
    void pluck(float hz, float gain, float pan, float bright);

    std::vector<float> m_echoLeft, m_echoRight;
    size_t m_echoAt = 0;
    std::vector<float> m_comb[2][4], m_all[2][2];
    size_t m_combAt[2][4] = {}, m_allAt[2][2] = {};
    float m_combLow[2][4] = {};

    int m_song = -1, m_step = 0, m_bar = 0;
    double m_left = 0; // samples until the next step
    float m_duck = 0, m_fade = 0;
    Noise m_noise{77};
    float m_bassLevel = 0, m_loudest = 0, m_band[8] = {};
    Filter m_split[8];
    OnePole m_lowEnd;
};

} // namespace gcs

#include "audio/MusicBox.h"
#include <algorithm>
#include <cstring>
#include <sstream>
#include <string>

namespace gcs {

namespace {
const SongName kNames[kSongs] = {{"Νύχτα στη Βουλιαγμένη", "Night in Vouliagmeni"}, {"Τσιφτετέλι στο πάρκινγκ", "Tsifteteli at the car park"}, {"Τραπ στην Πατησίων", "Trap on Patision"},
                                 {"Ζεϊμπεκιά της Εθνικής", "Zeibekiko of the motorway"}, {"Hardbass στον Κηφισό", "Hardbass on Kifisos"}, {"Παραλιακή 1986", "Coast road 1986"}};
enum { kLeadPluck, kLeadBouzouki, kLeadBell, kLeadSaw, kLeadSoft };
enum { kPadSaws, kPadStrings, kPadNone, kPadStab };
enum { kBassSaw, kBassRound, kBass808, kBassOff, kBassArp };

int noteOf(const std::string& t) { // "F#4" -> midi
    static const int white[7] = {9, 11, 0, 2, 4, 5, 7};
    if (t.empty() || t[0] < 'A' || t[0] > 'G') return 0;
    int n = white[t[0] - 'A'];
    size_t i = 1;
    if (i < t.size() && t[i] == '#') n++, i++;
    else if (i < t.size() && t[i] == 'b') n--, i++;
    return i < t.size() ? n + (t[i] - '0' + 1) * 12 : 0;
}
float hertz(float midi) { return 440 * std::pow(2.0f, (midi - 69) / 12); }

// A saw without the sharp edge that would sound false in the highest notes
float saw(float& phase, float step) {
    phase += step;
    if (phase >= 1) phase -= 1;
    float v = 2 * phase - 1;
    if (phase < step) {
        const float t = phase / step;
        v -= t + t - t * t - 1;
    } else if (phase > 1 - step) {
        const float t = (phase - 1) / step;
        v -= t * t + t + t + 1;
    }
    return v;
}
float soft(float x) { return x / (1 + std::fabs(x) * 0.35f); }
} // namespace

const SongName& songName(int k) { return kNames[std::clamp(k, 0, kSongs - 1)]; }

const std::vector<MusicBox::Song>& MusicBox::songs() {
    static const std::vector<Song> all = [] {
        auto line = [](const char* text) { // notes, "-" holds the last one, "." is silence
            std::vector<Tone> r;
            std::istringstream in(text);
            int last = -1;
            for (std::string t; in >> t;) {
                Tone q;
                if (t == "-") {
                    if (last >= 0) r[size_t(last)].length++;
                } else if (t == ".") last = -1;
                else q = {noteOf(t), 1}, last = int(r.size());
                r.push_back(q);
            }
            return r;
        };
        auto chords = [](std::initializer_list<const char*> bars) {
            std::vector<std::vector<int>> r;
            for (const char* b : bars) {
                std::istringstream in(b);
                std::vector<int> c;
                for (std::string t; in >> t;) c.push_back(noteOf(t));
                r.push_back(c);
            }
            return r;
        };
        std::vector<Song> s(kAllSongs);
        { // club, a minor
            Song& q = s[0];
            q.bpm = 126;
            q.chords = chords({"A3 C4 E4 A4", "F3 A3 C4 F4", "C4 E4 G4 C5", "G3 B3 D4 G4"});
            q.lead = line("A4 . . C5 . . E5 . A5 . G5 . E5 . C5 .  A4 . . C5 . . F5 . A5 . G5 . F5 . C5 .  G4 . . C5 . . E5 . G5 . E5 . D5 . C5 .  B4 . . D5 . . G5 . B5 . A5 . G5 . D5 . "
                          "E5 - - D5 . C5 . B4 C5 - - - . A4 . .  C5 - - B4 . A4 . G4 A4 - - - . F4 . .  G4 - - A4 . C5 . D5 E5 - - - . G5 . .  D5 - - E5 . D5 . B4 G4 - - - . . . .");
            q.bass = line(". . A1 - . . A1 - . . A1 - . . C2 -  . . F1 - . . F1 - . . F1 - . . A1 -  . . C2 - . . C2 - . . C2 - . . E2 -  . . G1 - . . G1 - . . G1 - . . B1 -");
            q.drums = {"x...x...x...x...", "", "....x.......x...", "x.x.x.x.x.x.x.xx", "..x...x...x...x.", "", ""};
            q.leadSound = kLeadPluck, q.padSound = kPadSaws, q.bassSound = kBassSaw, q.room = 0.25f, q.echo = 0.38f;
        }
        { // tsifteteli in hijaz on d
            Song& q = s[1];
            q.bpm = 106;
            q.chords = chords({"D3 F#3 A3", "D3 F#3 A3", "C3 Eb3 G3", "D3 F#3 A3", "G3 Bb3 D4", "C3 Eb3 G3", "Eb3 G3 Bb3", "D3 F#3 A3"});
            q.lead = line("D5 . Eb5 D5 C5 . Bb4 . A4 . Bb4 C5 D5 - - .  F#5 . G5 F#5 Eb5 . D5 . Eb5 F#5 Eb5 D5 C5 - - .  C5 . D5 Eb5 D5 . C5 . Bb4 . A4 . Bb4 C5 Bb4 .  A4 . Bb4 C5 D5 . Eb5 . D5 - - - - - . . "
                          "G5 - - F#5 G5 . A5 . Bb5 - A5 . G5 . F#5 .  Eb5 - - D5 Eb5 . F#5 . G5 - F#5 . Eb5 . D5 .  Eb5 . F#5 . G5 . A5 . G5 F#5 Eb5 . F#5 . Eb5 .  D5 - - - D5 . C5 . D5 - - - - - . .");
            q.bass = line("D2 - - D2 . . D2 - D2 - . . A1 - C2 -  D2 - - D2 . . D2 - D2 - . . A1 - C2 -  C2 - - C2 . . C2 - C2 - . . G1 - Bb1 -  D2 - - D2 . . D2 - D2 - . . A1 - C2 - "
                          "G1 - - G1 . . G1 - G1 - . . D2 - F2 -  C2 - - C2 . . C2 - C2 - . . G1 - Bb1 -  Eb2 - - Eb2 . . Eb2 - Eb2 - . . D2 - C2 -  D2 - - D2 . . D2 - D2 - . . D2 - - .");
            q.drums = {"x.......x.......", "", "....x.......x...", "..x...x...x...x.", "", "x.x.....x.......", "...x..x..x..x.xx"};
            q.leadSound = kLeadBouzouki, q.padSound = kPadStab, q.bassSound = kBassRound, q.room = 0.22f, q.echo = 0.20f;
        }
        { // trap, f sharp minor, the drums at half speed
            Song& q = s[2];
            q.bpm = 140;
            q.chords = chords({"F#3 A3 C#4", "F#3 A3 C#4", "D3 F#3 A3", "C#3 F3 G#3"});
            q.lead = line("F#5 - . . C#5 - . . A4 - . . G#4 . A4 .  F#4 - - - . . . . C#5 - . . B4 . A4 .  A5 - . . F#5 - . . D5 - . . C#5 . D5 .  C#5 - - - . . . . F5 - . . G#5 - - . "
                          "C#6 . . A5 . . F#5 . . . A5 . G#5 . F#5 .  F#5 - - - - - . . E5 . F#5 . A5 - . .  D6 . . A5 . . F#5 . . . A5 . B5 . A5 .  G#5 - - - - - . . F5 . G#5 . C#5 - . .");
            q.bass = line("F#1 - - - - - F#1 - - - A1 - - - - -  F#1 - - - - - . . F#1 - C#2 - B1 - A1 -  D1 - - - - - D1 - - - F#1 - - - - -  C#1 - - - - - . . C#1 - F1 - G#1 - - -");
            q.drums = {"x.....x...x.....", "", "........x.......", "x.x.xxx.x.x.x.xx", "..............x.", "", ""};
            q.leadSound = kLeadBell, q.padSound = kPadStrings, q.bassSound = kBass808, q.room = 0.36f, q.echo = 0.30f;
        }
        { // zeibekiko, nine beats, a minor
            Song& q = s[3];
            q.bpm = 66, q.steps = 18;
            q.chords = chords({"A2 E3 A3 C4", "A2 E3 A3 C4", "D3 A3 D4 F4", "E3 G#3 B3 E4", "A2 E3 A3 C4", "F3 A3 C4 F4", "E3 G#3 B3 D4", "A2 E3 A3 C4"});
            q.lead = line("E5 - D5 C5 B4 - A4 - C5 - B4 - A4 - G#4 - A4 -  A4 - B4 C5 D5 - E5 - F5 - E5 - D5 - C5 - B4 -  D5 - F5 E5 D5 - A4 - D5 - E5 - F5 - E5 - D5 -  E5 - D5 C5 B4 - G#4 - B4 - D5 - C5 - B4 - - - "
                          "C5 - E5 D5 C5 - A4 - E5 - - - A5 - G5 - E5 -  F5 - E5 D5 C5 - A4 - F4 - A4 - C5 - D5 - C5 -  B4 - C5 D5 E5 - G#5 - F5 - E5 - D5 - C5 - B4 -  A4 - - - E4 - A4 - C5 - B4 - A4 - - - - -");
            q.bass = line("A1 - - - E1 - A1 - - - E1 - A1 - - - E1 -  A1 - - - E1 - A1 - - - E1 - A1 - C2 - E2 -  D2 - - - A1 - D2 - - - A1 - D2 - - - A1 -  E1 - - - B1 - E1 - - - B1 - E1 - - - G#1 - "
                          "A1 - - - E1 - A1 - - - E1 - A1 - - - E1 -  F1 - - - C2 - F1 - - - C2 - F1 - - - C2 -  E1 - - - B1 - E1 - - - B1 - E1 - G#1 - B1 -  A1 - - - E1 - A1 - - - E1 - A1 - - - - -");
            q.drums = {"x.......x...x.....", "", "", "", "", "x...x...x...x.....", "..x...x...x...x.xx"};
            q.leadSound = kLeadBouzouki, q.padSound = kPadStab, q.bassSound = kBassRound, q.room = 0.34f, q.echo = 0.14f;
        }
        { // hard bass, e minor
            Song& q = s[4];
            q.bpm = 150;
            q.chords = chords({"E3 G3 B3", "E3 G3 B3", "C3 E3 G3", "D3 F#3 A3"});
            q.lead = line("E5 . E5 . G5 . E5 . D5 . E5 . B4 . D5 .  E5 . E5 . G5 . A5 . B5 . A5 . G5 . E5 .  C5 . C5 . E5 . C5 . B4 . C5 . G4 . B4 .  D5 . D5 . F#5 . A5 . B5 . A5 . F#5 . D5 . "
                          "B5 - - . A5 - G5 . E5 - - . G5 . A5 .  B5 - - . D6 - B5 . A5 - G5 . E5 . . .  C6 - - . B5 - G5 . E5 - - . G5 . B5 .  A5 - - . F#5 - D5 . F#5 . A5 . D6 - - .");
            q.bass = line(". . E2 . . E2 E2 . . . E2 . . G2 E2 .  . . E2 . . E2 E2 . . . B1 . . D2 E2 .  . . C2 . . C2 C2 . . . C2 . . E2 C2 .  . . D2 . . D2 D2 . . . D2 . . F#2 D2 .");
            q.drums = {"x...x...x...x...", "", "....x.......x...", "", "..x...x...x...x.", "", ""};
            q.leadSound = kLeadSaw, q.padSound = kPadNone, q.bassSound = kBassOff, q.room = 0.16f, q.echo = 0.22f;
        }
        { // synthesizers of the eighties, d minor
            Song& q = s[5];
            q.bpm = 102;
            q.chords = chords({"D3 A3 D4 F4", "Bb2 F3 Bb3 D4", "F3 A3 C4 F4", "C3 G3 C4 E4"});
            q.lead = line("A4 - - - - - F4 - G4 - A4 - - - . .  D5 - - - - - C5 - Bb4 - A4 - F4 - . .  C5 - - - - - A4 - Bb4 - C5 - - - . .  E5 - - - D5 - C5 - G4 - - - - - . . "
                          "F5 - - - E5 - D5 - A4 - - - D5 - E5 -  F5 - - - G5 - F5 - D5 - - - Bb4 - C5 -  A5 - - - G5 - F5 - C5 - - - F5 - G5 -  E5 - - - G5 - E5 - C5 - - - - - . .");
            q.bass = line("D2 D2 D3 D2 D2 D2 D3 D2 D2 D2 D3 D2 D2 D2 F2 A2  Bb1 Bb1 Bb2 Bb1 Bb1 Bb1 Bb2 Bb1 Bb1 Bb1 Bb2 Bb1 Bb1 Bb1 D2 F2  F2 F2 F3 F2 F2 F2 F3 F2 F2 F2 F3 F2 F2 F2 A2 C3  C2 C2 C3 C2 C2 C2 C3 C2 C2 C2 C3 C2 C2 C2 E2 G2");
            q.drums = {"x.......x.x.....", "....x.......x...", "", "x.x.x.x.x.x.x.x.", "", "", ""};
            q.leadSound = kLeadSoft, q.padSound = kPadStrings, q.bassSound = kBassArp, q.room = 0.40f, q.echo = 0.34f;
        }
        { // the theme of the story: slow, a minor, one bouzouki in the night
            Song& q = s[kStoryCalm];
            q.bpm = 58;
            q.chords = chords({"A2 E3 A3 C4", "F2 C3 F3 A3", "D3 A3 D4 F4", "E3 G#3 B3 E4", "A2 E3 A3 C4", "C3 G3 C4 E4", "D3 A3 D4 F4", "E3 B3 E4 G#4"});
            q.lead = line("E5 - - - - - D5 - C5 - - - B4 - A4 -  C5 - - - - - - - . . A4 - B4 - C5 -  D5 - - - - - E5 - F5 - - - E5 - D5 -  E5 - - - - - - - - - - - . . . . "
                          "A5 - - - - - G5 - E5 - - - D5 - C5 -  E5 - - - - - D5 - C5 - - - . . . .  F5 - - - E5 - D5 - C5 - - - D5 - C5 -  B4 - - - - - - - G#4 - - - - - - -");
            q.bass = line("A1 - - - - - - - - - - - - - - -  F1 - - - - - - - - - - - - - - -  D2 - - - - - - - - - - - - - - -  E1 - - - - - - - - - - - - - - -  A1 - - - - - - - - - - - - - - -  C2 - - - - - - - - - - - - - - -  D2 - - - - - - - - - - - - - - -  E1 - - - - - - - - - - - - - - -");
            q.drums = {"", "", "", "", "", "", ""};
            q.leadSound = kLeadBouzouki, q.padSound = kPadStrings, q.bassSound = kBassRound, q.room = 0.55f, q.echo = 0.30f;
        }
        { // when it becomes serious: e minor, low pulse
            Song& q = s[kStoryDark];
            q.bpm = 84;
            q.chords = chords({"E2 B2 E3 G3", "E2 B2 E3 G3", "C3 G3 C4 E4", "B2 F#3 B3 D#4"});
            q.lead = line("B4 - - - - - - - - - - - G4 - F#4 -  E4 - - - - - - - - - - - . . . .  G4 - - - - - - - - - - - A4 - B4 -  F#4 - - - - - - - D#4 - - - - - - - ");
            q.bass = line("E1 . . E1 . . E1 . E1 . . E1 . . G1 .  E1 . . E1 . . E1 . E1 . . E1 . . D1 .  C1 . . C1 . . C1 . C1 . . C1 . . E1 .  B0 . . B0 . . B0 . B0 . . B0 . . D#1 .");
            q.drums = {"x...............", "", "", "....x.......x...", "", "x.....x...x.....", "............x..."};
            q.leadSound = kLeadBell, q.padSound = kPadStrings, q.bassSound = kBassRound, q.room = 0.50f, q.echo = 0.34f;
        }
        static const float gains[kAllSongs] = {0.96f, 1.17f, 0.82f, 1.62f, 0.72f, 1.07f, 1.5f, 1.2f};
        for (int k = 0; k < kAllSongs; k++) s[size_t(k)].gain = gains[k];
        return s;
    }();
    return all;
}

MusicBox::MusicBox() {
    for (auto& s : m_string) s.line.assign(2400, 0.0f);
    m_echoLeft.assign(48000, 0.0f), m_echoRight.assign(48000, 0.0f);
    static const int combs[4] = {1693, 1811, 1987, 2143}, alls[2] = {347, 113};
    for (int c = 0; c < 2; c++) {
        for (int k = 0; k < 4; k++) m_comb[c][k].assign(size_t(combs[k] + c * 37), 0.0f);
        for (int k = 0; k < 2; k++) m_all[c][k].assign(size_t(alls[k] + c * 11), 0.0f);
    }
    static const float middle[8] = {55, 110, 220, 440, 900, 1900, 4200, 9000};
    for (int k = 0; k < 8; k++) m_split[k].set(middle[k], 1.1f);
    m_hatHigh.set(7800, 0.8f), m_clapBand.set(1500, 1.2f), m_snareBand.set(2400, 0.6f), m_tekBand.set(3100, 1.6f);
    m_lowEnd.set(110);
}

void MusicBox::play(int song) {
    m_song = song >= 0 ? song % kSongs : -1;
    m_step = m_bar = 0, m_left = 0, m_fade = 0;
    for (auto& s : m_string) s.on = false;
    m_lead = m_second = m_bass = Synth();
    m_kick.t = 9;
    for (Hit* h : {&m_snare, &m_clap, &m_hat, &m_open, &m_dum, &m_tek}) h->t = 9;
    m_tremolo = 0;
}

void MusicBox::pluck(float hz, float gain, float pan, float bright) {
    String& s = m_string[size_t(m_nextString = (m_nextString + 1) % int(std::size(m_string)))];
    s.damp = 0.40f + 0.25f * bright;
    const float soft_ = 0.35f + 0.6f * s.damp;
    s.period = std::min(kSoundRate / hz - (1 - soft_) / soft_, float(s.line.size() - 2)); // the filter in the loop takes its time too
    const int n = int(s.period) + 1;
    float low = 0;
    for (int i = 0; i < n; i++) { // the plectrum: noise, duller or brighter, struck near the bridge
        low += (m_noise.white() - low) * (0.25f + 0.70f * bright);
        s.line[size_t(i)] = low;
    }
    const int near = std::max(1, int(s.period * 0.13f));
    for (int i = n - 1; i >= near; i--) s.line[size_t(i)] -= s.line[size_t(i - near)] * 0.9f;
    s.at = 0, s.low = 0, s.gain = gain, s.pan = pan, s.on = true;
    s.keep = std::pow(0.001f, 1.0f / (hz * (1.0f + 260 / hz))); // high notes die sooner
}

void MusicBox::step() {
    const Song& q = songs()[size_t(m_song)];
    const int steps = q.steps, bars = int(q.lead.size()) / steps;
    const size_t at = size_t(m_bar % std::max(bars, 1) * steps + m_step);
    const float len = kSoundRate * 60 / q.bpm / 4 * (steps == 18 ? 2 : 1); // samples of one step
    const bool full = m_bar % 16 >= 2; // two bars of drums and bass before the tune comes in
    auto row = [&](size_t k) { return k < q.drums.size() && size_t(m_step) < std::strlen(q.drums[k]) && q.drums[k][m_step] == 'x'; };
    const bool fill = m_bar % 8 == 7 && m_step >= steps - 4;
    if (row(0) && !(fill && q.bassSound != kBass808)) {
        m_kick.phase = 0, m_kick.t = 0;
        const bool hard = q.bassSound == kBassOff, trap = q.bassSound == kBass808, light = q.leadSound == kLeadBouzouki;
        m_kick.f0 = hard ? 260.0f : 190.0f, m_kick.f1 = hard ? 54.0f : 47.0f, m_kick.decay = trap ? 11.0f : (light ? 9.0f : 6.0f), m_kick.drive = hard ? 3.2f : 1.7f;
        if (!light && !trap) m_duck = 1;
    }
    if (row(1) || (fill && m_step % 2 == 0 && q.steps == 16)) m_snare = {0, fill && !row(1) ? 0.55f : 1.0f};
    if (row(2)) m_clap = {0, 1};
    if (row(3)) m_hat = {0, m_step % 4 == 2 ? 1.0f : 0.62f};
    if (row(4)) m_open = {0, 0.8f};
    if (row(5)) m_dum = {0, 1};
    if (row(6)) m_tek = {0, m_step % 4 == 0 ? 1.0f : 0.70f};

    // chords
    const std::vector<int>& chord = q.chords[size_t(m_bar) % q.chords.size()];
    for (size_t k = 0; k < 4; k++) m_padNote[k] = k < chord.size() ? float(chord[k]) : 0;
    if (q.padSound == kPadStab && q.leadSound == kLeadBouzouki) { // the baglamas between the beats
        const bool nine = steps == 18;
        if (nine ? (m_step == 2 || m_step == 6 || m_step == 10 || m_step == 14 || m_step == 16) : (m_step % 4 == 2))
            for (size_t k = 0; k < chord.size(); k++) pluck(hertz(float(chord[k] + 12)) * (1 + 0.0012f * float(k)), 0.13f, -0.55f, 0.55f);
    }
    // bass
    const Tone b = q.bass.empty() ? Tone{} : q.bass[at % q.bass.size()];
    if (b.note) {
        m_bass.wanted = hertz(float(b.note)), m_bass.t = 0, m_bass.hold = float(b.length) * len / kSoundRate, m_bass.level = 1;
        if (q.bassSound != kBass808 || m_bass.f <= 0) m_bass.f = m_bass.wanted;
    }
    // tune
    const Tone l = full ? q.lead[at] : Tone{};
    if (l.note) {
        const float hz = hertz(float(l.note)), hold = float(l.length) * len / kSoundRate;
        if (q.leadSound == kLeadBouzouki) { // two strings for every note, the second one a little off
            pluck(hz * 0.9991f, 0.30f, 0.12f, 0.85f), pluck(hz * 1.0012f, 0.26f, 0.30f, 0.75f);
            if (l.note < 72) pluck(hz * 0.5f, 0.12f, 0.2f, 0.6f);
            m_tremolo = hold > 0.42f ? int(hold / 0.088f) : 0, m_tremoloNote = l.note, m_tremoloTime = 0.088f;
        } else {
            m_lead.f = hz, m_lead.wanted = hz, m_lead.t = 0, m_lead.hold = hold, m_lead.level = 1;
        }
    }
    if (++m_step >= steps) m_step = 0, m_bar++;
    m_left += double(len) * (1 + (m_step % 2 ? q.swing : -q.swing));
}

void MusicBox::render(float* left, float* right, int n) {
    const float dt = 1 / kSoundRate;
    if (m_song < 0) {
        std::fill(left, left + n, 0.0f), std::fill(right, right + n, 0.0f);
        m_bassLevel *= 0.9f;
        for (float& b : m_band) b *= 0.85f;
        return;
    }
    const Song& q = songs()[size_t(m_song)];
    float peak = 0, sum[8] = {};
    const float beat = 60 / q.bpm;
    const size_t back = std::min(size_t(kSoundRate * beat * 0.75f), m_echoLeft.size() - 1);
    for (int i = 0; i < n; i++) {
        if (m_left <= 0) step();
        m_left -= 1;
        m_fade = std::min(m_fade + dt / 0.03f, 1.0f);
        m_duck *= 1 - dt / 0.085f;
        const float duck = 1 - 0.75f * m_duck;
        float l = 0, r = 0, wetL = 0, wetR = 0, echo = 0; // dry, to the room, to the echo

        // ---- drums
        float low = 0;
        if (m_kick.t < 0.6f) {
            const float t = m_kick.t, f = m_kick.f1 + (m_kick.f0 - m_kick.f1) * std::exp(-t * 34);
            m_kick.phase += f * dt;
            const float body = std::sin(2 * kPi * m_kick.phase) * std::exp(-t * m_kick.decay);
            low += std::tanh(body * m_kick.drive) * 0.62f + (t < 0.004f ? m_noise.white() * 0.25f * (1 - t / 0.004f) : 0);
            m_kick.t += dt;
        }
        if (m_dum.t < 0.5f) {
            const float t = m_dum.t;
            low += std::sin(2 * kPi * (82 * t + 1.1f * (1 - std::exp(-t * 60)))) * std::exp(-t * 11) * 0.42f * m_dum.level;
            m_dum.t += dt;
        }
        if (m_tek.t < 0.2f) {
            const float t = m_tek.t, x = (m_tekBand.pass(m_noise.white()) * 0.55f + std::sin(2 * kPi * 640 * t) * 0.35f) * std::exp(-t * 48) * m_tek.level * 0.42f;
            l += x * 0.8f, r += x * 1.1f, wetL += x * 0.5f, wetR += x * 0.5f;
            m_tek.t += dt;
        }
        if (m_snare.t < 0.4f) {
            const float t = m_snare.t, x = (m_snareBand.pass(m_noise.white()) * std::exp(-t * 15) * 0.55f + std::sin(2 * kPi * 190 * t) * std::exp(-t * 26) * 0.35f) * m_snare.level * 0.75f;
            l += x, r += x, wetL += x * 1.1f, wetR += x * 1.1f;
            m_snare.t += dt;
        }
        if (m_clap.t < 0.35f) {
            const float t = m_clap.t, burst = t < 0.030f ? std::exp(-std::fmod(t, 0.010f) * 260) : std::exp(-(t - 0.030f) * 19);
            const float x = m_clapBand.pass(m_noise.white()) * burst * 0.62f * m_clap.level;
            l += x, r += x * 0.92f, wetL += x * 0.8f, wetR += x * 0.9f;
            m_clap.t += dt;
        }
        if (m_hat.t < 0.12f || m_open.t < 0.35f) {
            const float x = m_hatHigh.high(m_noise.white()) * ((m_hat.t < 0.12f ? std::exp(-m_hat.t * 62) * m_hat.level : 0) + (m_open.t < 0.35f ? std::exp(-m_open.t * 13) * m_open.level : 0)) * 0.20f;
            l += x * 0.85f, r += x * 1.15f;
            m_hat.t += dt, m_open.t += dt;
        }

        // ---- bass
        if (m_bass.t < m_bass.hold + 0.25f && m_bass.f > 0) {
            Synth& b = m_bass;
            const bool slide = q.bassSound == kBass808;
            if (slide) b.f += (b.wanted - b.f) * dt / 0.035f;
            const float end = b.t > b.hold ? std::exp(-(b.t - b.hold) * 40) : 1, step_ = b.f * dt;
            float x = 0;
            switch (q.bassSound) {
                case kBassSaw:
                    x = saw(b.phase[0], step_) * 0.5f + saw(b.phase[1], step_ * 1.007f) * 0.5f;
                    if (i % 16 == 0) b.filter.set(180 + 1500 * std::exp(-b.t * 9), 1.3f);
                    x = b.filter.low(x) * 0.52f;
                    b.phase[2] += step_, b.phase[2] -= std::floor(b.phase[2]);
                    x += std::sin(2 * kPi * b.phase[2]) * 0.34f;
                    break;
                case kBassOff: // the hollow knock of the hard bass
                    b.phase[2] += step_, b.phase[2] -= std::floor(b.phase[2]);
                    b.phase[3] += step_ * 2, b.phase[3] -= std::floor(b.phase[3]);
                    x = std::sin(2 * kPi * b.phase[2] + 2.6f * std::exp(-b.t * 16) * std::sin(2 * kPi * b.phase[3])) * std::exp(-b.t * 5) * 0.62f;
                    x = std::tanh(x * 2.2f) * 0.50f;
                    break;
                case kBass808:
                    b.phase[2] += step_, b.phase[2] -= std::floor(b.phase[2]);
                    x = std::tanh(std::sin(2 * kPi * b.phase[2]) * 1.9f) * std::exp(-b.t * 1.7f) * 0.56f;
                    break;
                case kBassArp:
                    x = saw(b.phase[0], step_);
                    if (i % 16 == 0) b.filter.set(240 + 1900 * std::exp(-b.t * 16), 1.6f);
                    x = b.filter.low(x) * 0.40f;
                    b.phase[2] += step_, b.phase[2] -= std::floor(b.phase[2]);
                    x += std::sin(2 * kPi * b.phase[2]) * 0.24f;
                    break;
                default: // round, like a played one
                    b.phase[2] += step_, b.phase[2] -= std::floor(b.phase[2]);
                    b.phase[3] += step_ * 2, b.phase[3] -= std::floor(b.phase[3]);
                    x = (std::sin(2 * kPi * b.phase[2]) + 0.35f * std::sin(2 * kPi * b.phase[3]) * std::exp(-b.t * 7)) * std::exp(-b.t * 2.2f) * 0.42f;
            }
            low += x * end * std::min(b.t / 0.003f, 1.0f) * (q.bassSound == kBassOff ? 1 : duck);
            b.t += dt;
        }
        l += low, r += low;

        // ---- chords
        if (q.padSound == kPadSaws || q.padSound == kPadStrings) {
            float a = 0, c = 0;
            const bool strings = q.padSound == kPadStrings;
            for (int k = 0; k < 4; k++) {
                if (m_padNote[k] <= 0) continue;
                const float f = i ? 0 : hertz(m_padNote[k] + (strings ? 12 : 0)) * dt;
                static thread_local float steps_[4];
                if (!i) steps_[k] = f;
                static const float off[5] = {0.994f, 0.9975f, 1.0f, 1.0028f, 1.0062f};
                for (int j = strings ? 1 : 0; j < (strings ? 4 : 5); j++) {
                    const float x = saw(m_padPhase[k][j], steps_[k] * off[j]);
                    (j & 1 ? a : c) += x;
                }
            }
            if (i % 32 == 0) {
                const float move = 0.5f + 0.5f * std::sin(float(m_bar % 16) / 16 * 2 * kPi + float(m_step) * 0.02f), hz = strings ? 900 + 700 * move : 1100 + 3400 * move;
                m_padLeft.set(hz, 0.8f), m_padRight.set(hz * 1.08f, 0.8f);
            }
            const float gain = (strings ? 0.040f : 0.034f) * duck;
            a = m_padLeft.low(a) * gain, c = m_padRight.low(c) * gain;
            l += a, r += c, wetL += a * 0.9f, wetR += c * 0.9f;
        }

        // ---- tune
        if (m_lead.t < m_lead.hold + 0.9f && m_lead.f > 0) {
            Synth& s = m_lead;
            const float step_ = s.f * dt, end = s.t > s.hold ? std::exp(-(s.t - s.hold) * 14) : 1;
            float x = 0;
            switch (q.leadSound) {
                case kLeadPluck:
                    x = saw(s.phase[0], step_) * 0.5f + saw(s.phase[1], step_ * 1.004f) * 0.35f + saw(s.phase[2], step_ * 0.5f) * 0.25f;
                    if (i % 16 == 0) s.filter.set(500 + 6500 * std::exp(-s.t * 14), 1.1f);
                    x = s.filter.low(x) * std::exp(-s.t * 5.0f) * 0.30f;
                    break;
                case kLeadBell:
                    s.phase[0] += step_, s.phase[0] -= std::floor(s.phase[0]);
                    s.phase[1] += step_ * 3.51f, s.phase[1] -= std::floor(s.phase[1]);
                    x = std::sin(2 * kPi * s.phase[0] + 1.6f * std::exp(-s.t * 7) * std::sin(2 * kPi * s.phase[1])) * std::exp(-s.t * 3.6f) * 0.24f;
                    break;
                case kLeadSaw:
                    x = saw(s.phase[0], step_) + saw(s.phase[1], step_ * 1.009f) + saw(s.phase[2], step_ * 0.992f) + 0.6f * saw(s.phase[3], step_ * 0.5f);
                    if (i % 16 == 0) s.filter.set(1200 + 3600 * std::exp(-s.t * 9), 1.2f);
                    x = std::tanh(s.filter.low(x) * 0.7f) * 0.19f;
                    break;
                default: { // soft, with a slow vibrato
                    const float v = 1 + 0.0055f * std::sin(2 * kPi * 5.2f * s.t) * smoothstep(0.15f, 0.5f, s.t);
                    x = saw(s.phase[0], step_ * v) * 0.6f + saw(s.phase[1], step_ * 2 * v) * 0.18f + saw(s.phase[2], step_ * 1.005f * v) * 0.5f;
                    if (i % 16 == 0) s.filter.set(2300, 0.9f);
                    x = s.filter.low(x) * std::min(s.t / 0.02f, 1.0f) * 0.19f;
                }
            }
            x *= end * std::min(s.t / 0.002f, 1.0f) * (0.45f + 0.55f * duck);
            l += x, r += x, wetL += x * 0.7f, wetR += x * 0.7f, echo += x;
            s.t += dt;
        }
        if (m_tremolo > 0 && (m_tremoloTime -= dt) <= 0) {
            m_tremoloTime += 0.088f, m_tremolo--;
            const float hz = hertz(float(m_tremoloNote));
            pluck(hz * (m_tremolo & 1 ? 0.9992f : 1.0011f), 0.20f, m_tremolo & 1 ? 0.12f : 0.30f, 0.75f);
        }
        for (String& s : m_string) { // plucked strings
            if (!s.on) continue;
            const int whole = int(s.period);
            const float part = s.period - float(whole);
            const size_t size = size_t(whole) + 1;
            const float a = s.line[s.at], b = s.line[(s.at + 1) % size];
            const float x = a + (b - a) * (1 - part);
            s.low += (x - s.low) * (0.35f + 0.6f * s.damp);
            s.line[s.at] = s.low * s.keep;
            s.at = (s.at + 1) % size;
            const float y = x * s.gain;
            l += y * (1 - s.pan), r += y * (1 + s.pan), wetL += y * 0.55f, wetR += y * 0.55f, echo += y * 0.5f;
        }

        // ---- echo and room
        const size_t read = (m_echoAt + m_echoLeft.size() - back) % m_echoLeft.size();
        const float el = m_echoLeft[read], er = m_echoRight[read];
        m_echoLeft[m_echoAt] = echo * q.echo + er * 0.42f, m_echoRight[m_echoAt] = el * 0.75f;
        m_echoAt = (m_echoAt + 1) % m_echoLeft.size();
        l += el, r += er, wetL += el * 0.3f, wetR += er * 0.3f;
        for (int c = 0; c < 2; c++) {
            const float in = (c ? wetR : wetL) * 0.22f;
            float o = 0;
            for (int k = 0; k < 4; k++) {
                std::vector<float>& d = m_comb[c][k];
                size_t& p = m_combAt[c][k];
                const float v = d[p];
                m_combLow[c][k] += (v - m_combLow[c][k]) * 0.45f;
                d[p] = in + m_combLow[c][k] * 0.80f;
                p = p + 1 < d.size() ? p + 1 : 0;
                o += v;
            }
            for (int k = 0; k < 2; k++) {
                std::vector<float>& d = m_all[c][k];
                size_t& p = m_allAt[c][k];
                const float v = d[p];
                d[p] = o + v * 0.5f;
                o = v - o * 0.5f;
                p = p + 1 < d.size() ? p + 1 : 0;
            }
            (c ? r : l) += o * q.room * 2.0f;
        }
        l = soft(l * m_fade * q.gain), r = soft(r * m_fade * q.gain);
        left[i] = l, right[i] = r;

        const float mono = (l + r) * 0.5f;
        peak = std::max(peak, std::fabs(m_lowEnd.low(mono)));
        if (i % 2 == 0)
            for (int k = 0; k < 8; k++) sum[k] += std::fabs(m_split[k].pass(mono));
    }
    m_loudest = std::max(peak, m_loudest * 0.9993f + 0.00002f); // of the last seconds: quiet songs move the loudspeakers too
    const float now = std::pow(saturate((peak / std::max(m_loudest, 0.03f) - 0.42f) / 0.52f), 1.4f);
    m_bassLevel = now > m_bassLevel ? now : m_bassLevel + (now - m_bassLevel) * 0.16f;
    static const float gain[8] = {3.2f, 3.6f, 5.5f, 6.5f, 8, 11, 17, 26};
    for (int k = 0; k < 8; k++) {
        const float v = saturate(sum[k] / float(n / 2) * gain[k]);
        m_band[k] = v > m_band[k] ? v : m_band[k] + (v - m_band[k]) * 0.10f;
    }
}

} // namespace gcs

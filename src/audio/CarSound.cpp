#include "audio/CarSound.h"
#include "physics/Ground.h"

namespace gcs {

constexpr int kPiece = 40;          // samples between two values of the engine
constexpr float kStepsPerSecond = 240;

namespace {
// One trumpet of an air horn: rich in overtones, a little rough, the membrane needs a moment
float trumpet(float phase, float t, float bright) {
    float v = 0;
    for (int k = 1; k <= 12; k++) v += std::sin(2 * kPi * phase * float(k)) * std::exp(-float(k) * bright) * (k == 1 ? 0.7f : 1.0f);
    return std::tanh(v * 0.9f) * std::min(t / 0.035f, 1.0f);
}
Clip airHorn() { // two long trumpets of a lorry, as long as the button is pressed
    Clip c;
    const int n = int(kSoundRate * 1.6f), from = int(kSoundRate * 0.4f), to = from + int(kSoundRate * 1.0f); // whole waves of both in the repeated part
    Noise noise(5);
    Filter air;
    air.set(2600, 0.8f);
    for (int i = 0; i < n; i++) {
        const float t = float(i) / kSoundRate, sag = 1 - 0.020f * std::exp(-t * 14), end = i > to ? std::exp(-float(i - to) / kSoundRate * 26) : 1;
        c.x.push_back((trumpet(235 * sag * t, t, 0.21f) * 0.42f + trumpet(296 * sag * t, t, 0.24f) * 0.40f + air.pass(noise.white()) * 0.020f) * end);
    }
    c.loopBegin = from, c.loopEnd = to;
    return c;
}
Clip cucaracha() { // the old Mexican song on five trumpets, played to its end once the button was pressed
    static const struct { int note; float beats; } tune[] = {{67, 1}, {67, 1}, {67, 1}, {72, 3}, {76, 2}, {67, 1}, {67, 1}, {67, 1}, {72, 3}, {76, 3}, {72, 2}, {72, 1}, {71, 1}, {71, 1}, {69, 1}, {69, 1}, {67, 4}};
    Clip c;
    for (const auto& q : tune) {
        const int n = int(q.beats * 0.118f * kSoundRate);
        const float f = 440 * std::pow(2.0f, (float(q.note) - 69) / 12);
        for (int i = 0; i < n; i++) {
            const float t = float(i) / kSoundRate, left = float(n - i) / kSoundRate;
            c.x.push_back(trumpet(f * (1 - 0.012f * std::exp(-t * 40)) * t, t * 3, 0.20f) * 0.5f * std::min(left / 0.018f, 1.0f));
        }
    }
    return c;
}
} // namespace

bool CarSound::load(const std::string& f, std::string& e) {
    m_hornAir = airHorn(), m_hornTune = cucaracha();
    return m_engine.load(f, e) && m_roadInside.load(f + "road_inside.wav", e) && m_windInside.load(f + "wind_inside.wav", e) && m_roadOutside.load(f + "road_outside.wav", e) &&
           m_roadWet.load(f + "road_wet.wav", e) && m_gravel.load(f + "gravel.wav", e) && m_squeal.load(f + "squeal.wav", e) && m_scrape.load(f + "scrape.wav", e) && m_horn.load(f + "horn.wav", e) &&
           m_on.load(f + "indicator_on.wav", e) && m_off.load(f + "indicator_off.wav", e) && m_crash[0].load(f + "crash_1.wav", e) && m_crash[1].load(f + "crash_2.wav", e) &&
           m_crash[2].load(f + "crash_3.wav", e) && m_rainInside.load(f + "rain_inside.wav", e) && m_rainHood.load(f + "rain_hood.wav", e);
}

void CarSound::reset() {
    m_steps.clear();
    m_place = 0;
    m_scraping = m_scrapeLevel = 0;
    for (Wheel& w : m_wheel) w.slide = w.last = 0;
}

CarStep CarSound::at(double place) const {
    if (m_steps.empty()) return m_last;
    size_t i = std::min(size_t(std::max(place, 0.0)), m_steps.size() - 1), j = std::min(i + 1, m_steps.size() - 1);
    const CarStep &a = m_steps[i], &b = m_steps[j];
    float t = saturate(float(place - double(i)));
    CarStep r = t < 0.5f ? a : b;
    r.rpm = lerp(a.rpm, b.rpm, t);
    r.load = lerp(a.load, b.load, t);
    r.pedal = lerp(a.pedal, b.pedal, t);
    r.turbo = lerp(a.turbo, b.turbo, t);
    r.boost = lerp(a.boost, b.boost, t);
    r.air = lerp(a.air, b.air, t);
    r.cold = lerp(a.cold, b.cold, t);
    r.speed = lerp(a.speed, b.speed, t);
    for (int w = 0; w < 4; w++) {
        r.wheel[w].load = lerp(a.wheel[w].load, b.wheel[w].load, t);
        r.wheel[w].slide = lerp(a.wheel[w].slide, b.wheel[w].slide, t);
    }
    return r;
}

static EngineState engineOf(const CarStep& c) {
    EngineState e;
    e.rpm = c.rpm, e.load = c.load, e.pedal = c.pedal, e.turbo = c.turbo, e.boost = c.boost, e.air = c.air, e.running = c.running, e.cranking = c.cranking, e.cold = c.cold;
    return e;
}

void CarSound::hit(float speed, bool rear) {
    if (speed < 0.8f || !m_heard) return;
    int clip = speed > 7 ? int(m_random.next() % 2) : 2;
    Voice& v = m_hits[m_nextHit = (m_nextHit + 1) % 3];
    v.start(m_crash[clip], clip == 2 ? m_random.range(0.62f, 0.85f) : m_random.range(0.9f, 1.05f));
    v.level(std::pow(saturate(speed / 13), 0.8f) * (rear ? 0.85f : 1.0f));
    v.dull(lerp(1200, 16000, saturate(speed / 9)));
}

void CarSound::render(SoundBuses& out, int n, const AudioScene& s, bool film) {
    const float seconds = float(n) / kSoundRate;
    bool on = s.drives || s.preview;
    if (on && m_gain < 1e-3f) { // begins again after a pause
        m_place = std::max(double(m_steps.size()) - 4, 0.0);
        m_engine.reset();
    }
    m_gain += ((on ? 1.0f : 0.0f) - m_gain) * std::min(seconds / (on ? 0.05f : 0.03f), 1.0f);
    m_heard = m_gain > 0.05f;
    if (!on && m_gain < 1e-3f) {
        if (!m_steps.empty()) m_last = m_steps.back();
        m_steps.clear();
        m_place = 0;
        m_gain = 0;
        m_hornVoice.stop();
        m_hornOn = false;
        for (Voice& v : m_hits) v.stop();
        return;
    }

    // ---- the steps of the physics arrive in packets, one per picture; a small reserve keeps the sound even
    if (!film) {
        double ahead = double(m_steps.size()) - 1 - m_place;
        m_leastAhead = std::min(m_leastAhead, float(ahead));
        m_watch += seconds;
        if (m_watch > 0.5f) {
            m_rate = clamp(1 + (m_leastAhead - 3.0f) * 0.012f, 0.97f, 1.08f);
            m_leastAhead = 1e9f;
            m_watch = 0;
        }
        if (ahead > 90) m_place = double(m_steps.size()) - 20; // the game was held up for long
    } else {
        m_rate = 1;
    }

    float bay[kSoundBlock] = {}, exhaust[kSoundBlock] = {}, thud[kSoundBlock] = {}, air[kSoundBlock] = {}, crack[kSoundBlock] = {};
    if (m_bangs >= 0 && s.bangs != m_bangs) m_engine.bang(s.bang);
    m_bangs = s.bangs;
    CarStep c = m_last;
    for (int k = 0; k < n; k += kPiece) {
        int m = std::min(kPiece, n - k);
        double before = m_place, last = std::max(double(m_steps.size()) - 1, 0.0);
        m_place = std::min(m_place + double(m) * double(kStepsPerSecond / kSoundRate) * double(m_rate), std::max(last, before));
        c = at(m_place);
        for (size_t i = size_t(before) + 1; i <= size_t(m_place) && i < m_steps.size(); i++) { // events of the steps that were passed
            const CarStep& q = m_steps[i];
            if (q.blowOff > 0) m_shake += q.blowOff;
            if (q.shifting && !m_shifting) m_engine.shift(q.load, q.rpm, s.programme);
            m_shifting = q.shifting;
        }
        if (m_shake > 0.03f) m_engine.blowOff(m_shake);
        m_shake *= 1 - std::min(float(m) / kSoundRate / 0.12f, 1.0f);
        if (s.preview && !s.drives && !c.running) { // the volumes are being set while the engine is off: it is heard at idle
            c.running = true, c.cranking = false;
            c.rpm = 700, c.load = 0.07f, c.pedal = 0;
        }
        m_engine.system = s.exhaust;
        m_engine.voice = s.voice;
        m_engine.render(engineOf(m_last), engineOf(c), s.programme, exhaust + k, bay + k, m, air + k, crack + k);
        // Springs and body: the changes of the wheel loads themselves, up to 120 Hz
        for (int w = 0; w < 4; w++) {
            Wheel& q = m_wheel[w];
            float load = c.wheel[w].load;
            q.mean += (load - q.mean) * std::min(float(m) / kSoundRate / 0.10f, 1.0f);
            float next = clamp((load - q.mean) / 9000, -1.2f, 1.2f);
            for (int i = 0; i < m; i++) thud[k + i] += lerp(q.last, next, float(i) / float(m));
            q.last = next;
        }
        m_last = c;
    }
    if (m_steps.size() > 4096 || m_place > 512) { // what was played is thrown away
        size_t gone = std::min(size_t(m_place), m_steps.size());
        m_steps.erase(m_steps.begin(), m_steps.begin() + ptrdiff_t(gone));
        m_place -= double(gone);
    }

    // ---- the engine, outside and through the walls of the cabin
    m_in += ((s.inside ? 1.0f : 0.0f) - m_in) * std::min(seconds / 0.04f, 1.0f);
    const float engine = s.volume.engine * m_gain, through = m_in, open = 1 - m_in;
    m_cutFront.set(900, 0.6f);
    m_cutRear.set(620, 0.6f);
    m_speaker.set(1900, 0.6f);
    m_cutAir.set(6800, 0.6f);
    m_cutCrack.set(3000, 0.6f);
    m_speakerHigh.set(85, 0.7f);
    for (int i = 0; i < n; i++) {
        float f = bay[i] * engine, r = exhaust[i] * engine;
        out.front[i] += f * open + (m_cutFront.low(f) * 0.62f + f * 0.035f) * through;
        out.rear[i] += r * open + (m_cutRear.low(r) * 0.50f + r * 0.020f) * through;
        const float p = crack[i] * engine, boom = m_cutCrack.low(p) * through; // pops and bangs: sharp, the cabin takes less from them than from the engine
        out.rear[i] += p * open * 1.1f + boom * 0.75f;
        float voice = m_speaker.low(m_speakerHigh.high(r * 0.75f + f * 0.4f)) * 0.30f * through; // the car plays its engine through the loudspeakers
        // The turbochargers are high tones: they come through the wall and the intake better than the rest
        const float t = air[i] * engine, soft = m_cutAir.low(t) * through;
        out.front[i] += t * open * 1.15f + soft * 0.55f;
        out.cabin[0][i] += voice + soft * 0.24f + boom * 0.15f; // the whole cabin booms
        out.cabin[1][i] += voice + soft * 0.30f + boom * 0.15f;
    }
    float car = s.volume.car * m_gain;
    thump(out, thud, n, car);
    body(out, n, s, c);
}

void CarSound::thump(SoundBuses& out, const float* thud, int n, float gain) {
    m_springs.set(125, 0.7f);
    m_slow.set(30, 0.7f); // the slow swinging of the body is felt, not heard
    float inside = gain * lerp(0.10f, 0.55f, m_in);
    for (int i = 0; i < n; i++) {
        float v = m_slow.high(m_springs.low(thud[i])) * inside;
        v = v / (1 + std::fabs(v) * 3.5f);
        out.cabin[0][i] += v;
        out.cabin[1][i] += v;
    }
}

void CarSound::body(SoundBuses& out, int n, const AudioScene& s, const CarStep& c) {
    const float seconds = float(n) / kSoundRate, speed = std::fabs(c.speed), open = 1 - m_in, car = s.volume.car * m_gain;
    auto start = [&](Voice& v, const Clip& clip, float from) { if (!v.playing()) v.start(clip, 1, from); };

    // ---- tyres
    for (int w = 0; w < 4; w++) {
        const CarStep::Wheel& q = c.wheel[w];
        Wheel& v = m_wheel[w];
        start(v.roll, m_roadOutside, 0.13f + 0.23f * float(w));
        start(v.wet, m_roadWet, 0.07f + 0.21f * float(w));
        start(v.loose, m_gravel, 0.05f + 0.24f * float(w));
        start(v.squeal, m_squeal, 0.02f + 0.27f * float(w));
        Ground g = Ground(std::min<int>(q.ground, int(Ground::Count) - 1));
        bool loose = g == Ground::Dirt || g == Ground::Grass || g == Ground::Soil || g == Ground::Sand, hard = !loose && g != Ground::Water;
        float weight = q.touches ? saturate(q.load / 3800) : 0, rolling = weight * std::pow(speed / 27.8f, 1.6f);
        float rough = g == Ground::OldAsphalt ? 1.35f : (g == Ground::Stones ? 1.9f : (loose ? 0.35f : 1.0f));
        float wet = saturate(s.wetness * 1.2f + q.water * 60) * (hard || g == Ground::Water ? 1.0f : 0.0f);
        v.roll.speed((g == Ground::Stones ? 0.70f : 0.84f) + 0.30f * saturate(speed / 60));
        v.roll.level(fromDb(-13) * rolling * rough * (1 - 0.3f * wet));
        v.wet.speed(0.9f + 0.2f * saturate(speed / 40));
        v.wet.level(fromDb(-9) * weight * std::pow(speed / 27.8f, 1.5f) * wet);
        float slow = hard ? 0.05f * smoothstep(0.2f, 1.5f, speed) * smoothstep(9, 3, speed) * (1 - wet) : 0; // grit under the tyres when parking
        float grind = loose ? (g == Ground::Dirt ? 1.0f : 0.45f) * std::min(std::pow(speed / 11, 1.1f) + q.slide * 0.09f, 2.6f) : slow;
        v.loose.dull(g == Ground::Grass || g == Ground::Sand ? 1500.0f : 19500.0f);
        v.loose.speed(0.8f + 0.35f * saturate(speed / 25));
        v.loose.level(fromDb(-8) * weight * grind);
        // Rubber that slides over the road screams, on a wet road hardly
        float scream = smoothstep(0.8f, 4.5f, q.slide) + 0.16f * smoothstep(0.90f, 1.03f, q.use) * smoothstep(6, 14, speed);
        scream *= hard ? saturate(q.load / 3300) * (q.touches ? 1.0f : 0.0f) * (1 - 0.92f * wet) * (g == Ground::Stones ? 0.35f : 1.0f) : 0;
        v.slide += (scream - v.slide) * std::min(seconds / (scream > v.slide ? 0.035f : 0.09f), 1.0f);
        v.squeal.speed(0.86f + 0.035f * std::min(q.slide, 7.0f) + 0.035f * float(w % 3));
        v.squeal.level(fromDb(-1) * v.slide);
        float raw[kSoundBlock] = {}, cry[kSoundBlock] = {};
        v.roll.add(raw, n), v.wet.add(raw, n), v.loose.add(raw, n);
        v.squeal.add(cry, n);
        m_cutWheel[w].set(1100, 0.6f);
        float roll = open + m_in * 0.12f; // inside, the noise of the road has its own recording
        for (int i = 0; i < n; i++) {
            float x = (raw[i] * roll + cry[i]) * car;
            out.wheel[w][i] += x * open + (m_cutWheel[w].low(x) * 0.45f + x * 0.03f) * m_in;
        }
    }

    // ---- road and wind in the cabin
    start(m_rollInside, m_roadInside, 0.3f);
    start(m_wind, m_windInside, 0.6f);
    float down = 0, rough = 0;
    for (const CarStep::Wheel& q : c.wheel) {
        down += q.touches ? 0.25f : 0;
        rough += q.touches ? 0.25f * (q.ground == uint8_t(Ground::OldAsphalt) ? 1.4f : (q.ground == uint8_t(Ground::Stones) || q.ground == uint8_t(Ground::Dirt) ? 2.0f : 1.0f)) : 0;
    }
    float left[2][kSoundBlock] = {};
    m_rollInside.speed(0.88f + 0.22f * saturate(speed / 55));
    m_rollInside.level(fromDb(-6) * std::pow(speed / 27.8f, 1.35f) * rough * m_in * car);
    m_rollInside.add(left[0], left[1], n, 0.05f);
    m_wind.speed(0.9f + 0.25f * saturate(speed / 70));
    m_wind.level((fromDb(-6) * std::pow(speed / 41.7f, 2.4f) * m_in + fromDb(-13) * std::pow(speed / 41.7f, 2.2f) * open) * car);
    m_wind.add(left[0], left[1], n, 0.05f);

    // ---- rain on the car
    float drops = std::pow(saturate(s.rain), 0.7f) * (1 - s.tunnel);
    if (drops > 0.001f || m_roof.playing()) {
        start(m_roof, m_rainInside, 0);
        start(m_hood, m_rainHood, 0);
        m_roof.level(fromDb(-11) * drops * (1 + 0.8f * saturate(speed / 35)) * m_in * car);
        m_roof.add(left[0], left[1], n, 0.1f);
        float hood[kSoundBlock] = {};
        m_hood.level(fromDb(-15) * drops * open * car);
        m_hood.add(hood, n, 0.1f);
        for (int i = 0; i < n; i++) out.front[i] += hood[i];
        if (drops <= 0.001f) m_roof.stop(0.3f), m_hood.stop(0.3f);
    }

    // ---- indicators
    if (s.indicator && s.indicatorLit != m_lit) {
        m_click.start(s.indicatorLit ? m_on : m_off);
        m_click.level(1);
    }
    m_lit = s.indicator && s.indicatorLit;
    float click[kSoundBlock] = {};
    m_click.add(click, n);
    for (int i = 0; i < n; i++) {
        float k = click[i] * fromDb(-18) * m_in * car;
        out.cabin[0][i] += left[0][i] + k;
        out.cabin[1][i] += left[1][i] + k;
    }

    // ---- horn, collisions, scraping along a wall
    if (s.horn && !m_hornOn) {
        m_hornVoice.start(s.hornKind == 2 ? m_hornTune : (s.hornKind == 1 ? m_hornAir : m_horn));
        m_hornVoice.level(fromDb(s.hornKind ? 1.0f : -4.0f));
    } else if (!s.horn && m_hornOn && s.hornKind != 2) {
        m_hornVoice.release();
    }
    m_hornOn = s.horn;
    float loud[kSoundBlock] = {};
    m_hornVoice.add(loud, n, 0.004f);
    for (Voice& v : m_hits) v.add(loud, n);
    m_scrapeLevel += (saturate(m_scraping / 14) - m_scrapeLevel) * std::min(seconds / 0.04f, 1.0f);
    m_scraping = std::max(m_scraping - seconds * 90, 0.0f);
    if (m_scrapeLevel > 0.003f) {
        start(m_scrapeVoice, m_scrape, 0.2f);
        m_scrapeVoice.speed(0.75f + 0.45f * m_scrapeLevel);
        m_scrapeVoice.level(fromDb(3) * std::pow(m_scrapeLevel, 0.7f));
        m_scrapeVoice.add(loud, n);
    }
    m_cutLoud.set(1500, 0.6f);
    for (int i = 0; i < n; i++) {
        float x = loud[i] * car;
        out.front[i] += x * open;
        float muffled = m_cutLoud.low(x) * 0.30f + x * 0.02f; // through the bonnet and the glass
        out.cabin[0][i] += muffled * m_in;
        out.cabin[1][i] += muffled * m_in;
    }
}

} // namespace gcs

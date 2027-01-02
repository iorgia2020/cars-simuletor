// Music in the car, light tubes below it, lamps on its roof
#include "app/Game.h"
#include "ui/Language.h"

namespace gcs {

void Game::nextSong() { // after the last one comes silence
    int& k = m_settings.sound.song;
    k = k + 1 < kSongs ? k + 1 : -1;
    m_ui.message(tr("Μουσική: ", "Music: ") + (k < 0 ? tr("κλειστή", "off") : tr(songName(k).greek, songName(k).english)), 3);
}

void Game::hear(AudioScene& s) const {
    if (m_state == State::Scene) { // the theme of the story
        s.music.on = m_scene.scene != nullptr && m_scene.time > 0.4f;
        s.music.song = m_scene.dark ? kStoryDark : kStoryCalm;
        s.music.score = true;
        return;
    }
    const bool shop = m_state == State::Shop && m_ui.lookSound(); // the loudspeakers are being chosen: they play
    const int song = m_state == State::Test ? m_testSong : m_settings.sound.song;
    s.music.on = m_vehicle.ready() && m_state != State::Menu && (song >= 0 || shop);
    s.music.song = std::max(song, 0);
    const CarSpeakers q = speakersOf(m_shown.tuning);
    s.music.inside = q.inside, s.music.outside = q.outside, s.music.deep = q.deep, s.music.punch = q.punch;
    const CarOpen& open = m_foot.open();
    s.music.open = saturate(open.door[0] * 0.5f + open.door[1] * 0.5f + open.trunk * 0.7f);
}

std::vector<Vec3> Game::exhausts() const {
    const CarData& d = m_vehicle.physics().data();
    if (d.engine.electric) return {};
    if (m_shown.id == CarCatalogue::kSmart && m_shown.tuning[Tune::Kit] == 1) return {{-0.092f, 0.266f, 1.37f}, {0, 0.266f, 1.37f}, {0.092f, 0.266f, 1.37f}};
    if (m_shown.id == CarCatalogue::kSmart && m_shown.tuning[Tune::Kit] == 2) return {{-0.112f, 0.266f, 1.37f}, {-0.037f, 0.266f, 1.37f}, {0.037f, 0.266f, 1.37f}, {0.112f, 0.266f, 1.37f}};
    if (m_shown.id == CarCatalogue::kScania) { // the stacks behind the cab, as tools/build_scania_parts.py makes them
        static const std::vector<Vec3> one = {{1.04f, 4.10f, -0.66f}}, two = {{-1.04f, 4.10f, -0.66f}, {1.04f, 4.10f, -0.66f}}, four = {{-1.08f, 4.10f, -0.66f}, {-0.90f, 3.92f, -0.66f}, {0.90f, 3.92f, -0.66f}, {1.08f, 4.10f, -0.66f}};
        const int k = m_shown.tuning[Tune::Stacks];
        if (k) return k == 1 ? one : (k == 3 ? four : two);
    }
    if (!other()) return carNow().pipes();
    return {{-d.half.x + 0.36f, 0.31f, d.rear - 0.02f}, {d.half.x - 0.36f, 0.31f, d.rear - 0.02f}};
}

float Game::pops() const {
    const CarTuning& t = m_shown.tuning;
    const float system = t[Tune::Exhaust] ? 0.5f * float(t[Tune::Exhaust]) : 0.0f;
    return std::min(float(m_vehicle.physics().data().engine.pops) + (m_settings.driving.programme == 2 ? 0.5f + system : 0.0f), 3.0f);
}

void Game::neonLamps(DVec3 origin) {
    auto below = [&](const CarTuning& t, const CarPose& p, const CarData& d, float beat) {
        if (!t[Tune::Neon] || length(p.position - m_input.camera.position) > 160) return;
        const Vec3 colour = neonColour(t, float(std::fmod(m_time, 3600.0)), beat) * 0.030f; // candela / 1000 of each of the pieces of the tubes
        const float side = d.half.x - 0.26f, front = d.front + 0.42f, rear = d.rear - 0.42f, a = lerp(front, rear, 0.24f), b = lerp(front, rear, 0.76f);
        auto lamp = [&](float x, float z) {
            Lamp q;
            q.position = Vec3(p.position - origin) + rotate(p.rotation, {x, 0.19f, z});
            q.range = 3.4f, q.colour = colour;
            m_input.lamps.push_back(q);
        };
        for (int i = 0; i < 4; i++)
            for (float x : {-side, side}) lamp(x, lerp(a, b, float(i) / 3));
        for (float x : {-side * 0.5f, side * 0.5f}) lamp(x, front), lamp(x, rear);
    };
    if (m_vehicle.ready()) {
        const CarPose& p = m_vehicle.pose();
        below(m_shown.tuning, p, m_vehicle.physics().data(), m_beat);
        if (m_effects.flash() > 0.03f && m_state != State::Menu) { // flames of the exhaust light the road
            Lamp q;
            q.position = Vec3(p.position - origin) + rotate(p.rotation, {0, 0.32f, m_vehicle.physics().data().rear + 0.16f});
            q.range = 5, q.colour = Vec3{1.0f, 0.42f, 0.12f} * (0.20f * m_effects.flash());
            m_input.lamps.push_back(q);
        }
        if (m_shown.tuning[Tune::RoofSound] == 2 && m_vehicle.highBeam()) { // the three lamps on the bar
            Lamp q;
            q.position = Vec3(p.position - origin) + rotate(p.rotation, {0, 1.70f, -0.15f});
            q.direction = rotate(p.rotation, normalize(Vec3{0, -0.055f, -1}));
            q.range = 170, q.colour = Vec3{1.0f, 0.93f, 0.80f} * 46, q.cone = 0.955f, q.softness = 0.045f;
            m_input.lamps.push_back(q);
        }
        auto beam = [&](Vec3 at, float strength) { // further lamps of the lorry shine with the main beam
            Lamp q;
            q.position = Vec3(p.position - origin) + rotate(p.rotation, at);
            q.direction = rotate(p.rotation, normalize(Vec3{0, -0.055f, -1}));
            q.range = 210, q.colour = Vec3{1.0f, 0.95f, 0.86f} * strength, q.cone = 0.945f, q.softness = 0.05f;
            m_input.lamps.push_back(q);
        };
        static const float roof[] = {0, 48, 66, 74, 92};
        if (m_shown.tuning[Tune::RoofLamps] && m_vehicle.highBeam()) beam({0, 3.45f, -3.25f}, roof[m_shown.tuning[Tune::RoofLamps]]);
        if (m_shown.tuning[Tune::Bull] == 3 && m_vehicle.highBeam()) beam({0, 1.34f, -3.75f}, 46);
    }
    for (const auto& [id, r] : m_remotes)
        if (r.there) below(r.look.tuning, r.pose, m_catalogue.get(r.look.id).data, 0);
    for (CarRenderer& c : m_detailed) c.setBeat(float(std::fmod(m_time, 3600.0)), m_beat);
}

} // namespace gcs

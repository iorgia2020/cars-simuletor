#include "save/SaveSystem.h"
#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "story/Story.h"
#include "core/Files.h"
#include "core/Log.h"

namespace gcs {

GraphicsSettings graphicsPreset(int preset) {
    GraphicsSettings g;
    switch (preset) {
        case 0: g.renderScale = 0.59f, g.shadows = 0, g.reflections = 1, g.ambientOcclusion = 1, g.clouds = 0, g.viewDistance = 0.5f, g.vegetation = 0.4f, g.bounce = 0; break;
        case 1: g.renderScale = 0.77f, g.shadows = 1, g.reflections = 2, g.ambientOcclusion = 1, g.clouds = 1, g.viewDistance = 0.8f, g.vegetation = 0.7f, g.bounce = 0; break;
        case 2: g.renderScale = 1.0f, g.shadows = 2, g.reflections = 2, g.ambientOcclusion = 2, g.clouds = 2, g.viewDistance = 1.0f, g.vegetation = 1.0f, g.bounce = 1; break;
        case 5: g.renderScale = 2.0f, g.shadows = 3, g.reflections = 3, g.ambientOcclusion = 3, g.clouds = 3, g.viewDistance = 1.6f, g.vegetation = 1.1f, g.bounce = 2; break; // 3840 x 2160 on every screen; the plants already have four times as many leaves for four times as many points
        default: g.renderScale = 1.0f, g.shadows = 3, g.reflections = 3, g.ambientOcclusion = 3, g.clouds = 3, g.viewDistance = 1.6f, g.vegetation = 1.4f, g.bounce = 2; break;
    }
    return g;
}

namespace {
// The same list for reading and writing, so nothing can be forgotten on one side
template <class F> void graphicsFields(GraphicsSettings& g, F&& f) {
    f("render_scale", g.renderScale, 0.4f, 2.0f);
    f("shadows", g.shadows, 0, 3);
    f("reflections", g.reflections, 0, 3);
    f("ambient_occlusion", g.ambientOcclusion, 0, 3);
    f("clouds", g.clouds, 0, 3);
    f("bounce", g.bounce, 0, 2);
    f("view_distance", g.viewDistance, 0.3f, 2.0f);
    f("vegetation", g.vegetation, 0.3f, 2.0f);
    f("motion_blur", g.motionBlur, 0.0f, 1.0f);
    f("bloom", g.bloom, 0.0f, 0.15f);
    f("sharpness", g.sharpness, 0.0f, 1.0f);
    f("brightness", g.brightness, 0.5f, 2.0f);
}
template <class F> void otherFields(Settings& s, F&& f) {
    f("game", "language", s.language, 0, 1);
    f("screen", "fullscreen", s.screen.fullscreen, false, true);
    f("screen", "vsync", s.screen.vsync, false, true);
    f("screen", "hdr", s.screen.hdr, false, true);
    f("screen", "limit", s.screen.limit, 0, 500);
    f("screen", "preset", s.screen.preset, 0, 5);
    f("sound", "master", s.sound.master, 0.0f, 1.0f);
    f("sound", "engine", s.sound.engine, 0.0f, 1.0f);
    f("sound", "car", s.sound.car, 0.0f, 1.0f);
    f("sound", "world", s.sound.world, 0.0f, 1.0f);
    f("sound", "menu", s.sound.menu, 0.0f, 1.0f);
    f("sound", "music", s.sound.music, 0.0f, 1.0f);
    f("sound", "voice", s.sound.voice, 0.0f, 1.0f);
    f("sound", "song", s.sound.song, -1, 5);
    f("driving", "automatic", s.driving.automatic, false, true);
    f("driving", "programme", s.driving.programme, 0, 2);
    f("driving", "abs", s.driving.abs, false, true);
    f("driving", "steering_help", s.driving.steeringHelp, false, true);
    f("driving", "computer_cars", s.driving.traffic, 0.0f, 1.0f);
    f("driving", "people", s.driving.people, 0.0f, 1.0f);
    f("driving", "short_trips", s.driving.shortTrips, false, true);
    f("driving", "police", s.driving.police, false, true);
    f("driving", "key_selector", s.driving.keySelector, false, true);
    f("view", "instruments", s.view.instruments, 0, 2);
    f("view", "map", s.view.map, false, true);
    f("view", "counter", s.view.counter, false, true);
    f("view", "analysis", s.view.analysis, false, true);
    f("view", "goals", s.view.goals, false, true);
    f("view", "miles", s.view.miles, false, true);
    f("view", "fov", s.view.fov, 40.0f, 90.0f);
    f("view", "head_movement", s.view.headMovement, 0.0f, 1.5f);
    f("view", "camera", s.view.camera, 0, 3);
}
struct Reader {
    const Ini& ini;
    std::string section;
    void take(const std::string& s, const char* n, float& v, float lo, float hi) { v = clamp(ini.number(s, n, v), lo, hi); }
    void take(const std::string& s, const char* n, int& v, int lo, int hi) { v = std::clamp(ini.integer(s, n, v), lo, hi); }
    void take(const std::string& s, const char* n, bool& v, bool, bool) { v = ini.flag(s, n, v); }
    template <class T> void operator()(const char* n, T& v, T lo, T hi) { take(section, n, v, lo, hi); }
    template <class T> void operator()(const char* s, const char* n, T& v, T lo, T hi) { take(s, n, v, lo, hi); }
};
struct Writer {
    Ini& ini;
    std::string section;
    template <class T> void operator()(const char* n, T& v, T, T) { ini.set(section, n, v); }
    template <class T> void operator()(const char* s, const char* n, T& v, T, T) { ini.set(s, n, v); }
};
} // namespace

bool SaveSystem::loadSettings(Settings& s, InputManager& input) {
    bool found = m_settings.load(files::saveFolder() + "settings.ini");
    Reader r{m_settings, "graphics"};
    if (found) {
        otherFields(s, r);
        if (s.screen.preset != 4) s.graphics = graphicsPreset(s.screen.preset);
        graphicsFields(s.graphics, r);
        s.online.name = online::clean(m_settings.text("online", "name"), online::kNameBytes), s.online.address = online::clean(m_settings.text("online", "address"), 100), s.online.chat = m_settings.flag("online", "chat", true);
        s.driving.stability = Stability(std::clamp(m_settings.integer("driving", "stability", 2), 0, 2));
    }
    input.load(m_settings);
    return found;
}

void SaveSystem::saveSettings(const Settings& settings, const InputManager& input) {
    Settings s = settings;
    Writer w{m_settings, "graphics"};
    otherFields(s, w);
    graphicsFields(s.graphics, w);
    m_settings.set("driving", "stability", int(s.driving.stability));
    m_settings.set("online", "name", s.online.name);
    m_settings.set("online", "address", s.online.address);
    m_settings.set("online", "chat", s.online.chat);
    input.save(m_settings);
    if (!m_settings.save(files::saveFolder() + "settings.ini")) log::error("the settings could not be saved in %s", files::saveFolder().c_str());
}

void SaveSystem::loadProgress(Progress& p) {
    if (!m_progress.load(files::saveFolder() + "player.ini")) return;
    const Ini& f = m_progress;
    p.saved = f.has("car", "x");
    p.x = std::strtod(f.text("car", "x", "0").c_str(), nullptr);
    p.z = std::strtod(f.text("car", "z", "0").c_str(), nullptr);
    p.heading = f.number("car", "heading", 0);
    p.odometer = std::max(std::strtod(f.text("car", "kilometres", "12").c_str(), nullptr), 0.0);
    p.fuel = clamp(f.number("car", "fuel", 1), 0.02f, 1);
    p.paint = std::clamp(f.integer("car", "paint", 0), 0, 8);
    p.leather = std::clamp(f.integer("car", "leather", 0), 0, 3);
    p.hour = clamp(f.number("world", "hour", p.hour), 0, 24);
    p.timeSpeed = clamp(f.number("world", "time_speed", p.timeSpeed), 0, 600);
    p.day = std::clamp(f.integer("world", "day", p.day), 1, 365);
    p.weather = std::clamp(f.integer("world", "weather", p.weather), 0, 7);
    p.mode = std::clamp(f.integer("game", "mode", 0), 0, 2);
}

namespace {
std::string garageFile(bool career) { return files::saveFolder() + (career ? "career.ini" : "free.ini"); }
} // namespace
bool SaveSystem::loadGarage(int mode, GarageSystem& g, DriverLog& log, Discoveries& finds, StoryProgress& story) {
    Ini f;
    if (mode < 1 || !f.load(garageFile(mode == 1))) return false;
    g.load(f);
    log.load(f), finds.load(f), story.load(f);
    return g.mode() != GarageSystem::Mode::None;
}
void SaveSystem::saveGarage(const GarageSystem& g, const DriverLog& log, const Discoveries& finds, const StoryProgress& story) {
    if (g.mode() == GarageSystem::Mode::None) return;
    Ini f;
    g.save(f);
    log.save(f), finds.save(f), story.save(f);
    if (!f.save(garageFile(g.career()))) log::error("the garage could not be saved in %s", files::saveFolder().c_str());
}

void SaveSystem::saveProgress(const Progress& p) {
    Ini& f = m_progress;
    if (p.saved) {
        f.set("car", "x", format("%.2f", p.x));
        f.set("car", "z", format("%.2f", p.z));
        f.set("car", "heading", p.heading);
    }
    f.set("car", "kilometres", format("%.3f", p.odometer));
    f.set("car", "fuel", p.fuel);
    f.set("car", "paint", p.paint);
    f.set("car", "leather", p.leather);
    f.set("world", "hour", p.hour);
    f.set("world", "time_speed", p.timeSpeed);
    f.set("world", "day", p.day);
    f.set("world", "weather", p.weather);
    f.set("game", "mode", p.mode);
    if (!f.save(files::saveFolder() + "player.ini")) log::error("the progress could not be saved in %s", files::saveFolder().c_str());
}

} // namespace gcs

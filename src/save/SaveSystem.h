// Settings and progress of the player: two small text files in %LOCALAPPDATA%\GreeceCarSimulator
#pragma once
#include "core/Ini.h"
#include "app/OnlinePlay.h"
#include "garage/GarageSystem.h"
#include "input/InputManager.h"
#include "render/Renderer.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

struct ScreenSettings {
    bool fullscreen = true, vsync = true;
    bool hdr = false; // HDR10, when the screen has it
    int limit = 0;  // pictures per second, 0: none
    int preset = 2; // 0 low, 1 medium, 2 high, 3 highest, 4 own
};
struct SoundSettings {
    float master = 0.8f, engine = 0.9f, car = 0.9f, world = 0.8f, menu = 0.6f, music = 0.8f, voice = 0.9f;
    int song = -1; // that was on last, -1: silence
};
struct ViewSettings {
    int instruments = 1; // on the picture: 0 never, 1 outside the car, 2 always
    bool map = true, counter = false, miles = false, analysis = false, goals = true; // goals: of the chapter, beside the picture
    float fov = 60, headMovement = 1;
    int camera = 0;
};
struct Settings {
    int language = 0; // 0 Greek, 1 English
    ScreenSettings screen;
    GraphicsSettings graphics;
    SoundSettings sound;
    DrivingSettings driving;
    ViewSettings view;
    OnlineSettings online;
};
GraphicsSettings graphicsPreset(int preset); // 0 .. 3; 5: 4K. 4 stands for the player's own choice

struct Progress {
    bool saved = false;
    double x = 0, z = 0, odometer = 12;
    float heading = 0, fuel = 1; // share of the tank
    int paint = 0, leather = 0;
    float hour = 10.5f, timeSpeed = 1;
    int day = 160, weather = 1;
    int mode = 0; // 0 not chosen, 1 career, 2 free: each has its own cars and its own file
};

class DriverLog;
class Discoveries;
class StoryProgress;

class SaveSystem {
public:
    bool loadSettings(Settings& s, InputManager& input); // false: first start
    void saveSettings(const Settings& s, const InputManager& input);
    void loadProgress(Progress& p);
    void saveProgress(const Progress& p);
    bool loadGarage(int mode, GarageSystem& g, DriverLog& log, Discoveries& finds, StoryProgress& story); // false: this way to play was never begun
    void saveGarage(const GarageSystem& g, const DriverLog& log, const Discoveries& finds, const StoryProgress& story);

private:
    Ini m_settings, m_progress;
};

} // namespace gcs

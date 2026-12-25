// The program: starts everything, runs the main loop, stops everything.
// A player sees the loading picture, the main menu, then drives. With a script (tests, pictures) nothing starts by itself.
#pragma once
#include "app/Options.h"
#include "app/Script.h"
#include "app/TestDriver.h"
#include "app/Window.h"
#include "assets/AssetManager.h"
#include "audio/AudioEngine.h"
#include "core/Jobs.h"
#include "input/InputManager.h"
#include "render/ParticleSystem.h"
#include "render/Renderer.h"
#include "save/SaveSystem.h"
#include "traffic/TrafficSystem.h"
#include "ui/UIManager.h"
#include "vehicle/CarCamera.h"
#include "vehicle/CarEffects.h"
#include "vehicle/CarRenderer.h"
#include "vehicle/VehicleSystem.h"
#include "weather/WeatherSystem.h"
#include "world/WorldManager.h"

namespace gcs {

class Game {
public:
    explicit Game(const Options& options) : m_options(options) {}
    void run();

private:
    enum class State { Test, Menu, Driving, Paused };

    void start();
    void stop();
    void loading(float progress, const std::string& what, bool frameIsOpen = false);
    void frame();
    void handleWindow(const SDL_Event& e);
    void enter(State s);
    void actions();                 // keys of the driver
    void menuEvents();              // what was chosen in the menu
    void menuCamera(float dt);
    void go(double x, double z, float heading, bool showLoading); // to another road
    void save();
    void photo();
    void updateFreeCamera(float dt);
    void loadWorldAround(DVec3 place, float from = 0, float to = 1, bool showLoading = false);
    bool savePicture(const std::string& path);
    void backToRoad();
    void enterGame();
    void drive(float dt);
    void sound(float dt);
    void writeSound(); // of a film
    CarView carView(DVec3 origin) const;
    bool placeOnRoad(double x, double z, float heading, bool keepDirection); // the right lane of the nearest road
    void registerCommands();

    Options m_options;
    Window m_window;
    Jobs m_jobs;
    Device m_device;
    GraphicsPipeline m_pipelines;
    AssetManager m_assets;
    MapFile m_map;
    WorldManager m_world;
    Renderer m_renderer;
    CarRenderer m_car;
    ParticleSystem m_particles;
    CarEffects m_effects;
    DVec3 m_lastCamera;
    VehicleSystem m_vehicle;
    CarCamera m_view;
    TrafficSystem m_traffic;
    float m_trafficTest = -1; // tests: amount of traffic, -1 none
    InputManager m_controls;
    WeatherSystem m_weather;
    SaveSystem m_save;
    Settings m_settings;
    Progress m_progress;
    UIManager m_ui;
    MapView m_mapView;
    CarScreens m_screens;
    TestDriver m_testDriver;
    AudioEngine m_audio;
    Surroundings m_around;
    float m_aroundTime = 0;
    std::vector<int16_t> m_filmSound;
    Script m_script;

    FrameInput m_input;
    SkyState m_sky;
    double m_time = 0;
    uint64_t m_lastTick = 0;
    uint64_t m_frames = 0;
    bool m_quit = false, m_cut = true;
    float m_yaw = 0, m_pitch = 0;
    std::string m_shotRequest;
    State m_state = State::Test;
    float m_menuAngle = 0.55f, m_menuInside = 0, m_saveTime = 0, m_pictures = 60, m_mouseTime = 0;
    bool m_firstDrive = true, m_photo = false, m_cursor = true;
    uint64_t m_nextFrame = 0; // for the limit of pictures per second
    bool m_showUi = false;      // tests: menu and instruments on the picture
    bool m_blind = false;       // tests of the driving: no picture is drawn
    bool m_running = false;     // the car is driven, otherwise it stands still in time
    bool m_cameraOnCar = false; // otherwise the free camera of the tests
    CarLamps m_testLamps;
    bool m_haveTestLamps = false;
    uint64_t m_lastPhysics = 0;
    float m_physicsTime = 0;    // milliseconds per frame
};

} // namespace gcs

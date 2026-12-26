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
#include "missions/MissionSystem.h"
#include "missions/RoadsideRepair.h"
#include "people/OnFoot.h"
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
    int hidden(float side) const; // how much stands between the camera of the menu and the car, seen from this side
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
    // GameFoot.cpp: the player as a person
    CarPlaces carPlaces() const;
    void leaveCar(int side);
    void footChoices();
    void onFoot(float dt);
    bool repairSpot(DVec3& at, float& heading) const;
    void endRepair();
    void seatAgain();
    void fillFoot(FootView& v) const;
    bool inCabin() const; // the picture is seen through the eyes of the driver
    // GameCareer.cpp: the player's cars, money, work
    void beginMode(int mode, bool again);   // 1 career, 2 free
    void showCar(const CarLook& look);      // this car stands in the world now
    void updateGarage(float dt);
    void fillOtherCar();                    // the picture of a car that is not the M4
    CarDamage::Body body() const;
    void crash(Vec3 place, Vec3 across, Vec3 way, float speed); // in the car: dents, parts that come off
    void career(float dt);                  // while driving
    bool other() const { return m_model >= 0; }
    CarSeat seat() const;
    CarLook activeLook() const;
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
    CarRenderer m_detailed[2]; // BMW M4 and BMW M3 (E46)
    CarRenderer& carNow() { return m_detailed[m_shown.id == CarCatalogue::kM3 ? 1 : 0]; }
    const CarRenderer& carNow() const { return m_detailed[m_shown.id == CarCatalogue::kM3 ? 1 : 0]; }
    CarCatalogue m_catalogue;
    GarageSystem m_garage;
    NavigationSystem m_navigation;
    MissionSystem m_missions;
    RivalSystem m_rivals;
    std::vector<MovingCar> m_moving; // all cars that move, for the picture
    uint32_t m_heardCars[AudioScene::kOthers] = {}; // which other car has which place in the sound
    std::vector<VehicleSystem::Trace> m_trace; // tests
    float m_rivalsLeft = 0;          // s since the race is over
    CarLook m_shown{CarCatalogue::kM4, 0, 0};
    int m_model = -1;      // of the traffic models; -1: the M4
    MovingCar m_otherCar;
    float m_lookTime = 0, m_hitTime = 0, m_fast = 0, m_stationWait = 0;
    DVec3 m_lastPlace;
    double m_station = 1e9; // m to the next petrol pump
    Collision m_struck;     // in this frame
    CarWreckage m_wreck;
    PeopleData m_people;
    PeopleRenderer m_peoplePicture;
    OnFoot m_foot;
    RoadsideRepair m_repair;
    struct FootChoice {
        std::string text, value;
        std::function<void()> run;
    };
    std::vector<FootChoice> m_choices; // of the small menu
    int m_choice = 0;
    bool m_footMenu = false, m_mouseCaught = false;
    std::string m_footTitle, m_footPrompt;
    float m_footProgress = -1;
    DVec3 m_footSpot;
    Vec2 m_testWalk; // tests
    bool m_haveWalk = false, m_testRun = false, m_testHold = false;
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
    WorldMap m_worldMap;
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
    float m_menuAngle = 0.55f, m_menuSide = 0.75f, m_menuLook = 0, m_menuInside = 0, m_menuLift = 0, m_menuPart = 0, m_menuTurn = 0.6f, m_menuDistance = 7.4f, m_menuEye = 1.05f, m_menuTarget = 0.62f, m_menuWidth = -1.75f, m_saveTime = 0, m_pictures = 60, m_mouseTime = 0;
    bool m_firstDrive = true, m_photo = false, m_cursor = true;
    uint64_t m_nextFrame = 0; // for the limit of pictures per second
    bool m_auto = false;        // tests: the test driver follows the navigation
    float m_autoLimit = 60, m_autoBend = 3;
    const Route* m_autoRoute = nullptr;
    int m_waited = 0;
    MissionSystem::Phase m_autoPhase = MissionSystem::Phase::None;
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

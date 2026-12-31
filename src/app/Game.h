// The program: starts everything, runs the main loop, stops everything.
// A player sees the loading picture, the main menu, then drives. With a script (tests, pictures) nothing starts by itself.
#pragma once
#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "activities/PoliceSystem.h"
#include "activities/SkillChain.h"
#include "app/OnlinePlay.h"
#include "app/Options.h"
#include "app/Script.h"
#include "app/TestDriver.h"
#include "app/Window.h"
#include "assets/AssetManager.h"
#include "audio/AudioEngine.h"
#include "core/Jobs.h"
#include "input/InputManager.h"
#include "missions/MissionSystem.h"
#include "navigation/Journey.h"
#include "missions/RoadsideRepair.h"
#include "people/Bystander.h"
#include "people/Occupants.h"
#include "people/Talk.h"
#include "people/Walkers.h"
#include "people/OnFoot.h"
#include "render/ParticleSystem.h"
#include "render/Renderer.h"
#include "save/SaveSystem.h"
#include "story/Story.h"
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
    enum class State { Test, Menu, Driving, Paused, Shop, Scene }; // Shop: at the counter of a dealer or workshop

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
    void travel();  // long ways: Journey
    void enterGame();
    void drive(float dt);
    void sound(float dt);
    // GameFoot.cpp: the player as a person
    CarPlaces carPlaces() const;
    void leaveCar(int side);
    void enterCar();
    void footChoices();
    void onFoot(float dt);
    bool repairSpot(DVec3& at, float& heading) const;
    void endRepair();
    void seatAgain();
    void fillFoot(FootView& v) const;
    bool inCabin() const; // the picture is seen through the eyes of the driver
    // GamePlaces.cpp: dealer, workshop, petrol station
    DVec3 player() const; // where the player is, in the car or on foot
    double floorAt(DVec3 p) const;
    void places(float dt);
    bool placePrompt(float dt);
    void setVenue(const gr::Venue* v);
    void setStand(int k, const std::string& id, int paint);
    std::string otherDetailed(uint32_t any) const;
    void showCars();
    void showPeople();
    void fillStands(DVec3 origin); // for the shadow below them
    void openShop(const std::string& car);
    void shopCamera(float dt);
    void order(int kind);
    void workshopJob(float dt);
    void finishJob();
    void takeActive();
    // GameTrial.cpp: test drive
    bool startTrial(const std::string& id, int paint);
    void trialStep(float dt);
    void endTrial(bool home);
    TestDrive m_trial;
    DVec3 m_home, m_trialLast; // where the own car waits
    float m_homeHeading = 0;
    const gr::Venue* m_trialVenue = nullptr; // the dealer; none: begun from the menu
    void bought();
    void findPumps();
    double litrePrice() const;
    DVec3 filler(Vec3* outward = nullptr) const;
    bool startAttendant();
    void endFuel();
    bool pour(float dt);
    void petrol(float dt);
    void fillPlaces(FootView& v) const;
    // GameCareer.cpp: the player's cars, money, work
    void beginMode(int mode, bool again);   // 1 career, 2 free
    void mount(const CarOffer& o, const CarTuning& t);
    EngineVoice m_voice;
    void showCar(const CarLook& look);      // this car stands in the world now
    void updateGarage(float dt);
    void fillOtherCar();                    // the picture of a car that is not the M4
    CarDamage::Body body() const;
    void crash(Vec3 place, Vec3 across, Vec3 way, float speed); // in the car: dents, parts that come off
    void career(float dt);                  // while driving
    // GameStory.cpp: the story and its scenes
    void startStory(int mission, bool scene = true);
    void beginMission();                       // after the scene
    void storyStep(float dt);                  // while driving
    void endMission(bool good, const std::string& why = "");
    void leaveStory();                         // the mission is given up
    void storyReward();
    void beginScene(const StoryScene& s, DVec3 at, float heading, bool onRoad);
    void sceneStep(float dt);
    void sceneCamera(float dt);
    void sceneShot();
    void endScene();
    void showScene();                          // its people and cars into the picture
    void sceneLamps(DVec3 origin);
    void fillStory(StoryView& v) const;
    void storyCommands();
    bool storyRuns() const { return m_tale.stage == Tale::Stage::Playing; }
    bool storyClears() const { return storyRuns() && (m_tale.kind == StoryKind::Tail || m_tale.kind == StoryKind::Catch); } // no traffic
    StoryProgress m_story;
    struct Tale {
        enum class Stage { None, Before, Playing, After, Ending } stage = Stage::None;
        int mission = -1;
        StoryKind kind = StoryKind::Drive;
        std::shared_ptr<const Route> route;
        std::string to;
        float time = 0, limit = 0, near = 0, far = 0, close = 0, wait = 0, gap = 0, said = 99, voiced = 0;
        size_t radio = 0;
        double points = 0;
        int own = -1;       // the player's car while another one is lent
        bool lent = false, hunted = false;
        std::string radioWho, radioText;
        uint32_t radioColour = 0;
    } m_tale;
    struct SceneRun {
        const StoryScene* scene = nullptr;
        size_t line = 0;
        float time = 0, said = 0, voiced = 0, leave = -1; // s since it began, since this line; until it is over
        bool dark = false, choosing = false, drivers = false;
        int option = 0;
        DVec3 at;           // of the car
        float heading = 0;
        std::vector<std::pair<Who, Bystander>> people;
        std::vector<MovingCar> cars;
        std::vector<uint32_t> bodies;
        DVec3 eye, look;    // of this shot
        Vec3 drift;         // m/s of the eye
        float fov = 40;
    } m_scene;
    // GameCrowd.cpp: the people around
    void crowd(float dt);
    int legendPerson(int legend) const;
    void crashes(float dt);
    void showCrowd();
    void crowdCommands();
    Bystander* inCrowd(uint32_t number);
    Walkers::Around surroundingsOfWalkers();
    const TrafficModel* modelOf(const MovingCar& c) const;
    Occupants m_occupants;
    Walkers m_walkers;
    struct Angry { // the driver of a car that was hit
        enum class Stage { Opens, Out, In, Back } stage = Stage::Opens;
        uint32_t number = 0, who = 0; // in the traffic; of the picture
        Bystander person;
        DVec3 door;
        float side = 0, time = 0;
        int said = 0;
        bool woman = false;
    };
    std::vector<Angry> m_angry;
    std::vector<uint32_t> m_stranded; // these cannot drive on
    DVec3 m_crowdEye, m_waitingVoice;
    float m_crowdTime = 0, m_impatient = 0, m_peopleTest = 0;
    int m_vehicleHits = 0;
    uint32_t m_scared = 0; // tests
    // GameVoices.cpp: people speak
    struct Portrait {
        int who = -1;
        float angle = 0, far = 0.7f, fov = 30, up = 0;
        uint32_t car = 0; // the driver of this one
    } m_portrait; // tests
    void portrait();
    void loadVoices();
    Bystander* somebody(uint32_t number); // of the people in the picture
    float say(const std::string& voice, const char* greek, const char* english, AudioScene::Talk::Way way, uint32_t who, float level = 1); // seconds; 0: nobody has spoken this
    float say(const std::string& voice, Moment m, AudioScene::Talk::Way way, uint32_t who, float level = 1);
    void hush();
    bool anybodySpeaks() const;
    void sceneVoice();
    void voices(float dt);
    void raceSaid(const MissionSystem::Result& r);
    void talkSound(AudioScene& s) const;
    VoiceBank m_voices[2]; // Greek, English
    struct Talking {
        SpeechPtr speech;
        uint32_t number = 0;
        AudioScene::Talk::Way way = AudioScene::Talk::World;
        uint32_t who = 0;
        float level = 1, left = 0;
    };
    std::array<Talking, AudioScene::kTalkers> m_talks;
    TalkPicker m_picker;
    uint32_t m_talkNumber = 0, m_met = 0, m_offered = 0;
    DVec3 m_talkVenue;
    float m_apart = 0;
    int m_talkedTo = -1, m_chats = 0, m_greetings = 0, m_rides = 0, m_aboardStage = 0, m_halted = 0;
    float m_idle = 0, m_talkWait = 0, m_bangWait = 0, m_fear = 0, m_policeWait = 0;
    bool m_metAttendant = false, m_noCar = false, m_aboard = false, m_arrived = false, m_atLine = false;
    DVec3 m_policeNear;
    // GameActivities.cpp: levels, things to find, points for the driving, the police
    void activities(float dt);
    void prizes();
    void showActivities(float dt);
    void policeLamps(DVec3 origin);
    void activityMarks();
    void activityCommands();
    void workDone(const MissionSystem::Result& r);
    bool barnPrompt();
    void jumped();
    DriverLog m_log;
    Discoveries m_finds;
    SkillChain m_skill;
    PoliceSystem m_police;
    DrivingNow m_now;
    struct BarnCar {
        uint32_t body = 0; // number + 1
        MovingCar shown;
    };
    std::vector<BarnCar> m_barnCars;
    std::vector<DVec3> m_beaconsBefore;
    DVec3 m_countedPlace, m_shine;
    float m_steady = 0, m_turnTime = 0, m_shineTime = 0, m_flash = 0;
    int m_barn = -1; // the forgotten car beside the player
    size_t m_dailyPaid = 0;
    bool m_dailyKnown = false, m_policeTest = false;
    bool other() const { return m_model >= 0; }
    bool opens(CarPiece piece) const; // has the car such a door, hood or boot that opens
    CarSeat seat() const;
    CarLook activeLook() const;
    void writeSound(); // of a film
    CarView carView(DVec3 origin) const;
    bool placeOnRoad(double x, double z, float heading, bool keepDirection); // the right lane of the nearest road
    void registerCommands();
    // GameOnline.cpp: other players
    struct RemoteCar {
        std::string name;
        uint32_t changes = UINT32_MAX; // of its look
        CarLook look;
        int model = 0, detail = -1; // of the street models; of m_detailed
        CarPose pose;
        CarLamps lamps;
        CarRenderer::State state;
        MovingCar shown;
        Bystander person;
        uint32_t body = UINT32_MAX;
        float solid = 0, speed = 0, spin = 0, left = 9, right = 9, steps = 0;
        bool there = false, first = true, drawn = false;
    };
    struct RaceSearch {
        std::mutex mutex;
        std::shared_ptr<Route> route;
        std::string name;
    };
    struct OnlineRace {
        bool on = false; // the own car stands at the start or drives
        double startX = 0, startZ = 0, endX = 0;
        std::shared_ptr<RaceSearch> search;
        std::shared_ptr<const Route> route;
        float tell = 0, look = 0;
    };
    online::CarState ownState() const;
    void playOnline(float dt);
    void shareWorld();
    void remoteCar(RemoteCar& r, const online::Remote& q, DVec3 own, float dt);
    void drawRemotes(int pass, DVec3 origin);
    void clearRemotes();
    void onlineRace(float dt);
    void endOnlineRace();
    bool raceHold() const;
    OnlinePlay m_online;
    std::map<uint8_t, RemoteCar> m_remotes;
    OnlineRace m_race;
    std::shared_ptr<RaceSearch> m_raceOffer;
    Progress m_ownClock;
    online::World m_knownWorld;
    bool m_worldTaken = false;
    float m_ghost = 0; // s in which nobody can hit the own car

    Options m_options;
    Window m_window;
    Jobs m_jobs;
    Device m_device;
    GraphicsPipeline m_pipelines;
    AssetManager m_assets;
    MapFile m_map;
    WorldManager m_world;
    Renderer m_renderer;
    void monkey(); // tests: presses whatever comes, to find what makes the game fall
    int m_monkey = 0;
    uint32_t m_monkeySeed = 1;
    CarRenderer m_detailed[CarCatalogue::kDetails];
    CarRenderer m_dials;         // instruments of the cars that have no detailed model
    bool m_dialsShown = false;
    CarRenderer& carNow() { return m_detailed[std::max(CarCatalogue::detail(m_shown.id), 0)]; }
    const CarRenderer& carNow() const { return m_detailed[std::max(CarCatalogue::detail(m_shown.id), 0)]; }
    CarCatalogue m_catalogue;
    GarageSystem m_garage;
    NavigationSystem m_navigation;
    Journey m_journey;
    double m_travelTime = 0; // s since the way began, for the tests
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
    // Places
    const gr::Venue* m_venue = nullptr; // the dealer or workshop near the player
    int m_shopKind = 0;                 // while its menu is open: 1 dealer, 2 workshop
    std::array<Bystander, 3> m_staff;
    Bystander m_attendant; // of a petrol station
    struct Stand {         // a car on show
        std::string id;
        int paint = 0, model = -1;
        uint32_t body = 0;
        DVec3 place;
        float heading = 0, turn = 0;
        bool first = true;
        MovingCar car;
    };
    std::array<Stand, 3> m_stands;
    int m_standDetail = -1; // of m_detailed, the one that stands there
    CarPose m_standPose;
    CarRenderer::State m_standState; // with this state the model of the player's car can stand there too
    void drawStand(int pass, DVec3 origin); // as drawRemotes()
    float m_standOpen = 0, m_step = 0;
    CarOpen m_shown3D; // of the player's car while parts are chosen in the workshop
    struct ShopJob {
        int kind = 0, stage = 0; // stage: 0 waits, 1 goes up, 2 work, 3 comes down, 4 done
        float time = 0, work = 8;
        bool shown = false;
    } m_job;
    struct PumpPlace {
        DVec3 holder, stand;
        float heading = 0;
    };
    std::vector<PumpPlace> m_pumps;
    float m_pumpWait = 0, m_poured = 0;
    float m_lids[6] = {}; // for the sound
    // Music and light tubes: src/app/GameMusic.cpp
    void nextSong();
    void hear(AudioScene& s) const; // what the loudspeakers of the car do
    void neonLamps(DVec3 origin);
    std::vector<Vec3> exhausts() const; // ends of the pipes, in the car
    float pops() const;                 // petrol that burns in the exhaust, 0 .. 3
    float m_beat = 0, m_testBeat = -1;
    int m_testSong = -1;
    int m_opened = 0, m_shut = 0;
    struct Fuel {
        int who = 0, stage = 0; // who: 1 the player, 2 the attendant
        float litres = 0;
        PumpPlace pump;
    } m_fuel;
    struct FootChoice {
        std::string text, value;
        std::function<void()> run;
    };
    std::vector<FootChoice> m_choices; // of the small menu
    int m_choice = 0;
    bool m_footMenu = false, m_mouseCaught = false;
    float m_wantOut = 0; // seconds left to stop the car, then the driver gets out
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
    const gr::Venue* m_testVenue = nullptr;

    FrameInput m_input;
    SkyState m_sky;
    double m_time = 0;
    uint64_t m_lastTick = 0;
    uint64_t m_frames = 0;
    bool m_quit = false, m_cut = true;
    float m_yaw = 0, m_pitch = 0;
    std::string m_shotRequest;
    State m_state = State::Test;
    float m_menuAngle = 0.55f, m_menuSide = 0.75f, m_menuLook = 0, m_menuInside = 0, m_menuCards = 0, m_menuLift = 0, m_menuPart = 0, m_menuTurn = 0.6f, m_menuDistance = 7.4f, m_menuEye = 1.05f, m_menuTarget = 0.62f, m_menuWidth = -1.75f, m_saveTime = 0, m_pictures = 60, m_mouseTime = 0;
    bool m_firstDrive = true, m_photo = false, m_cursor = true;
    uint64_t m_nextFrame = 0; // for the limit of pictures per second
    bool m_auto = false;        // tests: the test driver follows the navigation
    float m_autoLimit = 60, m_autoBend = 3;
    std::shared_ptr<const Route> m_autoRoute;
    int m_waited = 0;
    MissionSystem::Phase m_autoPhase = MissionSystem::Phase::None;
    bool m_showUi = false;      // tests: menu and instruments on the picture
    bool m_blind = false;       // tests of the driving: no picture is drawn
    bool m_running = false;     // the car is driven, otherwise it stands still in time
    bool m_cameraOnCar = false; // otherwise the free camera of the tests
    struct Rig { // the camera of a film: goes from one place to another while the car drives
        int mode = -1;             // 0 beside the car, 1 stands in the landscape and looks at the car, 2 flies over the land without a car
        DVec3 from[2], to[2];      // place and what it looks at; mode 0 and the target of mode 1: metres from the car (right, up, back)
        float fov[2] = {50, 50}, shake = 0;
        int frame = 0, frames = 1;
        float yaw = 0;             // of the car, smoothed
    } m_rig;
    void rigCamera(float dt);
    CarLamps m_testLamps;
    bool m_haveTestLamps = false;
    uint64_t m_lastPhysics = 0;
    float m_physicsTime = 0;    // milliseconds per frame
};

} // namespace gcs

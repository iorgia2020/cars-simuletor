// Everything flat on the picture: menu pages, instruments for the outside views, messages, loading picture
#pragma once
#include "garage/GarageSystem.h"
#include "app/OnlinePlay.h"
#include "missions/MissionSystem.h"
#include "missions/RivalSystem.h"
#include "render/FrameData.h"
#include "save/SaveSystem.h"
#include "story/Story.h"
#include "ui/CarScreens.h"
#include "ui/MapView.h"
#include "ui/Menu.h"
#include "ui/WorldMap.h"
#include "vehicle/CarRenderer.h"
#include "weather/WeatherSystem.h"

#include <deque>

namespace gcs {

class AssetManager;
class DriverLog;
class Discoveries;
class SkillChain;
class PoliceSystem;

struct StartPlace {
    const char *greek, *english, *text, *textEnglish;
    double x, z;
    float heading; // degrees, 0 north, 90 east: the car faces along the road, whichever way is closer to this
};
std::vector<StartPlace>& startPlaces();

struct FootView { // the player on foot and the small menu
    bool outside = false, menu = false, haveSpot = false;
    std::string title, prompt, task, warning;
    std::vector<std::pair<std::string, std::string>> rows;
    int chosen = 0, step = 0, steps = 0;
    float progress = -1;
    DVec3 spot;
};

struct StoryView { // the story: a scene, or a mission that is driven
    bool scene = false, choosing = false, playing = false, warn = false, known = false; // known: the player has a career or free game
    std::string speaker, text, question, option[2];
    uint32_t colour = 0xFFFFFF;
    float age = 0, open = 1, bar = -1; // s since this line; how far the black bars are in; of the goal, 0..1
    int chosen = 0;
    std::string card, cardText;        // chapter and title, at the start
    float cardAge = 99;
    std::string title, goal, value;
    std::string radioWho, radioText;
    uint32_t radioColour = 0;
    float radioAge = 99;
    int mission = -1;
};

struct UiContext { // what the pages show and change
    Settings& settings;
    Progress& progress;
    VehicleSystem& car;
    WeatherSystem& weather;
    InputManager& input;
    MapView& map;
    WorldMap& world;
    Device& device;
    GarageSystem& garage;
    MissionSystem& missions;
    NavigationSystem& navigation;
    const MapFile& file;
    OnlinePlay& online;
    CarLook shown;           // the car that stands in the world
    bool m4 = true;
    int shop = 0;            // 1 at a dealer, 2 at a workshop
    std::string shopName;    // of this place
    const Camera* camera = nullptr;
    double station = 1e9;    // m to the next petrol pump
    DVec3 target;            // end of the way
    bool targetNear = false;
    float pictures = 60; // per second
    const RivalSystem* rivals = nullptr;
    FootView foot;
    bool inside = false; // the driver's view
    uint32_t renderWidth = 0, renderHeight = 0;
    DriverLog* log = nullptr; // things to do: these four are always there
    Discoveries* finds = nullptr;
    const SkillChain* skill = nullptr;
    const PoliceSystem* police = nullptr;
    float flash = 0; // of a speed camera
    StoryView story;
    const TestDrive* trial = nullptr; // while it lasts
    bool trialShop = false;           // it began at a dealer
    StoryProgress* progressOfStory = nullptr;
};

class UIManager {
public:
    enum class Page { None, Main, Pause, Places, Car, World, Settings, Graphics, View, Sound, Driving, Controls, Keys, Wheel, Credits, Quit,
                      Mode, Dealer, Buy, Garage, OwnCar, Sell, Work, Money, Navigation, NewCareer, Tune, Collection, Map, Workshop, Ecu, Online, Player,
                      Todo, Sights, RoadSpots, Barns, Legends, Achievements, Businesses, Week, Statistics, Story, StoryFailed, StoryDone, Ads, Ad, TryOut, TrialDone };
    enum class Side { Free, Front, Flank, Wheel, Rear, Cabin }; // from where the car is seen while its parts are chosen
    enum class Event { Drive, Resume, Place, MainMenu, Reset, Quit, Screen, Graphics, Weather, Moved, Accepted, Back,
                       Career, Free, NewCareer, Traded, Look, Job, CancelJob, Navigate, StopNavigation,
                       Bought, RepairHere, TyresHere, ToDealer, ToWorkshop, ToFuel, Saved, Legend, StoryPlay, StoryAgain, StoryLeave, NewStory, TryOut, TryEnd };

    void init(Device& device, GraphicsPipeline& pipelines);
    void pictures(AssetManager& assets); // of the parts, for the workshop
    void destroy() { m_draw.destroy(); }
    UiDraw& draw() { return m_draw; }

    void open(Page p); // the first page of a menu: Main or Pause
    void close() { m_page = Page::None, m_path.clear(); }
    Page page() const { return m_page; }
    bool isOpen() const { return m_page != Page::None; }
    bool lookInside() const { return side() == Side::Cabin; }
    CarOpen lookOpen() const; // the workshop: lids that hide what is being chosen
    bool lookSound() const { return m_page == Page::Tune && m_group == kSoundGroup; } // loudspeakers are being chosen
    Side side() const { return m_page == Page::Tune ? m_side : Side::Free; }
    void frame(UiContext& c, float dt); // reads the input, changes the settings, prepares the picture
    void finish(Texture& target) { m_draw.end(target); }
    std::vector<Event> events;          // of this frame
    int place = 0;                      // chosen with Event::Place, Event::Job
    DVec3 target;                       // with Event::Navigate
    std::string targetName;
    bool showOpen = false;              // doors and hood of the car on show are open
    std::string tryId; // with Event::TryOut
    int tryPaint = 0;
    TestDrive trial;   // the last one
    void trialOver(const CarCatalogue& cars, const TestDrive& t); // opens the page with how it was
    void shopOffer(const CarCatalogue& cars, const std::string& id); // the car that is looked at first
    CarLook look;                       // the car that is looked at in the menu; no id: the active one
    void result(const MissionSystem::Result& r) { m_result = r, m_resultTime = 7; }
    struct Toast { // something good has happened
        std::string head, title, text;
        double money = 0, xp = 0;
        int stars = 0;
        bool showStars = false;
        uint32_t colour = 0x3AA0FF;
        float seconds = 4.5f;
    };
    void toast(const Toast& t) { if (m_toasts.size() < 12) m_toasts.push_back(t); } // one after the other
    void gain(const std::string& what, double xp, double money); // small, beside the level
    void noToasts() { m_toasts.clear(), m_gains.clear(), m_toastTime = 0, m_levelShown = 0; }
    bool speaking() const { return m_messageTime > 0 || m_resultTime > 0; }
    void message(const std::string& text, float seconds = 3);
    void says(const std::string& text, float seconds) { m_said = text, m_saidTime = seconds, m_saidAge = 0; } // the words of somebody, at the lower edge
    void help(float seconds) { m_help = seconds; } // the most important keys
    void black(float amount) { m_black = amount; } // then becomes clear by itself
    void journey(const std::string& to, float from, float now, float all, float progress); // the next loading picture shows this way
    void loading(Texture& target, float width, float height, float progress, const std::string& text);
    int storyPick = -1;                 // the answer below the mouse
    std::string storyWhy;               // why the mission failed
    double storyMoney = 0, storyXp = 0;  // of the mission that was done
    std::string storyCar;
    bool hidden = false;                // for photos

private:
    void instruments(UiContext& c, float dt);
    void analysis(UiContext& c, float dt); // PhysicsPage.cpp
    // OnlinePages.cpp
    void onlinePage(UiContext& c, float x, float y, float w, float bottom);
    void playerPage(UiContext& c, float x, float y, float w, float bottom);
    void online(UiContext& c, float dt); // names, chat and race over the driving picture
    std::string m_onlineName, m_onlinePlayer;
    bool m_writing = false; // a message of the chat
    struct Sample { float speed, throttle, brake, steer, side, ahead; }; // km/h, 0..1, 0..1, -1..1, g to the right, g forwards
    std::deque<Sample> m_samples; // of the last ten seconds
    float m_sampleWait = 0;
    void foot(UiContext& c); // FootPage.cpp
    void mainPage(UiContext& c, float dt);
    void pausePage(UiContext& c);
    void mapPage(UiContext& c, float dt);
    void workshopPage(UiContext& c, float x, float y, float w, float bottom);
    void collection(UiContext& c, float x, float y, float w, float bottom);
    static constexpr int kTabs = 3;
    int m_tab = 0;          // of the main page
    float m_tabX = 0, m_tabW = 0, m_slide = 0; // the moving line below the tabs; the tiles come in
    Vec2 m_cursor;          // on the map, pixels from its middle
    bool m_mapOpen = false, m_drag = false;
    bool m_fresh = false; // opened in this frame: the key that did it must not work in the page as well
    float m_dragged = 0;
    void page(UiContext& c, float dt);
    // CareerPages.cpp
    void careerPage(UiContext& c, float x, float y, float w, float bottom);
    void balance(UiContext& c);
    void carPanel(const CarOffer& o, const CarOffer* other);
    void tryButton(UiContext& c, const CarOffer& o, int paint);
    void work(UiContext& c, float dt); // over the driving picture: task, next turn, end of the way
    // ActivityPages.cpp
    void activityPage(UiContext& c, float x, float y, float w, float bottom);
    void activityHud(UiContext& c, float dt);
    void stars(float x, float y, float size, int have, float a);
    void goTo(double x, double z, const std::string& name) { target = {x, 0, z}, targetName = name, send(Event::Navigate); }
    std::deque<Toast> m_toasts;
    float m_toastTime = 0, m_xpShown = 0, m_goalsShown = 0;
    int m_levelShown = 0;
    struct Gain {
        std::string text;
        double xp, money;
        float age;
    };
    std::vector<Gain> m_gains;
    // StoryPages.cpp
    void storyPage(UiContext& c, float x, float y, float w, float bottom);
    void storyScene(UiContext& c);
    void storyHud(UiContext& c);
    // TunePage.cpp: cards with pictures, the basket, the payment
    void tunePage(UiContext& c, float dt);
    bool tuneBack();
    void tuneBars(const CarOffer& o, const CarTuning& now, float low);
    bool cardPicture(const std::string& name, float x, float y, float w, float h, Colour c = {});
    static constexpr int kNoPlace = -100;
    static constexpr int kSoundGroup = 6; // of the workshop
    int m_group = -1, m_place = kNoPlace; // the open group and the open place of the car; places: numbers of Tune, -1 paint, -2 leather
    float m_tuneShift = 0;
    bool m_tuneFresh = true;
    int m_tuneAsk = -1; // the card that gets the focus on the page that opens
    const Texture* m_cards = nullptr;
    int m_cardColumns = 8, m_cardRows = 8;
    std::map<std::string, int> m_cardOf;
    void paintRow(const std::string& id, int& paint);
    void ecuPage(UiContext& c, float x, float y, float w, float bottom);
    void curves(const CarOffer& o, const CarTuning& now, const CarTuning& then);
    int m_ecuName = 0, m_response = 2;
    int m_ad = 0; // used cars
    int m_offer = 0, m_paint = 0, m_own = -1, m_tryPaint = 0, m_tryLeather = 0, m_tryCar = -1;
    CarTuning m_try;
    Side m_side = Side::Free;
    MissionSystem::Result m_result;
    float m_resultTime = 0;
    void title(const std::string& text);
    void footer(UiContext& c);
    void to(Page p) { m_next = p; }
    void send(Event e) { events.push_back(e); }
    void logo(float x, float y, float size);

    Device* m_device = nullptr;
    UiDraw m_draw;
    Menu m_menu;
    Page m_page = Page::None, m_next = Page::None;
    std::vector<Page> m_path; // pages below this one
    float m_w = 1280, m_h = 720, m_s = 1, m_open = 0, m_black = 1;
    std::string m_message, m_street, m_said;
    float m_saidTime = 0, m_saidAge = 0;
    float m_messageTime = 0, m_streetTime = 0, m_streetWait = 0, m_help = 0;
    float m_rpm = 0, m_speed = 0, m_boost = 0, m_count = 60;
    bool m_leather = false, m_changed = false;
    struct {
        std::string to;
        float from = 0, now = 0, all = 1;
    } m_travel;
    bool m_travelling = false;
};

} // namespace gcs

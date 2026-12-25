// Everything flat on the picture: menu pages, instruments for the outside views, messages, loading picture
#pragma once
#include "save/SaveSystem.h"
#include "ui/CarScreens.h"
#include "ui/MapView.h"
#include "ui/Menu.h"
#include "weather/WeatherSystem.h"

namespace gcs {

struct StartPlace {
    const char *greek, *english, *text, *textEnglish;
    double x, z;
    float heading; // degrees, 0 north, 90 east: the car faces along the road, whichever way is closer to this
};
std::vector<StartPlace>& startPlaces();

struct UiContext { // what the pages show and change
    Settings& settings;
    Progress& progress;
    VehicleSystem& car;
    WeatherSystem& weather;
    InputManager& input;
    MapView& map;
    Device& device;
    float pictures = 60; // per second
    bool inside = false; // the driver's view
    uint32_t renderWidth = 0, renderHeight = 0;
};

class UIManager {
public:
    enum class Page { None, Main, Pause, Places, Car, World, Settings, Graphics, View, Sound, Driving, Controls, Keys, Wheel, Credits, Quit };
    enum class Event { Drive, Resume, Place, MainMenu, Reset, Quit, Screen, Graphics, Paint, Weather, Moved, Accepted, Back };

    void init(Device& device, GraphicsPipeline& pipelines);
    void destroy() { m_draw.destroy(); }
    UiDraw& draw() { return m_draw; }

    void open(Page p); // the first page of a menu: Main or Pause
    void close() { m_page = Page::None, m_path.clear(); }
    Page page() const { return m_page; }
    bool isOpen() const { return m_page != Page::None; }
    bool lookInside() const { return m_page == Page::Car && m_leather; } // the leather is being chosen
    void frame(UiContext& c, float dt); // reads the input, changes the settings, prepares the picture
    void finish(Texture& target) { m_draw.end(target); }
    std::vector<Event> events;          // of this frame
    int place = 0;                      // chosen with Event::Place
    void message(const std::string& text, float seconds = 3);
    void help(float seconds) { m_help = seconds; } // the most important keys
    void black(float amount) { m_black = amount; } // then becomes clear by itself
    void loading(Texture& target, float width, float height, float progress, const std::string& text);
    bool hidden = false;                // for photos

private:
    void instruments(UiContext& c, float dt);
    void mainPage(UiContext& c);
    void page(UiContext& c);
    void carData();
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
    std::string m_message, m_street;
    float m_messageTime = 0, m_streetTime = 0, m_streetWait = 0, m_help = 0;
    float m_rpm = 0, m_speed = 0, m_boost = 0, m_count = 60;
    bool m_leather = false, m_changed = false;
};

} // namespace gcs

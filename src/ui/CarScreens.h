// The two displays in the BMW: instruments behind the steering wheel, map and sport displays in the middle
#pragma once
#include "ui/MapView.h"
#include "ui/UiDraw.h"
#include "vehicle/VehicleSystem.h"
#include <map>
#include <string>
#include <vector>

namespace gcs {

struct ScreenInfo {
    float hour = 10, temperature = 20, fuel = 1; // share of the tank
    bool miles = false;
    int programme = 1;
    bool automatic = true;
    Stability stability = Stability::Full;
    std::string car;      // its instruments are in data/cars/dials.ini; the M4 has displays
    std::string song;     // empty: no music
    int number = 0;       // of the song
    float bands[8] = {}, beat = 0; // of the music, from low to high, 0..1
};

struct DialDesign { // what is printed on the instruments of one car; tools/dial_table.py
    enum Kind { Speed, Rpm, Fuel, Temperature, Oil, Volt, Power, Clock };
    struct Dial {
        Kind kind = Speed;
        float x = 0, y = 0, r = 0, half = 0, most = 1, step = 1, small = 1, every = 1, size = 20;
        bool inner = false;
    };
    std::vector<Dial> dials;
    Colour text, red, needle, lcd, slope, floor;
    std::vector<float> odo, trip, gear, fuelBar, speedText, arrows, lamps, logoAt; // empty: not there
    std::string logo;
    bool flat = false, warm = false; // a display instead of dials; the red zone moves with the temperature
};

class CarScreens {
public:
    void init(Device& device);
    void setQuality(uint32_t pictureHeight); // of the window: the screens are drawn as sharp as they can be seen
    void destroy() { m_dial = Texture(), m_middle = Texture(); }
    void draw(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info, float dt); // inside a frame, before the scene
    uint32_t dial() const { return m_dial.srv; }
    uint32_t middle() const { return m_middle.srv; }
    const float (&needles() const)[8] { return m_needle; } // radians from the top
    void next() { m_view = (m_view + 1) % 3; }
    void show(int view) { m_view = view; } // 2: the music

private:
    void instruments(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
    void centre(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
    void dials(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info, const DialDesign& g);
    float reading(const DialDesign::Dial& q, const VehicleSystem& car, const ScreenInfo& info, float& most) const; // of one dial, and the end of its scale
    const DialDesign* design(const std::string& car);
    std::map<std::string, DialDesign> m_designs;
    void radio(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
    void stereo(UiDraw& d, const ScreenInfo& info, float w, float dt); // the music: name, bars that dance
    float m_bar[24] = {}, m_peak[24] = {}, m_text = 0;
    void gauges(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info); // of the Lancer
    void meters(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info); // of the Skyline
    Device* m_device = nullptr;
    float m_warm = 0; // of the cooling water, 0 cold .. 1
    float m_zoom = 0;
    Texture m_dial, m_middle;
    int m_view = 0;
    float m_start = 0;      // 0..1 after the engine was started
    float m_speed = 0, m_rpm = 0;
    float m_used = 0, m_way = 0, m_consumption = 0, m_lastFuel = 0;
    Vec2 m_force, m_most;   // g, now and the largest lately
    float m_power = 0, m_torque = 0, m_boost = 0;
    float m_shaft = 0, m_most_ = 0; // Nm to the front axle, highest boost lately
    float m_past[2][120] = {};      // boost and throttle of the last twenty seconds
    int m_now = 0;
    float m_since = 0;
    float m_wait = 0;
    float m_needle[8] = {-2, -2, -1, -1, -1, -1, -1, -1};
    std::string m_needlesOf;
};

} // namespace gcs

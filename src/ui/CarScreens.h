// The two displays in the BMW: instruments behind the steering wheel, map and sport displays in the middle
#pragma once
#include "ui/MapView.h"
#include "ui/UiDraw.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

struct ScreenInfo {
    float hour = 10, temperature = 20, fuel = 1; // share of the tank
    bool miles = false;
    int programme = 1;
    bool automatic = true;
    Stability stability = Stability::Full;
    bool classic = false; // the BMW M3 (E46): pointers in front of printed scales, a radio with an orange display
};

class CarScreens {
public:
    void init(Device& device);
    void setQuality(uint32_t pictureHeight); // of the window: the screens are drawn as sharp as they can be seen
    void destroy() { m_dial = Texture(), m_middle = Texture(); }
    void draw(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info, float dt); // inside a frame, before the scene
    uint32_t dial() const { return m_dial.srv; }
    uint32_t middle() const { return m_middle.srv; }
    const float (&needles() const)[4] { return m_needle; } // of the M3: speed, engine, fuel, oil; radians from the top
    void next() { m_view = (m_view + 1) % 2; }

private:
    void instruments(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
    void centre(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
    void dials(UiDraw& d, const VehicleSystem& car, const ScreenInfo& info);
    void radio(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info);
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
    float m_wait = 0;
    float m_needle[4] = {-2.356f, -2.356f, -1.047f, -1.047f};
};

} // namespace gcs

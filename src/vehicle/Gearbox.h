// Automatic gearbox with torque converter, lock-up clutch and gear changes under load
#pragma once
#include "core/Ini.h"
#include "core/Math.h"

namespace gcs {

enum class Selector { Park, Reverse, Neutral, Drive };

struct GearboxData {
    std::vector<float> gears;
    float reverse = 3.5f, final = 3.15f, efficiency = 0.94f, shiftTime = 0.16f;
    bool fixed = false; // electric cars: one gear, always connected
    float converter = 0.0062f, converterGain = 1.8f, inertia = 0.05f;
    void read(const Ini& ini);
};

struct GearboxInput {
    float pedal = 0, brake = 0;
    float engineSpeed = 0, engineTorque = 0, engineIdle = 70, engineLimit = 750, engineInertia = 0.2f; // rad/s, Nm
    float outputSpeed = 0;   // of the driven wheels, rad/s
    float sideways = 0;      // acceleration, m/s2
    bool slipping = false;   // the driven wheels spin
    bool up = false, down = false; // paddles
    bool manual = false;
    int programme = 1; // 0 comfort, 1 sport, 2 sport plus
};

class Gearbox {
public:
    void init(const GearboxData& d) { m_d = d; reset(); }
    void reset();
    bool select(Selector s, float speed); // false: not possible at this speed
    Selector selector() const { return m_selector; }
    void engage(int gear); // at once: the car was put on the road at speed

    void control(const GearboxInput& in, float dt);
    int gear() const { return m_gear; } // -1 reverse, 0 neutral, 1..8
    float ratio(int gear) const;        // with final drive, negative for reverse
    float ratio() const { return ratio(m_gear); }
    bool shifting() const { return m_shift != 0; }
    float shiftCut() const { return m_cut; }     // share of the engine torque that is taken away
    float blip() const { return m_blip; }        // speed that the engine shall reach, rad/s
    float clutch() const { return m_capacity; }  // largest torque of the clutch that connects engine and gears now, Nm
    bool converterWorks() const { return m_shift == 0 && m_lock < 1; }
    void converter(float engineSpeed, float inputSpeed, float& pump, float& turbine) const;
    bool refused() const { return m_refused; }   // the last paddle was ignored: speed too high or too low
    int gears() const { return int(m_d.gears.size()); }
    const GearboxData& data() const { return m_d; }
    bool manualNow() const { return m_hold > 0; }

private:
    void change(int gear, const GearboxInput& in);
    GearboxData m_d;
    Selector m_selector = Selector::Park;
    int m_gear = 0, m_shift = 0; // shift: 0 no, 1 up, -1 down
    float m_time = 0, m_since = 10, m_hold = 0, m_lock = 0, m_capacity = 0, m_cut = 0, m_blip = 0, m_length = 0.16f, m_calm = 0, m_lastPedal = 0;
    bool m_refused = false;
};

} // namespace gcs

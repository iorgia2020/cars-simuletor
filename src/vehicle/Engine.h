// Petrol engine with two turbochargers. Air, exhaust gas, turbochargers and wastegate are calculated, so the delay of the
// boost, the torque at every speed and the whistle of the turbochargers follow from the same numbers.
// An electric motor has the same outside: torque and power are its limits, it slows the car down when the pedal is released.
#pragma once
#include "core/Ini.h"
#include "core/Math.h"

namespace gcs {

struct EngineData {
    float displacement = 0.003f; // m3
    float idle = 680, limit = 7200, inertia = 0.2f;
    float torque = 650, power = 375000;
    float air = 268; // Nm per bar in the cylinders
    std::vector<float> fillingRpm, filling;
    float dragConstant = 20, dragPerRpm = 0.0085f;
    bool electric = false;
    float recovery = 0; // electric: Nm against the movement without the pedal
    float boost = 1.7f, turboEnergy = 5600, turbine = 0.011f;
    // From the workshop (garage/CarTuning.cpp)
    int cylinders = 0;        // of another engine; 0: the one from the factory
    float super = 0;          // bar of a mechanical supercharger at high engine speed; it needs no time, but power
    float response = 0;       // of the pedal: 1 as quick as possible, -1 soft
    float mixture = 0;        // share of petrol more or less than usual
    float strain = 0;         // how much hotter it runs under load than from the factory, 0..1
    float launch = 0;         // rpm that are held before the start, 0: as the car has it
    int pops = 0;             // petrol is left for the exhaust: 0 no .. 3 much; from the factory or by the control unit
    float superBoost(float rpm) const { return super * clamp(rpm / (limit * 0.62f), 0.12f, 1.05f); }
    void read(const Ini& ini);
};

class Engine {
public:
    void init(const EngineData& d);
    void reset(bool running);
    void start();  // starter motor
    void stop() { m_running = m_cranking = false; }

    // Once per physics step: throttle pedal 0..1, largest torque and share of it that the electronics allow, reduction of a gear change.
    // blip: the gearbox asks for a higher speed (rad/s) while no gear is engaged, 0: no
    void control(float pedal, float most, float allowed, float shiftCut, float blip, float dt);
    float torque() const { return m_torque; } // at the crankshaft, Nm, now
    float demand() const { return m_demand; } // the same without the reduction of a gear change
    float speed = 0;                          // rad/s, moved by the drive train
    float cold = 0;                           // 1: just started in the morning, idles faster

    bool running() const { return m_running; }
    bool cranking() const { return m_cranking; }
    float rpm() const { return speed * (30 / kPi); }
    float boost() const { return m_pressure - 1; }        // bar in the intake, negative: vacuum
    float turboBoost() const { return m_turboPressure; }  // bar that the turbochargers can give now
    float turboSpeed() const { return std::sqrt(std::max(m_energy / m_d.turboEnergy, 0.0f)); } // 1 at full boost
    float throttle() const { return m_plate; }
    float load() const { return m_load; }                 // 0..1, share of the largest torque
    float wastegate() const { return m_gate; }
    float airFlow() const { return m_airFlow; }           // kg/s
    bool fuelCut() const { return m_cut; }
    float takeBlowOff() { float b = m_blowOff; m_blowOff = 0; return b; } // bar that were let off since the last call
    float fuelUsed = 0;                                   // kg, electric: kWh
    float fullTorque(float rpm) const;                    // the control unit does not allow more
    float drag(float rpm) const { return m_d.dragConstant + m_d.dragPerRpm * rpm; }
    const EngineData& data() const { return m_d; }

private:
    float filling(float rpm) const;
    void motor(float pedal, float most, float allowed, float dt);
    EngineData m_d;
    bool m_running = false, m_cranking = false, m_cut = false, m_awake = false; // m_awake: has reached its idle speed since the start
    float m_crankTime = 0;
    float m_torque = 0, m_demand = 0, m_pressure = 1, m_turboPressure = 0, m_energy = 0, m_gate = 1, m_plate = 0, m_load = 0, m_airFlow = 0;
    float m_idleSum = 0, m_blowOff = 0, m_heat = 700;
};

} // namespace gcs

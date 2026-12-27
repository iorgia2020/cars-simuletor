// Keyboard, mouse, gamepad and steering wheel. The rest of the game asks for actions, never for keys.
#pragma once
#include "core/Ini.h"
#include "core/Math.h"
#include <SDL3/SDL.h>
#include <string>
#include <vector>

namespace gcs {

struct DriverInput {
    float steer = 0;                                 // -1 left .. 1 right
    float throttle = 0, brake = 0, handBrake = 0;    // 0..1
    bool wheel = false;                              // a real steering wheel: nothing is added or limited
    float wheelRange = 7.85f;                        // radians from the middle to the stop of the real steering wheel
    bool digital = true;                             // keys: the game moves pedals and steering wheel smoothly
};

enum class Action : int {
    Throttle, Brake, SteerLeft, SteerRight, HandBrake, ShiftUp, ShiftDown,
    Camera, LookLeft, LookRight, LookBack,
    Lights, HighBeam, IndicatorLeft, IndicatorRight, Hazard, Horn, Wipers,
    Engine, GearMode, Programme, Stability, Park, Reverse, Neutral, Drive,
    Reset, Display, Music, Map, Analysis, Chat, Join, Photo, Use, Interact, Run, Menu, Count
};
constexpr int kActions = int(Action::Count);

enum class InputDevice { Keyboard, Gamepad, Wheel };

struct WheelMap { // which axis of the steering wheel does what; found out in the settings by moving them
    int steer = 0, throttle = 1, brake = 2;
    float steerSign = 1, throttleRest = 1, throttlePressed = -1, brakeRest = 1, brakePressed = -1;
    int button[kActions]; // -1: none
    WheelMap() { for (int& b : button) b = -1; }
};

struct ControlSettings {
    float wheelDegrees = 900;   // full turn of the real steering wheel from stop to stop
    float wheelForce = 0.7f;    // force feedback 0..1
    bool wheelReverse = false;  // some drivers push the other way round
    float padDeadZone = 0.08f;
    float vibration = 0.8f;     // of the gamepad
    float mouseSpeed = 1;
};

class InputManager {
public:
    void init();
    void destroy();
    void load(const Ini& ini);
    void save(Ini& ini) const;

    void begin();                     // before the events of a frame
    void event(const SDL_Event& e);
    void update(float dt);            // after the events

    bool pressed(Action a) const { return m_pressed[int(a)]; } // in this frame
    bool held(Action a) const { return m_value[int(a)] > 0.5f || m_forced[int(a)]; }
    DriverInput driver() const;
    Vec2 walk() const; // on foot: right, forwards, -1..1
    Vec2 look() const { return m_look; } // -1..1 from the right stick and the keys
    InputDevice device() const { return m_device; }
    std::string deviceName() const;

    struct Mouse {
        float x = -1, y = -1, dx = 0, dy = 0, wheel = 0;
        bool left = false, pressed = false, released = false, right = false, moved = false;
    } mouse;
    struct Navigation { // for the menu, with repetition while held
        int x = 0, y = 0;
        bool accept = false, back = false;
        int page = 0;   // Q and E, shoulder buttons: the tab before or behind
        float zoom = 0; // + and -, triggers: while held
    } menu;

    // ---- bindings
    static const char* id(Action a);
    SDL_Scancode key(Action a, int slot) const { return m_key[int(a)][slot]; }
    static std::string keyName(SDL_Scancode k);
    std::string names(Action a) const;                          // keys of an action as text
    static const char* padName(Action a);                       // button of the gamepad, "" when there is none
    void capture(Action a, int slot) { m_capture = a, m_captureSlot = slot, m_capturing = true; } // the next key or wheel button belongs to a
    bool capturing(Action a, int slot) const { return m_capturing && m_capture == a && m_captureSlot == slot; }
    bool capturing() const { return m_capturing; }
    void resetKeys();

    // ---- writing: a name, a code, a message. No key does anything else meanwhile
    void type(const std::string& begin, size_t most); // bytes
    bool typing() const { return m_typing; }
    const std::string& typed() const { return m_typed; }
    enum class Typed { Nothing, Done, Cancelled } typedNow = Typed::Nothing; // in this frame
    void stopTyping(Typed how);

    // ---- steering wheel
    bool haveWheel() const { return m_wheel != nullptr; }
    bool havePad() const { return m_pad != nullptr; }
    std::string wheelName() const { return m_wheel ? SDL_GetJoystickName(m_wheel) : ""; }
    int wheelButton(Action a) const { return m_map.button[int(a)]; }
    bool haveForce() const { return m_haptic != nullptr; }
    enum class Setup { Off, Steer, Throttle, Brake, PaddleUp, PaddleDown };
    void startSetup();
    void stopSetup() { m_setup = Setup::Off; }
    Setup setup() const { return m_setup; }
    float wheelAngle() const { return m_wheelSteer; } // -1..1, shown during the setup
    float wheelThrottle() const { return m_wheelThrottle; }
    float wheelBrake() const { return m_wheelBrake; }

    // What the driver feels. torque: Nm at the steering wheel, low and high: 0..1 vibration
    void feedback(float torque, float low, float high, float dt);

    ControlSettings settings;

    // ---- automated tests
    void setTest(const DriverInput& d) { m_test = d, m_haveTest = true; }
    void clearTest() { m_haveTest = false; }
    void press(Action a) { m_injected[int(a)] = true; }
    void hold(Action a, bool on) { m_forced[int(a)] = on; }

private:
    void openWheel(SDL_JoystickID id);
    void closeWheel();
    std::string wheelSection() const;
    void updateSetup();
    float padAction(int code) const;
    float axis(int a) const { return a >= 0 && m_wheel ? float(SDL_GetJoystickAxis(m_wheel, a)) / 32767.0f : 0.0f; }

    SDL_Scancode m_key[kActions][2] = {};
    float m_value[kActions] = {};
    bool m_pressed[kActions] = {}, m_injected[kActions] = {}, m_forced[kActions] = {}, m_keyEdge[kActions] = {};
    Vec2 m_look;
    InputDevice m_device = InputDevice::Keyboard;
    SDL_Gamepad* m_pad = nullptr;
    SDL_Joystick* m_wheel = nullptr;
    SDL_Haptic* m_haptic = nullptr;
    int m_effect = -1;
    WheelMap m_map;
    Ini m_saved; // also the wheels that are not connected now
    float m_wheelSteer = 0, m_wheelThrottle = 0, m_wheelBrake = 0, m_wheelLast = 0;
    bool m_wheelMoved[3] = {}; // axes that have reported anything: before that they stand at 0
    Setup m_setup = Setup::Off;
    std::vector<float> m_setupStart;
    int m_setupAxis = -1;
    float m_setupPeak = 0;
    Action m_capture = Action::Menu;
    int m_captureSlot = 0;
    bool m_capturing = false, m_typing = false;
    std::string m_typed;
    size_t m_typedMost = 0;
    float m_repeat = 0, m_rumble = 0;
    int m_heldX = 0, m_heldY = 0;
    bool m_haveTest = false;
    DriverInput m_test;
};

} // namespace gcs

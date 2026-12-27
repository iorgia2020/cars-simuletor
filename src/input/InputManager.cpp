#include "input/InputManager.h"
#include "core/Log.h"
#include <cstring>

namespace gcs {

namespace {
constexpr int kAxisUp = 100, kAxisDown = 200; // codes for the two directions of an axis of the gamepad
struct ActionInfo {
    const char* id;
    SDL_Scancode a, b;
    int pad;
    const char* padName;
};
const ActionInfo kInfo[kActions] = {
    {"throttle", SDL_SCANCODE_W, SDL_SCANCODE_UP, kAxisUp + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "RT"},
    {"brake", SDL_SCANCODE_S, SDL_SCANCODE_DOWN, kAxisUp + SDL_GAMEPAD_AXIS_LEFT_TRIGGER, "LT"},
    {"steer_left", SDL_SCANCODE_A, SDL_SCANCODE_LEFT, kAxisDown + SDL_GAMEPAD_AXIS_LEFTX, "Left stick"},
    {"steer_right", SDL_SCANCODE_D, SDL_SCANCODE_RIGHT, kAxisUp + SDL_GAMEPAD_AXIS_LEFTX, "Left stick"},
    {"hand_brake", SDL_SCANCODE_SPACE, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_SOUTH, "A"},
    {"shift_up", SDL_SCANCODE_E, SDL_SCANCODE_PAGEUP, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "RB"},
    {"shift_down", SDL_SCANCODE_Q, SDL_SCANCODE_PAGEDOWN, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "LB"},
    {"camera", SDL_SCANCODE_C, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_NORTH, "Y"},
    {"look_left", SDL_SCANCODE_KP_4, SDL_SCANCODE_UNKNOWN, -1, "Right stick"},
    {"look_right", SDL_SCANCODE_KP_6, SDL_SCANCODE_UNKNOWN, -1, "Right stick"},
    {"look_back", SDL_SCANCODE_B, SDL_SCANCODE_KP_2, SDL_GAMEPAD_BUTTON_EAST, "B"},
    {"lights", SDL_SCANCODE_L, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_DPAD_UP, "D-pad up"},
    {"high_beam", SDL_SCANCODE_K, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_WEST, "X"},
    {"indicator_left", SDL_SCANCODE_Z, SDL_SCANCODE_COMMA, SDL_GAMEPAD_BUTTON_DPAD_LEFT, "D-pad left"},
    {"indicator_right", SDL_SCANCODE_X, SDL_SCANCODE_PERIOD, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "D-pad right"},
    {"hazard", SDL_SCANCODE_J, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN, "D-pad down"},
    {"horn", SDL_SCANCODE_H, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_LEFT_STICK, "Left stick press"},
    {"wipers", SDL_SCANCODE_U, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"engine", SDL_SCANCODE_I, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"gear_mode", SDL_SCANCODE_G, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"programme", SDL_SCANCODE_T, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_RIGHT_STICK, "Right stick press"},
    {"stability", SDL_SCANCODE_O, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"park", SDL_SCANCODE_1, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"reverse", SDL_SCANCODE_2, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"neutral", SDL_SCANCODE_3, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"drive", SDL_SCANCODE_4, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"reset", SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_R, -1, ""},
    {"display", SDL_SCANCODE_TAB, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"music", SDL_SCANCODE_N, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"map", SDL_SCANCODE_M, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"analysis", SDL_SCANCODE_F2, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"chat", SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER, -1, ""},
    {"join", SDL_SCANCODE_F3, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"photo", SDL_SCANCODE_F12, SDL_SCANCODE_UNKNOWN, -1, ""},
    {"use", SDL_SCANCODE_F, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_SOUTH, "A"},
    {"interact", SDL_SCANCODE_Y, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_BACK, "Back"},
    {"run", SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, kAxisUp + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "RT"},
    {"menu", SDL_SCANCODE_ESCAPE, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_START, "Start"},
};
static_assert(std::size(kInfo) == kActions);

float zone(float v, float dead) { // nothing near the middle, the full way after it
    float a = std::fabs(v);
    return a <= dead ? 0 : sign(v) * std::min((a - dead) / (0.98f - dead), 1.0f);
}
} // namespace

const char* InputManager::id(Action a) { return kInfo[int(a)].id; }
const char* InputManager::padName(Action a) { return kInfo[int(a)].padName; }

void InputManager::resetKeys() {
    for (int i = 0; i < kActions; i++) {
        m_key[i][0] = kInfo[i].a;
        m_key[i][1] = kInfo[i].b;
    }
}

void InputManager::init() {
    resetKeys();
    int n = 0;
    if (SDL_JoystickID* ids = SDL_GetJoysticks(&n)) { // devices that are there already
        for (int i = 0; i < n; i++) {
            if (SDL_IsGamepad(ids[i])) {
                if (!m_pad) m_pad = SDL_OpenGamepad(ids[i]);
            } else {
                openWheel(ids[i]);
            }
        }
        SDL_free(ids);
    }
}

void InputManager::destroy() {
    closeWheel();
    if (m_pad) SDL_CloseGamepad(m_pad);
    m_pad = nullptr;
}

std::string InputManager::wheelSection() const {
    if (!m_wheel) return "";
    char guid[40];
    SDL_GUIDToString(SDL_GetJoystickGUID(m_wheel), guid, sizeof guid);
    return std::string("wheel ") + guid;
}

Vec2 InputManager::walk() const {
    const bool* k = SDL_GetKeyboardState(nullptr);
    auto down = [&](Action a) { return m_forced[int(a)] || (m_key[int(a)][0] != SDL_SCANCODE_UNKNOWN && k[m_key[int(a)][0]]) || (m_key[int(a)][1] != SDL_SCANCODE_UNKNOWN && k[m_key[int(a)][1]]); };
    Vec2 v{float(down(Action::SteerRight)) - float(down(Action::SteerLeft)), float(down(Action::Throttle)) - float(down(Action::Brake))};
    if (m_pad) v = v + Vec2{zone(float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767, 0.12f), -zone(float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767, 0.12f)};
    const float l = length(v);
    return l > 1 ? v * (1 / l) : v;
}

void InputManager::openWheel(SDL_JoystickID id) {
    if (m_wheel) return;
    SDL_Joystick* j = SDL_OpenJoystick(id);
    if (!j) return;
    if (SDL_GetNumJoystickAxes(j) < 2) { // neither a steering wheel nor pedals
        SDL_CloseJoystick(j);
        return;
    }
    m_wheel = j;
    m_map = WheelMap();
    if (SDL_GetJoystickVendor(j) == 0x044F) { // Thrustmaster: brake before accelerator
        m_map.throttle = 2;
        m_map.brake = 1;
    }
    m_map.button[int(Action::ShiftUp)] = 4; // the paddles of most wheels
    m_map.button[int(Action::ShiftDown)] = 5;
    std::string s = wheelSection();
    if (m_saved.has(s, "steer")) {
        m_map.steer = m_saved.integer(s, "steer");
        m_map.throttle = m_saved.integer(s, "throttle", 1);
        m_map.brake = m_saved.integer(s, "brake", 2);
        m_map.steerSign = m_saved.number(s, "steer_sign", 1);
        m_map.throttleRest = m_saved.number(s, "throttle_rest", 1);
        m_map.throttlePressed = m_saved.number(s, "throttle_pressed", -1);
        m_map.brakeRest = m_saved.number(s, "brake_rest", 1);
        m_map.brakePressed = m_saved.number(s, "brake_pressed", -1);
        for (int i = 0; i < kActions; i++) m_map.button[i] = m_saved.integer(s, std::string("button_") + kInfo[i].id, -1);
    }
    std::memset(m_wheelMoved, 0, sizeof m_wheelMoved);
    if (SDL_IsJoystickHaptic(j)) m_haptic = SDL_OpenHapticFromJoystick(j);
    if (m_haptic && (SDL_GetHapticFeatures(m_haptic) & SDL_HAPTIC_CONSTANT)) {
        SDL_SetHapticAutocenter(m_haptic, 0); // the tyres of the game centre it, not a spring
        SDL_HapticEffect e{};
        e.type = SDL_HAPTIC_CONSTANT;
        e.constant.direction.type = SDL_HAPTIC_STEERING_AXIS;
        e.constant.length = SDL_HAPTIC_INFINITY;
        m_effect = SDL_CreateHapticEffect(m_haptic, &e);
        if (m_effect >= 0) SDL_RunHapticEffect(m_haptic, m_effect, 1);
    }
    if (m_haptic && m_effect < 0) {
        SDL_CloseHaptic(m_haptic);
        m_haptic = nullptr;
    }
    log::info("steering wheel: %s, %d axes, %d buttons, force feedback %s", SDL_GetJoystickName(j), SDL_GetNumJoystickAxes(j), SDL_GetNumJoystickButtons(j), m_haptic ? "yes" : "no");
}

void InputManager::closeWheel() {
    if (m_haptic) SDL_CloseHaptic(m_haptic);
    if (m_wheel) SDL_CloseJoystick(m_wheel);
    m_haptic = nullptr;
    m_wheel = nullptr;
    m_effect = -1;
    m_setup = Setup::Off;
    if (m_device == InputDevice::Wheel) m_device = InputDevice::Keyboard;
}

void InputManager::load(const Ini& ini) {
    m_saved = ini;
    resetKeys();
    for (int i = 0; i < kActions; i++) {
        std::string name = std::string("key_") + kInfo[i].id;
        if (!ini.has("controls", name)) continue;
        std::vector<float> k = ini.numbers("controls", name);
        for (size_t s = 0; s < 2; s++) m_key[i][s] = s < k.size() && k[s] >= 0 && k[s] < float(SDL_SCANCODE_COUNT) ? SDL_Scancode(int(k[s])) : SDL_SCANCODE_UNKNOWN;
    }
    if (!ini.has("controls", "key_map")) // saved before the map had a key: until then M was the music
        for (int i = 0; i < kActions; i++)
            for (SDL_Scancode& k : m_key[i])
                if (Action(i) != Action::Map && k == SDL_SCANCODE_M) k = Action(i) == Action::Music ? SDL_SCANCODE_N : SDL_SCANCODE_UNKNOWN;
    m_key[int(Action::Menu)][0] = SDL_SCANCODE_ESCAPE; // always reachable
    settings.wheelDegrees = clamp(ini.number("controls", "wheel_degrees", settings.wheelDegrees), 180, 1440);
    settings.wheelForce = clamp(ini.number("controls", "wheel_force", settings.wheelForce), 0, 1);
    settings.wheelReverse = ini.flag("controls", "wheel_reverse", settings.wheelReverse);
    settings.padDeadZone = clamp(ini.number("controls", "pad_dead_zone", settings.padDeadZone), 0, 0.4f);
    settings.vibration = clamp(ini.number("controls", "vibration", settings.vibration), 0, 1);
    settings.mouseSpeed = clamp(ini.number("controls", "mouse_speed", settings.mouseSpeed), 0.2f, 3);
    if (m_wheel) { // read its own section now
        SDL_JoystickID id = SDL_GetJoystickID(m_wheel);
        closeWheel();
        openWheel(id);
    }
}

void InputManager::save(Ini& ini) const {
    for (int i = 0; i < kActions; i++) ini.set("controls", std::string("key_") + kInfo[i].id, std::to_string(int(m_key[i][0])) + " " + std::to_string(int(m_key[i][1])));
    ini.set("controls", "wheel_degrees", settings.wheelDegrees);
    ini.set("controls", "wheel_force", settings.wheelForce);
    ini.set("controls", "wheel_reverse", settings.wheelReverse);
    ini.set("controls", "pad_dead_zone", settings.padDeadZone);
    ini.set("controls", "vibration", settings.vibration);
    ini.set("controls", "mouse_speed", settings.mouseSpeed);
    if (!m_wheel) return;
    std::string s = wheelSection();
    ini.set(s, "name", std::string(SDL_GetJoystickName(m_wheel)));
    ini.set(s, "steer", m_map.steer);
    ini.set(s, "throttle", m_map.throttle);
    ini.set(s, "brake", m_map.brake);
    ini.set(s, "steer_sign", m_map.steerSign);
    ini.set(s, "throttle_rest", m_map.throttleRest);
    ini.set(s, "throttle_pressed", m_map.throttlePressed);
    ini.set(s, "brake_rest", m_map.brakeRest);
    ini.set(s, "brake_pressed", m_map.brakePressed);
    for (int i = 0; i < kActions; i++) ini.set(s, std::string("button_") + kInfo[i].id, m_map.button[i]);
}

void InputManager::begin() {
    std::memset(m_keyEdge, 0, sizeof m_keyEdge);
    menu = Navigation();
    typedNow = Typed::Nothing;
    mouse.dx = mouse.dy = mouse.wheel = 0;
    mouse.pressed = mouse.released = mouse.moved = false;
}

void InputManager::type(const std::string& begin, size_t most) {
    m_typing = true;
    m_typed = begin;
    m_typedMost = most;
    std::memset(m_keyEdge, 0, sizeof m_keyEdge);
    if (SDL_Window* w = SDL_GetKeyboardFocus()) SDL_StartTextInput(w);
}
void InputManager::stopTyping(Typed how) {
    if (!m_typing) return;
    m_typing = false;
    typedNow = how;
    if (SDL_Window* w = SDL_GetKeyboardFocus()) SDL_StopTextInput(w);
}

void InputManager::event(const SDL_Event& e) {
    if (m_typing) {
        auto add = [&](const char* t) {
            for (const char* p = t; p && *p;) { // whole letters, as many as fit
                size_t n = 1;
                while ((uint8_t(p[n]) & 0xC0) == 0x80) n++;
                if (m_typed.size() + n > m_typedMost) break;
                if (uint8_t(*p) >= 32) m_typed.append(p, n);
                p += n;
            }
        };
        if (e.type == SDL_EVENT_TEXT_INPUT) return add(e.text.text);
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) stopTyping(Typed::Cancelled);
        if (e.type == SDL_EVENT_KEY_DOWN) {
            const SDL_Scancode k = e.key.scancode;
            if (k == SDL_SCANCODE_BACKSPACE && !m_typed.empty()) {
                while (m_typed.size() > 1 && (uint8_t(m_typed.back()) & 0xC0) == 0x80) m_typed.pop_back();
                m_typed.pop_back();
            }
            if ((k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) && !e.key.repeat) stopTyping(Typed::Done);
            if (k == SDL_SCANCODE_ESCAPE) stopTyping(Typed::Cancelled);
            if (k == SDL_SCANCODE_V && (e.key.mod & SDL_KMOD_CTRL))
                if (char* t = SDL_GetClipboardText()) add(t), SDL_free(t);
            return;
        }
        if (e.type == SDL_EVENT_KEY_UP) return;
    }
    switch (e.type) {
        case SDL_EVENT_KEY_DOWN: {
            SDL_Scancode k = e.key.scancode;
            if (e.key.repeat) break;
            if (m_capturing) {
                if (k != SDL_SCANCODE_ESCAPE) {
                    for (auto& a : m_key) // a key has one job only
                        for (SDL_Scancode& s : a)
                            if (s == k) s = SDL_SCANCODE_UNKNOWN;
                    if (k != SDL_SCANCODE_DELETE) m_key[int(m_capture)][m_captureSlot] = k;
                }
                m_capturing = false;
                break;
            }
            m_device = InputDevice::Keyboard;
            for (int i = 0; i < kActions; i++)
                if (m_key[i][0] == k || m_key[i][1] == k) m_keyEdge[i] = true;
            if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE) menu.accept = true;
            if (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_BACKSPACE) menu.back = true;
            if (k == SDL_SCANCODE_Q) menu.page = -1;
            if (k == SDL_SCANCODE_E || k == SDL_SCANCODE_TAB) menu.page = 1;
            break;
        }
        case SDL_EVENT_MOUSE_MOTION:
            mouse.dx += e.motion.xrel;
            mouse.dy += e.motion.yrel;
            mouse.x = e.motion.x;
            mouse.y = e.motion.y;
            mouse.moved = true;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            mouse.x = e.button.x;
            mouse.y = e.button.y;
            if (e.button.button == SDL_BUTTON_LEFT) {
                mouse.left = e.button.down;
                (e.button.down ? mouse.pressed : mouse.released) = true;
            }
            if (e.button.button == SDL_BUTTON_RIGHT) mouse.right = e.button.down;
            break;
        case SDL_EVENT_MOUSE_WHEEL: mouse.wheel += e.wheel.y; break;
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!m_pad) {
                m_pad = SDL_OpenGamepad(e.gdevice.which);
                if (m_pad) log::info("gamepad: %s", SDL_GetGamepadName(m_pad));
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (m_pad && SDL_GetGamepadID(m_pad) == e.gdevice.which) {
                SDL_CloseGamepad(m_pad);
                m_pad = nullptr;
                if (m_device == InputDevice::Gamepad) m_device = InputDevice::Keyboard;
            }
            break;
        case SDL_EVENT_JOYSTICK_ADDED:
            if (!SDL_IsGamepad(e.jdevice.which)) openWheel(e.jdevice.which);
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            if (m_wheel && SDL_GetJoystickID(m_wheel) == e.jdevice.which) closeWheel();
            break;
        case SDL_EVENT_JOYSTICK_AXIS_MOTION:
            if (m_wheel && SDL_GetJoystickID(m_wheel) == e.jaxis.which) {
                const int a[3] = {m_map.steer, m_map.throttle, m_map.brake};
                for (int i = 0; i < 3; i++)
                    if (e.jaxis.axis == a[i]) m_wheelMoved[i] = true;
            }
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            if (m_wheel && SDL_GetJoystickID(m_wheel) == e.jbutton.which) {
                int b = e.jbutton.button;
                m_device = InputDevice::Wheel;
                if (m_capturing) {
                    for (int& q : m_map.button)
                        if (q == b) q = -1;
                    m_map.button[int(m_capture)] = b;
                    m_capturing = false;
                } else if (m_setup == Setup::PaddleUp || m_setup == Setup::PaddleDown) {
                    for (int& q : m_map.button)
                        if (q == b) q = -1;
                    m_map.button[int(m_setup == Setup::PaddleUp ? Action::ShiftUp : Action::ShiftDown)] = b;
                    m_setup = m_setup == Setup::PaddleUp ? Setup::PaddleDown : Setup::Off;
                } else {
                    for (int i = 0; i < kActions; i++)
                        if (m_map.button[i] == b) m_keyEdge[i] = true;
                }
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: m_device = InputDevice::Gamepad;
            if (m_pad && SDL_GetGamepadID(m_pad) != e.gbutton.which) { // the player took another one
                if (SDL_Gamepad* p = SDL_OpenGamepad(e.gbutton.which)) {
                    SDL_CloseGamepad(m_pad);
                    m_pad = p;
                }
            }
            for (int i = 0; i < kActions; i++)
                if (kInfo[i].pad == e.gbutton.button) m_keyEdge[i] = true;
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) menu.accept = true;
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) menu.back = true;
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) menu.page = -1;
            if (e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) menu.page = 1;
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: m_capturing = false; break;
        default: break;
    }
}

float InputManager::padAction(int code) const {
    if (!m_pad || code < 0) return 0;
    if (code < kAxisUp) return SDL_GetGamepadButton(m_pad, SDL_GamepadButton(code)) ? 1.0f : 0.0f;
    bool down = code >= kAxisDown;
    auto a = SDL_GamepadAxis(code - (down ? kAxisDown : kAxisUp));
    float v = float(SDL_GetGamepadAxis(m_pad, a)) / 32767.0f;
    bool trigger = a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    v = zone(v, trigger ? 0.03f : settings.padDeadZone);
    return std::max(down ? -v : v, 0.0f);
}

void InputManager::update(float dt) {
    const bool* keys = SDL_GetKeyboardState(nullptr);
    for (int i = 0; i < kActions; i++) {
        bool key = !m_capturing && !m_typing && ((m_key[i][0] && keys[m_key[i][0]]) || (m_key[i][1] && keys[m_key[i][1]]));
        float pad = padAction(kInfo[i].pad);
        bool button = m_wheel && m_map.button[i] >= 0 && SDL_GetJoystickButton(m_wheel, m_map.button[i]);
        m_value[i] = std::max({key ? 1.0f : 0.0f, pad, button ? 1.0f : 0.0f});
        m_pressed[i] = m_keyEdge[i] || m_injected[i];
        m_injected[i] = false;
        if (pad > 0.25f && kInfo[i].pad >= kAxisUp) m_device = InputDevice::Gamepad;
    }
    Vec2 right{};
    if (m_pad) right = {zone(float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_RIGHTX)) / 32767, 0.12f), -zone(float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_RIGHTY)) / 32767, 0.12f)};
    m_look = {clamp(right.x + m_value[int(Action::LookRight)] - m_value[int(Action::LookLeft)], -1, 1), clamp(right.y, -1, 1)};

    if (m_wheel) {
        auto pedal = [&](int a, float rest, float down, bool moved) { return moved && std::fabs(down - rest) > 0.1f ? saturate(((axis(a) - rest) / (down - rest) - 0.02f) / 0.95f) : 0.0f; };
        m_wheelSteer = clamp(axis(m_map.steer) * m_map.steerSign, -1, 1);
        m_wheelThrottle = pedal(m_map.throttle, m_map.throttleRest, m_map.throttlePressed, m_wheelMoved[1]);
        m_wheelBrake = pedal(m_map.brake, m_map.brakeRest, m_map.brakePressed, m_wheelMoved[2]);
        if (std::fabs(m_wheelSteer - m_wheelLast) > 0.02f || m_wheelThrottle > 0.2f || m_wheelBrake > 0.2f) {
            m_device = InputDevice::Wheel;
            m_wheelLast = m_wheelSteer;
        }
        updateSetup();
    }

    // Menu: arrows, D-pad, left stick; repeats while held
    int x = 0, y = 0;
    if (!m_capturing && !m_typing) {
        x = int(keys[SDL_SCANCODE_RIGHT]) - int(keys[SDL_SCANCODE_LEFT]);
        y = int(keys[SDL_SCANCODE_DOWN]) - int(keys[SDL_SCANCODE_UP]);
        if (m_pad) {
            float sx = float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTX)) / 32767, sy = float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767;
            x += int(SDL_GetGamepadButton(m_pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) - int(SDL_GetGamepadButton(m_pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) + (sx > 0.6f) - (sx < -0.6f);
            y += int(SDL_GetGamepadButton(m_pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) - int(SDL_GetGamepadButton(m_pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) + (sy > 0.6f) - (sy < -0.6f);
        }
        if (m_wheel && SDL_GetNumJoystickHats(m_wheel) > 0) {
            Uint8 h = SDL_GetJoystickHat(m_wheel, 0);
            x += ((h & SDL_HAT_RIGHT) != 0) - ((h & SDL_HAT_LEFT) != 0);
            y += ((h & SDL_HAT_DOWN) != 0) - ((h & SDL_HAT_UP) != 0);
        }
        x = std::clamp(x, -1, 1);
        y = std::clamp(y, -1, 1);
    }
    menu.zoom = 0;
    if (!m_capturing && !m_typing) {
        menu.zoom = float(keys[SDL_SCANCODE_EQUALS] || keys[SDL_SCANCODE_KP_PLUS] || keys[SDL_SCANCODE_PAGEUP]) - float(keys[SDL_SCANCODE_MINUS] || keys[SDL_SCANCODE_KP_MINUS] || keys[SDL_SCANCODE_PAGEDOWN]);
        if (m_pad) menu.zoom += float(SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - SDL_GetGamepadAxis(m_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767;
        menu.zoom = clamp(menu.zoom, -1, 1);
    }
    if (x != m_heldX || y != m_heldY) {
        menu.x = x;
        menu.y = y;
        m_repeat = 0.42f;
    } else if (x || y) {
        m_repeat -= dt;
        if (m_repeat <= 0) {
            menu.x = x;
            menu.y = y;
            m_repeat = 0.09f;
        }
    }
    m_heldX = x;
    m_heldY = y;
}

DriverInput InputManager::driver() const {
    if (m_haveTest) return m_test;
    DriverInput d;
    auto v = [&](Action a) { return m_value[int(a)]; };
    d.handBrake = v(Action::HandBrake);
    if (m_device == InputDevice::Wheel) {
        d.wheel = true;
        d.digital = false;
        d.steer = m_wheelSteer;
        d.wheelRange = radians(settings.wheelDegrees * 0.5f);
        d.throttle = std::max(m_wheelThrottle, v(Action::Throttle));
        d.brake = std::max(m_wheelBrake, v(Action::Brake));
        return d;
    }
    d.digital = m_device == InputDevice::Keyboard;
    d.steer = v(Action::SteerRight) - v(Action::SteerLeft);
    d.throttle = v(Action::Throttle);
    d.brake = v(Action::Brake);
    return d;
}

std::string InputManager::deviceName() const {
    if (m_device == InputDevice::Wheel && m_wheel) return SDL_GetJoystickName(m_wheel);
    if (m_device == InputDevice::Gamepad && m_pad) return SDL_GetGamepadName(m_pad);
    return "";
}

std::string InputManager::keyName(SDL_Scancode k) {
    if (k == SDL_SCANCODE_UNKNOWN) return "";
    const char* n = SDL_GetKeyName(SDL_GetKeyFromScancode(k, SDL_KMOD_NONE, false));
    if (!n || !*n || (n[0] & 0x80)) n = SDL_GetScancodeName(k); // letters of the Latin keyboard, also with a Greek layout
    return n ? n : "";
}

std::string InputManager::names(Action a) const {
    std::string s = keyName(m_key[int(a)][0]), t = keyName(m_key[int(a)][1]);
    return t.empty() ? s : (s.empty() ? t : s + " / " + t);
}

// ---------------------------------------------------------------- setting up a steering wheel
void InputManager::startSetup() {
    if (!m_wheel) return;
    m_setup = Setup::Steer;
    m_setupAxis = -1;
    m_setupStart.clear();
}

void InputManager::updateSetup() {
    if (m_setup != Setup::Steer && m_setup != Setup::Throttle && m_setup != Setup::Brake) return;
    int n = SDL_GetNumJoystickAxes(m_wheel);
    if (m_setupStart.empty()) {
        for (int i = 0; i < n; i++) m_setupStart.push_back(axis(i));
        m_setupAxis = -1;
        m_setupPeak = 0;
        return;
    }
    if (m_setupAxis < 0) { // the axis that moves most
        float most = 0.35f;
        for (int i = 0; i < n; i++) {
            if (m_setup != Setup::Steer && i == m_map.steer) continue;
            if (m_setup == Setup::Brake && i == m_map.throttle) continue;
            float d = std::fabs(axis(i) - m_setupStart[size_t(i)]);
            if (d > most) most = d, m_setupAxis = i;
        }
        return;
    }
    float start = m_setupStart[size_t(m_setupAxis)], d = axis(m_setupAxis) - start;
    if (std::fabs(d) > std::fabs(m_setupPeak)) m_setupPeak = d;
    if (std::fabs(d) > std::fabs(m_setupPeak) * 0.35f) return; // wait until it goes back
    float pressed = start + m_setupPeak;
    if (m_setup == Setup::Steer) {
        m_map.steer = m_setupAxis;
        m_map.steerSign = m_setupPeak > 0 ? 1.0f : -1.0f;
        m_wheelMoved[0] = true;
        m_setup = Setup::Throttle;
    } else if (m_setup == Setup::Throttle) {
        m_map.throttle = m_setupAxis;
        m_map.throttleRest = std::fabs(start) > 0.8f ? sign(start) : start;
        m_map.throttlePressed = pressed;
        m_wheelMoved[1] = true;
        m_setup = Setup::Brake;
    } else {
        m_map.brake = m_setupAxis;
        m_map.brakeRest = std::fabs(start) > 0.8f ? sign(start) : start;
        m_map.brakePressed = pressed;
        m_wheelMoved[2] = true;
        m_setup = Setup::PaddleUp;
    }
    m_setupStart.clear();
}

// ---------------------------------------------------------------- what the driver feels
void InputManager::feedback(float torque, float low, float high, float dt) {
    if (m_haptic && m_effect >= 0) {
        float t = clamp(torque / 9.0f * settings.wheelForce, -1, 1) * (settings.wheelReverse ? -1.0f : 1.0f);
        t += low * 0.12f * settings.wheelForce * std::sin(float(SDL_GetTicks() % 100000) * 0.19f); // rough ground
        SDL_HapticEffect e{};
        e.type = SDL_HAPTIC_CONSTANT;
        e.constant.direction.type = SDL_HAPTIC_STEERING_AXIS;
        e.constant.length = SDL_HAPTIC_INFINITY;
        e.constant.level = Sint16(clamp(t, -1, 1) * 32000);
        SDL_UpdateHapticEffect(m_haptic, m_effect, &e);
    }
    m_rumble -= dt;
    if (m_pad && m_rumble <= 0) {
        m_rumble = 0.04f;
        float k = m_device == InputDevice::Gamepad ? settings.vibration : 0;
        SDL_RumbleGamepad(m_pad, Uint16(saturate(low * k) * 65535), Uint16(saturate(high * k) * 65535), 120);
    }
}

} // namespace gcs

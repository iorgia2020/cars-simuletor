#include "ui/CarScreens.h"
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/Menu.h"

namespace gcs {
using namespace look;

namespace {
constexpr float kDialW = 1280, kDialH = 536, kMidW = 1280, kMidH = 466;
const Colour kNight = Colour::hex(0x05070A), kIce = Colour::hex(0xE8F2FF);

std::string clockText(float hour) {
    int m = int(hour * 60) % 1440;
    return format("%d:%02d", m / 60, m % 60);
}
} // namespace

void CarScreens::init(Device& device) {
    m_device = &device;
    setQuality(1080);
}

void CarScreens::setQuality(uint32_t height) {
    float zoom = height > 1800 ? 1.0f : (height > 1200 ? 0.8f : 0.6f);
    if (zoom == m_zoom) return;
    m_zoom = zoom;
    if (m_dial) m_device->release(m_dial);
    if (m_middle) m_device->release(m_middle);
    TextureDesc t;
    t.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    t.use = kRenderTarget;
    t.width = uint32_t(kDialW * zoom);
    t.height = uint32_t(kDialH * zoom);
    t.name = "instruments of the car";
    m_dial = m_device->createTexture(t);
    t.width = uint32_t(kMidW * zoom);
    t.height = uint32_t(kMidH * zoom);
    t.name = "middle screen of the car";
    m_middle = m_device->createTexture(t);
    m_wait = 0;
}

void CarScreens::draw(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info, float dt) {
    const VehiclePhysics& p = car.physics();
    bool on = p.engine().running() || p.engine().cranking();
    m_start = approach(m_start, on ? 1.0f : 0.0f, dt * (on ? 0.8f : 2.0f));
    m_warm = approach(m_warm, on ? 1.0f : 0.0f, dt / (on ? 150.0f : 900.0f));
    float unit = info.miles ? 2.23694f : 3.6f;
    m_speed = damp(m_speed, std::fabs(p.speed()) * unit, 0.05f, dt);
    m_rpm = damp(m_rpm, p.engine().rpm(), 0.03f, dt);
    Vec3 a = p.acceleration();
    m_force = {damp(m_force.x, a.x / 9.81f, 0.08f, dt), damp(m_force.y, a.z / 9.81f, 0.08f, dt)};
    float now = length(m_force), most = length(m_most);
    m_most = now > most ? m_force : m_most * std::exp2(-dt / 4.0f);
    m_torque = damp(m_torque, std::max(p.engine().torque(), 0.0f), 0.08f, dt);
    m_power = damp(m_power, std::max(p.engine().torque(), 0.0f) * p.engine().speed / 735.5f, 0.08f, dt);
    m_boost = damp(m_boost, p.engine().boost(), 0.05f, dt);
    // Consumption over the last minutes
    float used = std::max(p.engine().fuelUsed - m_lastFuel, 0.0f);
    m_lastFuel = p.engine().fuelUsed;
    m_used = m_used * std::exp2(-dt / 90) + used / 0.745f;            // litres
    m_way = m_way * std::exp2(-dt / 90) + std::fabs(p.speed()) * dt; // metres
    m_consumption = m_way > 40 ? std::min(m_used / m_way * 100000, 99.0f) : 0;

    // Pointers of the M3. They swing once when the ignition is switched on
    const float sweep = m_start > 0 && m_start < 1 ? smoothstep(0, 0.45f, m_start) * (1 - smoothstep(0.5f, 0.95f, m_start)) : 0, wide = radians(135), narrow = radians(60);
    auto at = [](float share, float half) { return lerp(-half, half, clamp(share, 0, 1.02f)); };
    m_needle[0] = at(std::max(m_speed / (info.miles ? 180.0f : 300.0f), sweep), wide), m_needle[1] = at(std::max(m_rpm / 9000, sweep), wide);
    m_needle[2] = damp(m_needle[2], at(on ? info.fuel : 0, narrow), 0.25f, dt), m_needle[3] = damp(m_needle[3], at(on ? lerp(30, 95, m_warm) / 150 : 0, narrow), 0.25f, dt);

    m_wait -= dt;
    if (m_wait > 0) return; // thirty pictures per second are enough
    m_wait = std::max(m_wait + 1.0f / 30, 0.0f);
    d.begin(kDialW, kDialH, m_zoom);
    info.classic ? dials(d, car, info) : instruments(d, car, map, info);
    d.end(m_dial);
    d.begin(kMidW, kMidH, m_zoom);
    info.classic ? radio(d, car, map, info) : centre(d, car, map, info);
    d.end(m_middle);
    for (Texture* t : {&m_dial, &m_middle}) m_device->transition(*t, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_device->flushBarriers();
}

void CarScreens::instruments(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info) {
    const float w = kDialW, h = kDialH;
    d.box(0, 0, w, h, kNight);
    if (m_start <= 0) return;
    const VehiclePhysics& p = car.physics();
    static const Colour themes[3] = {Colour::hex(0x3AA0FF), Colour::hex(0xFF6A2B), Colour::hex(0xFF2A2A)};
    Colour theme = themes[info.programme];
    float sweep = m_start < 1 ? smoothstep(0, 0.45f, m_start) * (1 - smoothstep(0.5f, 0.95f, m_start)) : 0; // the scales run once when the car is started

    // Map in the middle, darker towards the scales
    Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
    map.draw(d, 440, 96, 400, 330, car.pose().position, std::atan2(f.x, -f.z), 420, 15, 0.9f * m_start);
    d.box(440, 96, 90, 330, kNight, kNight.fade(0), kNight, kNight.fade(0));
    d.box(750, 96, 90, 330, kNight.fade(0), kNight, kNight.fade(0), kNight);
    d.box(440, 96, 400, 60, kNight, kNight, kNight.fade(0), kNight.fade(0));
    d.box(440, 366, 400, 60, kNight.fade(0), kNight.fade(0), kNight, kNight);

    const float from = radians(-132), to = radians(132), radius = 212, cy = 288;
    auto scale = [&](float cx, float value, float most, float step, float red) {
        d.shadow(cx - 120, cy - 120, 240, 240, theme.fade(0.10f), 120, 120);
        d.ring(cx, cy, radius, 20, from, to, Colour{1, 1, 1, 0.07f});
        d.ring(cx, cy, radius + 14, 2.5f, from, to, Colour{1, 1, 1, 0.30f});
        if (red < most) {
            float a = lerp(from, to, red / most);
            d.ring(cx, cy, radius, 20, a, to, kRed.fade(0.40f));
            d.ring(cx, cy, radius + 14, 3.5f, a, to, kRed);
        }
        float t = std::max(saturate(value / most), sweep), a = lerp(from, to, t);
        bool hot = value > red;
        Colour c = hot ? kRed : theme;
        for (int k = 0; k < 6; k++) d.ring(cx, cy, radius, 20, std::max(from, a - 0.9f * float(6 - k) / 6), a, c.fade(0.16f)); // brighter towards the end
        d.ring(cx, cy, radius, 20, from, a, c.fade(0.35f));
        float x = std::sin(a), y = -std::cos(a);
        d.line(cx + x * (radius - 26), cy + y * (radius - 26), cx + x * (radius + 15), cy + y * (radius + 15), 6, kIce);
        for (float v = 0; v <= most + 0.01f; v += step) {
            float q = lerp(from, to, v / most), sx = std::sin(q), sy = -std::cos(q);
            d.line(cx + sx * (radius + 4), cy + sy * (radius + 4), cx + sx * (radius + 14), cy + sy * (radius + 14), 3, v >= red ? kRed : kIce);
            d.text(Font::Head, 27, cx + sx * (radius - 38), cy + sy * (radius - 38) - 10, format("%.0f", double(v)), v >= red ? kRed : kIce.fade(std::fabs(value - v) < step ? 1.0f : 0.62f), Align::Centre);
        }
    };
    const float lx = 242, rx = w - 242;
    scale(lx, m_speed, info.miles ? 200 : 330, info.miles ? 20 : 30, 1e9f);
    scale(rx, m_rpm / 1000, 8, 1, 7.2f);

    // Speed, gear
    d.digits(Font::Head, 122, lx, cy - 52, format("%.0f", double(m_speed)), kWhite, Align::Centre);
    d.text(Font::Strong, 22, lx, cy + 58, info.miles ? "mph" : "km/h", kSoft, Align::Centre);
    const Gearbox& g = p.gearbox();
    std::string gear = "P", small;
    switch (g.selector()) {
        case Selector::Park: gear = "P"; break;
        case Selector::Reverse: gear = "R"; break;
        case Selector::Neutral: gear = "N"; break;
        case Selector::Drive:
            gear = std::to_string(std::max(g.gear(), 1));
            small = info.automatic && !g.manualNow() ? (info.programme ? "S" : "D") : "M";
            break;
    }
    if (small.empty()) {
        d.text(Font::Head, 128, rx, cy - 54, gear, kWhite, Align::Centre);
    } else {
        d.text(Font::Head, 128, rx + 22, cy - 54, gear, kWhite, Align::Centre);
        d.text(Font::Head, 62, rx - 52, cy - 8, small, theme, Align::Centre);
    }
    static const char* const names[3] = {"COMFORT", "SPORT", "SPORT PLUS"};
    d.text(Font::Strong, 21, rx, cy + 60, names[info.programme], theme, Align::Centre, 1);

    // Shift lights in manual mode
    if (!info.automatic || g.manualNow()) {
        float t = (p.engine().rpm() - 5400) / (7100 - 5400);
        for (int i = 0; i < 8; i++) {
            bool lit = t * 8 > float(i);
            Colour c = i < 4 ? kAmber : (i < 6 ? Colour::hex(0xFF7A18) : kRed);
            if (t > 1.02f && std::fmod(m_rpm * 0.013f, 2.0f) > 1) lit = false;
            d.box(w / 2 - 152 + float(i) * 38, 62, 34, 9, lit ? c : Colour{1, 1, 1, 0.08f}, 4);
        }
    }
    // Upper line
    d.text(Font::Strong, 27, w / 2 - 96, 24, clockText(info.hour), kWhite, Align::Centre);
    d.text(Font::Strong, 27, w / 2 + 96, 24, info.miles ? format("%.0f °F", double(info.temperature * 1.8f + 32)) : format("%.0f °C", double(info.temperature)), kWhite, Align::Centre);
    // Indicators
    auto arrow = [&](float x, float dir, bool on) {
        Colour c = on ? kGreen : Colour{1, 1, 1, 0.05f};
        d.triangle({x + dir * 26, 34}, {x, 14}, {x, 54}, c);
        d.box(dir > 0 ? x - 18 : x, 25, 18, 18, c);
    };
    bool lit = car.indicatorLit();
    arrow(452, -1, lit && car.indicatorSide() != 1);
    arrow(w - 452, 1, lit && car.indicatorSide() != -1);
    // Lamps below
    float x = 470;
    auto lamp = [&](const std::string& s, Colour c, bool on) {
        if (!on) return;
        float tw = d.width(Font::Strong, 20, s);
        d.frame(x, 438, tw + 20, 32, c, 7, 2);
        d.text(Font::Strong, 20, x + 10, 447, s, c);
        x += tw + 30;
    };
    lamp("P", kRed, g.selector() == Selector::Park || p.controls.handBrake > 0.2f);
    lamp("ABS", kAmber, p.absWorks() || !p.controls.abs);
    lamp(info.stability == Stability::Off ? "DSC OFF" : (info.stability == Stability::Dynamic ? "MDM" : "DSC"), kAmber, info.stability != Stability::Full || p.stabilityWorks());
    lamp("LOW", kGreen, car.lowBeam());
    lamp("HIGH", Colour::hex(0x4A90FF), car.highBeam());
    if (p.launching()) d.text(Font::Head, 40, w / 2, 402, "LAUNCH CONTROL", theme, Align::Centre, 1);
    // Lower line: kilometres and fuel
    float unit = info.miles ? 0.621371f : 1;
    const char* length_ = info.miles ? "mi" : "km";
    d.text(Font::Text, 23, w / 2 - 8, 494, format("%.0f %s", car.odometer * double(unit), length_), kSoft, Align::Right);
    d.text(Font::Text, 23, w / 2 + 8, 494, format("TRIP %.1f %s", double(car.trip * unit), length_), kSoft);
    float fx = 60, fw = 170;
    d.box(fx, 508, fw, 7, Colour{1, 1, 1, 0.14f}, 3.5f);
    d.box(fx, 508, fw * info.fuel, 7, info.fuel < 0.12f ? kAmber : kIce, 3.5f);
    d.text(Font::Strong, 18, fx - 26, 503, "E", kSoft);
    d.text(Font::Strong, 18, fx + fw + 14, 503, "F", kSoft);
    d.text(Font::Text, 21, w - 40, 498, info.miles ? format("%.1f mpg", double(m_consumption > 0.1f ? 235.2f / m_consumption : 0)) : format("%.1f l/100 km", double(m_consumption)), kSoft, Align::Right);
    if (m_start < 0.45f) d.box(0, 0, w, h, kNight.fade(1 - m_start / 0.45f));
}

// ------------------------------------------------------------ BMW M3 (E46)
void CarScreens::dials(UiDraw& d, const VehicleSystem& car, const ScreenInfo& info) {
    const float w = kDialW, h = kDialH;
    const Colour face = Colour::hex(0x151517), white = Colour::hex(0xF1EFE9), orange = Colour::hex(0xFF5A12), needle = Colour::hex(0xFF2B12);
    const VehiclePhysics& p = car.physics();
    const bool on = p.engine().running() || p.engine().cranking();
    const float light = car.lowBeam() ? 1.0f : 0.80f; // the scales are lit from behind with the lamps
    // The dials are deep in the model (tools/e46_cabin.py, instruments); this is what is printed on them
    d.box(0, 0, w, h, face);
    d.box(0, 0, 14, 14, needle), d.box(w - 14, 0, 14, 14, Colour::hex(0x2A2A2E)); // colours of the pointers and their caps: these corners are never seen
    auto at = [](float cx, float cy, float a, float r) { return Vec2{cx + std::sin(a) * r, cy - std::cos(a) * r}; };
    auto dial = [&](float cx, float cy, float r, float half, float most, float number, int small, float red, float size, float shown, auto&& label) {
        d.disc(cx, cy, r + 9, Colour::hex(0x1C1C1F));   // slope that carries the marks
        d.disc(cx, cy, r * 0.84f, Colour::hex(0x0D0D0F)); // the bottom
        for (int k = 0; k < 8; k++) { // the edge above keeps the light away
            const float reach = 1.9f - 0.16f * float(k), q = float(k) * r * 0.022f;
            d.ring(cx, cy, r + 9 - q, r * 0.024f, -reach, reach, Colour{0, 0, 0, 0.55f - 0.065f * float(k)});
            d.ring(cx, cy, r * 0.84f - q, r * 0.024f, -reach, reach, Colour{0, 0, 0, 0.60f - 0.07f * float(k)});
        }
        d.ring(cx, cy, r * 0.44f, 1.5f, -kPi, kPi, Colour{1, 1, 1, 0.05f});
        const int marks = int(most / number + 0.5f) * small;
        if (red < most) d.ring(cx, cy, r + 3, r * 0.035f, lerp(-half, half, red / most), half, orange.fade(0.9f));
        for (int i = 0; i <= marks; i++) {
            const float v = most * float(i) / float(marks), a = lerp(-half, half, v / most);
            const bool big = i % small == 0;
            const Vec2 o = at(cx, cy, a, r - 2), q = at(cx, cy, a, r * (big ? 0.87f : 0.93f));
            d.line(o.x, o.y, q.x, q.y, big ? r * 0.028f : r * 0.016f, (v >= red ? orange : white).fade(light));
            if (big)
                if (std::string t = label(v); !t.empty()) {
                    const Vec2 n = at(cx, cy, a, r * 0.68f);
                    d.text(Font::Strong, size, n.x, n.y - size * 0.40f, t, (v >= red ? orange : white).fade(light), Align::Centre);
                }
        }
        const Vec2 tip = at(cx, cy, shown, r * 0.82f), tail = at(cx, cy, shown + kPi, r * 0.14f); // the soft shadow of the pointer
        for (float k : {0.13f, 0.09f, 0.05f}) d.line(tail.x + r * 0.02f, tail.y + r * 0.05f, tip.x + r * 0.02f, tip.y + r * 0.05f, r * k, Colour{0, 0, 0, 0.30f});
        d.shadow(cx - r * 0.13f, cy - r * 0.08f, r * 0.26f, r * 0.26f, Colour{0, 0, 0, 0.6f}, r * 0.13f, r * 0.08f);
    };
    const float wide = radians(135), narrow = radians(60);
    dial(430, 250, 198, wide, info.miles ? 180.0f : 300.0f, 20, 2, 1e9f, 26, m_needle[0], [&](float v) { return int(v + 0.5f) % 40 == 20 && !info.miles ? std::string() : std::to_string(int(v + 0.5f)); });
    d.text(Font::Text, 21, 430, 188, info.miles ? "mph" : "km/h", white.fade(0.8f * light), Align::Centre);
    // The red zone moves with the temperature of the engine, as in the real one
    const float red = lerp(5.5f, 8.0f, smoothstep(0, 1, m_warm * 1.6f));
    dial(850, 250, 198, wide, 9, 1, 5, red, 38, m_needle[1], [](float v) { return std::to_string(int(v + 0.5f)); });
    d.text(Font::Text, 19, 850, 188, "1/min x 1000", white.fade(0.8f * light), Align::Centre);
    d.text(Font::Head, 32, 866, 298, "M", white.fade(light), Align::Centre);
    for (int i = 0; i < 3; i++) d.box(822 + float(i) * 9, 303, 7, 21, i == 0 ? Colour::hex(0x3AA0E8) : (i == 1 ? Colour::hex(0x1C2F7C) : Colour::hex(0xD8202E)));
    dial(118, 285, 84, narrow, 1, 0.5f, 2, 1e9f, 19, m_needle[2], [](float v) { return std::string(v < 0.1f ? "0" : (v > 0.9f ? "1/1" : "1/2")); });
    dial(w - 118, 285, 84, narrow, 150, 50, 2, 130, 19, m_needle[3], [](float v) { return std::to_string(int(v + 0.5f)); });
    d.text(Font::Text, 16, 118, 322, tr("βενζίνη", "fuel"), white.fade(0.7f), Align::Centre);
    d.text(Font::Text, 16, w - 118, 322, tr("λάδι °C", "oil °C"), white.fade(0.7f), Align::Centre);
    if (info.fuel < 0.12f && on) d.disc(118, 346, 6, orange);
    // Displays in the lower part of the dials: orange on black
    if (on) {
        auto lcd = [&](float cx, float y, float lw, const std::string& s) {
            d.box(cx - lw / 2, y, lw, 30, Colour::hex(0x190900), 4);
            d.text(Font::Strong, 22, cx, y + 5, s, orange, Align::Centre);
        };
        const float unit = info.miles ? 0.621371f : 1;
        lcd(430, 370, 130, format("%06.0f", car.odometer * double(unit)));
        lcd(430, 405, 92, format("%.1f", double(car.trip * unit)));
        const Gearbox& g = p.gearbox();
        lcd(850, 388, 62, g.selector() == Selector::Drive ? std::to_string(std::max(g.gear(), 1)) : (g.selector() == Selector::Reverse ? "R" : "N"));
    }
    // Lamps in the middle
    const bool lit = car.indicatorLit();
    auto arrow = [&](float x, float dir, bool shines) {
        const Colour c = shines ? kGreen : Colour{1, 1, 1, 0.05f};
        d.triangle({x + dir * 24, 44}, {x, 26}, {x, 62}, c);
        d.box(dir > 0 ? x - 16 : x, 36, 16, 16, c);
    };
    arrow(612, -1, lit && car.indicatorSide() != 1);
    arrow(668, 1, lit && car.indicatorSide() != -1);
    float y = 372;
    auto lamp = [&](const std::string& s, Colour c, bool shines) {
        if (!shines || !on) return;
        d.frame(640 - 42, y, 84, 28, c, 6, 2);
        d.text(Font::Strong, 18, 640, y + 7, s, c, Align::Centre);
        y += 34;
    };
    lamp("(P)", kRed, p.gearbox().selector() == Selector::Park || p.controls.handBrake > 0.2f);
    lamp("DSC", kAmber, info.stability != Stability::Full || p.stabilityWorks());
    lamp("ABS", kAmber, p.absWorks() || !p.controls.abs);
    if (car.highBeam()) d.disc(640, 90, 9, Colour::hex(0x2E7BFF));
    if (car.lowBeam()) d.disc(640, 116, 6, kGreen);
}

void CarScreens::radio(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info) {
    const float w = kMidW, h = kMidH;
    const Colour orange = Colour::hex(0xFF6A14), dim = orange.fade(0.45f);
    d.box(0, 0, w, h, Colour::hex(0x0C0501));
    if (m_start <= 0) return;
    const VehiclePhysics& p = car.physics();
    if (m_view == 0) { // board computer
        d.text(Font::Head, 150, 60, 50, clockText(info.hour), orange);
        d.text(Font::Head, 92, w - 60, 84, info.miles ? format("%+.0f °F", double(info.temperature * 1.8f + 32)) : format("%+.1f °C", double(info.temperature)), orange, Align::Right);
        d.box(60, 226, w - 120, 4, dim);
        d.text(Font::Strong, 58, 60, 258, format("%.1f l/100", double(m_consumption)), orange);
        d.text(Font::Strong, 58, w - 60, 258, format("%.0f km", double(info.fuel * car.tank() / std::max(m_consumption > 3 ? m_consumption : 11.9f, 5.0f) * 100)), orange, Align::Right);
        d.text(Font::Strong, 48, w / 2, 366, map.street.empty() ? "BMW M3" : map.street, orange, Align::Centre);
    } else { // what the engine does
        auto bar = [&](float y, const std::string& name, float value, float most, const std::string& unit) {
            d.text(Font::Strong, 52, 60, y, name, orange);
            d.text(Font::Strong, 52, w - 60, y, format("%.0f ", double(value)) + unit, orange, Align::Right);
            d.box(60, y + 66, w - 120, 18, dim.fade(0.4f));
            d.box(60, y + 66, (w - 120) * saturate(value / most), 18, orange);
        };
        bar(36, tr("Ισχύς", "Power"), m_power, p.data().engine.power / 735.5f, "PS");
        bar(172, tr("Ροπή", "Torque"), m_torque, p.data().engine.torque, "Nm");
        bar(308, "g", length(m_force) * 100, 120, "%");
    }
}

void CarScreens::centre(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info) {
    const float w = kMidW, h = kMidH;
    d.box(0, 0, w, h, kNight);
    if (m_start <= 0) return;
    static const Colour themes[3] = {Colour::hex(0x3AA0FF), Colour::hex(0xFF6A2B), Colour::hex(0xFF2A2A)};
    Colour theme = themes[info.programme];
    const VehiclePhysics& p = car.physics();
    if (m_view == 0) {
        Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
        map.draw(d, 0, 0, 830, h, car.pose().position, std::atan2(f.x, -f.z), 520, 20);
        d.box(0, h - 84, 830, 84, kNight.fade(0), kNight.fade(0), kNight.fade(0.92f), kNight.fade(0.92f));
        d.text(Font::Strong, 31, 28, h - 58, map.street.empty() ? tr("Δρόμος χωρίς όνομα", "Unnamed road") : map.street, kWhite);
        d.text(Font::Text, 22, 28, h - 24, map.place, kSoft);
        float x = 862, y = 26;
        d.text(Font::Head, 74, x, y, clockText(info.hour), kWhite);
        d.text(Font::Strong, 30, w - 32, y + 8, format("%.0f °C", double(info.temperature)), kWhite, Align::Right);
        y += 88;
        auto line = [&](const std::string& name, const std::string& value) {
            d.box(x, y, w - 32 - x, 1.5f, Colour{1, 1, 1, 0.12f});
            d.text(Font::Text, 22, x, y + 21, name, kSoft);
            d.text(Font::Strong, 26, w - 32, y + 19, value, kWhite, Align::Right);
            y += 58;
        };
        line(tr("Κατανάλωση", "Consumption"), format("%.1f l/100 km", double(m_consumption)));
        line(tr("Διαδρομή", "Trip"), format("%.1f km", double(car.trip)));
        line(tr("Καύσιμο", "Fuel"), format("%.0f l", double(info.fuel * car.tank())));
        line(tr("Υψόμετρο", "Altitude"), format("%.0f m", car.pose().position.y));
        static const char* const winds[2][8] = {{"Β", "ΒΑ", "Α", "ΝΑ", "Ν", "ΝΔ", "Δ", "ΒΔ"}, {"N", "NE", "E", "SE", "S", "SW", "W", "NW"}};
        int k = int(std::floor((std::atan2(f.x, -f.z) + 2 * kPi) / (kPi / 4) + 0.5f)) & 7;
        line(tr("Κατεύθυνση", "Heading"), winds[Language::now][k]);
    } else { // sport displays
        d.text(Font::Strong, 23, 32, 28, tr("ΣΠΟΡ ΕΝΔΕΙΞΕΙΣ", "SPORT DISPLAYS"), theme, Align::Left, 1.2f);
        auto dial = [&](float cx, float value, float most, const std::string& name, const std::string& text, const std::string& unit) {
            float cy = 232, r = 128, from = radians(-130), to = radians(130);
            d.ring(cx, cy, r, 16, from, to, Colour{1, 1, 1, 0.09f});
            d.ring(cx, cy, r, 16, from, lerp(from, to, saturate(value / most)), theme);
            d.digits(Font::Head, 74, cx, cy - 30, text, kWhite, Align::Centre);
            d.text(Font::Strong, 22, cx, cy + 40, unit, kSoft, Align::Centre);
            d.text(Font::Text, 23, cx, cy + 118, name, kSoft, Align::Centre);
        };
        dial(175, m_power, 510, tr("Ισχύς", "Power"), format("%.0f", double(m_power)), "PS");
        dial(480, m_torque, 650, tr("Ροπή", "Torque"), format("%.0f", double(m_torque)), "Nm");
        dial(785, std::max(m_boost, 0.0f), 1.7f, tr("Πίεση turbo", "Boost"), format("%.1f", double(std::max(m_boost, 0.0f))), "bar");
        float cx = 1105, cy = 232, r = 132;
        for (int i = 1; i <= 2; i++) d.ring(cx, cy, r * float(i) / 2, 2, -kPi, kPi, Colour{1, 1, 1, i == 2 ? 0.40f : 0.18f});
        d.line(cx - r, cy, cx + r, cy, 1.5f, Colour{1, 1, 1, 0.16f});
        d.line(cx, cy - r, cx, cy + r, 1.5f, Colour{1, 1, 1, 0.16f});
        float s = r / 1.2f;
        d.ring(cx + m_most.x * s, cy + m_most.y * s, 10, 3, -kPi, kPi, theme.fade(0.8f));
        d.disc(cx + m_force.x * s, cy + m_force.y * s, 12, kWhite);
        d.text(Font::Text, 23, cx, cy + 150, format("%.2f g", double(length(m_force))), kWhite, Align::Centre);
        // Brakes
        float x = 60;
        static const char* const names[2][4] = {{"Φρένο ΕΑ", "Φρένο ΕΔ", "Φρένο ΠΑ", "Φρένο ΠΔ"}, {"Brake FL", "Brake FR", "Brake RL", "Brake RR"}};
        for (int i = 0; i < 4; i++) {
            float t = p.wheel(i).discHeat - 273;
            d.text(Font::Text, 21, x, h - 54, names[Language::now][i], kSoft);
            d.text(Font::Strong, 24, x + 108, h - 56, format("%.0f °C", double(t)), t > 550 ? kRed : (t > 350 ? kAmber : kWhite));
            x += 235;
        }
    }
    if (m_start < 0.45f) d.box(0, 0, w, h, kNight.fade(1 - m_start / 0.45f));
}

} // namespace gcs

#include "ui/CarScreens.h"
#include "core/Files.h"
#include "core/Ini.h"
#include "core/Log.h"
#include <sstream>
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
    m_most_ = std::max(m_boost, m_most_ - dt * 0.05f);
    m_shaft = damp(m_shaft, std::max(p.engine().torque(), 0.0f) * std::fabs(p.gearbox().ratio()) / std::max(p.data().gearbox.final, 1.0f) * p.data().drive[0], 0.08f, dt);
    if ((m_since += dt) > 20.0f / 120) m_since = 0, m_now = (m_now + 1) % 120, m_past[0][m_now] = m_boost, m_past[1][m_now] = p.controls.throttle;
    // Consumption over the last minutes
    float used = std::max(p.engine().fuelUsed - m_lastFuel, 0.0f);
    m_lastFuel = p.engine().fuelUsed;
    m_used = m_used * std::exp2(-dt / 90) + used / 0.745f;            // litres
    m_way = m_way * std::exp2(-dt / 90) + std::fabs(p.speed()) * dt; // metres
    m_consumption = m_way > 40 ? std::min(m_used / m_way * 100000, 99.0f) : 0;

    const DialDesign* g = design(info.car);
    if (g) { // the pointers swing once when the ignition is switched on
        const float sweep = m_start > 0 && m_start < 1 ? smoothstep(0, 0.45f, m_start) * (1 - smoothstep(0.5f, 0.95f, m_start)) : 0;
        const bool fresh = m_needlesOf != info.car;
        m_needlesOf = info.car;
        for (size_t i = 0; i < g->dials.size() && i < 8; i++) {
            const DialDesign::Dial& q = g->dials[i];
            float most = 1;
            float share = reading(q, car, info, most) / most;
            const bool quick = q.kind == DialDesign::Speed || q.kind == DialDesign::Rpm || q.kind == DialDesign::Power;
            if (quick) share = std::max(share, sweep);
            const float a = lerp(-q.half, q.half, clamp(share, 0, 1.02f));
            m_needle[i] = fresh || q.kind == DialDesign::Speed || q.kind == DialDesign::Rpm ? a : damp(m_needle[i], a, quick ? 0.10f : 0.25f, dt);
        }
    }

    m_wait -= dt;
    if (m_wait > 0) return; // thirty pictures per second are enough
    m_wait = std::max(m_wait + 1.0f / 30, 0.0f);
    d.begin(kDialW, kDialH, m_zoom);
    g ? dials(d, car, map, info, *g) : instruments(d, car, map, info);
    d.end(m_dial);
    d.begin(kMidW, kMidH, m_zoom);
    if (m_view == 2 || (m_view == 0 && info.car.starts_with("smart") && !info.song.empty())) stereo(d, info, info.car.starts_with("nissan_skyline") ? 975 : kMidW, 1.0f / 30);
    else if (!g) centre(d, car, map, info);
    else if (info.car.starts_with("nissan_skyline")) meters(d, car, map, info);
    else if (info.car.starts_with("mitsubishi_lancer") || info.car.starts_with("toyota_supra")) gauges(d, car, map, info);
    else radio(d, car, map, info);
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
    scale(lx, m_speed, info.miles ? 260 : 420, info.miles ? 20 : 30, 1e9f);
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

// ------------------------------------------------------------ dials with pointers
const DialDesign* CarScreens::design(const std::string& car) {
    if (m_designs.empty()) {
        Ini ini;
        if (!ini.load(files::data("cars/dials.ini"))) fatal("data/cars/dials.ini is missing. Unpack the whole folder of the game again.");
        std::istringstream list(ini.text("cars", "list"));
        for (std::string id; list >> id;) {
            DialDesign g;
            for (int i = 0; i < ini.integer(id, "dials"); i++) {
                std::vector<float> v = ini.numbers(id, "dial" + std::to_string(i));
                v.resize(11);
                g.dials.push_back({DialDesign::Kind(int(v[0])), v[1], v[2], v[3], radians(v[4]), v[5], v[6], v[7], v[8], v[9], v[10] > 0});
            }
            auto colour = [&](const char* name, const char* otherwise) { return Colour::hex(uint32_t(std::strtoul(ini.text(id, name, otherwise).c_str(), nullptr, 16))); };
            g.text = colour("text", "F1EFE9"), g.red = colour("red", "FF5A12"), g.needle = colour("needle", "FF2B12"), g.lcd = colour("lcd", "FF5A12"), g.slope = colour("slope", "1C1C1F"), g.floor = colour("floor", "0D0D0F");
            g.odo = ini.numbers(id, "odo"), g.trip = ini.numbers(id, "trip"), g.gear = ini.numbers(id, "gear"), g.fuelBar = ini.numbers(id, "fuel_bar"), g.speedText = ini.numbers(id, "speed_text");
            g.arrows = ini.numbers(id, "arrows"), g.lamps = ini.numbers(id, "lamps"), g.logoAt = ini.numbers(id, "logo_at");
            g.logo = ini.text(id, "logo");
            g.flat = ini.integer(id, "flat") != 0, g.warm = ini.integer(id, "warm") != 0;
            m_designs[id] = g;
        }
        m_designs[""]; // looked at
    }
    const auto it = m_designs.find(car);
    return car.empty() || it == m_designs.end() ? nullptr : &it->second;
}

float CarScreens::reading(const DialDesign::Dial& q, const VehicleSystem& car, const ScreenInfo& info, float& most) const {
    const VehiclePhysics& p = car.physics();
    const bool on = p.engine().running() || p.engine().cranking();
    most = q.most;
    switch (q.kind) {
        case DialDesign::Speed:
            if (info.miles) most = std::ceil(q.most * 0.6214f / 20) * 20;
            return m_speed;
        case DialDesign::Rpm: return m_rpm / 1000;
        case DialDesign::Fuel: return on ? info.fuel : 0;
        case DialDesign::Temperature: return on ? lerp(20, 90, saturate(m_warm * 2.2f)) + 45 * car.heat : 0;
        case DialDesign::Oil: return on ? lerp(30, 95, m_warm) : 0;
        case DialDesign::Volt: return p.engine().running() ? 14.1f : (on ? 10.5f : 0);
        case DialDesign::Clock: return std::fmod(info.hour / 12 + 0.5f, 1.0f) * q.most; // twelve o'clock is above
        case DialDesign::Power: return on ? 100 * saturate(m_power / std::max(p.data().engine.power / 735.5f, 1.0f)) : 0;
    }
    return 0;
}

void CarScreens::dials(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info, const DialDesign& g) {
    const float w = kDialW, h = kDialH;
    const Colour white = g.text;
    const VehiclePhysics& p = car.physics();
    const bool on = p.engine().running() || p.engine().cranking();
    const float light = car.lowBeam() || g.flat ? 1.0f : 0.80f; // the scales are lit from behind with the lamps
    // The dials are deep in the model (tools/e46_cabin.py, dial_set); this is what is printed on them
    d.box(0, 0, w, h, g.flat ? g.floor : Colour::hex(0x151517));
    if (g.flat && !on) return;
    if (g.flat) { // displays: the map stands beside the numbers
        const Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
        if (g.dials.empty()) map.draw(d, 330, 0, 510, h, car.pose().position, std::atan2(f.x, -f.z), 420, 16);
    }
    d.box(0, 0, 14, 14, g.needle), d.box(w - 14, 0, 14, 14, Colour::hex(0x2A2A2E)); // colours of the pointers and their caps: these corners are never seen
    auto at = [](float cx, float cy, float a, float r) { return Vec2{cx + std::sin(a) * r, cy - std::cos(a) * r}; };
    for (size_t i = 0; i < g.dials.size(); i++) {
        const DialDesign::Dial& q = g.dials[i];
        const float cx = q.x, cy = q.y, r = q.r, half = q.half, shown = i < 8 ? m_needle[i] : 0;
        float most = 1;
        const float now = reading(q, car, info, most);
        (void)now;
        float red = 1e9f;
        if (q.kind == DialDesign::Rpm) {
            red = std::floor(p.data().engine.limit / 1000 * 2 + 0.2f) / 2 - 0.5f;
            if (g.warm) red = lerp(5.5f, 8.0f, smoothstep(0, 1, m_warm * 1.6f)); // moves with the temperature of the engine, as in the real one
        }
        if (q.kind == DialDesign::Oil) red = 130;
        if (q.kind == DialDesign::Temperature) red = 110;
        if (q.kind == DialDesign::Power) red = 80; // the last fifth
        d.disc(cx, cy, r + 9, g.slope);     // slope that carries the marks
        d.disc(cx, cy, r * 0.84f, g.floor); // the bottom
        if (!g.flat)
            for (int k = 0; k < 8; k++) { // the edge above keeps the light away
                const float reach = 1.9f - 0.16f * float(k), v = float(k) * r * 0.022f;
                d.ring(cx, cy, r + 9 - v, r * 0.024f, -reach, reach, Colour{0, 0, 0, 0.55f - 0.065f * float(k)});
                d.ring(cx, cy, r * 0.84f - v, r * 0.024f, -reach, reach, Colour{0, 0, 0, 0.60f - 0.07f * float(k)});
            }
        d.ring(cx, cy, r * 0.44f, 1.5f, -kPi, kPi, Colour{1, 1, 1, 0.05f});
        const int small = int(q.small), marks = int(most / q.step + 0.5f) * small;
        if (red < most) d.ring(cx, cy, r + 3, r * 0.035f, lerp(-half, half, red / most), half, g.red.fade(0.9f));
        for (int k = 0; k <= marks; k++) {
            const float v = most * float(k) / float(marks), a = lerp(-half, half, v / most);
            const bool big = k % small == 0;
            const Vec2 o = at(cx, cy, a, r - 2), e = at(cx, cy, a, r * (big ? 0.87f : 0.93f));
            const Colour c = (v >= red - 0.001f ? g.red : white).fade(light);
            d.line(o.x, o.y, e.x, e.y, big ? r * 0.028f : r * 0.016f, c);
            const float every = info.miles && q.kind == DialDesign::Speed ? 20 : q.every;
            if (!big || std::fabs(v / every - std::round(v / every)) > 0.01f) continue;
            std::string t = std::to_string(int(v + 0.5f));
            if (q.kind == DialDesign::Fuel) t = v < 0.1f ? "0" : (v > 0.9f ? "1/1" : "1/2");
            if (q.kind == DialDesign::Clock) {
                if (k == marks) continue; // six o'clock is there already
                t = std::to_string((int(v + 0.5f) + 5) % 12 + 1);
            }
            const Vec2 n = at(cx, cy, a, r * 0.68f);
            d.text(Font::Strong, q.size, n.x, n.y - q.size * 0.40f, t, c, Align::Centre);
        }
        std::string name;
        switch (q.kind) {
            case DialDesign::Speed: name = info.miles ? "mph" : "km/h"; break;
            case DialDesign::Rpm: name = r > 100 ? "1/min x 1000" : "x1000"; break;
            case DialDesign::Fuel: name = p.data().engine.electric ? tr("μπαταρία", "battery") : tr("βενζίνη", "fuel"); break;
            case DialDesign::Temperature: name = tr("νερό °C", "water °C"); break;
            case DialDesign::Oil: name = tr("λάδι °C", "oil °C"); break;
            case DialDesign::Volt: name = "VOLT"; break;
            case DialDesign::Power: name = tr("ισχύς %", "power %"); break;
            case DialDesign::Clock: { // the minutes are drawn, the pointer of the model shows the hours
                const Vec2 e = at(cx, cy, std::fmod(info.hour, 1.0f) * 2 * kPi, r * 0.86f);
                d.line(cx, cy, e.x, e.y, r * 0.035f, white);
                break;
            }
        }
        if (r > 140) d.text(Font::Text, 20, cx, cy - r * 0.32f, name, white.fade(0.8f * light), Align::Centre);
        else d.text(Font::Text, std::max(r * 0.19f, 12.0f), cx, cy + r * 0.42f, name, white.fade(0.7f), Align::Centre);
        if (q.kind == DialDesign::Fuel && info.fuel < 0.12f && on) d.disc(cx, cy + r * 0.74f, std::max(r * 0.07f, 5.0f), kAmber);
        const Vec2 tip = at(cx, cy, shown, r * (g.flat ? 0.88f : 0.82f)), tail = at(cx, cy, shown + kPi, r * 0.14f);
        if (g.flat) { // drawn: this car has a display
            d.line(tail.x, tail.y, tip.x, tip.y, r * 0.030f, g.needle);
            d.disc(cx, cy, r * 0.11f, Colour::hex(0x2A2A2E));
            continue;
        }
        for (float k : {0.13f, 0.09f, 0.05f}) d.line(tail.x + r * 0.02f, tail.y + r * 0.05f, tip.x + r * 0.02f, tip.y + r * 0.05f, r * k, Colour{0, 0, 0, 0.30f}); // the soft shadow of the pointer
        d.shadow(cx - r * 0.13f, cy - r * 0.08f, r * 0.26f, r * 0.26f, Colour{0, 0, 0, 0.6f}, r * 0.13f, r * 0.08f);
    }
    if (g.logoAt.size() == 2) {
        const float x = g.logoAt[0], y = g.logoAt[1];
        if (g.logo == "M") {
            d.text(Font::Head, 32, x + 16, y - 15, "M", white.fade(light), Align::Centre);
            for (int i = 0; i < 3; i++) d.box(x - 28 + float(i) * 9, y - 10, 7, 21, i == 0 ? Colour::hex(0x3AA0E8) : (i == 1 ? Colour::hex(0x1C2F7C) : Colour::hex(0xD8202E)));
        } else d.text(Font::Head, 30, x, y - 14, g.logo, g.red, Align::Centre);
    }
    if (on) { // displays: numbers in the colour of the car
        auto lcd = [&](const std::vector<float>& a, const std::string& s) {
            if (a.size() < 3) return;
            if (!g.flat) d.box(a[0] - a[2] / 2, a[1], a[2], 30, mix(Colour::hex(0x000000), g.lcd, 0.08f), 4);
            d.text(Font::Strong, 22, a[0], a[1] + 5, s, g.lcd, Align::Centre);
        };
        const float unit = info.miles ? 0.621371f : 1;
        lcd(g.odo, format(g.flat ? "%.0f %s" : "%06.0f", car.odometer * double(unit), info.miles ? "mi" : "km"));
        lcd(g.trip, format(g.flat ? "TRIP %.1f" : "%.1f", double(car.trip * unit)));
        const Gearbox& b = p.gearbox();
        std::string gear = "P";
        if (b.selector() == Selector::Reverse) gear = "R";
        if (b.selector() == Selector::Neutral) gear = "N";
        if (b.selector() == Selector::Drive) gear = p.data().engine.electric ? "D" : std::to_string(std::max(b.gear(), 1));
        if (g.gear.size() == 3 && g.gear[2] > 65) d.text(Font::Head, 54, g.gear[0], g.gear[1] - 12, gear, g.lcd, Align::Centre);
        else lcd(g.gear, gear);
        if (g.speedText.size() == 3) {
            const float size = g.speedText[2] * 0.62f;
            d.digits(Font::Head, size, g.speedText[0], g.speedText[1] - size * 0.45f, format("%.0f", double(m_speed)), white, Align::Centre);
            d.text(Font::Text, 24, g.speedText[0], g.speedText[1] + size * 0.48f, info.miles ? "mph" : "km/h", white.fade(0.6f), Align::Centre);
        }
        if (g.fuelBar.size() == 3) {
            const float x = g.fuelBar[0] - g.fuelBar[2] / 2, y = g.fuelBar[1], lw = g.fuelBar[2];
            const bool low = info.fuel < 0.12f;
            d.frame(x, y, lw, 16, g.lcd.fade(0.55f), 4, 2);
            d.box(x + 4, y + 4, (lw - 8) * saturate(info.fuel), 8, low ? kAmber : (p.data().engine.electric ? kGreen : g.lcd), 2);
            d.text(Font::Strong, 15, x + lw / 2, y - 18, p.data().engine.electric ? format("%.0f %%", double(info.fuel * 100)) : tr("ΒΕΝΖΙΝΗ", "FUEL"), g.lcd.fade(0.8f), Align::Centre);
        }
    }
    // Lamps
    const bool lit = car.indicatorLit();
    auto arrow = [&](float x, float y, float dir, bool shines) {
        const Colour c = shines ? kGreen : Colour{1, 1, 1, 0.05f};
        d.triangle({x + dir * 24, y}, {x, y - 18}, {x, y + 18}, c);
        d.box(dir > 0 ? x - 16 : x, y - 8, 16, 16, c);
    };
    if (g.arrows.size() >= 3) {
        arrow(g.arrows[0], g.arrows[2], -1, lit && car.indicatorSide() != 1);
        arrow(g.arrows[1], g.arrows[2], 1, lit && car.indicatorSide() != -1);
        const bool own = g.arrows.size() == 5;
        const float x = own ? g.arrows[3] : (g.arrows[0] + g.arrows[1]) / 2, by = own ? g.arrows[4] : g.arrows[2] + 34;
        if (car.highBeam()) d.disc(x - 11, by, 7, Colour::hex(0x2E7BFF));
        if (car.lowBeam()) d.disc(x + 11, by, 6, kGreen);
    }
    if (g.lamps.size() != 2) return;
    float y = g.lamps[1];
    auto lamp = [&](const std::string& s, Colour c, bool shines) {
        if (!shines || !on) return;
        d.frame(g.lamps[0] - 38, y, 76, 26, c, 6, 2);
        d.text(Font::Strong, 17, g.lamps[0], y + 6, s, c, Align::Centre);
        y += 31;
    };
    lamp("(P)", kRed, p.gearbox().selector() == Selector::Park || p.controls.handBrake > 0.2f);
    lamp(info.car.starts_with("bmw") || info.car.starts_with("mini") ? "DSC" : "ESP", kAmber, info.stability != Stability::Full || p.stabilityWorks());
    lamp("ABS", kAmber, p.absWorks() || !p.controls.abs);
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
        d.text(Font::Strong, 48, w / 2, 366, map.street.empty() ? (info.car.starts_with("smart") ? "smart BRABUS" : "BMW M3") : map.street, orange, Align::Centre);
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

void CarScreens::stereo(UiDraw& d, const ScreenInfo& info, float w, float dt) {
    const float h = kMidH;
    d.box(0, 0, kMidW, h, Colour::hex(0x04060C));
    if (m_start <= 0 && info.song.empty()) return; // the radio plays without the engine too
    const Colour low = Colour::hex(0x22D3FF), high = Colour::hex(0xFF2FB2), white = Colour::hex(0xF2F6FF);
    const bool plays = !info.song.empty();
    d.text(Font::Strong, 34, 34, 26, plays ? format("CD  %02d / 06", info.number + 1) : "CD", low);
    d.text(Font::Strong, 34, w - 34, 26, clockText(info.hour), white, Align::Right);
    const std::string name = plays ? info.song : tr("Πάτα N για μουσική", "Press N for music");
    float size = 74;
    while (size > 40 && d.width(Font::Head, size, name) > w - 68) size -= 2;
    d.text(Font::Head, size, w / 2, 92, name, white, Align::Centre);
    // Bars: eight bands of the music, with values between them
    const int n = 24;
    const float left = 34, step = (w - 68) / float(n), floor_ = h - 26, tall = 214;
    for (int i = 0; i < n; i++) {
        const float at = float(i) * 7 / float(n - 1);
        const int k = std::min(int(at), 6);
        const float wave = 0.80f + 0.20f * std::sin(float(i) * 2.4f + info.beat * 5), v = plays ? saturate(lerp(info.bands[k], info.bands[k + 1], at - float(k)) * wave) : 0;
        m_bar[i] = v > m_bar[i] ? lerp(m_bar[i], v, 0.7f) : std::max(m_bar[i] - dt * 2.2f, v);
        m_peak[i] = m_bar[i] > m_peak[i] ? m_bar[i] : std::max(m_peak[i] - dt * 0.55f, 0.0f);
        const float x = left + float(i) * step + 4;
        for (int q = 0; q < 14; q++) {
            const float y = floor_ - float(q + 1) * tall / 14, share = float(q) / 13;
            const bool lit = float(q) + 0.5f < m_bar[i] * 14, top = int(m_peak[i] * 13.9f) == q && m_peak[i] > 0.04f;
            const Colour c = mix(low, high, share);
            d.box(x, y, step - 8, tall / 14 - 4, lit ? c : (top ? white : c.fade(0.10f)), 2);
        }
    }
    if (m_start < 0.45f && !plays) d.box(0, 0, w, h, Colour::hex(0x04060C).fade(1 - m_start / 0.45f));
}

// The display on the dashboard of the Skyline GT-R: what turbochargers, oil, cooling water and the drive of the front wheels do. It uses the left 975 of the 1280 columns
// Three round gauges below the radio: boost, oil, battery
void CarScreens::gauges(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info) {
    const float w = kMidW, h = kMidH;
    const Colour black = Colour::hex(0x050506), white = Colour::hex(0xF4F2EE), red = Colour::hex(0xFF2A14), rim = Colour::hex(0x8E949C);
    d.box(0, 0, w, h, black);
    if (m_start <= 0) return;
    if (m_view == 1) { // the way
        const Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
        map.draw(d, 0, 0, w, h, car.pose().position, std::atan2(f.x, -f.z), 480, 22);
        d.box(0, h - 76, w, 76, black.fade(0.85f));
        d.text(Font::Strong, 40, 26, h - 58, map.street.empty() ? tr("Δρόμος χωρίς όνομα", "Unnamed road") : map.street, white);
        d.text(Font::Strong, 40, w - 26, h - 58, clockText(info.hour), red, Align::Right);
        return;
    }
    const VehiclePhysics& p = car.physics();
    const bool on = p.engine().running();
    const float oil = lerp(30, 95, m_warm) + 40 * car.heat, sweep = m_start < 1 ? smoothstep(0, 0.45f, m_start) * (1 - smoothstep(0.5f, 0.95f, m_start)) : 0;
    struct Gauge { float x, from, to, value, warn; int steps, small; const char *name, *unit; float scale; };
    const Gauge list[3] = {{216, -1, 2, m_boost, 1.6f, 3, 5, "BOOST", "x100 kPa", 1}, {640, 50, 150, oil, 130, 4, 5, "OIL TEMP", "°C", 1}, {1064, 8, 18, on ? 14.1f : 12.3f, 16, 5, 2, "VOLT", "V", 1}};
    for (const Gauge& g : list) {
        const float cy = 233, r = 186, a0 = radians(-128), a1 = radians(128);
        auto at = [&](float v) { return lerp(a0, a1, saturate((v - g.from) / (g.to - g.from))); };
        d.ring(g.x, cy, 216, 12, 0, radians(360), rim); // metal ring
        d.ring(g.x, cy, 219, 3, 0, radians(360), white.fade(0.8f));
        d.ring(g.x, cy, 204, 5, 0, radians(360), Colour::hex(0x202226));
        d.ring(g.x, cy, r, 5, a0, a1, white.fade(0.75f));
        d.ring(g.x, cy, r, 11, at(g.warn), a1, red);
        for (int i = 0; i <= g.steps * g.small; i++) {
            const bool big = i % g.small == 0;
            const float v = g.from + (g.to - g.from) * float(i) / float(g.steps * g.small), a = at(v), x = std::sin(a), y = -std::cos(a), in = big ? 32.0f : 18.0f;
            d.line(g.x + x * (r - in), cy + y * (r - in), g.x + x * r, cy + y * r, big ? 7.0f : 3.5f, v >= g.warn - 0.001f ? red : white);
            if (big) d.text(Font::Strong, 40, g.x + x * (r - 62), cy + y * (r - 60) - 20, format("%.0f", double(v)), white, Align::Centre);
        }
        d.text(Font::Strong, 30, g.x, cy + 74, g.name, white, Align::Centre, 1);
        d.text(Font::Strong, 24, g.x, cy + 108, g.unit, white.fade(0.7f), Align::Centre);
        const float a = lerp(at(g.value), a1, sweep), x = std::sin(a), y = -std::cos(a);
        d.line(g.x - x * 34, cy - y * 34, g.x + x * (r - 14), cy + y * (r - 14), 15, red.fade(0.25f));
        d.line(g.x - x * 34, cy - y * 34, g.x + x * (r - 14), cy + y * (r - 14), 8, red);
        d.disc(g.x, cy, 27, Colour::hex(0x15161A));
        d.disc(g.x, cy, 20, Colour::hex(0x2A2C32));
    }
    d.text(Font::Strong, 34, 428, 20, clockText(info.hour), red, Align::Centre);
    if (m_start < 0.45f) d.box(0, 0, w, h, black.fade(1 - m_start / 0.45f));
}

void CarScreens::meters(UiDraw& d, const VehicleSystem& car, MapView& map, const ScreenInfo& info) {
    const float w = 975, h = kMidH;
    d.box(0, 0, kMidW, h, Colour::hex(0x02050C));
    if (m_start <= 0) return;
    const VehiclePhysics& p = car.physics();
    const Colour line = Colour::hex(0x5C88C8), white = Colour::hex(0xEAF2FF), green = Colour::hex(0x3CE08A), amber = Colour::hex(0xFFB030);
    if (m_view == 1) { // the way
        const Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
        map.draw(d, 0, 0, w, h, car.pose().position, std::atan2(f.x, -f.z), 480, 22);
        d.box(0, h - 76, w, 76, Colour::hex(0x02050C).fade(0.85f));
        d.text(Font::Strong, 40, 26, h - 58, map.street.empty() ? tr("Δρόμος χωρίς όνομα", "Unnamed road") : map.street, white);
        d.text(Font::Strong, 40, w - 26, h - 58, clockText(info.hour), amber, Align::Right);
        return;
    }
    d.box(0, 0, w, 54, Colour::hex(0x0C1E3E));
    d.text(Font::Strong, 34, 24, 10, "GT-R", Colour::hex(0xFF3A30));
    d.text(Font::Strong, 32, w - 24, 11, clockText(info.hour), white, Align::Right);
    d.text(Font::Strong, 30, w / 2, 12, tr("ΠΙΕΣΗ TURBO", "BOOST METER"), white, Align::Centre, 1.5f);
    // Boost: round scale from -1 to 2 bar
    const float cx = 208, cy = 226, r = 146, from = radians(-130), to = radians(130);
    auto at = [&](float bar) { return lerp(from, to, saturate((bar + 1) / 3)); };
    d.ring(cx, cy, r, 6, from, to, line.fade(0.7f));
    d.ring(cx, cy, r, 6, at(1.6f), to, kRed);
    d.ring(cx, cy, r - 16, 22, at(0), std::max(at(m_boost), at(0) + 0.001f), m_boost > 1.6f ? kRed : green);
    if (m_boost < 0) d.ring(cx, cy, r - 16, 22, at(m_boost), at(0), line.fade(0.6f));
    for (int i = -2; i <= 4; i++) {
        const float v = float(i) * 0.5f, a = at(v), x = std::sin(a), y = -std::cos(a);
        d.line(cx + x * (r - 2), cy + y * (r - 2), cx + x * (r + 10), cy + y * (r + 10), 4, white);
        if (i % 2 == 0) d.text(Font::Strong, 27, cx + x * (r + 30), cy + y * (r + 28) - 11, format("%.0f", double(v)), white, Align::Centre);
    }
    { // pointer to the highest
        const float a = at(m_most_), x = std::sin(a), y = -std::cos(a);
        d.line(cx + x * (r - 32), cy + y * (r - 32), cx + x * (r + 4), cy + y * (r + 4), 5, amber);
    }
    d.digits(Font::Head, 70, cx, cy - 26, format("%.2f", double(m_boost)), white, Align::Centre);
    d.text(Font::Strong, 27, cx, cy + 48, "bar", line, Align::Centre);
    // The other values
    const float oil = lerp(30, 95, m_warm), water = lerp(20, 88, saturate(m_warm * 2.2f)) + 45 * car.heat, peak = std::max(p.data().engine.power, 1.0f);
    struct Row { std::string name; float value, most, warn; const char* unit; };
    const Row rows[5] = {{tr("ΜΠΡΟΣΤΑ", "FRONT"), m_shaft, 500, 1e9f, "Nm"}, {tr("ΛΑΔΙ", "OIL"), oil, 150, 130, "°C"}, {tr("ΝΕΡΟ", "WATER"), water, 130, 110, "°C"}, {tr("ΓΚΑΖΙ", "THROTTLE"), p.controls.throttle * 100, 100, 1e9f, "%"},
                         {tr("ΜΠΕΚ", "INJECTOR"), 6 * float(p.engine().running()) + 82 * saturate(m_power * 735.5f / peak), 100, 92, "%"}};
    for (int i = 0; i < 5; i++) {
        const Row& q = rows[i];
        const float y = 72 + float(i) * 52, x = 428, wide = 340;
        d.text(Font::Strong, 28, x - 8, y + 4, q.name, line);
        d.box(x + 150, y + 6, wide - 150 + 130, 24, line.fade(0.18f), 2);
        d.box(x + 150, y + 6, (wide - 150 + 130) * saturate(q.value / q.most), 24, q.value > q.warn ? kRed : (i == 0 ? amber : green), 2);
        d.text(Font::Strong, 28, w - 24, y + 4, format("%.0f %s", double(q.value), q.unit), white, Align::Right);
    }
    // The last twenty seconds
    const float gx = 420, gy = 344, gw = w - 24 - gx, gh = 104;
    d.frame(gx, gy, gw, gh, line.fade(0.6f), 2, 2);
    for (int k = 1; k < 4; k++) d.box(gx + gw * float(k) / 4, gy, 1.5f, gh, line.fade(0.25f));
    for (int k = 0; k < 2; k++) {
        const Colour c = k ? amber : green;
        for (int i = 1; i < 120; i++) {
            const float a = m_past[k][(m_now + i) % 120], b = m_past[k][(m_now + i + 1) % 120], s = k ? 1.0f : 1 / 1.8f;
            d.line(gx + gw * float(i - 1) / 119, gy + gh - 4 - (gh - 8) * saturate(a * s), gx + gw * float(i) / 119, gy + gh - 4 - (gh - 8) * saturate(b * s), 3, c);
        }
    }
    d.text(Font::Text, 24, 24, 414, tr("πράσινο: πίεση, κίτρινο: γκάζι", "green: boost, yellow: throttle"), line);
    if (m_start < 0.45f) d.box(0, 0, w, h, Colour::hex(0x02050C).fade(1 - m_start / 0.45f));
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

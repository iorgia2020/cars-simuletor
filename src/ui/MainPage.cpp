// The main page with its tabs and tiles, the map page and the collection of cars
#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include "vehicle/CarRenderer.h"

namespace gcs {
using namespace look;

namespace {
enum class Icon { Drive, People, Work, Map, Pin, Road, Clock, Garage, Car, Rim, Grid, Coin, Screen, Speaker, Pad, Gauge, Camera, Sliders, Info, Power, Star, Book };

// Drawn with lines, so that they are sharp at every size. r: half of the size
void icon(UiDraw& d, Icon k, float x, float y, float r, Colour c) {
    const float t = r * 0.13f, full = 2 * kPi;
    auto line = [&](float a, float b, float e, float f) { d.line(x + a * r, y + b * r, x + e * r, y + f * r, t, c); };
    auto frame = [&](float a, float b, float w, float h, float round) { d.frame(x + a * r, y + b * r, w * r, h * r, c, round * r, t); };
    auto ring = [&](float a, float b, float q, float from, float to) { d.ring(x + a * r, y + b * r, q * r, t, from, to, c); };
    auto disc = [&](float a, float b, float q) { d.disc(x + a * r, y + b * r, q * r, c); };
    switch (k) {
        case Icon::Drive:
            ring(0, 0, 0.92f, 0, full), disc(0, 0.05f, 0.2f);
            line(-0.86f, -0.05f, 0, 0.05f), line(0.86f, -0.05f, 0, 0.05f), line(0, 0.05f, 0, 0.86f);
            break;
        case Icon::People:
            ring(-0.32f, -0.42f, 0.34f, 0, full), ring(-0.32f, 0.86f, 0.62f, -1.45f, 1.45f), line(-0.95f, 0.88f, 0.30f, 0.88f);
            ring(0.48f, -0.34f, 0.26f, 0, full), ring(0.50f, 0.80f, 0.46f, -0.6f, 1.45f), line(0.45f, 0.88f, 0.97f, 0.88f);
            break;
        case Icon::Work:
            line(-0.7f, -0.9f, -0.7f, 0.95f);
            for (int i = 0; i < 4; i++)
                for (int j = 0; j < 3; j++)
                    if ((i + j) % 2 == 0) d.box(x + (-0.62f + 0.36f * float(i)) * r, y + (-0.85f + 0.36f * float(j)) * r, 0.36f * r, 0.36f * r, c);
            frame(-0.66f, -0.88f, 1.5f, 1.12f, 0.05f);
            break;
        case Icon::Map:
            line(-0.9f, -0.6f, -0.3f, -0.85f), line(-0.3f, -0.85f, 0.3f, -0.6f), line(0.3f, -0.6f, 0.9f, -0.85f), line(0.9f, -0.85f, 0.9f, 0.6f), line(0.9f, 0.6f, 0.3f, 0.85f), line(0.3f, 0.85f, -0.3f, 0.6f);
            line(-0.3f, 0.6f, -0.9f, 0.85f), line(-0.9f, 0.85f, -0.9f, -0.6f), line(-0.3f, -0.85f, -0.3f, 0.6f), line(0.3f, -0.6f, 0.3f, 0.85f);
            break;
        case Icon::Pin:
            ring(0, -0.28f, 0.6f, -2.2f, 2.2f), line(-0.49f, 0.06f, 0, 0.95f), line(0.49f, 0.06f, 0, 0.95f), disc(0, -0.28f, 0.2f);
            break;
        case Icon::Road:
            line(-0.32f, -0.9f, -0.85f, 0.9f), line(0.32f, -0.9f, 0.85f, 0.9f), line(0, -0.85f, 0, -0.5f), line(0, -0.18f, 0, 0.2f), line(0, 0.5f, 0, 0.9f);
            break;
        case Icon::Clock: ring(0, 0, 0.92f, 0, full), line(0, 0, 0, -0.58f), line(0, 0, 0.42f, 0.22f); break;
        case Icon::Garage:
            line(-0.95f, -0.25f, 0, -0.9f), line(0, -0.9f, 0.95f, -0.25f), line(-0.8f, -0.3f, -0.8f, 0.88f), line(0.8f, -0.3f, 0.8f, 0.88f);
            for (int i = 0; i < 4; i++) line(-0.5f, -0.02f + 0.3f * float(i), 0.5f, -0.02f + 0.3f * float(i));
            line(-0.5f, -0.02f, -0.5f, 0.88f), line(0.5f, -0.02f, 0.5f, 0.88f);
            break;
        case Icon::Car:
            line(-0.95f, 0.32f, -0.95f, 0.02f), line(-0.95f, 0.02f, -0.55f, -0.12f), line(-0.55f, -0.12f, -0.22f, -0.52f), line(-0.22f, -0.52f, 0.36f, -0.52f), line(0.36f, -0.52f, 0.68f, -0.10f), line(0.68f, -0.10f, 0.95f, 0.0f), line(0.95f, 0.0f, 0.95f, 0.32f);
            line(-0.95f, 0.32f, -0.74f, 0.32f), line(-0.30f, 0.32f, 0.30f, 0.32f), line(0.74f, 0.32f, 0.95f, 0.32f), ring(-0.52f, 0.34f, 0.22f, 0, full), ring(0.52f, 0.34f, 0.22f, 0, full);
            break;
        case Icon::Rim:
            ring(0, 0, 0.95f, 0, full), ring(0, 0, 0.68f, 0, full), disc(0, 0, 0.17f);
            for (int i = 0; i < 5; i++) {
                float a = float(i) * full / 5;
                line(0, 0, std::sin(a) * 0.62f, -std::cos(a) * 0.62f);
            }
            break;
        case Icon::Grid:
            for (float a : {-0.88f, 0.10f})
                for (float b : {-0.88f, 0.10f}) frame(a, b, 0.78f, 0.78f, 0.14f);
            break;
        case Icon::Coin: ring(0, 0, 0.92f, 0, full), d.text(Font::Strong, r * 1.25f, x, y - r * 0.45f, "€", c, Align::Centre); break;
        case Icon::Screen: frame(-0.95f, -0.75f, 1.9f, 1.25f, 0.12f), line(0, 0.5f, 0, 0.82f), line(-0.45f, 0.84f, 0.45f, 0.84f); break;
        case Icon::Speaker:
            line(-0.9f, -0.28f, -0.5f, -0.28f), line(-0.9f, 0.28f, -0.5f, 0.28f), line(-0.9f, -0.28f, -0.9f, 0.28f), line(-0.5f, -0.28f, -0.05f, -0.72f), line(-0.5f, 0.28f, -0.05f, 0.72f), line(-0.05f, -0.72f, -0.05f, 0.72f);
            ring(-0.02f, 0, 0.45f, 0.85f, 2.29f), ring(-0.02f, 0, 0.82f, 0.85f, 2.29f);
            break;
        case Icon::Pad: frame(-0.95f, -0.52f, 1.9f, 1.08f, 0.5f), line(-0.68f, 0, -0.24f, 0), line(-0.46f, -0.22f, -0.46f, 0.22f), disc(0.34f, 0.12f, 0.11f), disc(0.60f, -0.14f, 0.11f); break;
        case Icon::Gauge:
            ring(0, 0.1f, 0.92f, -2.1f, 2.1f), line(0, 0.1f, 0.42f, -0.42f), disc(0, 0.1f, 0.14f);
            break;
        case Icon::Camera: frame(-0.95f, -0.5f, 1.9f, 1.25f, 0.18f), ring(0, 0.12f, 0.36f, 0, full), line(-0.35f, -0.52f, -0.2f, -0.8f), line(-0.2f, -0.8f, 0.2f, -0.8f), line(0.2f, -0.8f, 0.35f, -0.52f); break;
        case Icon::Sliders:
            line(-0.9f, -0.6f, 0.9f, -0.6f), line(-0.9f, 0, 0.9f, 0), line(-0.9f, 0.6f, 0.9f, 0.6f);
            disc(-0.35f, -0.6f, 0.2f), disc(0.4f, 0, 0.2f), disc(-0.05f, 0.6f, 0.2f);
            break;
        case Icon::Info: ring(0, 0, 0.92f, 0, full), disc(0, -0.42f, 0.11f), line(0, -0.1f, 0, 0.5f); break;
        case Icon::Star:
            for (int i = 0; i < 10; i++) {
                auto p = [&](int k, float& a, float& b) { const float w = float(k) * kPi / 5, q = k & 1 ? 0.42f : 0.98f; a = std::sin(w) * q, b = -std::cos(w) * q + 0.06f; };
                float a, b, e, f;
                p(i, a, b), p(i + 1, e, f);
                line(a, b, e, f);
            }
            break;
        case Icon::Book: // a clapper board
            frame(-0.92f, -0.28f, 1.84f, 1.14f, 0.08f), line(-0.92f, -0.36f, 0.86f, -0.82f), line(-0.86f, -0.60f, 0.80f, -1.02f), line(-0.92f, -0.36f, -0.86f, -0.60f), line(0.86f, -0.82f, 0.80f, -1.02f);
            line(-0.45f, -0.70f, -0.30f, -0.50f), line(0.05f, -0.84f, 0.20f, -0.64f);
            break;
        case Icon::Power: ring(0, 0.06f, 0.85f, 0.6f, full - 0.6f), line(0, -0.95f, 0, -0.05f); break;
    }
}
std::string clock(float v) {
    int m = int(v * 60 + 0.5f) % 1440;
    return format("%d:%02d", m / 60, m % 60);
}
std::string paintName(const CarLook& l) {
    if (CarCatalogue::detailed(l.id)) return carPaints(l.id)[size_t(std::clamp(l.paint, 0, int(carPaints(l.id).size()) - 1))].name;
    const StreetPaint& p = streetPaints()[size_t(std::clamp(l.paint, 0, int(streetPaints().size()) - 1))];
    return tr(p.greek, p.english);
}
} // namespace

void UIManager::mainPage(UiContext& c, float dt) {
    const float s = m_s, left = 90 * s, right = m_w - 90 * s;
    GarageSystem& g = c.garage;
    const bool career = g.career();
    logo(left, 62 * s, 50 * s);
    m_slide = damp(m_slide, 1, 0.07f, dt);

    // Tabs
    const std::string tabs[kTabs] = {tr("ΠΑΙΞΕ", "PLAY"), tr("ΑΥΤΟΚΙΝΗΤΑ", "CARS"), tr("ΡΥΘΜΙΣΕΙΣ", "SETTINGS")};
    float x = left, y = 146 * s;
    for (int i = 0; i < kTabs; i++) {
        const float w = m_draw.width(Font::Head, 36 * s, tabs[i], 1.2f * s);
        const auto& m = c.input.mouse;
        const bool over = m.x >= x - 14 * s && m.x < x + w + 14 * s && m.y >= y - 16 * s && m.y < y + 46 * s;
        if (over && m.pressed && m_tab != i) m_tab = i, m_slide = 0, send(Event::Accepted);
        m_draw.text(Font::Head, 36 * s, x, y, tabs[i], i == m_tab ? kWhite : (over ? kSoft : kFaint), Align::Left, 1.2f * s);
        if (i == m_tab) {
            if (m_tabW == 0) m_tabX = x / s, m_tabW = w / s;
            m_tabX = damp(m_tabX, x / s, 0.05f, dt), m_tabW = damp(m_tabW, w / s, 0.05f, dt);
        }
        x += w + 54 * s;
    }
    m_draw.box(left, y + 43 * s, right - left, 1.5f * s, Colour{1, 1, 1, 0.12f});
    m_draw.box(m_tabX * s, y + 41 * s, m_tabW * s, 4 * s, kAccent, 2 * s);

    // What stands on the tiles
    struct Tile {
        Icon icon;
        std::string title, text;
        std::function<void()> go;
        float width = 1;
    };
    std::vector<Tile> tiles;
    auto open_ = [this](Page p) { return [this, p] { to(p); }; };
    const CarOffer& car = g.catalogue().get(c.shown.id);
    if (m_tab == 0) {
        std::string where = c.map.place.empty() ? c.map.street : c.map.place;
        tiles.push_back({Icon::Drive, tr("Οδήγηση", "Drive"), where.empty() ? car.title : where + (c.map.street.empty() ? "" : "  ·  " + c.map.street), [this] { send(Event::Drive); }, 1.55f});
        tiles.push_back({Icon::Book, tr("Ιστορία", "Story"), c.progressOfStory->told() ? tr("Νύχτες Ασφάλτου", "Nights of Asphalt") : format("%d / %zu", c.progressOfStory->next(), storyMissions().size()), open_(Page::Story), 1.15f});
        tiles.push_back({Icon::People, "Online", c.online.on() ? format("%zu ", c.online.client.others().size() + 1) + tr("παίκτες μέσα", "players inside") : tr("με άλλους παίκτες", "with other players"), open_(Page::Online), 1.15f});
        tiles.push_back({Icon::Work, tr("Δουλειές και αγώνες", "Work and races"), tr("δέματα, επιβάτες", "parcels, passengers"), [this, &c] {
                             if (c.missions.offers().empty()) send(Event::Look);
                             to(Page::Work);
                         }});
        tiles.push_back({Icon::Star, tr("Πράγματα να κάνεις", "Things to do"), tr("επίπεδο ", "level ") + std::to_string(c.log->level()), open_(Page::Todo)});
        tiles.push_back({Icon::Map, tr("Χάρτης", "Map"), tr("όλη η Ελλάδα", "all of Greece"), open_(Page::Map)});
        tiles.push_back({Icon::Pin, tr("Πλοήγηση GPS", "GPS navigation"), c.navigation.active() ? c.navigation.name() : tr("διάλεξε προορισμό", "choose where to go"), open_(Page::Navigation)});
        tiles.push_back({Icon::Road, tr("Ταξίδι", "Travel"), format("%zu ", startPlaces().size()) + tr("μέρη για αρχή", "places to start"), open_(Page::Places)});
        tiles.push_back({Icon::Clock, tr("Ώρα και καιρός", "Time and weather"), clock(c.progress.hour), open_(Page::World)});
    } else if (m_tab == 1) {
        const size_t all = g.catalogue().all().size();
        size_t have = 0;
        for (const CarOffer& o : g.catalogue().all()) have += g.owns(o.id);
        tiles.push_back({Icon::Garage, tr("Γκαράζ", "Garage"), format("%zu ", g.cars().size()) + (g.cars().size() == 1 ? tr("αυτοκίνητο", "car") : tr("αυτοκίνητα", "cars")), open_(Page::Garage), 1.25f});
        tiles.push_back({Icon::Grid, tr("Συλλογή", "Collection"), format("%zu / %zu", have, all), open_(Page::Collection)});
        if (career) tiles.push_back({Icon::Coin, tr("Οικονομικά", "Economy"), tr("λογαριασμός, προκλήσεις", "account, challenges"), open_(Page::Money)});
    } else {
        const Settings& t = c.settings;
        tiles.push_back({Icon::Screen, tr("Γραφικά", "Graphics"), format("%u × %u", c.renderWidth, c.renderHeight), open_(Page::Graphics)});
        tiles.push_back({Icon::Speaker, tr("Ήχος", "Audio"), format("%.0f %%", double(t.sound.master * 100)), open_(Page::Sound)});
        tiles.push_back({Icon::Pad, tr("Χειρισμός", "Controls"), c.input.device() == InputDevice::Gamepad ? tr("χειριστήριο", "gamepad") : (c.input.device() == InputDevice::Keyboard ? tr("πληκτρολόγιο", "keyboard") : tr("τιμονιέρα", "steering wheel")), open_(Page::Controls)});
        tiles.push_back({Icon::Gauge, tr("Οδήγηση", "Driving"), t.driving.automatic ? tr("αυτόματο κιβώτιο", "automatic gearbox") : tr("χειροκίνητο κιβώτιο", "manual gearbox"), open_(Page::Driving)});
        tiles.push_back({Icon::Camera, tr("Κάμερα", "Camera"), tr("κάμερα και ενδείξεις", "camera and displays"), open_(Page::View)});
        tiles.push_back({Icon::Sliders, tr("Παιχνίδι", "Game"), career ? tr("καριέρα, γλώσσα", "career, language") : tr("ελεύθερη οδήγηση, γλώσσα", "free driving, language"), open_(Page::Settings)});
        tiles.push_back({Icon::Info, tr("Συντελεστές", "Credits"), tr("πηγές και άδειες", "sources and licences"), open_(Page::Credits)});
        tiles.push_back({Icon::Power, tr("Έξοδος", "Quit"), tr("στα Windows", "to Windows"), open_(Page::Quit)});
    }

    // The car that stands there
    const float top = m_h - 372 * s, h = 236 * s, gap = 14 * s;
    float tw = m_draw.text(Font::Head, 46 * s, left, top - 92 * s, car.title, kWhite);
    m_draw.text(Font::Text, 22 * s, left + tw + 20 * s, top - 80 * s, format("%d", car.year), kSoft);
    m_draw.text(Font::Text, 21 * s, left, top - 46 * s, paintName(c.shown) + format("  ·  %.0f PS  ·  ", double(c.car.physics().data().engine.power / 735.5f)) + kilometres(g.active().kilometres), kSoft);

    float parts = 0;
    for (const Tile& t : tiles) parts += t.width;
    const float unit = (right - left - gap * float(tiles.size() - 1)) / parts;
    x = left;
    std::function<void()> go;
    for (size_t i = 0; i < tiles.size(); i++) {
        const Tile& t = tiles[i];
        const float w = t.width * unit, come = saturate(m_slide * 1.6f - float(i) * 0.07f), shift = (1 - come * come * (3 - 2 * come)) * 46 * s;
        float glow = 0;
        bool focus = false;
        if (m_menu.tile(x, top, w, h, glow, focus)) go = t.go;
        const float up = 9 * s * glow, bx = x - 2 * s * glow, by = top - up + shift, bw = w + 4 * s * glow, bh = h + up * 0.6f, a = come;
        if (glow > 0.02f) m_draw.shadow(bx, by + 6 * s, bw, bh, Colour::hex(0x3AA0FF, 0.38f * glow * a), 14 * s, 26 * s);
        Colour high = mix(Colour::hex(0x1B2531, 0.93f), Colour::hex(0x2C86DE, 0.98f), glow).fade(a), deep = mix(Colour::hex(0x0D131B, 0.95f), Colour::hex(0x12406F, 0.98f), glow).fade(a);
        m_draw.box(bx, by, bw, bh, high, high, deep, deep, 14 * s);
        m_draw.frame(bx, by, bw, bh, mix(Colour{1, 1, 1, 0.10f}, Colour::hex(0xA9D6FF, 0.9f), glow).fade(a), 14 * s, 1.5f * s);
        icon(m_draw, t.icon, bx + 48 * s, by + 54 * s, 23 * s, mix(kAccent, kWhite, glow).fade(a));
        m_draw.clip(bx + 8 * s, by, bw - 16 * s, bh);
        // Titles that are too long for one line stand in two
        float size = 33 * s, room = bw - 48 * s, ty = by + bh - 84 * s;
        std::string one = t.title, two;
        if (m_draw.width(Font::Head, size, one) > room) {
            size_t cut = one.rfind(' ');
            if (cut != std::string::npos) two = one.substr(cut + 1), one = one.substr(0, cut), ty -= 36 * s;
            while (std::max(m_draw.width(Font::Head, size, one), m_draw.width(Font::Head, size, two)) > room && size > 18 * s) size -= s;
        }
        m_draw.text(Font::Head, size, bx + 24 * s, ty, one, kWhite.fade(a));
        if (!two.empty()) m_draw.text(Font::Head, size, bx + 24 * s, ty + 36 * s, two, kWhite.fade(a));
        float small = 18 * s;
        while (m_draw.width(Font::Text, small, t.text) > room && small > 14 * s) small -= 0.5f * s;
        std::string text = t.text;
        while (!text.empty() && m_draw.width(Font::Text, small, text + "…") > room + 8 * s) { // whole letters only
            do text.pop_back();
            while (!text.empty() && (uint8_t(text.back()) & 0xC0) == 0x80);
            if (!text.empty() && uint8_t(text.back()) >= 0xC0) text.pop_back();
        }
        if (text != t.text) text += "…";
        m_draw.text(Font::Text, small, bx + 24 * s, by + bh - 40 * s, text, mix(kSoft, Colour{1, 1, 1, 0.9f}, glow).fade(a));
        m_draw.noClip();
        x += w + gap;
    }
    if (go) go();
}

void UIManager::mapPage(UiContext& c, float dt) {
    const float s = m_s;
    const DVec3 car = c.car.pose().position;
    const Vec3 f = rotate(c.car.pose().rotation, {0, 0, -1});
    if (!m_mapOpen) {
        m_mapOpen = true;
        m_drag = false;
        m_cursor = {0, 0};
        c.world.show(car.x, car.z, 38 / s);
    }
    // Moving: with the mouse, the arrow keys, the wheel
    const auto& m = c.input.mouse;
    auto& n = c.input.menu;
    const Vec2 middle{m_w * 0.5f, m_h * 0.5f};
    if (m.pressed) m_drag = true, m_dragged = 0;
    bool clicked = false;
    if (m_drag && !m.left) m_drag = false, clicked = m_dragged < 6 * s;
    if (m_drag && (m.dx != 0 || m.dy != 0)) m_dragged += std::fabs(m.dx) + std::fabs(m.dy), c.world.move(-m.dx, -m.dy, m_w);
    if (m.moved) m_cursor = {m.x - middle.x, m.y - middle.y};
    if (n.x || n.y) m_cursor = {0, 0}, c.world.move(float(n.x) * 95 * s, float(n.y) * 95 * s, m_w);
    if (m.wheel != 0) c.world.zoom(std::pow(0.80f, m.wheel), m.x - middle.x, m.y - middle.y);
    if (n.zoom != 0) c.world.zoom(std::pow(0.25f, n.zoom * dt), 0, 0);
    c.world.update(dt, m_w, m_h);
    c.world.draw(m_draw, m_w, m_h, s, car, std::atan2(f.x, -f.z), c.navigation.active() ? c.navigation.route() : nullptr);

    // Dealers and workshops
    const gr::Venue* venue = nullptr;
    if (c.world.metres() < 60) {
        const float dot_ = c.world.metres() < 12 ? 9 * s : 5 * s;
        float least = 20 * s;
        for (const gr::Venue& v : c.file.core().venues) {
            const Vec2 q = c.world.toPixel(v.x, v.z);
            if (std::fabs(q.x) > middle.x || std::fabs(q.y) > middle.y) continue;
            const Colour k = v.kind == 1 ? Colour::hex(0x2F7DF6) : Colour::hex(0xE5483B);
            m_draw.disc(middle.x + q.x, middle.y + q.y, dot_ + 2.5f * s, kWhite), m_draw.disc(middle.x + q.x, middle.y + q.y, dot_, k);
            const float d = std::hypot(q.x - m_cursor.x, q.y - m_cursor.y);
            if (d < least) least = d, venue = &v;
        }
        float lx = 100 * s;
        for (int k = 1; k <= 2; k++) {
            m_draw.disc(lx, m_h - 152 * s, 8 * s, k == 1 ? Colour::hex(0x2F7DF6) : Colour::hex(0xE5483B));
            lx += 18 * s + m_draw.text(Font::Text, 18 * s, lx + 16 * s, m_h - 161 * s, k == 1 ? tr("αντιπροσωπεία", "car dealer") : tr("συνεργείο", "workshop"), kSoft) + 26 * s;
        }
    }

    // Things to do
    struct Found {
        std::string name;
        double x = 0, z = 0;
        float least;
    } thing{"", 0, 0, 17 * s};
    auto show = [&](double x, double z, uint32_t colour, float size, const std::string& name) {
        const Vec2 q = c.world.toPixel(x, z);
        if (std::fabs(q.x) > middle.x || std::fabs(q.y) > middle.y) return;
        m_draw.disc(middle.x + q.x, middle.y + q.y, size + 2 * s, Colour::hex(0x05080D)), m_draw.disc(middle.x + q.x, middle.y + q.y, size, Colour::hex(colour));
        if (const float d = std::hypot(q.x - m_cursor.x, q.y - m_cursor.y); d < thing.least) thing = {name, x, z, d};
    };
    const float zoomed = c.world.metres();
    for (const Spot& q : c.finds->spots()) {
        if (zoomed > (q.kind == SpotKind::Coin ? 9 : 45)) continue;
        if (q.kind == SpotKind::Coin && c.finds->found(q.id)) continue;
        const int stars = c.finds->record(q.id).stars;
        const std::string have = stars ? "  ·  " + std::to_string(stars) + tr(" αστέρια", " stars") : "";
        if (q.kind == SpotKind::Coin) show(q.x, q.z, 0xFFC93C, 4 * s, tr("Χρυσή δραχμή", "Golden drachma"));
        else if (q.kind == SpotKind::Trap) show(q.x, q.z, 0xB47BFF, 6 * s, tr("Κάμερα ταχύτητας", "Speed camera") + have);
        else if (q.kind == SpotKind::Speed) show(q.x, q.z, 0xFF8A2A, 6 * s, tr("Ζώνη ταχύτητας", "Speed zone") + have);
        else show(q.x, q.z, 0xFF5FA8, 6 * s, tr("Ζώνη ντριφτ", "Drift zone") + have);
    }
    for (size_t i = 0; i < barnFinds().size(); i++) {
        const BarnFind& b = barnFinds()[i];
        if (c.finds->barnFound(i) || zoomed > 60) continue;
        const Vec2 q = c.world.toPixel(b.x, b.z);
        if (std::fabs(q.x) < middle.x && std::fabs(q.y) < middle.y) m_draw.ring(middle.x + q.x, middle.y + q.y, std::max(2600 / zoomed, 14 * s), 2.5f * s, 0, 2 * kPi, Colour::hex(0xC9854A, 0.9f));
    }
    for (size_t i = 0; i < sights().size(); i++)
        if (c.file.covers(sights()[i].x, sights()[i].z)) show(sights()[i].x, sights()[i].z, c.finds->sightSeen(i) ? 0x36D06A : 0xFFE27A, 7 * s, tr(sights()[i].greek, sights()[i].english));
    if (zoomed < 45) {
        float lx = 100 * s;
        const std::pair<uint32_t, std::string> list[] = {{0xFFE27A, tr("αξιοθέατο", "sight")}, {0xB47BFF, tr("κάμερα", "camera")}, {0xFF8A2A, tr("ζώνη ταχύτητας", "speed zone")}, {0xFF5FA8, tr("ζώνη ντριφτ", "drift zone")}, {0xC9854A, tr("ξεχασμένο αμάξι κάπου εδώ", "a forgotten car around here")}};
        for (const auto& [k, text] : list) {
            m_draw.disc(lx, m_h - 184 * s, 7 * s, Colour::hex(k));
            lx += 18 * s + m_draw.text(Font::Text, 18 * s, lx + 16 * s, m_h - 193 * s, text, kSoft) + 26 * s;
        }
    }

    for (const OnlinePlay::Tag& t : c.online.tags) { // the other players
        const Vec2 q = c.world.toPixel(t.place.x, t.place.z);
        if (std::fabs(q.x) > middle.x || std::fabs(q.y) > middle.y) continue;
        const Colour k = Colour{t.colour.x, t.colour.y, t.colour.z, 1};
        m_draw.disc(middle.x + q.x, middle.y + q.y, 9 * s, Colour::hex(0x05080D)), m_draw.disc(middle.x + q.x, middle.y + q.y, 7 * s, k);
        m_draw.text(Font::Strong, 18 * s, middle.x + q.x + 14 * s, middle.y + q.y - 7 * s, t.name, k);
    }

    // What the pointer shows
    const Place* place = c.world.placeAt(m_cursor.x, m_cursor.y, 34 * s);
    DVec3 at = c.world.toWorld(m_cursor.x, m_cursor.y);
    if (venue) place = nullptr, at = {venue->x + std::sin(venue->yaw) * 14, 0, venue->z + std::cos(venue->yaw) * 14};
    if (!thing.name.empty() && !venue) place = nullptr, at = {thing.x, 0, thing.z};
    if (place) at = {place->x, 0, place->z};
    const std::string shop = !venue ? "" : (venue->kind == 1 ? tr("Αντιπροσωπεία αυτοκινήτων", "Car dealer") : tr("Συνεργείο", "Workshop"));
    const Vec2 p = middle + (venue ? c.world.toPixel(venue->x, venue->z) : place ? c.world.toPixel(place->x, place->z) : !thing.name.empty() ? c.world.toPixel(thing.x, thing.z) : m_cursor);
    m_draw.ring(p.x, p.y, 15 * s, 3 * s, 0, 2 * kPi, kAccent);
    m_draw.line(p.x - 26 * s, p.y, p.x - 18 * s, p.y, 2.5f * s, kWhite), m_draw.line(p.x + 18 * s, p.y, p.x + 26 * s, p.y, 2.5f * s, kWhite);
    m_draw.line(p.x, p.y - 26 * s, p.x, p.y - 18 * s, 2.5f * s, kWhite), m_draw.line(p.x, p.y + 18 * s, p.x, p.y + 26 * s, 2.5f * s, kWhite);
    const bool busy = c.missions.active();
    const double way = std::hypot(at.x - car.x, at.z - car.z);
    if ((clicked || n.accept) && !busy) {
        if (way < 60) {
            message(tr("Είσαι ήδη εκεί", "You are there already"));
        } else if (!c.file.covers(at.x, at.z)) {
            message(tr("Αυτό το μέρος δεν υπάρχει σε αυτή την έκδοση του χάρτη", "This place is not in this edition of the map"));
        } else {
            target = at;
            targetName = venue ? shop : place ? place->title(Language::now) : !thing.name.empty() ? thing.name : tr("σημείο στον χάρτη", "a point on the map");
            send(Event::Navigate);
        }
        send(Event::Accepted);
    }

    // The frame around it
    Colour top = Colour::hex(0x05080D, 0.85f), clear = Colour::hex(0x05080D, 0);
    m_draw.fill(0, 0, m_w, 210 * s, top, top, clear, clear);
    m_draw.fill(0, m_h - 170 * s, m_w, 170 * s, clear, clear, top, top);
    title(tr("Χάρτης", "Map"));
    const std::string name = venue ? shop : place ? place->title(Language::now) : !thing.name.empty() ? thing.name : tr("Σημείο στον χάρτη", "Point on the map");
    const std::string text = (way < 1000 ? format("%.0f m", way) : format("%.1f km", way / 1000)) + tr(" σε ευθεία", " as the crow flies");
    const std::string what = busy ? tr("Τελείωσε πρώτα τη δουλειά σου", "Finish your job first") : tr("Enter ή κλικ: GPS μέχρι εδώ", "Enter or click: GPS to here");
    const float w = std::max({m_draw.width(Font::Head, 34 * s, name), m_draw.width(Font::Text, 19 * s, text), m_draw.width(Font::Text, 19 * s, what)}) + 60 * s, x = m_w - w - 90 * s, y = m_h - 262 * s;
    m_draw.box(x, y, w, 140 * s, kPanel, 12 * s);
    m_draw.text(Font::Head, 34 * s, x + 30 * s, y + 24 * s, name, kWhite);
    m_draw.text(Font::Text, 19 * s, x + 30 * s, y + 66 * s, text, kSoft);
    m_draw.text(Font::Text, 19 * s, x + 30 * s, y + 98 * s, what, busy ? kAmber : kAccent);
    // Scale
    const float wide = 220 * s * c.world.metres();
    float step = std::pow(10.0f, std::floor(std::log10(wide)));
    step *= wide / step >= 5 ? 5.0f : (wide / step >= 2 ? 2.0f : 1.0f);
    const float bar = step / c.world.metres(), bx = 100 * s, by = m_h - 108 * s;
    m_draw.line(bx, by, bx + bar, by, 3 * s, kWhite), m_draw.line(bx, by - 7 * s, bx, by, 3 * s, kWhite), m_draw.line(bx + bar, by - 7 * s, bx + bar, by, 3 * s, kWhite);
    m_draw.text(Font::Strong, 18 * s, bx + bar + 14 * s, by - 10 * s, step < 1000 ? format("%.0f m", double(step)) : format("%.0f km", double(step / 1000)), kWhite);
    m_draw.text(Font::Text, 15 * s, m_w - 90 * s, m_h - 40 * s, "© OpenStreetMap contributors", kFaint, Align::Right);
}

void UIManager::collection(UiContext& c, float x, float y, float w, float bottom) {
    const float s = m_s;
    GarageSystem& g = c.garage;
    const auto& list = g.catalogue().all();
    size_t have = 0;
    for (const CarOffer& o : list) have += g.owns(o.id);
    title(tr("Συλλογή αυτοκινήτων", "Car collection"));
    // How much of it is there
    m_draw.text(Font::Strong, 24 * s, x + w, 118 * s, format("%zu / %zu", have, list.size()), kWhite, Align::Right);
    m_draw.box(x + w - 260 * s, 154 * s, 260 * s, 6 * s, Colour{1, 1, 1, 0.14f}, 3 * s);
    m_draw.box(x + w - 260 * s, 154 * s, std::max(260 * s * float(have) / float(list.size()), 6 * s), 6 * s, kAccent, 3 * s);
    m_menu.area(x, y, w, bottom);
    const int focus = std::clamp(m_menu.focus(), 0, int(list.size()) - 1);
    for (size_t i = 0; i < list.size(); i++) {
        const CarOffer& o = list[i];
        const bool mine = g.owns(o.id);
        if (m_menu.button(o.title + format("  %d", o.year), mine ? tr("δικό σου", "yours") : euro(o.price))) {
            if (mine) {
                for (size_t k = 0; k < g.cars().size(); k++)
                    if (g.cars()[k].id == o.id) m_own = int(k);
                m_tryCar = -1;
                to(Page::OwnCar);
            } else {
                message(tr("Θα το βρεις στις αντιπροσωπείες του χάρτη", "You find it at the car dealers on the map"), 3);
            }
        }
    }
    const CarOffer& o = list[size_t(focus)];
    look = {o.id, 0, 0, {}, {}};
    for (const OwnedCar& q : g.cars())
        if (q.id == o.id) look = {q.id, q.paint, q.leather, q.tuning, q.damage};
    carPanel(o, nullptr);
}

} // namespace gcs

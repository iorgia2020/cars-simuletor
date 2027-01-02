// The player as a person: getting out, walking, the small menu beside the car (Y), repairs beside the road
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <SDL3/SDL.h>

namespace gcs {

CarPlaces Game::carPlaces() const {
    CarPlaces c;
    const CarData& d = m_vehicle.physics().data();
    c.half = d.half.x, c.height = d.half.y, c.front = d.front, c.rear = d.rear;
    for (int i = 0; i < 4; i++) c.wheel[i] = m_vehicle.pose().wheel[i].centre;
    if (!other()) {
        c.eye = carNow().marker("eye");
        if (m_shown.id == CarCatalogue::kSmart) c.foot = {0.050f, -0.795f, -0.735f}; // it sits high, the pedals are further away
        if (m_shown.id == CarCatalogue::kScania) c.foot = {0.050f, -0.900f, -0.800f};
        static const struct { float ahead, radius, tube; } rims[] = {{-0.020f, 0.170f, 0.0185f}, {0, 0.170f, 0.0168f}, {0, 0.1662f, 0.0145f}, {0, 0.1745f, 0.0155f}, {0, 0.1800f, 0.0155f}, {0, 0.1900f, 0.0155f}, {0, 0.2199f, 0.0195f}}; // measured on the models
        const auto& rim = rims[std::max(CarCatalogue::detail(m_shown.id), 0)];
        c.rim.axis = normalize(carNow().markerDirection("steering_axis"));
        c.rim.centre = carNow().marker("steering_axis") + c.rim.axis * rim.ahead;
        c.rim.radius = rim.radius, c.rim.tube = rim.tube;
        return c;
    }
    const TrafficModel& t = m_world.carModels()[size_t(m_model)];
    c.eye = t.eye;
    static const Rim rims[] = {
#include "world/SteeringRims.inc"
    };
    if (size_t(m_model) < std::size(rims)) c.rim = rims[m_model];
    return c;
}

namespace {
constexpr float kSlow = 25; // m/s: up to here the car stops by itself when the driver wants to get out
}

void Game::leaveCar(int side) {
    if (m_foot.outside() || !m_vehicle.ready()) return;
    if (m_missions.closedRoad()) return m_ui.message(tr("Στον αγώνα μένεις στο αυτοκίνητο", "Stay in the car during the race"), 2);
    const float speed = std::fabs(m_vehicle.physics().speed());
    if (speed > kSlow) return m_ui.message(tr("Κόψε ταχύτητα για να βγεις", "Slow down to get out"), 2);
    if (speed > 0.6f) { // the car brakes by itself first: drive()
        if (m_wantOut <= 0) m_wantOut = 12;
        return;
    }
    m_wantOut = 0;
    if (!m_foot.leave(m_vehicle, carPlaces(), side)) { // walls on both sides: out behind the car or in front of it
        const CarPlaces c = carPlaces();
        const CarPose& pose = m_vehicle.pose();
        for (float z : {c.rear + 0.7f, c.front - 0.7f}) {
            const GroundHit down = m_vehicle.world().ray(pose.position + rotate(pose.rotation, {0, 1.0f, z}), {0, -2.5f, 0});
            if (!down.hit) continue;
            const Vec3 f = rotate(pose.rotation, {0, 0, z > 0 ? 1.0f : -1.0f});
            m_foot.put(m_vehicle, pose.position + rotate(pose.rotation, {0, 1.0f, z}) + Vec3{0, -down.distance, 0}, std::atan2(f.x, -f.z));
            m_vehicle.select(Selector::Park);
            m_ui.black(1);
            m_cut = true;
            return;
        }
        return m_ui.message(tr("Δεν υπάρχει χώρος να βγεις. Προχώρα λίγο.", "There is no room to get out. Drive on a little."), 3);
    }
    m_vehicle.select(Selector::Park);
    if (!opens(CarPiece::DoorLeft)) m_foot.hurry(), m_ui.black(1);
    if (m_fuel.who) endFuel();
    m_cut = true;
}

void Game::enterCar() {
    m_foot.enter(m_vehicle, carPlaces());
    if (!opens(CarPiece::DoorLeft) && m_foot.stage() == OnFoot::Stage::Entering) m_foot.hurry(), m_ui.black(1);
}

bool Game::opens(CarPiece piece) const {
    if (!other()) return m_detailed[std::max(CarCatalogue::detail(m_shown.id), 0)].canOpen(piece);
    const TrafficModel& t = m_world.carModels()[size_t(m_model)];
    if (piece == CarPiece::Trunk) return t.boot();
    return t.opens() && (piece == CarPiece::DoorLeft || piece == CarPiece::DoorRight || piece == CarPiece::Hood);
}

bool Game::inCabin() const { return m_cameraOnCar && m_view.inside() && !m_foot.outside(); }

// What the player can do now, for the small menu
void Game::footChoices() {
    m_choices.clear();
    const CarDamage::State& broken = m_shown.damage.state();
    const CarOpen& now = m_foot.want;
    const bool detailed = !other(), out = m_foot.outside();
    auto add = [&](const std::string& text, const std::string& value, std::function<void()> f) { m_choices.push_back({text, value, std::move(f)}); };
    auto toggle = [&](CarPiece piece, float CarOpen::* what, const std::string& name) {
        if (!opens(piece) || (detailed && broken.piece[size_t(piece)] == 2)) return;
        const bool open = now.*what > 0.5f;
        add(open ? tr("Κλείσε ", "Close ") + name : tr("Άνοιξε ", "Open ") + name, "", [this, what, open] { m_foot.want.*what = open ? 0.0f : 1.0f; });
    };
    auto door = [&](int k) {
        if (!opens(k ? CarPiece::DoorRight : CarPiece::DoorLeft)) return;
        const bool open = now.door[k] > 0.5f;
        const std::string name = k ? tr("δεξιά πόρτα", "the right door") : tr("αριστερή πόρτα", "the left door");
        add((open ? tr("Κλείσε την ", "Close ") : tr("Άνοιξε την ", "Open ")) + name, "", [this, k, open] { m_foot.want.door[k] = open ? 0.0f : 1.0f; });
    };
    auto rearDoor = [&](int k) {
        if (detailed ? !opens(k ? CarPiece::RearDoorRight : CarPiece::RearDoorLeft) : !m_world.carModels()[size_t(m_model)].rearDoors()) return;
        const bool open = now.rear[k] > 0.5f;
        const std::string name = k ? tr("πίσω δεξιά πόρτα", "the rear right door") : tr("πίσω αριστερή πόρτα", "the rear left door");
        add((open ? tr("Κλείσε την ", "Close ") : tr("Άνοιξε την ", "Open ")) + name, "", [this, k, open] { m_foot.want.rear[k] = open ? 0.0f : 1.0f; });
    };
    const std::string hood = tr("το καπό", "the hood"), trunk = tr("το πορτμπαγκάζ", "the trunk");
    auto common = [&] {
        const bool running = m_vehicle.physics().engine().running();
        add(running ? tr("Σβήσε τη μηχανή", "Stop the engine") : tr("Βάλε μπρος", "Start the engine"), m_vehicle.boiled() && !running ? tr("ζεματάει", "too hot") : "", [this] { m_vehicle.toggleEngine(); });
        static const char* const lamps[2][4] = {{"αυτόματα", "κλειστά", "θέσης", "μεσαία"}, {"automatic", "off", "parking", "low beam"}};
        add(tr("Φώτα", "Lights"), lamps[Language::now][m_vehicle.lights()], [this] { m_vehicle.setLights((m_vehicle.lights() + 1) % 4); });
        add(tr("Αλάρμ", "Hazard lights"), m_vehicle.indicatorSide() == 2 ? tr("ανοιχτό", "on") : tr("κλειστό", "off"), [this] { m_vehicle.indicator(2); });
    };
    auto music = [&] {
        const int k = m_settings.sound.song;
        add(tr("Μουσική", "Music"), k < 0 ? tr("κλειστή", "off") : tr(songName(k).greek, songName(k).english), [this] { nextSong(); });
    };
    if (!out) {
        m_footTitle = tr("Στο αυτοκίνητο", "In the car");
        add(tr("Βγες από το αυτοκίνητο", "Get out"), "", [this] { leaveCar(0); });
        door(0), door(1), rearDoor(0), rearDoor(1);
        toggle(CarPiece::Hood, &CarOpen::hood, hood);
        toggle(CarPiece::Trunk, &CarOpen::trunk, trunk);
        common();
        if (detailed) add(tr("Οθόνη στο ταμπλό", "Screen in the dashboard"), "", [this] { m_screens.next(); });
        music();
        return;
    }
    if (m_repair.active()) {
        m_footTitle = tr("Επισκευή", "Repair");
        toggle(CarPiece::Hood, &CarOpen::hood, hood);
        toggle(CarPiece::Trunk, &CarOpen::trunk, trunk);
        add(tr("Σταμάτα την επισκευή", "Stop the repair"), "", [this] { m_repair.cancel(), m_foot.rest(); });
        return;
    }
    const Vec3 p = m_foot.inCar(m_vehicle);
    const CarPlaces c = carPlaces();
    const float away = std::max({std::fabs(p.x) - c.half, p.z - c.rear, c.front - p.z, 0.0f});
    if (away > 2.2f || m_vehicle.hoist > 0 || m_fuel.who == 1) return;
    auto repair = [&](RoadsideRepair::Kind kind, int wheel, const std::string& name) {
        const double price = RoadsideRepair::price(kind);
        add(name, m_garage.career() ? format("%.0f €", price) : "", [this, kind, wheel, price] {
            if (!m_garage.can(price)) return m_ui.message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
            m_repair.begin(kind, wheel);
        });
    };
    auto say = [](float v) { return v < 0.02f ? std::string(tr("εντάξει", "fine")) : format("%.0f %%", double(v * 100)); };
    const bool front = p.z < c.front + 1.0f, rear = p.z > c.rear - 0.9f, side = std::fabs(p.x) > c.half - 0.1f && !front && !rear;
    int wheel = -1;
    for (int i = 0; i < 4; i++)
        if (std::hypot(p.x - (c.wheel[i].x + (i & 1 ? 0.55f : -0.55f)), p.z - c.wheel[i].z) < 0.85f) wheel = i;
    if (front) {
        m_footTitle = tr("Μπροστά", "The front");
        toggle(CarPiece::Hood, &CarOpen::hood, hood);
        if (m_vehicle.cylinders() > 0) add(tr("Νερό κινητήρα", "Cooling water"), m_vehicle.heat > 0.8f ? tr("βράζει", "boiling") : format("%.0f °C", double(lerp(20, 180, m_vehicle.heat))), [] {});
        add(tr("Ζημιά κινητήρα", "Damage of the engine"), say(broken.engine), [] {});
        if (broken.radiator > 0.12f) repair(RoadsideRepair::Kind::Water, 0, tr("Κλείσε τη διαρροή νερού", "Close the leak of the cooler"));
        if (broken.engine > 0.05f) repair(RoadsideRepair::Kind::Engine, 0, tr("Φτιάξε πρόχειρα τον κινητήρα", "Mend the engine for the way home"));
    } else if (rear) {
        m_footTitle = tr("Πίσω", "The rear");
        toggle(CarPiece::Trunk, &CarOpen::trunk, trunk);
        if (m_vehicle.fuel < 0.25f && m_vehicle.cylinders() > 0) repair(RoadsideRepair::Kind::Fuel, 0, tr("Βάλε 5 λίτρα από το μπιτόνι", "Pour in 5 litres from the can"));
    } else {
        m_footTitle = side && p.x < 0 ? tr("Αριστερά", "The left side") : tr("Δεξιά", "The right side");
        add(tr("Μπες στο αυτοκίνητο", "Get in"), "", [this] { enterCar(); });
        door(p.x > 0), rearDoor(p.x > 0);
    }
    if (wheel >= 0) {
        static const char* const names[2][4] = {{"Μπροστά αριστερή ρόδα", "Μπροστά δεξιά ρόδα", "Πίσω αριστερή ρόδα", "Πίσω δεξιά ρόδα"}, {"Front left wheel", "Front right wheel", "Rear left wheel", "Rear right wheel"}};
        const float bent = broken.wheel[size_t(wheel)];
        add(names[Language::now][wheel], bent < 0.02f ? std::string(tr("εντάξει", "fine")) : (bent > 0.5f ? tr("χαλασμένη", "broken") : tr("στραβή", "bent")), [] {});
        if (bent > 0.09f) repair(RoadsideRepair::Kind::Tyre, wheel, tr("Βάλε τη ρεζέρβα", "Put on the spare wheel"));
    }
    common();
    music();
}

// Where the work of this step is done, and how the person stands there
bool Game::repairSpot(DVec3& at, float& heading) const {
    if (!m_repair.active()) return false;
    const CarPlaces c = carPlaces();
    const CarPose& pose = m_vehicle.pose();
    Vec3 p, look;
    switch (m_repair.step().place) {
        case RepairPlace::Hood: p = {0.25f, 0, c.front - 0.30f}, look = {-0.05f, 0, 1}; break;
        case RepairPlace::Trunk: p = {0.10f, 0, c.rear + 0.32f}, look = {-0.05f, 0, -1}; break;
        case RepairPlace::Filler: p = {c.half + 0.34f, 0, c.wheel[3].z + 0.05f}, look = {-1, 0, 0}; break;
        case RepairPlace::Wheel: {
            const int w = m_repair.wheel();
            const float side = w & 1 ? 1.0f : -1.0f;
            p = {side * (c.half + 0.52f), 0, c.wheel[w].z + 0.10f}, look = {-side, 0, -0.1f};
            break;
        }
    }
    const Vec3 f = rotate(pose.rotation, look);
    at = pose.position + rotate(pose.rotation, p);
    heading = std::atan2(f.x, -f.z);
    return true;
}

void Game::onFoot(float dt) {
    if (!m_vehicle.ready() || m_state == State::Menu || m_state == State::Paused || m_state == State::Shop || m_state == State::Scene) return;
    auto pressed = [&](Action a) { return m_controls.pressed(a); };
    const bool out = m_foot.outside(), idle = m_controls.device() != InputDevice::Gamepad;
    const float speed = std::fabs(m_vehicle.physics().speed());
    if (m_wantOut > 0) {
        m_wantOut -= dt;
        if (out || pressed(Action::Throttle)) m_wantOut = 0; // the driver goes on
        else if (speed <= 0.6f) leaveCar(0);
    }
    if (pressed(Action::Interact) && !out && !m_footMenu && speed > kSlow) m_ui.message(tr("Κόψε ταχύτητα πρώτα", "Slow down first"), 2);
    else if (pressed(Action::Interact) && (!out || m_foot.walking() || m_foot.stage() == OnFoot::Stage::Working)) {
        m_footMenu = !m_footMenu;
        m_choice = 0;
        if (m_footMenu) m_audio.cue(Cue::Move);
    }
    if (m_foot.stage() == OnFoot::Stage::Leaving || m_foot.stage() == OnFoot::Stage::Entering) m_footMenu = false;
    footChoices();
    if (m_footMenu && m_choices.empty()) m_footMenu = false;
    WalkInput in;
    const bool chose = m_footMenu;
    if (out) {
        in.move = m_controls.walk();
        in.run = m_controls.held(Action::Run);
        const float mouse = m_controls.settings.mouseSpeed;
        in.look = {m_controls.mouse.dx * 0.0026f * mouse + m_controls.look().x * dt * 2.6f, m_controls.mouse.dy * 0.0022f * mouse - m_controls.look().y * dt * 1.8f};
        in.zoom = m_controls.mouse.wheel;
        if (m_haveWalk) in.move = m_testWalk, in.run = m_testRun;
    }
    if (m_footMenu) { // the keys belong to the menu
        in.move = {};
        const int n = int(m_choices.size()), step = m_controls.menu.y;
        if (step) m_choice = (m_choice + step + n) % n, m_audio.cue(Cue::Move);
        m_choice = std::clamp(m_choice, 0, n - 1);
        if (m_controls.menu.accept || (idle && pressed(Action::Use))) {
            m_audio.cue(Cue::Accept);
            const auto run = m_choices[size_t(m_choice)].run;
            const bool stay = m_choices[size_t(m_choice)].value != "" || m_choices[size_t(m_choice)].text.starts_with(tr("Άνοιξε", "Open")) || m_choices[size_t(m_choice)].text.starts_with(tr("Κλείσε", "Close"));
            run();
            if (!stay || m_repair.active()) m_footMenu = false;
            footChoices();
        } else if (m_controls.menu.back) m_footMenu = false;
    }
    m_footPrompt.clear();
    m_footProgress = -1;
    // In the car one key is enough to get out; beside a pump it calls the man of the station
    if (!m_footMenu && !out && m_foot.stage() == OnFoot::Stage::Seated && (m_state == State::Driving || m_policeTest) && barnPrompt()) {
    } else if (!out && !m_footMenu && m_foot.stage() == OnFoot::Stage::Seated && !m_missions.closedRoad() && !(m_station < 9 && m_vehicle.fuel < 0.99f)) {
        if (speed < 0.6f && m_state == State::Driving) m_footPrompt = tr("Βγες από το αυτοκίνητο", "Get out");
        if (idle && !chose && pressed(Action::Use)) leaveCar(0);
    }
    if (m_foot.walking() || m_foot.stage() == OnFoot::Stage::Working) {
        const Vec3 p = m_foot.inCar(m_vehicle);
        const CarPlaces c = carPlaces();
        DVec3 at;
        float heading;
        if (!m_repair.active() && !m_footMenu && m_foot.walking() && barnPrompt()) {
            // a forgotten car
        } else if (!m_repair.active() && !m_footMenu && placePrompt(dt)) {
            // a dealer, a workshop or a petrol pump
        } else if (repairSpot(at, heading)) {
            const RepairStep& s = m_repair.step();
            const float away = float(std::hypot(at.x - m_foot.feet().x, at.z - m_foot.feet().z));
            m_footSpot = at + Vec3{0, 0.9f, 0};
            const bool closed = s.open && ((s.place == RepairPlace::Hood && opens(CarPiece::Hood) && m_foot.open().hood < 0.9f) || (s.place == RepairPlace::Trunk && opens(CarPiece::Trunk) && m_foot.open().trunk < 0.9f));
            const bool near = away < 1.1f || m_foot.stage() == OnFoot::Stage::Working;
            m_footPrompt = near ? (closed ? (s.place == RepairPlace::Hood ? tr("Άνοιξε το καπό", "Open the hood") : tr("Άνοιξε το πορτμπαγκάζ", "Open the trunk")) : tr("Κράτα πατημένο", "Hold")) : tr("Πήγαινε στο σημάδι", "Go to the mark");
            const bool held = m_controls.held(Action::Use) || m_testHold;
            if (near && closed) {
                if (pressed(Action::Use) || m_testHold) (s.place == RepairPlace::Hood ? m_foot.want.hood : m_foot.want.trunk) = 1;
            } else if (near) {
                if (held && m_foot.walking()) m_foot.work(s.how, at, heading);
                else if (held && m_foot.busy()) {
                    const int before = m_repair.number();
                    if (m_repair.work(dt)) endRepair();
                    else if (m_repair.number() != before) {
                        m_audio.cue(Cue::Accept);
                        const RepairStep& next = m_repair.step();
                        if (next.place != s.place || std::string(next.how) != s.how) m_foot.rest();
                    }
                } else if (!held && m_foot.stage() == OnFoot::Stage::Working) m_foot.rest();
                if (m_repair.active()) m_footProgress = m_repair.progress();
            }
        } else {
            const bool beside = std::fabs(p.x) > c.half - 0.2f && std::fabs(p.x) < c.half + 1.5f && p.z > c.eye.z - 1.3f && p.z < c.eye.z + 1.2f;
            if (beside && !m_footMenu && m_vehicle.hoist <= 0) {
                m_footPrompt = tr("Μπες στο αυτοκίνητο", "Get in");
                if (pressed(Action::Use)) enterCar();
            }
        }
    }
    m_foot.update(m_vehicle, carPlaces(), in, dt);
    carNow().setOpen(m_foot.open());
}

void Game::endRepair() {
    const RoadsideRepair::Kind kind = m_repair.kind();
    CarDamage d = m_shown.damage;
    if (kind == RoadsideRepair::Kind::Tyre) d.mendWheel(m_repair.wheel());
    if (kind == RoadsideRepair::Kind::Engine) d.mendEngine();
    if (kind == RoadsideRepair::Kind::Water) d.mendRadiator(), m_vehicle.heat = std::min(m_vehicle.heat, 0.4f);
    if (kind == RoadsideRepair::Kind::Fuel) m_vehicle.fuel = std::min(m_vehicle.fuel + 5 / m_vehicle.tank(), 1.0f), m_garage.active().fuel = m_vehicle.fuel;
    m_log.add(Stat::Repairs);
    m_garage.pay(RoadsideRepair::price(kind), tr("Επισκευή στον δρόμο", "Repair beside the road"));
    m_shown.damage = d;
    m_garage.active().damage = d;
    carNow().setDamage(d);
    m_vehicle.setDamage(d);
    m_repair.cancel();
    m_foot.rest();
    m_audio.cue(Cue::Accept);
    m_ui.message(tr("Έτοιμο. Μπορείς να συνεχίσεις τον δρόμο σου.", "Done. You can go on now."), 4);
    log::info("repair beside the road done: %d", int(kind));
}

void Game::seatAgain() { // the car or the player was put to another place
    if (!m_vehicle.ready()) return;
    m_foot.reset(m_vehicle);
    m_repair.cancel();
    m_footMenu = false;
    m_wantOut = 0;
}

void Game::fillFoot(FootView& v) const {
    v.outside = m_foot.outside();
    v.menu = m_footMenu;
    v.title = m_footTitle;
    for (const FootChoice& c : m_choices) v.rows.push_back({c.text, c.value});
    v.chosen = m_choice;
    v.prompt = m_footPrompt;
    v.progress = m_footProgress;
    fillPlaces(v);
    if (m_repair.active()) {
        v.task = tr(m_repair.step().greek, m_repair.step().english);
        v.step = m_repair.number() + 1, v.steps = m_repair.count();
        v.spot = m_footSpot, v.haveSpot = m_foot.outside();
    }
    if (!v.outside) {
        if (m_vehicle.boiled()) v.warning = tr("Ο κινητήρας έβρασε. Βγες έξω (Y) και δες το νερό.", "The engine boiled. Get out (Y) and look at the water.");
        else if (m_vehicle.heat > 0.8f) v.warning = tr("Ο κινητήρας ζεσταίνεται πολύ", "The engine is getting too hot");
        else if (m_vehicle.fuel <= 0 && m_vehicle.cylinders() > 0) v.warning = tr("Έμεινες από βενζίνη. Βγες έξω (Y): έχεις μπιτόνι πίσω.", "Out of petrol. Get out (Y): there is a can in the boot.");
    }
}

} // namespace gcs

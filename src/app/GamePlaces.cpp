// Places of the world where the player does something on foot: car dealer, workshop, petrol station
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

namespace {
constexpr float kHose = 6.4f, kHoist = Places::kLift;
double flat(DVec3 a, DVec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
std::string amount(float v) { // 12,40
    std::string s = format("%.2f", double(v));
    if (!Language::now) std::replace(s.begin(), s.end(), '.', ',');
    return s;
}
} // namespace

DVec3 Game::player() const { return m_foot.outside() ? m_foot.feet() : m_vehicle.pose().position; }

double Game::floorAt(DVec3 p) const { // under somebody's feet
    const GroundHit h = m_vehicle.world().ray(p + Vec3{0, 1.1f, 0}, {0, -2.6f, 0});
    return h.hit ? p.y + 1.1 - double(h.distance) : p.y;
}

// ------------------------------------------------------------ cars on show
std::string Game::otherDetailed(uint32_t any) const { // one of the detailed cars that the player does not drive now
    const int own = CarCatalogue::detail(m_shown.id);
    int k = int(any % uint32_t(CarCatalogue::kDetails));
    if (k == own) k = (k + 1) % CarCatalogue::kDetails;
    return CarCatalogue::kDetailed[k];
}
void Game::setStand(int k, const std::string& id, int paint) {
    Stand& s = m_stands[size_t(k)];
    if (s.body && s.id != id) m_vehicle.physicsWorld().removeVehicle(s.body), s.body = 0;
    s.paint = paint;
    if (s.id == id) return;
    s.id = id;
    s.model = -1;
    s.first = true;
    if (id.empty()) return;
    const CarOffer& o = m_catalogue.get(id);
    const auto& list = m_world.carModels();
    for (size_t i = 0; !o.model.empty() && i < list.size(); i++)
        if (list[i].name == o.model) s.model = int(i);
    if (s.model >= 0) {
        const TrafficModel& t = list[size_t(s.model)];
        s.body = m_vehicle.physicsWorld().addVehicle(t.lo, t.hi, t.front, t.rear, t.radius);
    } else {
        const CarData& d = o.data;
        const float w = d.axle[0].track * 0.5f, l = d.wheelbase * 0.5f;
        s.body = m_vehicle.physicsWorld().addVehicle({-d.half.x, 0.12f, d.front}, {d.half.x, 1.39f, d.rear}, {w, 0.33f, -l}, {w, 0.33f, l}, 0.33f);
    }
}

void Game::setVenue(const gr::Venue* v) {
    for (int k = 0; k < 3; k++) setStand(k, "", 0);
    for (Bystander& b : m_staff) b.clear();
    m_venue = v;
    if (!v) return;
    const Places& p = m_world.places();
    auto put = [&](size_t i, const char* who, const char* mark, const char* habit) {
        const VenueSpot s = p.spot(*v, mark);
        m_staff[i].place(m_people, who, s.place, s.heading, habit);
    };
    const uint32_t h = uint32_t(int64_t(v->x) * 73856093 ^ int64_t(v->z) * 19349663);
    if (v->kind == int(VenueKind::Dealer)) {
        put(0, "saleswoman", "clerk", "idle_f");
        put(1, "dealer", "seller", "idle");
        const auto& all = m_catalogue.all();
        const size_t third = std::max<size_t>(all.size() / 3, 1);
        for (int k = 0; k < 3; k++) {
            size_t i = std::min(size_t(k) * third + (h >> (k * 5)) % third, all.size() - 1);
            while (CarCatalogue::detailed(all[i].id)) i = i ? i - 1 : 3;
            const std::string id = k == 1 ? otherDetailed(h >> 21) : all[i].id;
            const VenueSpot s = p.spot(*v, k == 0 ? "car0" : (k == 1 ? "car1" : "car2"));
            m_stands[size_t(k)].place = s.place, m_stands[size_t(k)].heading = s.heading;
            setStand(k, id, int(h >> (12 + k * 3)) % (k == 1 ? 4 : int(streetPaints().size())));
        }
    } else {
        put(0, "woman", "clerk", "idle_f");
        put(1, "mechanic", "mechanic", "work_table");
        put(2, "mechanic", "mechanic2", "idle");
    }
}

void Game::drawStand(int pass, DVec3 origin) {
    if (m_standDetail < 0) return;
    CarRenderer& c = m_detailed[m_standDetail];
    const CarRenderer::State own = c.state();
    c.setState(m_standState);
    if (pass == 0) c.drawSurfaces(origin);
    else if (pass == 1) c.drawShadow(origin);
    else if (pass == 2) c.drawLit(origin);
    else c.drawGlass(origin);
    c.setState(own);
}

void Game::showCars() { // into the picture
    m_standDetail = -1;
    if (m_state != State::Shop && m_state != State::Scene && m_stands[1].id == m_shown.id && m_stands[1].model < 0) setStand(1, otherDetailed(0), 1); // there is one model of it, and the player has it
    for (Stand& s : m_stands) {
        if (s.id.empty()) continue;
        const Quat q = axisAngle({0, 1, 0}, -(s.heading + s.turn));
        if (s.body) m_vehicle.physicsWorld().guideVehicle(s.body, s.place, q, {});
        if (s.model < 0) {
            m_standDetail = CarCatalogue::detail(s.id);
            const CarData& d = m_catalogue.get(s.id).data;
            CarPose& p = m_standPose;
            p = CarPose();
            p.position = s.place;
            p.rotation = q;
            for (int i = 0; i < 4; i++) p.wheel[i].centre = {(i & 1 ? 0.5f : -0.5f) * d.axle[i / 2].track, d.axle[i / 2].tyre.radius, (i / 2 ? 0.5f : -0.5f) * d.wheelbase};
            m_standOpen = approach(m_standOpen, m_ui.showOpen && m_state == State::Shop ? 1.0f : 0.0f, m_step * 0.8f);
            CarRenderer::State& c = m_standState;
            c.openBefore = c.open, c.open = {{m_standOpen, m_standOpen}, m_standOpen, m_standOpen};
            c.paint = s.paint, c.leather = 0;
            c.lamps = CarLamps(), c.lamps.screens = 0; // nobody has switched it on
            continue;
        }
        MovingCar& o = s.car;
        const TrafficModel& t = m_world.carModels()[size_t(s.model)];
        o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
        o.model = s.model;
        o.position = s.place;
        o.x = rotate(q, {1, 0, 0}), o.y = {0, 1, 0}, o.z = rotate(q, {0, 0, 1});
        if (s.first || m_cut) o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z, s.first = false;
        o.paint = streetPaints()[size_t(std::clamp(s.paint, 0, int(streetPaints().size()) - 1))].colour;
        o.random = 0.13f;
        if (&s == &m_stands[1]) {
            m_standOpen = approach(m_standOpen, m_ui.showOpen && m_state == State::Shop && t.opens() ? 1.0f : 0.0f, m_step * 0.8f);
            for (int k = 0; k < 6; k++) o.open[k] = k > 1 && k < 4 && !t.rearDoors() ? 0 : m_standOpen;
        }
        m_moving.push_back(o);
    }
}

// ------------------------------------------------------------ dealer and workshop
void Game::openShop(const std::string& id) {
    if (!m_venue) return;
    if (m_trial.on) {
        if (m_venue == m_trialVenue) return endTrial(true);
        return m_ui.message(tr("Πρώτα δώσε πίσω το αυτοκίνητο του test drive", "First give back the car of the test drive"), 4);
    }
    m_footMenu = false;
    m_shopKind = m_venue->kind;
    if (m_shopKind == 2) { // the mechanic brings the car into the middle of the hall, its nose to the gate
        const VenueSpot bay = m_world.places().spot(*m_venue, "bay");
        if (m_vehicle.physics().engine().running()) m_vehicle.toggleEngine();
        m_vehicle.reset(m_world.places().world(*m_venue, {-0.1f, 0.03f, -1.2f}), wrapAngle(bay.heading + kPi));
        m_vehicle.physics().engine().reset(false);
        m_vehicle.select(Selector::Park);
        m_foot.want = CarOpen();
    }
    enter(State::Shop);
    m_ui.open(m_shopKind == 1 ? UIManager::Page::Dealer : UIManager::Page::Tune);
    m_ui.showOpen = false;
    m_shown3D = CarOpen();
    m_ui.shopOffer(m_catalogue, id);
}

void Game::shopCamera(float dt) {
    if (!m_venue) return;
    if (m_shopKind != 1) {
        {
            const CarOpen want = m_ui.lookOpen();
            for (int k = 0; k < 2; k++) m_shown3D.door[k] = approach(m_shown3D.door[k], want.door[k], dt * 1.3f);
            m_shown3D.hood = approach(m_shown3D.hood, want.hood, dt * 1.1f), m_shown3D.trunk = approach(m_shown3D.trunk, want.trunk, dt * 1.1f);
            if (!other()) carNow().setOpen(m_shown3D);
        }
        return menuCamera(dt);
    }
    Camera& c = m_input.camera;
    const Places& p = m_world.places();
    Stand& s = m_stands[1];
    if (!m_ui.look.id.empty()) setStand(1, m_ui.look.id, m_ui.look.paint);
    s.turn = wrapAngle(s.turn + dt * 0.22f);
    const bool lorry = m_ui.look.id == CarCatalogue::kScania; // twice as high as the cars
    const DVec3 eye = p.world(*m_venue, {4.7f, 1.75f, -2.9f}), to = p.world(*m_venue, {-1.6f, lorry ? 0.55f : -0.62f, 2.6f});
    const Vec3 d = to - eye, side = normalize(cross(d, Vec3{0, 1, 0}));
    c.position = eye;
    c.up = {0, 1, 0};
    c.forward = normalize(d - side * (lorry ? 2.1f : 1.45f)); // the car stands to the right of the menu
    c.fovY = radians(lorry ? 60.0f : 43.0f);
    c.zNear = 0.1f;
}

void Game::order(int kind) { // 1 repair, 2 parts and paint
    if (!m_venue || m_venue->kind != int(VenueKind::Workshop)) return;
    const VenueSpot lift = m_world.places().spot(*m_venue, "lift");
    m_job = ShopJob();
    m_job.kind = kind;
    m_job.work = kind == 1 ? 9.0f + 10 * (1 - m_garage.active().condition) : 8.0f;
    if (m_vehicle.physics().engine().running()) m_vehicle.toggleEngine();
    m_vehicle.reset(lift.place, lift.heading);
    m_vehicle.physics().engine().reset(false);
    m_vehicle.select(Selector::Park);
    m_foot.want = CarOpen();
    enter(State::Driving);
    if (!m_foot.outside()) {
        const VenueSpot s = m_world.places().spot(*m_venue, "talk");
        m_foot.put(m_vehicle, s.place, s.heading);
    }
    m_ui.black(1);
    m_met |= 1, m_noCar = true, m_talkWait = 8;
    say("woman", kind == 1 ? Moment::Repair : Moment::Parts, AudioScene::Talk::World, 101);
    m_ui.message(tr("Το αυτοκίνητο πάει στο ανυψωτικό", "The car goes on the lift"), 3);
}

void Game::workshopJob(float dt) {
    if (!m_job.kind) return;
    Places& places = m_world.places();
    if (!m_venue || m_venue->kind != int(VenueKind::Workshop)) { // the player has left: it is done meanwhile
        m_job.stage = 4;
    }
    Bystander& man = m_staff[2];
    m_job.time += dt;
    const float up = m_venue ? places.lifted(*m_venue) : 0;
    if (m_job.stage == 0 && m_job.time > 0.8f) {
        m_job.stage = 1;
        places.lift(m_venue, kHoist);
        auto at = [&](float x, float z) { return places.world(*m_venue, {x, 0.03f, z}); };
        man.go({at(-2.6f, -4.4f), at(-5.0f, -4.4f), at(-5.4f, -3.1f)}, wrapAngle(kPi - m_venue->yaw), "work");
    } else if (m_job.stage == 1 && up >= kHoist - 0.01f && man.arrived()) {
        m_job.stage = 2, m_job.time = 0;
    } else if (m_job.stage == 2 && m_job.time > m_job.work) {
        m_job.stage = 3;
        places.lift(m_venue, 0);
        auto at = [&](float x, float z) { return places.world(*m_venue, {x, 0.03f, z}); };
        const VenueSpot home = places.spot(*m_venue, "mechanic2");
        man.go({at(-5.0f, -4.4f), at(-2.6f, -4.4f), home.place}, home.heading, "idle");
        if (m_job.kind == 1) m_audio.cue(Cue::Accept);
        m_job.shown = true; // the repaired car, the new parts
        const CarTuning& t = m_garage.active().tuning;
        if (m_job.kind == 2 && m_settings.sound.song < 0 && t[Tune::DoorSound] + t[Tune::BootSound] + t[Tune::NoseSound] + t[Tune::RoofSound] > 0) nextSong(); // the mechanic tries the loudspeakers
    } else if (m_job.stage == 3 && up <= 0.005f) m_job.stage = 4;
    if (m_job.stage >= 1 && m_job.stage < 4) m_vehicle.hoist = std::max(up, 0.001f);
    if (m_job.stage == 4) {
        if (m_venue) places.lift(m_venue, 0);
        m_vehicle.hoist = 0;
        if (m_venue && flat(m_staff[2].feet(), player()) < 14) say("mechanic", Moment::Done, AudioScene::Talk::World, 103);
        m_job = ShopJob();
        m_ui.message(tr("Έτοιμο! Το αυτοκίνητό σου σε περιμένει.", "Done! Your car is waiting for you."), 4);
        m_audio.cue(Cue::Accept);
        save();
    }
}

void Game::finishJob() { // the player does not want to wait
    if (!m_job.kind || !m_venue) return;
    m_world.places().lift(nullptr, 0);
    const VenueSpot home = m_world.places().spot(*m_venue, "mechanic2");
    m_staff[2].place(m_people, "mechanic", home.place, home.heading, "idle");
    m_job.stage = 4;
    m_ui.black(1);
}

// ------------------------------------------------------------ petrol
void Game::findPumps() {
    m_pumps.clear();
    for (const WorldManager::Found& f : m_world.findObjects(gr::I_FUEL, player())) {
        if (flat(f.place, player()) > 45) break;
        const float s = std::sin(f.yaw), c = std::cos(f.yaw);
        auto at = [&](float x, float y, float z) { return f.place + Vec3{x * c + z * s, y, z * c - x * s}; };
        for (float island : {-3.3f, 3.3f})
            for (float x : {-1.02f, 1.02f})
                for (float q : {-1.0f, 1.0f}) m_pumps.push_back({at(island + x, 1.05f, q * 0.31f), at(island + x, 0, q * 0.86f), wrapAngle(q > 0 ? -f.yaw : kPi - f.yaw)});
    }
}

double Game::litrePrice() const { return m_garage.fuelPrice(m_garage.active()); }

DVec3 Game::filler(Vec3* outward) const {
    const CarPlaces c = carPlaces();
    const CarPose& p = m_vehicle.pose();
    if (outward) *outward = rotate(p.rotation, {1, 0, 0});
    return p.position + rotate(p.rotation, {c.half - 0.03f, 0.87f, c.wheel[3].z - 0.02f});
}

bool Game::startAttendant() {
    if (m_fuel.who || m_pumps.empty()) return false;
    const DVec3 at = filler();
    const PumpPlace* best = nullptr;
    for (const PumpPlace& p : m_pumps)
        if (flat(p.holder, at) < kHose - 0.5f && (!best || flat(p.holder, at) < flat(best->holder, at))) best = &p;
    if (!best) {
        m_ui.message(tr("Σταμάτα πιο κοντά στην αντλία", "Stop closer to the pump"), 3);
        return true;
    }
    m_fuel = Fuel();
    m_fuel.who = 2;
    m_fuel.pump = *best;
    if (!m_attendant.there()) m_attendant.place(m_people, "mechanic", best->stand, best->heading, "idle");
    m_attendant.go({best->stand}, best->heading, "idle");
    m_metAttendant = true;
    say("mechanic", Moment::Fill, AudioScene::Talk::World, 150);
    m_vehicle.startEngine();
    if (m_vehicle.physics().engine().running()) m_vehicle.toggleEngine();
    return true;
}

void Game::endFuel() {
    if (m_fuel.who == 2 && m_fuel.litres > 0.01f) say("mechanic", Moment::Filled, AudioScene::Talk::World, 150);
    if (m_fuel.litres > 0.01f) {
        m_log.add(Stat::Refuels);
        const double price = double(m_fuel.litres) * litrePrice();
        m_garage.pay(price, m_catalogue.get(m_shown.id).electric ? tr("Φόρτιση", "Charging") : tr("Καύσιμα", "Fuel"));
        m_ui.message(amount(m_fuel.litres) + (m_catalogue.get(m_shown.id).electric ? " kWh" : tr(" λίτρα", " litres")) + (m_garage.career() ? "   ·   -" + amount(float(price)) + " €" : ""), 4);
        m_audio.cue(Cue::Accept);
    }
    m_garage.active().fuel = m_vehicle.fuel;
    m_foot.carry(false);
    m_attendant.carry(false);
    m_world.places().noNozzle();
    m_fuel = Fuel();
}

bool Game::pour(float dt) { // false: full, or no more money
    const float tank = m_vehicle.tank(), rate = m_catalogue.get(m_shown.id).electric ? 4.0f : 2.3f;
    float l = std::min(rate * dt, (1 - m_vehicle.fuel) * tank);
    if (m_garage.career()) l = std::min(l, float(std::max(m_garage.money() / litrePrice() - double(m_fuel.litres), 0.0)));
    if (m_garage.career() && m_vehicle.fuel < 0.05f && m_garage.money() < litrePrice()) { // nobody stays on the road
        m_garage.active().fuel = m_vehicle.fuel;
        if (m_garage.fill(false)) m_vehicle.fuel = m_garage.active().fuel;
        return false;
    }
    m_fuel.litres += l;
    m_vehicle.fuel = std::min(m_vehicle.fuel + l / tank, 1.0f);
    m_garage.active().fuel = m_vehicle.fuel;
    return l > rate * dt * 0.05f;
}

void Game::petrol(float dt) {
    if ((m_pumpWait -= dt) < 0) m_pumpWait = 0.5f, findPumps();
    // somebody who works there
    if (m_pumps.empty()) {
        if (!m_fuel.who) m_attendant.clear();
    } else if (!m_attendant.there()) {
        const PumpPlace& p = m_pumps[0];
        const Vec3 aside = normalize(p.stand - m_pumps[2].stand); // beside the island
        m_attendant.place(m_people, "mechanic", p.stand + aside * 1.1f, p.heading + kPi, "idle");
    }
    if (m_attendant.there()) {
        const bool close = m_foot.walking() && flat(m_attendant.feet(), m_foot.feet()) < 2.2 && !m_fuel.who;
        const DVec3 me = m_foot.feet();
        m_attendant.face(close ? &me : nullptr);
        m_attendant.update(dt, [this](DVec3 p) { return floorAt(p); });
    }
    if (!m_fuel.who) return;
    Vec3 out;
    const DVec3 at = filler(&out), hand = at + out * 0.40f + Vec3{0, 0.05f, 0};
    const Quat into = fromAxes(cross(normalize(out * -1.0f + Vec3{0, -0.12f, 0}), Vec3{0, 1, 0}), {0, 1, 0}, out);
    if (m_fuel.who == 2) {
        const CarPlaces c = carPlaces();
        const CarPose& pose = m_vehicle.pose();
        auto inWorld = [&](Vec3 v) { return pose.position + rotate(pose.rotation, v); };
        const Vec3 from = rotate(conjugate(pose.rotation), m_fuel.pump.stand - pose.position), beside{c.half + 0.72f, 0, c.wheel[3].z - 0.02f};
        std::deque<DVec3> way;
        if (from.x < 0) way = {inWorld({-(c.half + 0.75f), 0, c.rear + 0.75f}), inWorld({c.half + 0.65f, 0, c.rear + 0.75f})};
        const Vec3 look = out * -1.0f;
        if (std::fabs(m_vehicle.physics().speed()) > 0.8f) return endFuel(); // drives away
        if (m_fuel.stage == 0 && m_attendant.arrived()) {
            m_fuel.stage = 1;
            way.push_back(inWorld(beside));
            m_attendant.carry(true, &hand);
            m_attendant.go(way, std::atan2(look.x, -look.z), "idle");
        } else if (m_fuel.stage == 1 && m_attendant.arrived()) {
            m_fuel.stage = 2;
        } else if (m_fuel.stage == 2 && !pour(dt)) {
            m_fuel.stage = 3;
            std::reverse(way.begin(), way.end());
            way.push_back(m_fuel.pump.stand);
            m_attendant.carry(true);
            m_attendant.go(way, m_fuel.pump.heading, "idle");
        } else if (m_fuel.stage == 3 && m_attendant.arrived()) {
            return endFuel();
        }
        const Grip g = rightHand(m_people, m_attendant.view());
        if (m_fuel.stage >= 1) m_world.places().nozzle(m_fuel.stage == 2 ? hand : g.place, m_fuel.stage == 2 ? into : g.rotation, m_fuel.pump.holder);
        return;
    }
    // The player holds it
    if (!m_foot.outside() || flat(m_foot.feet(), m_fuel.pump.holder) > kHose + 0.6) {
        m_ui.message(tr("Το λάστιχο δεν φτάνει πιο μακριά. Η αντλία κρεμάστηκε.", "The hose is not longer. The nozzle is back in its holder."), 3);
        if (m_foot.stage() == OnFoot::Stage::Working) m_foot.rest();
        return endFuel();
    }
    const bool pours = m_foot.stage() == OnFoot::Stage::Working;
    m_foot.carry(true, pours ? &hand : nullptr);
    PersonView v;
    m_foot.view(v, m_vehicle);
    const Grip g = rightHand(m_people, v);
    m_world.places().nozzle(m_foot.busy() ? hand : g.place, m_foot.busy() ? into : g.rotation, m_fuel.pump.holder);
}

// ------------------------------------------------------------ what the key F does here. True: something was found
bool Game::placePrompt(float dt) {
    const bool use = m_controls.pressed(Action::Use), held = m_controls.held(Action::Use) || m_testHold;
    const DVec3 me = m_foot.feet();
    if (m_fuel.who == 1) {
        Vec3 out;
        const DVec3 at = filler(&out), stand = at + out * 0.72f;
        const float away = float(flat(me, stand));
        const bool works = m_foot.stage() == OnFoot::Stage::Working;
        if (works || (away < 1.0f && m_vehicle.fuel < 0.999f)) {
            m_footPrompt = tr("Κράτα πατημένο", "Hold");
            if (held && m_foot.walking()) m_foot.work("pump", stand, std::atan2(-out.x, out.z));
            else if (works && (!held || (m_foot.busy() && !pour(dt)))) {
                m_foot.rest();
                if (held) m_audio.cue(Cue::Accept);
            }
        } else if (flat(me, m_fuel.pump.stand) < 1.3) {
            m_footPrompt = m_fuel.litres > 0.01f ? tr("Κρέμασε την αντλία και πλήρωσε ", "Hang up the nozzle and pay ") + amount(float(m_fuel.litres * litrePrice())) + " €" : tr("Κρέμασε την αντλία", "Hang up the nozzle");
            if (use) endFuel();
        } else {
            m_footPrompt = m_vehicle.fuel < 0.999f ? tr("Πήγαινε στην τάπα του ρεζερβουάρ", "Go to the filler of the car") : tr("Γύρνα την αντλία στη θέση της", "Bring the nozzle back");
        }
        m_footSpot = m_vehicle.fuel < 0.999f ? at : m_fuel.pump.holder;
        return true;
    }
    if (!m_foot.walking()) return false;
    if (!m_fuel.who)
        for (const PumpPlace& p : m_pumps) {
            if (flat(me, p.stand) > 0.95) continue;
            if (flat(filler(), p.holder) > kHose - 0.3) m_footPrompt = tr("Φέρε το αυτοκίνητο πιο κοντά στην αντλία", "Bring the car closer to the pump");
            else if (m_vehicle.fuel > 0.99f) m_footPrompt = tr("Το ρεζερβουάρ είναι γεμάτο", "The tank is full");
            else {
                m_footPrompt = tr("Πάρε την αντλία", "Take the nozzle") + (m_garage.career() ? "   ·   " + amount(float(litrePrice())) + (m_catalogue.get(m_shown.id).electric ? " €/kWh" : " €/L") : "");
                if (use) {
                    m_fuel = Fuel();
                    m_fuel.who = 1, m_fuel.pump = p;
                    if (m_vehicle.physics().engine().running()) m_vehicle.toggleEngine();
                    m_audio.cue(Cue::Accept);
                }
            }
            return true;
        }
    if (!m_venue) return false;
    const Places& places = m_world.places();
    if (m_job.kind) {
        if (m_job.stage < 3 && places.on(me) == m_venue) {
            m_footPrompt = tr("Μην περιμένεις, τελείωσέ το τώρα", "Do not wait, finish it now");
            if (use) finishJob();
            return true;
        }
        return false;
    }
    if (flat(me, places.spot(*m_venue, "talk").place) < 2.1) {
        if (m_venue->kind == int(VenueKind::Dealer)) {
            m_footPrompt = tr("Δες όλα τα αυτοκίνητα", "See all cars");
            if (use) openShop("");
        } else if (places.on(m_vehicle.pose().position) != m_venue) {
            m_footPrompt = tr("Φέρε το αυτοκίνητό σου στο συνεργείο", "Bring your car to the workshop");
        } else {
            m_footPrompt = tr("Επισκευή και μετατροπές", "Repairs and tuning");
            if (use) openShop("");
        }
        return true;
    }
    if (m_venue->kind == int(VenueKind::Dealer)) {
        for (const Stand& s : m_stands)
            if (!s.id.empty() && flat(me, s.place) < 4.1) {
                m_footPrompt = m_catalogue.get(s.id).title + (m_garage.career() ? "   ·   " + euro(m_catalogue.get(s.id).price) : "");
                if (use) openShop(s.id);
                return true;
            }
        if (m_staff[1].there() && flat(me, m_staff[1].feet()) < 1.7) {
            m_footPrompt = tr("Μίλα με τον πωλητή", "Talk to the salesman");
            if (use) openShop("");
            return true;
        }
    }
    return false;
}

void Game::places(float dt) { // every frame
    m_step = m_state == State::Paused ? 0 : dt;
    if (!m_vehicle.ready() || m_state == State::Paused) return;
    const auto& near = m_world.places().near();
    const DVec3 me = player();
    const gr::Venue* v = nullptr;
    if (!near.empty() && std::hypot(near[0]->x - me.x, near[0]->z - me.z) < 110) v = near[0];
    if (v != m_venue && m_state != State::Shop && m_state != State::Scene) setVenue(v);
    for (Bystander& b : m_staff) {
        if (!b.there()) continue;
        const bool close = m_foot.outside() && flat(b.feet(), me) < 2.7 && !(m_job.kind && &b == &m_staff[2]);
        b.face(close ? &me : nullptr);
        b.update(m_step, [this](DVec3 p) { return floorAt(p); });
    }
    workshopJob(m_step);
    petrol(m_step);
}

void Game::showPeople() {
    showCrowd();
    uint32_t number = 100;
    for (const Bystander& b : m_staff) {
        number++;
        if (b.there()) m_peoplePicture.add(number, b.view());
    }
    if (m_attendant.there()) m_peoplePicture.add(150, m_attendant.view());
    for (size_t i = 0; i < m_scene.people.size(); i++) m_peoplePicture.add(300u + uint32_t(m_scene.people[i].first), m_scene.people[i].second.view());
    for (const auto& [id, r] : m_remotes)
        if (r.there && r.person.there()) m_peoplePicture.add(200u + id, r.person.view());
}

void Game::fillStands(DVec3 origin) {
    int n = 0;
    auto add = [&](DVec3 p, float w) {
        if (n < 12) m_input.stands[n++] = Vec4(p - origin, w);
    };
    if (m_venue && m_vehicle.ready()) {
        for (const Stand& s : m_stands)
            if (!s.id.empty() && (s.model >= 0 || s.id != m_shown.id)) add(s.place, s.heading + s.turn);
        const CarPose& p = m_vehicle.pose();
        const Vec3 f = rotate(p.rotation, {0, 0, -1});
        if (m_vehicle.hoist < 0.4f) add(p.position, std::atan2(f.x, -f.z));
        if (m_foot.walking() || m_foot.stage() == OnFoot::Stage::Working) add(m_foot.feet(), 100);
        for (const Bystander& b : m_staff)
            if (b.there()) add(b.feet(), 100);
    }
    while (n < 12) m_input.stands[n++] = {0, 0, 0, -100};
}

void Game::fillPlaces(FootView& v) const {
    if (m_fuel.who) {
        const bool electric = m_catalogue.get(m_shown.id).electric;
        v.task = amount(m_fuel.litres) + (electric ? " kWh" : tr(" λίτρα", " litres")) + (m_garage.career() ? "     " + amount(float(double(m_fuel.litres) * litrePrice())) + " €" : "");
        v.progress = m_vehicle.fuel;
        v.steps = 0;
        v.spot = m_footSpot, v.haveSpot = m_fuel.who == 1;
    } else if (m_job.kind) {
        v.task = m_job.stage < 2 ? tr("Το αυτοκίνητο ανεβαίνει", "The car goes up") : (m_job.stage == 2 ? (m_job.kind == 1 ? tr("Ο μηχανικός επισκευάζει", "The mechanic repairs it") : tr("Ο μηχανικός βάζει τα εξαρτήματα", "The mechanic fits the parts")) : tr("Το αυτοκίνητο κατεβαίνει", "The car comes down"));
        v.progress = m_job.stage == 2 ? m_job.time / m_job.work : (m_job.stage > 2 ? 1.0f : 0.0f);
        v.steps = 0;
    }
}

} // namespace gcs

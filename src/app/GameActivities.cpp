// Everything there is to do besides driving from here to there: connects DriverLog, Discoveries, SkillChain and PoliceSystem with the game
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <SDL3/SDL.h>

namespace gcs {

namespace {
constexpr uint32_t kGold = 0xFFC93C, kGreen = 0x36D06A, kBlue = 0x3AA0FF, kOrange = 0xFF8A2A, kViolet = 0xB47BFF, kRed = 0xFF4B45;
std::string carTitle(const CarCatalogue& cars, const std::string& id) { return id.empty() ? "" : cars.get(id).title; }
} // namespace

void Game::jumped() { // the car was put to another place
    m_skill.reset();
    m_finds.jumped();
    m_police.clear();
}

void Game::workDone(const MissionSystem::Result& r) {
    log::info("work done: %s; %s; %.0f euro", r.title.c_str(), r.text.c_str(), r.money);
    raceSaid(r);
    const double km = double(r.metres) / 1000;
    if (isRace(r.kind)) {
        m_log.add(Stat::Races);
        const bool alone = r.kind == JobKind::Race && !m_missions.job().rivals;
        if (r.win && (r.kind != JobKind::Cup || !r.last)) m_log.add(Stat::Wins);
        if (r.medal == 1 && alone) m_log.add(Stat::Golds);
        if (r.kind == JobKind::Race && r.win && m_missions.job().stake) m_log.add(Stat::Bets);
        double xp = r.win ? 260 : (r.good ? 140 : 50);
        if (r.kind == JobKind::Cup && r.last && r.metres > 0) {
            if (r.win) m_log.add(Stat::Cups);
            xp += r.win ? 500 : (r.good ? 200 : 50);
        }
        if (r.kind == JobKind::Legend && r.win) {
            const bool first = !m_log.beaten(r.legend);
            m_log.beat(r.legend);
            xp += first ? 500 + 40 * legends()[size_t(std::clamp(r.legend, 0, int(legends().size()) - 1))].level : 100;
        }
        m_log.experience(xp, r.win ? tr("Νίκη", "Victory") : tr("Αγώνας", "Race"));
        return;
    }
    if (!r.good) return;
    m_log.add(Stat::Jobs);
    switch (r.kind) {
        case JobKind::Parcel: m_log.add(Stat::Parcels); break;
        case JobKind::Passenger: m_log.add(Stat::Passengers); break;
        case JobKind::Food: m_log.add(Stat::FoodRounds); break;
        case JobKind::Urgent: m_log.add(Stat::Urgent); break;
        case JobKind::Fragile: m_log.add(Stat::Fragile); break;
        case JobKind::Taxi: m_log.add(Stat::TaxiShifts); break;
        case JobKind::Vip: m_log.add(Stat::Vips); break;
        case JobKind::Cash: m_log.add(Stat::CashRuns); break;
        case JobKind::Film: m_log.add(Stat::Films); break;
        case JobKind::Haul: m_log.add(Stat::Hauls); break;
        default: break;
    }
    m_log.experience(120 + 45 * km, tr("Δουλειά", "Job"));
}

// While the car is driven or the player walks
void Game::activities(float dt) {
    const VehiclePhysics& p = m_vehicle.physics();
    const DVec3 place = p.position();
    const Vec3 velocity = p.velocity(), forward = rotate(p.rotation(), {0, 0, -1}), up = rotate(p.rotation(), {0, 1, 0});
    const bool outside = m_foot.outside();
    // Kilometres and other sums
    const float hour = m_progress.hour, way = float(std::hypot(place.x - m_countedPlace.x, place.z - m_countedPlace.z));
    if (way > 0.5f) {
        if (way < 30 && !outside) {
            const double km = double(way) / 1000;
            m_log.add(Stat::Kilometres, km);
            if (hour > 21 || hour < 6) m_log.add(Stat::NightKm, km);
            if (m_mapView.unpaved) m_log.add(Stat::DirtKm, km);
            if (m_weather.view().rain > 0.15f) m_log.add(Stat::RainKm, km);
            m_log.experience(km * 22);
        }
        m_countedPlace = place;
    }
    if (!outside && std::fabs(p.speed()) > 1) m_log.add(Stat::Hours, double(dt) / 3600);
    const bool firm = p.wheelsOnGround() >= 3 && up.y > 0.8f;
    m_steady = firm ? m_steady + dt : 0;
    if (m_steady > 0.6f && m_struck.speed < 1) m_log.reach(Stat::TopSpeed, std::floor(double(std::fabs(p.speed()) * 3.6f)));
    m_log.work(double(dt));

    // Points for the driving
    if (!outside) {
        DrivingNow& n = m_now;
        n.place = place, n.forward = forward, n.velocity = velocity;
        n.speed = p.speed(), n.sideways = p.sideSpeed();
        n.wheels = p.wheelsOnGround(), n.upright = up.y > 0.6f, n.dirt = m_mapView.unpaved;
        n.hit = m_struck.speed;
        n.limit = float(m_mapView.limit);
        n.half = (p.data().rear - p.data().front) * 0.5f, n.wide = p.data().half.x;
        n.others.clear();
        for (const TrafficSystem::Heard& h : m_traffic.heard(place, 45)) n.others.push_back({h.number + 64, h.position, h.velocity});
        uint32_t number = 1;
        for (const RivalSystem::Heard& h : m_rivals.heard()) n.others.push_back({number++, h.position, h.velocity});
        m_skill.update(n, m_log, dt);
    }

    // What there is to find
    Discoveries::Now q;
    q.place = outside ? m_foot.feet() : place;
    q.velocity = outside ? Vec3{} : velocity;
    q.drives = !outside;
    q.fair = !m_missions.closedRoad() && !m_race.on;
    m_finds.update(q, m_world, m_log, m_garage, dt);
    for (const Discoveries::Event& e : m_finds.events) {
        using Kind = Discoveries::Event::Kind;
        UIManager::Toast t;
        t.title = e.title, t.text = e.text, t.money = m_garage.career() ? e.money : 0, t.xp = e.xp, t.stars = e.stars;
        if (storyRuns() && (e.kind == Kind::Sight || e.kind == Kind::Island || e.kind == Kind::Trap || e.kind == Kind::Zone)) { // not over the task of the story
            m_ui.gain(e.title, e.xp, t.money);
            continue;
        }
        switch (e.kind) {
            case Kind::Coin:
                m_ui.gain(e.title, e.xp, t.money);
                m_audio.cue(Cue::Coin);
                m_shineTime = 0.5f, m_shine = e.place;
                continue;
            case Kind::Sight: t.head = tr("ΑΝΑΚΑΛΥΨΕΣ ΕΝΑ ΑΞΙΟΘΕΑΤΟ", "YOU DISCOVERED A SIGHT"), t.colour = kGold, t.seconds = 6.5f; break;
            case Kind::Island: t.head = tr("ΝΕΟ ΝΗΣΙ", "NEW ISLAND"), t.colour = kBlue; break;
            case Kind::Town: m_ui.gain(e.title, e.xp, t.money); continue;
            case Kind::Trap: t.head = tr("ΚΑΜΕΡΑ ΤΑΧΥΤΗΤΑΣ", "SPEED CAMERA"), t.colour = kViolet, t.showStars = true; break;
            case Kind::Zone: t.head = e.title.find("km/h") != std::string::npos ? tr("ΖΩΝΗ ΤΑΧΥΤΗΤΑΣ", "SPEED ZONE") : tr("ΖΩΝΗ ΝΤΡΙΦΤ", "DRIFT ZONE"), t.colour = kOrange, t.showStars = true; break;
            case Kind::Lost: m_ui.message(e.title + ": " + e.text, 3); continue;
            case Kind::Barn: t.head = tr("ΒΡΗΚΕΣ ΕΝΑ ΞΕΧΑΣΜΕΝΟ ΑΥΤΟΚΙΝΗΤΟ", "YOU FOUND A FORGOTTEN CAR"), t.colour = kOrange, t.seconds = 6; break;
        }
        m_ui.toast(t);
        m_audio.cue(e.stars >= 3 || e.kind == Kind::Sight || e.kind == Kind::Barn || e.kind == Kind::Island ? Cue::Level : Cue::Accept);
    }
    m_finds.events.clear();
    if (m_finds.over > 0) m_flash = 0.22f;

    // The police
    PoliceSystem::Now w;
    w.place = place, w.velocity = velocity, w.speed = p.speed(), w.limit = float(m_mapView.limit), w.hit = m_struck.speed;
    w.top = m_catalogue.get(m_shown.id).top / 3.6f * (1 + 0.03f * float(m_shown.tuning[Tune::Engine]));
    w.allowed = m_settings.driving.police && !m_missions.closedRoad() && !m_online.on() && !m_race.on && (m_state == State::Driving || m_policeTest);
    if (m_tale.stage == Tale::Stage::Playing) w.allowed = m_tale.kind == StoryKind::Escape;
    w.night = m_sky.night > 0.12f, w.wet = m_weather.view().wetness > 0.35f;
    if (m_finds.over > 0 && w.allowed) m_police.cameraFlash(m_finds.over);
    m_police.update(w, m_vehicle.physicsWorld(), dt);
    if (storyRuns() && m_tale.kind == StoryKind::Escape && (m_police.escaped || m_police.caught)) {
        const bool away = m_police.escaped;
        if (away) m_log.add(Stat::Escapes);
        m_police.began = m_police.more = m_police.escaped = m_police.caught = false;
        return endMission(away, tr("Σε έπιασαν", "They caught you"));
    }
    if (m_police.began || m_police.more) {
        m_ui.message(m_police.began ? tr("Αστυνομία! Σταμάτα, ή χάσε τους.", "Police! Stop, or lose them.") : tr("Ήρθε κι άλλο περιπολικό!", "Another patrol car has come!"), 4);
        m_audio.cue(Cue::Back);
    }
    if (m_police.escaped || m_police.caught) say("police", m_police.escaped ? Moment::Lost : Moment::Caught, m_police.escaped ? AudioScene::Talk::Phone : AudioScene::Talk::World, 2, m_police.escaped ? 0.7f : 1.4f), m_policeWait = 12;
    if (m_police.escaped) {
        const int heat = m_police.heat();
        m_log.add(Stat::Escapes);
        m_log.experience(250.0 * heat);
        UIManager::Toast t;
        t.head = tr("ΤΟΥΣ ΕΧΑΣΕΣ", "YOU LOST THEM"), t.title = tr("Ξέφυγες!", "Escaped!");
        t.text = format("%.0f ", double(m_police.time())) + tr("δευτερόλεπτα καταδίωξη", "seconds of pursuit");
        t.xp = 250.0 * heat, t.colour = kGreen;
        m_ui.toast(t);
        m_audio.cue(Cue::Level);
        log::info("police: escaped after %.0f s, heat %d", double(m_police.time()), heat);
    }
    if (m_police.caught) {
        const double fine = std::min(150.0 * m_police.heat() + std::floor(std::max(m_garage.money(), 0.0) * 0.03), 2500.0);
        const double paid = m_garage.career() ? std::min(fine, std::max(m_garage.money(), 0.0)) : 0;
        m_log.add(Stat::Caught);
        m_garage.pay(paid, tr("Κλήση της τροχαίας", "Fine of the traffic police"));
        UIManager::Toast t;
        t.head = tr("ΑΣΤΥΝΟΜΙΑ", "POLICE"), t.title = tr("Σε έπιασαν", "Caught"), t.colour = kRed;
        t.text = paid > 0 ? tr("Κλήση ", "Fine ") + euro(paid) : tr("Αυτή τη φορά μόνο παρατήρηση", "Only a warning this time");
        m_ui.toast(t);
        m_audio.cue(Cue::Back);
        log::info("police: caught after %.0f s, fine %.0f", double(m_police.time()), paid);
    }
    m_police.began = m_police.more = m_police.escaped = m_police.caught = false;

    // Beside a forgotten car
    m_barn = -1;
    const DVec3 me = outside ? m_foot.feet() : place;
    for (size_t i = 0; i < barnFinds().size(); i++) {
        DVec3 at;
        float heading;
        if (m_finds.barnPlace(i, at, heading) && std::hypot(at.x - me.x, at.z - me.z) < (outside ? 3.2 : 8.0) && std::fabs(p.speed()) < 1) m_barn = int(i);
    }
}

bool Game::barnPrompt() { // the key for a forgotten car. True: there is one
    if (m_barn < 0) return false;
    const BarnFind& b = barnFinds()[size_t(m_barn)];
    m_footPrompt = tr("Πάρε το ξεχασμένο ", "Take the forgotten ") + m_catalogue.get(b.car).title;
    if (m_controls.pressed(Action::Use)) {
        m_finds.takeBarn(size_t(m_barn), m_log, m_garage);
        log::info("forgotten car %s taken, %zu cars", b.car, m_garage.cars().size());
        m_barn = -1;
        m_footPrompt.clear();
        save();
    }
    return true;
}

// In every state of the game, also in the menu: levels, prizes, the present of the day
void Game::prizes() {
    if (m_garage.mode() == GarageSystem::Mode::None) return;
    size_t paid = 0;
    for (const DailyChallenge& c : m_garage.challenges()) paid += c.paid;
    if (paid > m_dailyPaid && m_dailyKnown) m_log.add(Stat::Dailies, double(paid - m_dailyPaid)), m_log.experience(200.0 * double(paid - m_dailyPaid), tr("Πρόκληση ημέρας", "Daily challenge"));
    m_dailyPaid = paid, m_dailyKnown = true;
    m_log.settle(m_garage);
    for (const std::string& car : m_log.presents)
        if (m_garage.gift(car, 0, 1)) log::info("present: %s", car.c_str());
    m_log.presents.clear();
    if (m_state == State::Menu || (m_state == State::Paused && m_log.news.empty()) || m_state == State::Scene || m_tale.stage != Tale::Stage::None) return; // shown when the player drives, after a mission of the story
    for (const DriverLog::News& n : m_log.news) {
        using Kind = DriverLog::News::Kind;
        UIManager::Toast t;
        t.title = n.title, t.text = n.text, t.money = m_garage.career() ? n.money : 0, t.xp = n.xp;
        switch (n.kind) {
            case Kind::Xp: m_ui.gain(n.title, n.xp, 0); continue;
            case Kind::Goal: t.head = tr("ΣΤΟΧΟΣ ΕΓΙΝΕ", "GOAL REACHED"), t.colour = kGreen, t.seconds = 3; break;
            case Kind::Level: t.head = tr("ΑΝΕΒΗΚΕΣ ΕΠΙΠΕΔΟ", "LEVEL UP"), t.colour = kBlue; break;
            case Kind::Achievement: t.head = tr("ΕΠΙΤΕΥΓΜΑ", "ACHIEVEMENT"), t.colour = kGold; break;
            case Kind::Chapter: t.head = tr("ΤΕΛΟΣ ΚΕΦΑΛΑΙΟΥ", "CHAPTER COMPLETE"), t.colour = kGold, t.seconds = 7; break;
            case Kind::Week: t.head = tr("ΕΓΙΝΕ", "DONE"), t.colour = kGreen; break;
            case Kind::Day: t.head = tr("ΚΑΛΩΣ ΗΡΘΕΣ", "WELCOME"), t.colour = kGold; break;
        }
        if (!n.car.empty()) t.text = tr("Δώρο για σένα: ", "A present for you: ") + carTitle(m_catalogue, n.car);
        m_ui.toast(t);
        if (n.kind != Kind::Goal) m_audio.cue(Cue::Level);
        log::info("news: %s %s, %s +%.0f euro +%.0f xp", t.head.c_str(), n.title.c_str(), n.text.c_str(), n.money, n.xp);
    }
    m_log.news.clear();
}

// Into the picture: coins, cameras, flags, forgotten cars, patrol cars with their lights
void Game::showActivities(float dt) {
    auto& things = m_world.places().things;
    things.clear();
    if (!m_vehicle.ready() || m_state == State::Shop) return;
    using Thing = Places::Thing;
    m_turnTime = std::fmod(m_turnTime + dt, 1000.0f);
    const DVec3 eye = m_input.camera.position;
    for (const Discoveries::Near& n : m_finds.near()) {
        if (!n.placed) continue;
        const Vec3 right{-n.along.z, 0, n.along.x};
        const float heading = std::atan2(n.along.x, -n.along.z);
        const Quat along = axisAngle({0, 1, 0}, -heading);
        switch (n.spot->kind) {
            case SpotKind::Coin: {
                const float t = m_turnTime * 2.1f + float(n.spot->id % 64);
                things.push_back({Thing::Coin, n.place + Vec3{0, 1.05f + 0.10f * std::sin(m_turnTime * 2.4f + float(n.spot->id % 7)), 0}, axisAngle({0, 1, 0}, std::fmod(t, 2 * kPi))});
                break;
            }
            case SpotKind::Trap: {
                DVec3 at = n.place + right * (n.half + 1.1f);
                if (const SurfacePoint g = m_world.surface(at.x, at.z); g.loaded) at.y = g.height;
                things.push_back({Thing::Camera, at, along});
                break;
            }
            case SpotKind::Speed:
            case SpotKind::Drift: {
                const Thing gate = n.spot->kind == SpotKind::Speed ? Thing::GateSpeed : Thing::GateDrift;
                const size_t last = n.line.size() - 1;
                const Vec3 end = normalize(Vec3(n.line[last] - n.line[last - 1]));
                for (int k = 0; k < 4; k++) {
                    const Vec3 d = k < 2 ? n.along : Vec3{end.x, 0, end.z}, r{-d.z, 0, d.x};
                    const bool other = k & 1;
                    DVec3 at = n.line[k < 2 ? 0 : last] + r * ((other ? -1.0f : 1.0f) * (n.half + 0.9f));
                    if (const SurfacePoint g = m_world.surface(at.x, at.z); g.loaded) at.y = g.height;
                    things.push_back({gate, at, axisAngle({0, 1, 0}, -std::atan2(d.x, -d.z) + (other ? kPi : 0))}); // the flags blow away from the road
                }
                break;
            }
            case SpotKind::Barn: break;
        }
    }
    // Forgotten cars
    m_barnCars.resize(barnFinds().size());
    for (size_t i = 0; i < m_barnCars.size(); i++) {
        BarnCar& b = m_barnCars[i];
        DVec3 at;
        float heading = 0;
        if (!m_finds.barnPlace(i, at, heading) || std::hypot(at.x - eye.x, at.z - eye.z) > 330) {
            if (b.body) m_vehicle.physicsWorld().removeVehicle(b.body - 1), b.body = 0;
            b.shown.model = -1;
            continue;
        }
        const BarnFind& f = barnFinds()[i];
        const auto& list = m_world.carModels();
        MovingCar& o = b.shown;
        if (o.model < 0) {
            const std::string& model = m_catalogue.get(f.car).model;
            for (size_t k = 0; k < list.size(); k++)
                if (list[k].name == model) o.model = int(k);
            if (o.model < 0) continue;
            const TrafficModel& t = list[size_t(o.model)];
            if (!b.body) b.body = m_vehicle.physicsWorld().addVehicle(t.lo, t.hi, t.front, t.rear, t.radius) + 1;
            Vec3 n = m_world.surface(at.x, at.z).normal;
            const Vec3 z = normalize(Vec3{-std::sin(heading), 0, std::cos(heading)} - n * dot(Vec3{-std::sin(heading), 0, std::cos(heading)}, n)), x = normalize(cross(n, z));
            o.position = o.before = at;
            o.x = o.beforeX = x, o.y = o.beforeY = cross(z, x), o.z = o.beforeZ = z;
            const Vec3 paint = streetPaints()[size_t(f.paint) % streetPaints().size()].colour;
            o.paint = lerp(paint, Vec3{0.20f, 0.15f, 0.10f}, 0.55f); // years of dust
            o.steer = 0.35f, o.random = 0.6f;
            if (list[size_t(o.model)].opens()) o.open[4] = 0.55f;
        }
        m_vehicle.physicsWorld().guideVehicle(b.body - 1, o.position, fromAxes(o.x, o.y, o.z), {});
        m_moving.push_back(o);
    }
    // The police
    m_moving.insert(m_moving.end(), m_police.cars().begin(), m_police.cars().end());
    m_beaconsBefore.resize(m_police.beacons().size());
    for (size_t i = 0; i < m_police.beacons().size(); i++) {
        const PoliceSystem::Beacon& b = m_police.beacons()[i];
        Vec3 step = b.place - m_beaconsBefore[i];
        if (length(step) > 8 || m_cut) step = {};
        m_beaconsBefore[i] = b.place;
        things.push_back({Thing::Bar, b.place, b.rotation, 0, step});
        things.push_back({Thing::BarLeft, b.place, b.rotation, b.left, step});
        things.push_back({Thing::BarRight, b.place, b.rotation, b.right, step});
    }
    // A coin leaves some sparks
    if (m_shineTime > 0) {
        m_shineTime = 0;
        for (int i = 0; i < 26; i++) {
            const float a = float(i) * 2.399f, r = 1.0f + 1.6f * std::fmod(float(i) * 0.37f, 1.0f);
            Particle s;
            s.position = m_shine + Vec3{0, 1.1f, 0};
            s.velocity = Vec3{std::cos(a) * r, 1.2f + 2.4f * std::fmod(float(i) * 0.61f, 1.0f), std::sin(a) * r} + m_vehicle.velocity() * 0.75f;
            s.size = 0.022f, s.growth = 0, s.life = 0.55f + 0.3f * std::fmod(float(i) * 0.23f, 1.0f), s.alpha = 1, s.colour = {1.0f, 0.66f, 0.18f}, s.drag = 1.2f, s.lift = -7, s.glow = 26;
            m_particles.add(s);
        }
    }
}

void Game::policeLamps(DVec3 origin) { // their light on the road and the houses
    if (m_sky.night < 0.05f) return;
    for (const PoliceSystem::Beacon& b : m_police.beacons()) {
        const float bright = std::max(b.left, b.right);
        if (bright <= 0 || length(Vec3(b.place - m_input.camera.position)) > 160) continue;
        Lamp l;
        l.position = b.place + rotate(b.rotation, {b.left > b.right ? -0.33f : 0.33f, 0.25f, 0}) - origin;
        l.range = 26;
        l.colour = Vec3{0.05f, 0.16f, 1.0f} * (2.6f * bright);
        m_input.lamps.push_back(l);
    }
}

// Marks on the small map and the big one
void Game::activityMarks() {
    auto colour = [](uint32_t c) { return Vec3{float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255}; };
    for (const PoliceSystem::Beacon& b : m_police.beacons()) m_mapView.marks.push_back({b.place, std::fmod(m_turnTime * 2, 1.0f) < 0.5f ? colour(kRed) : colour(0x3A6BFF), 1.0f});
    for (const Discoveries::Near& n : m_finds.near()) {
        const DVec3 at{n.spot->x, 0, n.spot->z};
        switch (n.spot->kind) {
            case SpotKind::Coin: m_mapView.marks.push_back({n.placed ? n.place : at, colour(kGold), 0.55f}); break;
            case SpotKind::Trap: m_mapView.marks.push_back({n.placed ? n.place : at, colour(kViolet), 0.8f}); break;
            case SpotKind::Speed: m_mapView.marks.push_back({n.placed ? n.line[0] : at, colour(kOrange), 0.8f}); break;
            case SpotKind::Drift: m_mapView.marks.push_back({n.placed ? n.line[0] : at, colour(0xFF5FA8), 0.8f}); break;
            case SpotKind::Barn: break; // must be found
        }
    }
}

void Game::activityCommands() {
    m_script.add("log", [this](const Script::Arguments& a) { // name of a sum, how much is added: as if it was driven
        for (int i = 0; i < kStats; i++)
            if (!a.empty() && a[0] == statInfo(Stat(i)).id) statInfo(Stat(i)).best ? m_log.reach(Stat(i), Script::real(a, 1)) : m_log.add(Stat(i), Script::real(a, 1));
        if (a.empty()) log::info("level %d, %.0f xp of %.0f, chapter %d, %d achievements, till %.1f of %.0f", m_log.level(), m_log.xp(), DriverLog::need(m_log.level()), m_log.chapter(), m_log.achieved(), m_log.till(), m_log.most());
        if (a.empty())
            for (int i = 0; i < kStats; i++)
                if (m_log.value(Stat(i)) > 0) log::info("  %s %.3f", statInfo(Stat(i)).id, m_log.value(Stat(i)));
    });
    m_script.add("drive", [this](const Script::Arguments&) { enter(State::Driving), m_ui.black(0); }); // after "play": as with the first tile of the menu
    m_script.add("xp", [this](const Script::Arguments& a) { m_log.experience(Script::real(a, 0), "test"); });
    m_script.add("police", [this](const Script::Arguments& a) { // heat: they come now; 0: they go
        m_policeTest = true;
        const int heat = int(Script::number(a, 0, 1));
        if (!heat) return m_police.clear();
        PoliceSystem::Now w;
        w.place = m_vehicle.physics().position(), w.velocity = m_vehicle.velocity(), w.speed = m_vehicle.physics().speed();
        m_police.start(heat, w);
    });
    m_script.add("hunt", [this](const Script::Arguments&) {
        log::info("police: state %d, heat %d, nearest %.0f m, losing %.2f, catching %.2f, attention %.2f, %.0f s; own speed %.0f km/h", int(m_police.state()), m_police.heat(), double(m_police.nearest()), double(m_police.losing()), double(m_police.catching()),
                  double(m_police.attention()), double(m_police.time()), double(m_vehicle.physics().speed() * 3.6f));
    });
    m_script.add("near", [this](const Script::Arguments& a) { // coin trap speed drift barn sight legend [number]: the car goes to the nearest one, 120 m before it
        const std::string k = a.empty() ? "" : a[0];
        const size_t n = size_t(std::max(Script::number(a, 1), 0.0f));
        const DVec3 me = m_vehicle.physics().position();
        double x = 0, z = 0;
        if (k == "sight" || k == "legend") {
            const bool s = k == "sight";
            if (n >= (s ? sights().size() : legends().size())) return;
            x = s ? sights()[n].x : legends()[n].x, z = s ? sights()[n].z : legends()[n].z;
        } else {
            const Spot* s = nullptr;
            if (k == "barn") s = m_finds.barnSpot(n);
            else {
                const auto list = m_finds.around(k == "coin" ? SpotKind::Coin : (k == "trap" ? SpotKind::Trap : (k == "speed" ? SpotKind::Speed : SpotKind::Drift)), me, n + 1);
                if (n < list.size()) s = list[n];
            }
            if (!s) return log::warn("no such place");
            x = s->x, z = s->z;
            float goal[3];
            Discoveries::goals(*s, goal);
            log::info("%s %08x at %.0f %.0f, limit %d, length %.0f, goals %.0f %.0f %.0f", k.c_str(), s->id, x, z, s->limit, double(s->length), double(goal[0]), double(goal[1]), double(goal[2]));
        }
        loadWorldAround({x, 0, z});
        placeOnRoad(x, z, 0, true);
    });
    m_script.add("before", [this](const Script::Arguments& a) { // coin trap speed drift barn [m]: so far before the nearest one that is loaded, looking at it
        const std::string k = a.empty() ? "" : a[0];
        const float away = Script::number(a, 1, 40);
        const Discoveries::Near* best = nullptr;
        double least = 1e18;
        const DVec3 me = m_vehicle.physics().position();
        for (const Discoveries::Near& n : m_finds.near()) {
            const char* const names[] = {"coin", "trap", "speed", "drift", "barn"};
            const double d = std::hypot(n.place.x - me.x, n.place.z - me.z);
            if (n.placed && k == names[int(n.spot->kind)] && d < least) least = d, best = &n;
        }
        if (!best) return log::warn("no %s is near", k.c_str());
        const DVec3 at = best->place - best->along * away;
        placeOnRoad(at.x, at.z, std::atan2(best->along.x, -best->along.z), true);
        if (best->spot->length > 0) log::info("  %.0f m long, ends at %.0f %.0f", double(best->way.back()), best->line.back().x, best->line.back().z);
        log::info("before %s at %.1f %.1f %.1f", k.c_str(), best->place.x, best->place.y, best->place.z);
    });
    m_script.add("finds", [this](const Script::Arguments&) {
        log::info("finds: ready %d, %zu near; %zu coins, %zu cameras, %zu speed zones, %zu drift zones", m_finds.ready(), m_finds.near().size(), m_finds.count(SpotKind::Coin), m_finds.count(SpotKind::Trap), m_finds.count(SpotKind::Speed),
                  m_finds.count(SpotKind::Drift));
        for (const Discoveries::Near& n : m_finds.near()) log::info("  kind %d placed %d at %.0f %.0f %.1f", int(n.spot->kind), n.placed, n.placed ? n.place.x : n.spot->x, n.placed ? n.place.z : n.spot->z, n.place.y);
    });
    m_script.add("wait_finds", [this](const Script::Arguments&) { // until the places are known
        Discoveries::Now q;
        q.place = m_vehicle.physics().position(), q.drives = false;
        if (!m_finds.ready() && ++m_waited < 4000) SDL_Delay(5), m_finds.update(q, m_world, m_log, m_garage, 0.01f), m_script.again();
        else m_waited = 0;
    });
    m_script.add("legend", [this](const Script::Arguments& a) { // number: the race against this one
        m_missions.cancel(m_navigation);
        m_missions.challenge(int(Script::number(a, 0)), m_vehicle.pose().position, 1);
        for (int i = 0; i < 1200 && m_missions.looking(); i++) SDL_Delay(50), m_missions.collect();
        for (const Job& j : m_missions.offers())
            if (j.legend >= 0) log::info("legend %d: %.0f m to %s, begins %.0f m away", j.legend, double(j.route->length), j.to.c_str(), double(j.approach));
    });
    m_script.add("open_shop", [this](const Script::Arguments& a) { log::info("business %d: %d", int(Script::number(a, 0)), m_log.open(int(Script::number(a, 0)), m_garage)); });
    m_script.add("take_barn", [this](const Script::Arguments&) { m_controls.press(Action::Use); });
    m_script.add("offer_list", [this](const Script::Arguments&) {
        for (size_t i = 0; i < m_missions.offers().size(); i++) {
            const Job& j = m_missions.offers()[i];
            log::info("offer %zu: kind %d %s, %s to %s, %.0f m in %zu parts, %d euro, clock %.0f, rivals %d", i, int(j.kind), j.cargo.c_str(), j.from.c_str(), j.to.c_str(), double(j.length()), j.more.size() + 1, j.pay, double(j.express), j.rivals);
        }
    });
}

} // namespace gcs

// The player's cars, money and work: connects GarageSystem, MissionSystem and NavigationSystem with the car in the world
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <SDL3/SDL.h>

namespace gcs {

CarLook Game::activeLook() const {
    const OwnedCar& c = m_garage.active();
    return {c.id, c.paint, c.leather, c.tuning, c.damage};
}

CarSeat Game::seat() const {
    CarSeat s;
    if (!other()) {
        s.eye = carNow().marker("eye");
        const CarOffer& o = m_catalogue.get(m_shown.id);
        if (o.data.half.y > 1.48f) { // the Smart: short and high
            s.bonnet = {0, s.eye.y + 0.02f, s.eye.z - 1.05f};
            if (o.id == CarCatalogue::kScania) s.bonnet = {0, 2.55f, o.data.front - 0.35f}; // before the windscreen
            s.longer = (o.data.rear - o.data.front) - 4.79f;
            s.higher = (o.data.half.y - 1.39f) * 0.8f;
        }
        return s;
    }
    const TrafficModel& t = m_world.carModels()[size_t(m_model)];
    s.eye = t.eye;
    s.bonnet = {0, t.eye.y + 0.03f, t.eye.z - 1.08f};
    s.longer = (t.hi.z - t.lo.z) - 4.79f;
    s.higher = std::max(t.hi.y - 1.39f, -0.05f) * 0.8f;
    return s;
}

void Game::mount(const CarOffer& o, const CarTuning& t) { // the car with its parts, and its voice
    const CarData d = tuned(o.data, t);
    const int cylinders = d.engine.cylinders ? d.engine.cylinders : o.cylinders;
    m_vehicle.setCar(d, cylinders);
    EngineVoice& v = m_voice;
    v = EngineVoice();
    v.cylinders = cylinders;
    v.litres = d.engine.displacement * 1000;
    v.limit = d.engine.limit;
    v.recorded = o.id == CarCatalogue::kM4 && !t[Tune::Swap] ? 1.0f : (o.id == CarCatalogue::kM3 || cylinders == 6 ? 0.7f : 0.0f);
    v.diesel = o.data.engine.limit < 5000 && !t[Tune::Swap];
    v.super = d.engine.super;
    v.turbo = d.engine.boost;
    v.big = t[Tune::Charger] == 2 ? 1.0f : 0.0f;
    v.openValve = t[Tune::Charger] >= 2;
    v.pops = d.engine.pops;
    for (char c : o.id) v.seed = v.seed * 31 + uint32_t(c);
    if (!t[Tune::Swap]) ownVoice(v, o.id);
    else v.seed = uint32_t(t[Tune::Swap]) * 977, v.recorded = cylinders == 6 ? 0.7f : 0.0f, v.howl = t[Tune::Swap] == 6 ? 0.7f : 0.0f, v.raw = 0.35f, v.rasp = 0.6f, v.grit = 0.4f;
}

void Game::showCar(const CarLook& look) {
    const CarOffer& o = m_catalogue.get(look.id);
    if (o.id != m_shown.id) {
        int model = -1;
        const auto& list = m_world.carModels();
        for (size_t i = 0; !o.model.empty() && i < list.size(); i++)
            if (list[i].name == o.model) model = int(i);
        if (!o.model.empty() && model < 0) fatal("The model \"" + o.model + "\" is missing in data/props/traffic.bin. Unpack the whole folder of the game again.");
        m_model = model;
        seatAgain();
        mount(o, look.tuning);
        m_audio.moved();
        m_effects.reset();
        m_otherCar = MovingCar();
        m_view.cut();
        m_cut = true;
        log::info("car: %s", o.title.c_str());
    } else {
        bool parts = false; // that change the driving
        for (Tune t : {Tune::Engine, Tune::Exhaust, Tune::Tyres, Tune::Brakes, Tune::Height, Tune::Wheels, Tune::Splitter, Tune::Skirts, Tune::Spoiler, Tune::Diffuser, Tune::Swap, Tune::Charger, Tune::Cooler, Tune::Ecu, Tune::Gearbox, Tune::Bumper, Tune::Hood, Tune::Fenders,
                       Tune::Kit, Tune::DoorSound, Tune::BootSound, Tune::NoseSound, Tune::RoofSound})
            parts |= look.tuning[t] != m_shown.tuning[t];
        for (int k = kLorryTunes; k < kTunes; k++) parts |= look.tuning[Tune(k)] != m_shown.tuning[Tune(k)];
        parts |= look.tuning[Tune::Ecu] && !(look.tuning.ecu == m_shown.tuning.ecu);
        if (parts) mount(o, look.tuning);
    }
    if (o.id != m_shown.id || !(look.damage == m_shown.damage)) m_wreck.clear();
    m_shown = {o.id, look.paint, look.leather, look.tuning, look.damage};
    if (!other()) carNow().setPaint(look.paint, look.leather), carNow().setTuning(look.tuning);
    carNow().setDamage(look.damage);
    m_vehicle.setDamage(look.damage);
}

void Game::beginMode(int mode, bool again) {
    endTrial(false);
    if (m_state != State::Test) save();
    leaveStory();
    m_missions.cancel(m_navigation);
    m_navigation.stop();
    if (again || !m_save.loadGarage(mode, m_garage, m_log, m_finds, m_story)) {
        m_log.begin(), m_finds.begin(), m_story.begin();
        OwnedCar before = m_garage.active();
        bool first = m_garage.mode() == GarageSystem::Mode::None;
        m_garage.begin(mode == 1 ? GarageSystem::Mode::Career : GarageSystem::Mode::Free);
        if (first && mode == 2) m_garage.active().paint = before.paint, m_garage.active().leather = before.leather;
    }
    m_progress.mode = mode;
    m_dailyKnown = false;
    m_ui.noToasts();
    if (m_state != State::Test) {
        showCar(activeLook());
        save();
        m_ui.open(UIManager::Page::Main);
    } else {
        showCar(activeLook());
    }
}

void Game::updateGarage(float dt) {
    if (m_state == State::Test) return;
    // While the player looks at cars, the chosen one stands on the street
    CarLook wanted = activeLook();
    if (m_job.kind && !m_job.shown) return; // the change is seen when the mechanic has done it
    if (m_state != State::Driving && m_shopKind != 1 && !m_ui.look.id.empty()) wanted = m_ui.look;
    if (!(wanted == m_shown)) {
        m_lookTime += dt;
        if (wanted.id == m_shown.id || m_lookTime > 0.18f || m_state == State::Driving) showCar(wanted), m_lookTime = 0; // not for every row that is passed
    } else {
        m_lookTime = 0;
    }
    OwnedCar& c = m_garage.active();
    if (m_state == State::Driving) {
        c.fuel = m_vehicle.fuel;
        c.kilometres = m_vehicle.odometer;
        m_vehicle.condition = c.condition;
        for (int i = 0; i < 4; i++) c.tyres[size_t(i)] = m_vehicle.physics().wheel(i).tyre.wear;
    } else {
        for (int i = 0; i < 4; i++) m_vehicle.physics().setWear(i, c.tyres[size_t(i)]);
        m_vehicle.fuel = c.fuel;
        m_vehicle.odometer = c.kilometres;
        m_vehicle.condition = c.condition;
    }
    SDL_Time now = 0;
    SDL_DateTime t{};
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &t, true)) {
        m_garage.newDay(t.year * 10000 + t.month * 100 + t.day);
        m_log.day(t.year * 10000 + t.month * 100 + t.day, m_garage);
    }
    m_missions.collect();
}

void Game::fillOtherCar() {
    if (!other() || !m_vehicle.ready()) return;
    const CarPose& p = m_vehicle.pose();
    const CarLamps& l = m_haveTestLamps ? m_testLamps : m_vehicle.lamps();
    const TrafficModel& t = m_world.carModels()[size_t(m_model)];
    MovingCar& o = m_otherCar;
    const bool first = o.model != m_model;
    o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
    o.model = m_model;
    o.position = p.position;
    o.x = rotate(p.rotation, {1, 0, 0}), o.y = rotate(p.rotation, {0, 1, 0}), o.z = rotate(p.rotation, {0, 0, 1});
    if (first || m_cut) o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
    const auto& paints = streetPaints();
    o.paint = paints[size_t(std::clamp(m_shown.paint, 0, int(paints.size()) - 1))].colour;
    o.random = 0.37f;
    const bool front = m_vehicle.physics().data().drive[0] > 0.6f;
    o.spin = -p.wheel[front ? 0 : 2].spin; // these models turn the other way round
    o.steer = p.wheel[0].steer;
    o.steering = p.steering;
    for (int i = 0; i < 4; i++) o.travel[i] = p.wheel[i].centre.y - (i < 2 ? t.front.y : t.rear.y);
    o.head = std::max(l.low, l.high);
    o.tail = l.rear;
    o.brake = l.brake;
    o.left = std::max(l.left, 0.0f);
    o.right = std::max(l.right, 0.0f);
    const CarOpen& open = m_state == State::Shop ? m_shown3D : m_foot.open();
    const float lids[6] = {open.door[0], open.door[1], open.rear[0], open.rear[1], open.hood, open.trunk};
    std::copy(lids, lids + 6, o.open);
}

CarDamage::Body Game::body() const {
    const CarData& d = m_vehicle.physics().data();
    return {d.front, d.rear, d.half.x, d.half.y};
}

void Game::crash(Vec3 place, Vec3 across, Vec3 way, float speed) {
    const CarDamage::State before = m_shown.damage.state();
    CarDamage damage = m_shown.damage;
    damage.hit(place, across, way, speed, body());
    const CarDamage::State& now = damage.state();
    const CarPose& pose = m_vehicle.pose();
    const Vec3 v = m_vehicle.velocity(), spin = m_vehicle.physics().spin();
    int glass = 0;
    for (size_t i = 0; i < now.lamp.size(); i++) glass += now.lamp[i] && !before.lamp[i] ? 35 : 0;
    for (size_t i = 0; i < now.glass.size(); i++) glass += now.glass[i] == 2 && before.glass[i] < 2 ? 90 : (now.glass[i] > before.glass[i] ? 12 : 0);
    if (!other())
        for (int k = 1; k < kPieces; k++) {
            if (now.piece[size_t(k)] < 2 || before.piece[size_t(k)] == 2) continue;
            Vec3 middle, half;
            carNow().size(CarPiece(k), middle, half);
            const Vec3 off = rotate(pose.rotation, normalize(Vec3{middle.x * 0.8f, 0.5f, middle.z}));
            m_wreck.add(CarPiece(k), middle, half, pose.position, pose.rotation, v + off * std::min(1.0f + speed * 0.12f, 3.5f), spin + rotate(pose.rotation, {speed * 0.08f, way.x * speed * 0.10f, way.x * 1.5f}));
        }
    if (speed > 3) m_effects.splinters(pose.position + rotate(pose.rotation, place), v, rotate(pose.rotation, way) * -1.0f, glass, std::min(int(speed * 2.5f), 45), m_particles);
    m_shown.damage = damage;
    m_garage.active().damage = damage;
    carNow().setDamage(damage);
    m_vehicle.setDamage(damage);
}

// A long way: when a part of it has been driven, the next one begins further on
void Game::travel() {
    const Route* r = m_navigation.route();
    if (!r || !m_settings.driving.shortTrips || m_missions.closedRoad() || m_missions.clocked() || storyRuns() || m_trial.on || m_foot.outside()) return m_journey.clear();
    if (!m_journey.of(r)) {
        m_journey.plan(m_navigation.shared(), m_navigation.driven());
        m_travelTime = 0;
        if (m_journey.active()) {
            m_ui.message(tr("Μακρινό ταξίδι: οδηγείς τα κυριότερα κομμάτια, περίπου ", "A long trip: you drive the main parts, about ") + format("%.0f", double(m_journey.minutes())) + tr(" λεπτά", " minutes"), 7);
            log::info("journey: %.0f km in %zu parts, about %.1f minutes", double(r->length / 1000), m_journey.legs().size(), double(m_journey.minutes()));
        }
    }
    const int next = m_journey.due(m_navigation.driven());
    if (next < 0 || m_navigation.beside() > 40) return;
    const Journey::Leg& leg = m_journey.legs()[size_t(next)];
    const float before = m_navigation.driven(), now = std::fabs(m_vehicle.physics().speed());
    // Not on a crossing road: the nearest road there must go where the way goes
    float at = leg.from;
    DVec3 p;
    float heading = 0, speed = 20;
    for (int tries = 0; tries < 30; tries++, at += 90) {
        size_t i = size_t(std::clamp<ptrdiff_t>(std::lower_bound(r->along.begin(), r->along.end(), at) - r->along.begin(), 1, ptrdiff_t(r->points.size()) - 1));
        const Route::Point &a = r->points[i - 1], &b = r->points[i];
        const double t = r->along[i] > r->along[i - 1] ? double((at - r->along[i - 1]) / (r->along[i] - r->along[i - 1])) : 0;
        p = {a.x + (b.x - a.x) * t, 0, a.z + (b.z - a.z) * t};
        heading = std::atan2(float(b.x - a.x), float(a.z - b.z));
        speed = Journey::speed(*r, i);
        const RoadPoint q = m_world.roads().nearest(p.x, p.z, 30);
        const float along = std::atan2(q.direction.x, -q.direction.z), off = std::fabs(wrapAngle(along - heading));
        if (q.found && q.distance < 2.5f && std::min(off, std::fabs(off - kPi)) < 0.2f && !q.tunnel && !q.bridge) break;
    }
    const float skipped = at - before, hours = skipped / 1000 / 92;
    m_ui.journey(m_navigation.name(), before, at, r->length, 0);
    const uint64_t begin = SDL_GetTicksNS();
    loadWorldAround(p, 0, 1, true);
    while (m_options.step <= 0 && SDL_GetTicksNS() - begin < 1600000000ull && !m_quit) loading(1, ""), SDL_Delay(12); // long enough to read it
    m_ui.journey("", 0, 0, 1, 1);
    placeOnRoad(p.x, p.z, heading, true);
    m_vehicle.roll(clamp(now, speed * 0.75f, speed * 1.1f));
    m_navigation.jump(at);
    // Time, petrol and kilometres of the part that was not driven
    m_progress.hour = std::fmod(m_progress.hour + hours, 24.0f);
    const CarData& d = m_vehicle.physics().data();
    const float use = d.engine.electric ? 0.17f * d.mass / 1800 : (0.043f + d.mass * 0.000014f + d.engine.power * 6.0e-8f); // per kilometre
    m_vehicle.fuel = std::max(m_vehicle.fuel - use * skipped / 1000 / m_vehicle.tank(), std::min(m_vehicle.fuel, 0.09f));
    m_vehicle.odometer += double(skipped / 1000);
    for (int i = 0; i < 4; i++) m_vehicle.physics().setWear(i, std::min(m_vehicle.physics().wheel(i).tyre.wear + skipped / 1000 * 2.6e-5f, 1.25f));
    m_garage.active().fuel = m_vehicle.fuel, m_garage.active().kilometres = m_vehicle.odometer;
    m_rivals.clear();
    m_traffic.clear();
    m_lastPlace = m_vehicle.physics().position();
    m_autoRoute = nullptr;
    m_ui.black(1);
    m_cut = true;
    m_lastTick = SDL_GetTicksNS();
    m_ui.message(m_vehicle.fuel < 0.12f ? tr("Η βενζίνη τελειώνει. GPS: Κοντινότερο βενζινάδικο", "The petrol runs out. GPS: Nearest petrol station") : wayText(skipped) + tr(" πίσω σου. Μένουν ", " behind you. Still ") + wayText(r->length - at), 4);
    log::info("journey: part %d at %.1f km after %.1f minutes, %.0f km/h, fuel %.0f %%", next + 1, double(at / 1000), m_travelTime / 60, double(m_vehicle.physics().speed() * 3.6f), double(m_vehicle.fuel * 100));
}

void Game::career(float dt) {
    m_hitTime -= dt;
    if (!m_vehicle.ready() || !m_running) return;
    const VehiclePhysics& p = m_vehicle.physics();
    const DVec3 place = p.position();
    m_navigation.update(place, dt);
    travel();
    m_travelTime += double(dt);
    if (m_state != State::Driving && m_state != State::Test) return;
    if (m_auto) {
        const bool race = m_missions.phase() == MissionSystem::Phase::Countdown;
        if (!m_navigation.route() || race) m_testDriver.stop(), m_autoRoute.reset();
        else if (m_autoRoute != m_navigation.shared() && m_missions.phase() != MissionSystem::Phase::Loading) {
            m_autoRoute = m_navigation.shared();
            Vec3 f = rotate(p.rotation(), {0, 0, -1});
            if (m_navigation.driven() < 200 && std::fabs(wrapAngle(std::atan2(f.x, -f.z) - m_autoRoute->direction)) > 1.2f) placeOnRoad(m_autoRoute->points[0].x, m_autoRoute->points[0].z, m_autoRoute->direction, true); // this driver cannot turn round
            m_testDriver.start(m_map.core(), *m_autoRoute, m_vehicle, m_autoLimit, m_autoBend);
        }
        if (m_missions.phase() != m_autoPhase) {
            m_autoPhase = m_missions.phase();
            log::info("job: %s; at %.0f m of the way, %.1f s", m_missions.task().c_str(), double(m_navigation.driven()), double(m_missions.time()));
        }
    }
    if (m_navigation.failed()) {
        m_ui.message(tr("Δεν φτάνει δρόμος μέχρι εκεί. Πήγαινε πρώτα κοντά: κεντρικό μενού > Ταξίδι", "No road leads there. Go near it first: main menu > Travel"), 7);
        m_missions.cancel(m_navigation);
        m_navigation.stop();
    }
    // Hits
    m_struck.speed = std::min(m_struck.speed, m_fast * 1.15f + 0.6f); // a car that only leans on a wall breaks nothing
    m_fast = std::max(length(p.velocity()), m_fast - 25 * dt); // the speed before the hit
    if (m_struck.speed > 2.2f && m_hitTime <= 0) {
        m_hitTime = 0.5f;
        float damage = m_garage.hit(m_struck.speed);
        m_missions.hit(damage);
        const Quat back = conjugate(p.rotation());
        const Vec3 centre{0, p.data().gravityHeight, p.data().gravityZ()};
        crash(centre + rotate(back, m_struck.place), rotate(back, m_struck.across), rotate(back, m_struck.normal) * -1.0f, m_struck.speed);
        if (m_auto || m_state == State::Test) log::info("hit at %.1f %.1f %.1f: %.1f m/s, from %.1f %.1f %.1f of the car, speed %.0f km/h, %.1f m beside the way", place.x, place.y, place.z, double(m_struck.speed), double(m_struck.place.x), double(m_struck.place.y), double(m_struck.place.z), double(p.speed() * 3.6f), double(m_navigation.beside()));
        m_vehicle.condition = m_garage.active().condition;
        if (damage > 0.01f && m_garage.career()) m_ui.message(m_trial.on ? tr("Ζημιά! Στο τέλος πληρώνεις ", "Damage! At the end you pay ") + euro(std::min(std::ceil(m_garage.repairPrice(m_garage.active())), GarageSystem::kExcess)) : tr("Ζημιά! Επισκευή: ", "Damage! Repair: ") + euro(m_garage.repairPrice(m_garage.active())), 3);
    }
    // Way that was driven, for the challenges
    float metres = float(std::hypot(place.x - m_lastPlace.x, place.z - m_lastPlace.z));
    if (metres > 0.5f) {
        if (metres < 30) {
            float hour = m_progress.hour;
            m_garage.drive(metres, std::fabs(p.speed()) * 3.6f < float(m_mapView.limit) + 12, hour > 21 || hour < 6, m_mapView.unpaved);
        }
        m_lastPlace = place;
    }
    // Work
    m_missions.position = m_rivals.present() ? m_rivals.place() : 1;
    m_missions.starters = m_rivals.count();
    m_missions.order.clear();
    for (int k = 1; k <= m_rivals.count(); k++) m_missions.order.push_back(m_rivals.name(k));
    m_missions.style = float(m_log.value(Stat::DriftPoints) + 300 * m_log.value(Stat::NearMisses) + 200 * m_log.value(Stat::Overtakes) + 400 * m_log.value(Stat::Jumps));
    m_missions.update(place, p.speed(), p.acceleration(), dt, m_navigation, m_garage);
    if (m_missions.place) { // to the start line
        m_missions.place = false;
        const Route& r = *m_missions.way();
        placeOnRoad(r.points[0].x, r.points[0].z, r.direction, true);
        m_rivals.clear();
        if (const int count = m_missions.job().rivals) {
            m_traffic.clear();
            const CarOffer& o = m_catalogue.get(m_shown.id);
            const float pace = o.t100 * (1 - 0.07f * float(m_shown.tuning[Tune::Engine])) * (1 - 0.02f * float(m_shown.tuning[Tune::Tyres]));
            RivalSystem::Champion champion;
            const int l = m_missions.job().legend;
            const bool story = m_missions.job().kind == JobKind::Story && m_tale.mission >= 0;
            if (story) {
                const StoryMission& q = storyMissions()[size_t(m_tale.mission)];
                const float ease = 0.03f * float(std::min(m_story.fails, 8));
                champion = {q.kind == StoryKind::Duel ? tr(storyPerson(q.rival).greek, storyPerson(q.rival).english) : "", q.kind == StoryKind::Duel ? q.rivalCar : "", std::max(q.skill - ease, 0.08f), q.pace + ease, true, 200, -1};
                if (q.kind == StoryKind::Duel) champion.person = m_people.person(storyPerson(q.rival).model);
            }
            if (l >= 0) {
                const Legend& q = legends()[size_t(l)];
                champion = {tr(q.greek, q.english), q.car, q.skill, q.tuned};
                champion.person = legendPerson(l);
            }
            const uint32_t seed = m_missions.job().seed ? m_missions.job().seed : uint32_t(m_garage.earned()) * 7919u + uint32_t(int(r.points[0].x));
            m_rivals.line(m_map, r, count, m_shown.id, pace, seed, m_vehicle.physicsWorld(), l >= 0 || story ? &champion : nullptr);
        }
        m_ui.black(1);
        m_cut = true;
    }
    // The other drivers
    if (m_rivals.present()) {
        const bool racing = m_missions.closedRoad() || storyClears();
        if (m_missions.phase() == MissionSystem::Phase::Race) m_rivals.go();
        m_rivalsLeft = racing ? 0 : m_rivalsLeft + dt;
        if (!racing) m_rivals.end();
        float nearest = 1e9f;
        for (DVec3 q : m_rivals.positions()) nearest = std::min(nearest, length(q - place));
        if (m_rivalsLeft > 8 && nearest > 180) m_rivals.clear();
        else m_rivals.update(m_vehicle, m_sky.night > 0.12f, m_weather.view().wetness > 0.35f, dt);
    }
    if (m_missions.result.fresh) {
        m_missions.result.fresh = false;
        if (m_missions.result.kind == JobKind::Story) {
            workDone(m_missions.result);
            const bool win = m_missions.result.win;
            const std::string why = m_missions.result.text.empty() ? tr("Τερμάτισες ", "You finished ") + std::to_string(m_missions.position) + tr("ος", ".") : m_missions.result.text;
            return endMission(win, why);
        }
        m_ui.result(m_missions.result);
        workDone(m_missions.result);
        log::info("job done: %s, %s, %.0f euro; balance %.0f, fuel %.0f %%, condition %.0f %%", m_missions.result.title.c_str(), m_missions.result.text.c_str(), m_missions.result.money, m_garage.money(), double(m_vehicle.fuel * 100), double(m_garage.active().condition * 100));
        m_audio.cue(Cue::Accept);
        if (m_state == State::Driving) save();
    }
    if (!m_garage.news.empty() && !m_ui.speaking()) {
        m_ui.message(m_garage.news.front(), 4);
        m_garage.news.erase(m_garage.news.begin());
    }
    activities(dt);
    storyStep(dt);
    if (m_state == State::Driving || m_state == State::Test) trialStep(dt);
    if (m_state != State::Driving && m_state != State::Test) return; // a scene has begun
    // Petrol pumps
    m_stationWait -= dt;
    if (m_stationWait <= 0) {
        m_stationWait = 0.4f;
        auto list = m_world.findObjects(gr::I_FUEL, place);
        m_station = list.empty() ? 1e9 : std::hypot(list[0].place.x - place.x, list[0].place.z - place.z);
    }
    if (m_controls.pressed(Action::Use) && !m_foot.outside() && !m_footMenu && m_barn < 0 && m_station < 9 && std::fabs(p.speed()) < 0.5f && m_vehicle.fuel < 0.99f) startAttendant(); // on foot the player does it: GamePlaces.cpp
}

void Game::bought() { // the new car stands before the dealer
    m_ui.look = CarLook();
    const DVec3 me = m_foot.feet();
    const float heading = m_foot.heading();
    const bool foot = m_foot.outside();
    showCar(activeLook());
    if (m_venue) {
        const VenueSpot s = m_world.places().spot(*m_venue, "delivery");
        jumped();
        m_vehicle.reset(s.place, s.heading);
        m_vehicle.physics().engine().reset(false);
    }
    m_vehicle.fuel = m_garage.active().fuel, m_vehicle.odometer = m_garage.active().kilometres, m_vehicle.condition = m_garage.active().condition;
    for (int i = 0; i < 4; i++) m_vehicle.physics().setWear(i, m_garage.active().tyres[size_t(i)]);
    if (foot) m_foot.put(m_vehicle, me, heading);
    save();
    enter(State::Driving);
    m_ui.black(1);
    if (m_venue) say("saleswoman", Moment::Bought, AudioScene::Talk::World, 101);
    m_ui.message(tr("Δικό σου! Σε περιμένει έξω: ", "It is yours! It waits outside: ") + m_catalogue.get(m_shown.id).title, 6);
}

} // namespace gcs

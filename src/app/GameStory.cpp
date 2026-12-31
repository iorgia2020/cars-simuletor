// "Nights of Asphalt": plays the missions of story/Story.cpp with the systems of the game, and its scenes with people, cars and cameras
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <SDL3/SDL.h>

namespace gcs {

namespace {
float headingOf(Vec3 v) { return std::atan2(v.x, -v.z); }
Vec3 ahead(float heading) { return {std::sin(heading), 0, -std::cos(heading)}; }
const char* idleOf(Who w) { return w == Who::Dina || w == Who::Vlachou || w == Who::Rea ? "idle_f" : "idle"; }
std::string text(const StoryLine& l) { return tr(l.greek, l.english); }
// A part of a way, from and to in metres along it
Route part(const Route& r, float from, float to) {
    Route q;
    size_t a = 0, b = r.points.size() - 1;
    while (a + 2 < r.points.size() && r.along[a + 1] <= from) a++;
    while (b > a + 1 && r.along[b - 1] >= to) b--;
    const float zero = r.along[a];
    for (size_t i = a; i <= b; i++) {
        q.points.push_back(r.points[i]), q.along.push_back(r.along[i] - zero);
        if (i < r.limit.size()) q.limit.push_back(r.limit[i]);
        if (i < r.covered.size()) q.covered.push_back(r.covered[i]);
    }
    for (Turn t : r.turns)
        if (t.at > zero && t.at < r.along[b]) t.at -= zero, q.turns.push_back(t);
    q.length = q.along.back();
    q.time = r.time * q.length / std::max(r.length, 1.0f);
    q.end = q.points.back();
    q.direction = float(std::atan2(q.points[1].x - q.points[0].x, q.points[0].z - q.points[1].z));
    q.found = true;
    return q;
}
std::string nameOf(Who w) { return tr(storyPerson(w).greek, storyPerson(w).english); }
} // namespace

// ------------------------------------------------------------ missions
void Game::startStory(int number, bool scene) {
    const auto& all = storyMissions();
    if (number < 0 || number >= int(all.size()) || m_online.on() || !m_vehicle.ready()) return;
    const StoryMission& q = all[size_t(number)];
    endTrial(false);
    leaveStory();
    m_missions.cancel(m_navigation);
    m_navigation.stop();
    m_police.clear();
    // Where to
    double toX = q.toX, toZ = q.toZ, x = q.x, z = q.z;
    m_tale = Tale();
    m_tale.to = tr("Τερματισμός", "Finish");
    if (toX == 0 && q.kind == StoryKind::Drive) {
        const gr::Venue* v = m_world.places().nearest(VenueKind::Workshop, {-27906, 0, 49904});
        if (!v) return;
        const VenueSpot p = m_world.places().spot(*v, "delivery");
        toX = p.place.x, toZ = p.place.z;
        m_tale.to = tr("Το συνεργείο του Στέλιου", "Stelios' workshop");
    }
    if (toX != 0) {
        Route r = findRoute(m_map, x, z, toX, toZ);
        if (!r.found || r.points.size() < 2) {
            log::error("story %s: there is no road from %.0f %.0f to %.0f %.0f", q.id, x, z, toX, toZ);
            m_ui.message(tr("Αυτή η αποστολή δεν χωράει σε αυτόν τον χάρτη", "This mission does not fit on this map"), 5);
            return;
        }
        if (q.kind == StoryKind::Drive && r.length > 6200) r = part(r, r.length - 6000, r.length); // long enough
        if (q.kind == StoryKind::Tail && r.length > 3300) r = part(r, 0, 3200);
        x = r.points[0].x, z = r.points[0].z;
        m_tale.route = std::make_shared<const Route>(std::move(r));
    }
    m_tale.mission = number, m_tale.kind = q.kind;
    // The car: the own one, able to drive, with some petrol; or one that is lent
    if (q.loan) {
        int have = -1;
        for (size_t i = 0; i < m_garage.cars().size(); i++)
            if (m_garage.cars()[i].id == q.loan) have = int(i);
        m_tale.own = m_garage.activeIndex();
        if (have < 0 && m_garage.gift(q.loan, 1, 1)) have = int(m_garage.cars().size()) - 1, m_tale.lent = true, m_garage.active().fuel = m_vehicle.fuel;
        if (have >= 0) m_garage.cars()[size_t(have)].fuel = std::max(m_garage.cars()[size_t(have)].fuel, 0.7f), m_garage.use(have);
    }
    OwnedCar& car = m_garage.active();
    car.damage.mendEngine(), car.damage.mendRadiator();
    for (int i = 0; i < 4; i++) car.damage.mendWheel(i);
    car.fuel = std::max(car.fuel, 0.30f);
    m_ui.close();
    showCar(activeLook());
    m_vehicle.fuel = car.fuel, m_vehicle.condition = car.condition, m_vehicle.odometer = car.kilometres, m_vehicle.heat = 0;
    m_progress.hour = q.hour, m_progress.weather = q.weather;
    m_weather.set(Weather(q.weather), true);
    const float heading = m_tale.route ? m_tale.route->direction : 0;
    go(x, z, degrees(heading), true);
    if (m_tale.route) placeOnRoad(x, z, heading, true);
    log::info("story: %d %s, %.0f m", number, q.id, m_tale.route ? double(m_tale.route->length) : 0.0);
    const Vec3 f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
    m_tale.stage = Tale::Stage::Before;
    if (scene && !q.before.lines.empty()) beginScene(q.before, m_vehicle.physics().position(), headingOf(f), true);
    else beginMission();
}

void Game::beginMission() {
    const StoryMission& q = storyMissions()[size_t(m_tale.mission)];
    Tale& t = m_tale;
    t.stage = Tale::Stage::Playing;
    t.time = t.near = t.far = t.close = t.wait = 0;
    t.radio = 0, t.said = 99;
    if (t.route) t.limit = q.kind == StoryKind::Drive ? q.limit * t.route->time * (1 + 0.06f * float(std::min(m_story.fails, 5))) + (q.limit > 0 ? 12.0f : 0.0f) : 0;
    if (q.kind == StoryKind::Skill) t.limit = q.limit, t.points = m_skill.total;
    enter(State::Driving);
    m_firstDrive = false;
    m_vehicle.startEngine();
    m_vehicle.select(Selector::Drive);
    m_ui.black(1);
    m_ui.noToasts();
    if (q.kind == StoryKind::Race || q.kind == StoryKind::Duel) {
        Job j;
        j.kind = JobKind::Story;
        j.cargo = tr(q.greek, q.english);
        j.to = m_tale.to;
        j.route = t.route;
        j.x = t.route->points[0].x, j.z = t.route->points[0].z;
        j.rivals = q.kind == StoryKind::Duel ? 1 : q.rivals;
        j.seed = uint32_t(m_tale.mission) * 7717u + 11;
        m_missions.start(std::move(j), m_navigation);
    } else if (q.kind == StoryKind::Drive) {
        m_navigation.take(t.route, t.to);
    } else if (storyClears()) {
        m_traffic.clear();
        m_navigation.stop();
        RivalSystem::Champion c = {q.rival == Who::Nobody ? tr("Ο στόχος", "The target") : nameOf(q.rival), q.rivalCar, std::max(q.skill - 0.03f * float(m_story.fails), 0.05f), 0.95f, true, q.limit * (q.kind == StoryKind::Catch ? 1 - 0.03f * float(std::min(m_story.fails, 8)) : 1.0f), -1};
        m_rivals.line(m_map, *t.route, 1, m_shown.id, 9, 5, m_vehicle.physicsWorld(), &c);
        m_rivals.go();
    }
    log::info("story: %s begins", q.id);
}

// While the player drives
void Game::storyStep(float dt) {
    if (!storyRuns()) return;
    Tale& t = m_tale;
    const StoryMission& q = storyMissions()[size_t(t.mission)];
    const DVec3 place = m_vehicle.physics().position();
    const float speed = std::fabs(m_vehicle.physics().speed());
    t.said += dt;
    // Who starts with the others waits as well
    const bool racing = q.kind == StoryKind::Race || q.kind == StoryKind::Duel;
    if (!racing || m_missions.phase() == MissionSystem::Phase::Race) t.time += dt;
    float share = 0;
    switch (q.kind) {
        case StoryKind::Race:
        case StoryKind::Duel: share = t.route ? m_navigation.driven() / std::max(t.route->length, 1.0f) : 0; break; // the end: career() tells it
        case StoryKind::Drive: {
            const double away = std::hypot(t.route->end.x - place.x, t.route->end.z - place.z);
            share = 1 - float(away / std::max(std::hypot(t.route->end.x - t.route->points[0].x, t.route->end.z - t.route->points[0].z), 1.0));
            if (m_navigation.route()) share = 1 - m_navigation.left() / std::max(t.route->length, 1.0f);
            if (away < 28 && speed < 1.2f) return endMission(true);
            if (t.limit > 0 && t.time > t.limit) return endMission(false, tr("Δεν πρόλαβες", "You were too late"));
            if (!m_navigation.active()) m_navigation.go(t.route->end.x, t.route->end.z, t.to);
            break;
        }
        case StoryKind::Tail:
        case StoryKind::Catch: {
            const auto list = m_rivals.positions();
            if (list.empty()) return endMission(false, tr("Τον έχασες", "You lost him"));
            t.gap = float(std::hypot(list[0].x - place.x, list[0].z - place.z));
            const bool arrived = m_rivals.arrived();
            m_rivals.hurry(q.kind == StoryKind::Tail ? lerp(1.0f, 0.45f, smoothstep(75, 170, t.gap)) : lerp(1.0f, 0.50f, smoothstep(25, 200, t.gap)));
            share = std::min(t.time / std::max(t.route->length / std::max(q.limit * 0.8f, 5.0f), 1.0f), 1.0f);
            if (q.kind == StoryKind::Tail) {
                const bool close = t.gap < 16 && t.time > 9, far = t.gap > 190 && t.time > 9;
                t.close = clamp(t.close + (close ? dt / 3.5f : -dt / 3), 0, 1), t.far = clamp(t.far + (far ? dt / 8 : -dt / 3), 0, 1);
                if (t.close >= 1) return endMission(false, tr("Σε είδε", "He saw you"));
                if (t.far >= 1) return endMission(false, tr("Τον έχασες", "You lost him"));
                if (arrived && t.gap < 190) return endMission(true);
            } else {
                t.near = clamp(t.near + (t.gap < 15 && t.time > 4 ? dt / 7 : -dt / 16), 0, 1);
                t.far = clamp(t.far + (t.gap > 320 ? dt / 8 : -dt / 3), 0, 1);
                if (t.near >= 1) return endMission(true);
                if (t.far >= 1 || arrived) return endMission(false, tr("Ξέφυγε", "He got away"));
            }
            break;
        }
        case StoryKind::Escape:
            share = std::min(t.time / 60, 1.0f);
            if (!t.hunted && (m_police.trail() > 170 || t.time > 25)) {
                PoliceSystem::Now w;
                w.place = place, w.velocity = m_vehicle.velocity(), w.speed = m_vehicle.physics().speed();
                m_police.start(q.heat > 2 && (m_story.flags() & kTrustsPolice) ? q.heat - 1 : q.heat, w); // Vlachou keeps one of them away
                t.hunted = true;
            }
            break; // the end: activities() tells it
        case StoryKind::Skill:
            share = t.time / std::max(t.limit, 1.0f);
            if (m_skill.total - t.points >= double(q.points)) return endMission(true);
            if (t.time > t.limit) return endMission(false, tr("Τέλειωσε ο χρόνος", "The time is over"));
            break;
    }
    if (t.radio < q.radio.size() && share >= q.radio[t.radio].at && t.said > std::max(5.0f, t.voiced + 0.8f)) {
        const StoryLine& l = q.radio[t.radio++].line;
        t.radioWho = nameOf(l.who), t.radioText = text(l), t.radioColour = storyPerson(l.who).colour;
        t.said = 0;
        m_audio.cue(Cue::Move);
        t.voiced = say(storyVoice(l.who), l.greek, l.english, l.who == Who::You ? AudioScene::Talk::Near : AudioScene::Talk::Phone, 0, 0.9f);
    }
}

void Game::endMission(bool good, const std::string& why) {
    if (!storyRuns()) return;
    Tale& t = m_tale;
    const StoryMission& q = storyMissions()[size_t(t.mission)];
    log::info("story: %s %s after %.0f s %s", q.id, good ? "done" : "failed", double(t.time), why.c_str());
    m_missions.cancel(m_navigation);
    m_missions.result.fresh = false;
    m_navigation.stop();
    if (!good) {
        t.stage = Tale::Stage::None;
        if (t.mission == m_story.next()) m_story.fails++;
        m_police.clear();
        m_ui.storyWhy = why;
        enter(State::Paused);
        m_ui.open(UIManager::Page::StoryFailed);
        m_audio.cue(Cue::Back);
        return;
    }
    t.stage = Tale::Stage::After;
    m_story.fails = 0;
    m_audio.cue(Cue::Level);
    // The car stands at the end of the way for the scene
    DVec3 at = m_vehicle.physics().position();
    Vec3 f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
    float heading = headingOf(f);
    if (storyClears()) { // where the other one has stopped
        const auto list = m_rivals.positions();
        if (!list.empty()) at = list[0];
    }
    bool venue = false;
    if (q.kind == StoryKind::Drive && q.toX == 0) {
        if (const gr::Venue* v = m_world.places().nearest(VenueKind::Workshop, at)) {
            const VenueSpot p = m_world.places().spot(*v, "delivery");
            at = p.place, heading = p.heading, venue = true;
        }
    }
    m_rivals.clear();
    m_police.clear();
    if (q.after.lines.empty() && !q.choice.greek) return storyReward();
    if (venue) {
        jumped();
        seatAgain();
        m_vehicle.reset(at, heading);
        m_view.cut();
    } else {
        loadWorldAround(at);
        placeOnRoad(at.x, at.z, heading, true);
        f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
        heading = headingOf(f);
    }
    beginScene(q.after, m_vehicle.physics().position(), heading, !venue);
}

void Game::storyReward() {
    const int number = m_tale.mission;
    const StoryMission& q = storyMissions()[size_t(number)];
    const bool first = number == m_story.next();
    m_ui.storyMoney = m_ui.storyXp = 0;
    m_ui.storyCar.clear();
    if (first) {
        m_story.done(number);
        m_garage.earn(q.money, tr("Ιστορία: ", "Story: ") + tr(q.greek, q.english));
        m_log.experience(q.xp);
        m_ui.storyMoney = m_garage.career() ? q.money : 0, m_ui.storyXp = q.xp;
        if (m_tale.lent) m_ui.storyCar = m_catalogue.get(q.loan).title; // it stays
    } else if (m_tale.lent) {
        m_garage.cars().erase(m_garage.cars().begin() + m_garage.activeIndex());
        m_garage.use(m_tale.own);
    }
    m_tale.lent = false;
    m_tale.stage = Tale::Stage::None;
    if (first && m_story.told()) { // the last scene: Sounio, sunrise
        m_tale.stage = Tale::Stage::Ending;
        m_progress.hour = 6.75f, m_progress.weather = int(Weather::FewClouds);
        m_weather.set(Weather::FewClouds, true);
        go(1673, 81976, 200, true);
        const Vec3 f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
        return beginScene(storyEnding(m_story.flags()), m_vehicle.physics().position(), headingOf(f), true);
    }
    save();
    enter(State::Paused);
    m_ui.open(UIManager::Page::StoryDone);
}

void Game::leaveStory() {
    if (m_scene.scene) endScene();
    if (m_tale.stage == Tale::Stage::None && !m_tale.lent) return;
    if (m_tale.stage == Tale::Stage::Playing) m_missions.cancel(m_navigation), m_navigation.stop(), m_rivals.clear(), m_police.clear();
    if (m_tale.lent) { // the car goes back
        m_garage.cars().erase(m_garage.cars().begin() + m_garage.activeIndex());
        m_garage.use(m_tale.own);
        showCar(activeLook());
        m_vehicle.fuel = m_garage.active().fuel, m_vehicle.condition = m_garage.active().condition, m_vehicle.odometer = m_garage.active().kilometres;
    }
    m_tale = Tale();
}

// ------------------------------------------------------------ scenes
void Game::beginScene(const StoryScene& s, DVec3 at, float heading, bool onRoad) {
    if (m_scene.scene) endScene();
    m_scene = SceneRun();
    m_scene.scene = &s;
    m_scene.at = at, m_scene.heading = heading;
    m_scene.dark = m_tale.mission >= 0 && (m_tale.kind == StoryKind::Escape || m_tale.kind == StoryKind::Catch || storyMissions()[size_t(m_tale.mission)].weather >= int(Weather::Drizzle));
    (void)onRoad;
    enter(State::Scene);
    m_ui.close();
    m_ui.black(1);
    m_traffic.clear();
    m_world.places().noNozzle();
    if (m_progress.hour < 7 || m_progress.hour > 19.5f) m_vehicle.startEngine(); // with its lamps
    const Vec3 f = ahead(heading), right{-f.z, 0, f.x};
    const float nose = -m_vehicle.physics().data().front, sky = float(at.y);
    auto ground = [&](DVec3 p) { p.y = double(sky) + 0.4; p.y = floorAt(p); return p; };
    for (const StoryActor& a : s.actors) {
        Bystander b;
        const Person_& who = storyPerson(a.who);
        DVec3 p = ground(at + f * (nose + a.ahead - 0.9f) + right * a.right);
        for (float in = 0.7f; std::fabs(p.y - at.y) > 0.45 && in > -0.1f; in -= 0.25f) p = ground(at + f * (nose + a.ahead - 0.9f) + right * (a.right * in)); // not on a parked car
        for (float on = 0.8f; std::fabs(p.y - at.y) > 0.45 && on < 3; on += 0.8f) p = ground(at + f * (nose + a.ahead - 0.9f + on));
        b.place(m_people, who.model, p, wrapAngle(heading + kPi + radians(a.turn)), idleOf(a.who));
        b.dress(who.tint);
        m_scene.people.push_back({a.who, b});
        m_scene.drivers |= a.who == Who::You;
    }
    const auto& models = m_world.carModels();
    int stands = 0;
    for (const StoryCar& q : s.cars) {
        const CarOffer& o = m_catalogue.get(q.car);
        const float turn = heading + radians(q.turn);
        auto room = [&](DVec3 c) { // nothing stands where the car would
            for (const float u : {-1.9f, 0.0f, 1.9f})
                for (const float w : {-0.75f, 0.75f})
                    if (std::fabs(ground(c + ahead(turn) * u + Vec3{std::cos(turn), 0, std::sin(turn)} * w).y - at.y) > 0.55) return false;
            return true;
        };
        DVec3 p = ground(at + f * q.ahead + right * q.right);
        bool free = room(p);
        for (const auto& [r, a] : {std::pair{-q.right, q.ahead}, {q.right, q.ahead + 6}, {-q.right, q.ahead + 6}, {0.3f, 9.5f}, {0.3f, 13.0f}, {-3.0f, -7.0f}, {0.0f, -8.5f}}) {
            if (free) break;
            p = ground(at + f * a + right * r), free = room(p);
        }
        if (!free) continue;
        if (o.model.empty()) { // one with its own model
            if (stands++) continue;
            setStand(1, o.id == m_shown.id ? otherDetailed(3) : o.id, q.paint);
            m_stands[1].place = p, m_stands[1].heading = turn, m_stands[1].turn = 0;
            continue;
        }
        MovingCar c;
        for (size_t k = 0; k < models.size(); k++)
            if (models[k].name == o.model) c.model = int(k);
        if (c.model < 0) continue;
        const Vec3 z = ahead(turn) * -1.0f;
        c.position = c.before = p;
        c.y = c.beforeY = {0, 1, 0}, c.z = c.beforeZ = z, c.x = c.beforeX = normalize(cross(c.y, z));
        c.paint = streetPaints()[size_t(q.paint) % streetPaints().size()].colour;
        c.random = 0.4f;
        c.head = m_sky.night > 0.1f ? 1.0f : 0.0f, c.tail = c.head;
        const TrafficModel& t = models[size_t(c.model)];
        const uint32_t body = m_vehicle.physicsWorld().addVehicle(t.lo, t.hi, t.front, t.rear, t.radius);
        m_vehicle.physicsWorld().guideVehicle(body, p, fromAxes(c.x, c.y, c.z), {});
        m_scene.bodies.push_back(body);
        m_scene.cars.push_back(c);
    }
    sceneShot();
}

void Game::endScene() {
    for (const uint32_t b : m_scene.bodies) m_vehicle.physicsWorld().removeVehicle(b);
    if (!m_venue || m_venue->kind != int(VenueKind::Dealer)) setStand(1, "", 0);
    m_scene = SceneRun();
    hush();
    m_cut = true;
}

// The camera for this line: looks at whoever speaks, from a place that nothing hides
void Game::sceneShot() {
    SceneRun& s = m_scene;
    const StoryLine& l = s.scene->lines[std::min(s.line, s.scene->lines.size() - 1)];
    const Bystander *speaker = nullptr, *listener = nullptr;
    for (auto& [who, b] : s.people)
        if (who == l.who) speaker = &b;
    auto there = [&](Who w) { // somebody else than the speaker who stands here
        for (auto& [who, b] : s.people)
            if (who == w && &b != speaker) return &b;
        return static_cast<Bystander*>(nullptr);
    };
    for (size_t k = s.line; k-- > 0 && !listener;) listener = there(s.scene->lines[k].who); // who spoke before
    for (size_t k = s.line + 1; k < s.scene->lines.size() && !listener; k++) listener = there(s.scene->lines[k].who);
    if (!listener) listener = there(Who::You);
    // Everybody looks at the one who speaks
    for (auto& [who, b] : s.people) {
        const Bystander* to = &b == speaker ? listener : speaker;
        if (to) b.look(headingOf(Vec3(to->feet() - b.feet())));
        b.act(idleOf(who));
        const DVec3 eyes = to ? to->feet() + Vec3{0, 1.62f, 0} : DVec3{};
        b.watch(to ? &eyes : nullptr);
        b.feel(who == Who::Aris ? -0.35f : (who == Who::Vlachou ? -0.1f : 0.12f));
    }
    sceneVoice();
    if (speaker && s.voiced <= 0)
        for (auto& [who, b] : s.people)
            if (&b == speaker) b.act("talk");
    const Vec3 f = ahead(s.heading), right{-f.z, 0, f.x};
    const float half = (m_vehicle.physics().data().rear - m_vehicle.physics().data().front) * 0.5f;
    const Vec3 up{0, 1, 0};
    struct Try {
        DVec3 eye, look;
        float fov;
    };
    std::vector<Try> list;
    DVec3 middle = s.at + f * (half + 1.6f) + up * 1.25f;
    if (!s.people.empty()) {
        Vec3 sum;
        for (auto& [who, b] : s.people) sum += Vec3(b.feet() - s.at);
        middle = s.at + sum * (1.0f / float(s.people.size())) + up * 1.35f;
    }
    const uint32_t dice = hash32(uint32_t(s.line) * 977u + uint32_t(m_tale.mission + 3) * 131u);
    const float side = dice & 1 ? 1.0f : -1.0f;
    const bool alone = s.people.empty() || (l.who == Who::Nobody && s.line == 0);
    if (speaker && listener && s.line > 0) {
        const DVec3 head = speaker->feet() + up * 1.60f, other = listener->feet() + up * 1.62f;
        const Vec3 way = normalize(Vec3{float(other.x - head.x), 0, float(other.z - head.z)}), across{-way.z, 0, way.x};
        const bool over = (dice >> 3) % 3 == 0;
        for (const float k : {side, -side}) {
            if (over) list.push_back({other + way * 0.55f + across * (0.48f * k) + up * 0.10f, head - up * 0.06f, 34});
            list.push_back({head + way * 1.45f + across * (0.75f * k) + up * 0.04f, head - up * 0.07f, 30});
            list.push_back({head + way * 1.0f + across * (1.3f * k) + up * 0.02f, head - up * 0.09f, 33});
        }
    } else if (speaker && s.line > 0) {
        const DVec3 head = speaker->feet() + up * 1.60f;
        const Vec3 way = ahead(speaker->heading()), across{-way.z, 0, way.x};
        for (const float k : {side, -side}) list.push_back({head + way * 1.7f + across * (0.8f * k), head - up * 0.10f, 32});
    }
    if (!s.people.empty()) // all of them, the car behind
        for (const float k : {side, -side}) {
            list.push_back({middle + f * 4.6f + right * (2.5f * k) + up * 0.15f, middle - f * 0.6f - up * 0.28f, 42});
            list.push_back({middle + f * 1.2f + right * (4.2f * k) + up * 0.05f, middle - up * 0.25f, 44});
        }
    if (alone || list.empty()) {
        std::vector<Try> wide;
        const DVec3 car = s.at + up * 0.75f;
        const float a = float((dice >> 5) % 5) * 0.5f - 1.0f;
        for (const float k : {side, -side}) {
            wide.push_back({car + f * (6.4f + a) + right * (4.4f * k) + up * 0.35f, car + f * 0.6f, 44});
            wide.push_back({car - f * 6.2f + right * (3.6f * k) + up * 0.75f, car + f * 1.5f, 46});
            wide.push_back({car + f * 2.4f + right * (4.8f * k) - up * 0.25f, car, 42});
        }
        if (s.line == 0 && m_tale.stage != Tale::Stage::After) wide.insert(wide.begin(), {car - f * 13.0f + right * (5.0f * side) + up * 6.5f, car + f * 5.0f, 50});
        else std::rotate(wide.begin(), wide.begin() + ptrdiff_t(dice % wide.size()), wide.end());
        list.insert(list.begin(), wide.begin(), wide.end());
    }
    if (s.scene->seen == int(s.line) && !m_stands[1].id.empty()) { // the car that this is about
        const Stand& c = m_stands[1];
        const Vec3 on = ahead(c.heading), by{-on.z, 0, on.x};
        std::vector<Try> near;
        for (const float k : {side, -side})
            for (const float a : {1.0f, -1.0f}) near.push_back({c.place + on * (4.6f * a) + by * (2.5f * k) + up * 0.95f, c.place + on * (0.4f * a) + up * 0.60f, 44});
        list.insert(list.begin(), near.begin(), near.end());
    }
    const Try* best = &list.back();
    for (const Try& t : list) {
        const Vec3 way = t.eye - t.look;
        const float l2 = length(way);
        const GroundHit h = m_vehicle.world().ray(t.look, way * (1 + 0.25f / l2)), g = m_vehicle.world().ray(t.eye + up * 0.5f, up * -0.9f);
        bool close = false; // somebody stands before the lens
        for (auto& [who, b] : s.people) {
            const Vec3 q = b.feet() + up * 1.5f - t.look;
            const float along = clamp(dot(q, way) / std::max(l2 * l2, 0.01f), 0, 1);
            const float off = std::hypot(q.x - way.x * along, q.z - way.z * along);
            if (&b != speaker && along > 0.12f && off < (&b == listener ? 0.33f : 0.45f)) close = true;
            if (std::hypot(float(b.feet().x - t.eye.x), float(b.feet().z - t.eye.z)) < 0.5f) close = true;
        }
        const float high = float(t.eye.y - s.at.y); // not on a balcony, not in a corner
        if (high > 3 && m_vehicle.world().ray(t.eye, up * -(high - 1.5f)).hit) continue;
        for (int k = 0; k < 6; k++) {
            const float a = float(k) * kPi / 3;
            close |= m_vehicle.world().ray(t.eye, Vec3{std::sin(a), 0, std::cos(a)} * (high > 3 ? 1.6f : (t.fov > 41 ? 0.8f : 0.35f))).hit;
        }
        if (h.hit || g.hit || close) continue;
        best = &t;
        break;
    }
    s.eye = best->eye, s.look = best->look, s.fov = best->fov;
    const Vec3 in = normalize(Vec3(s.look - s.eye)), aside = normalize(cross(in, up));
    s.drift = in * (0.035f + 0.02f * length(Vec3(s.look - s.eye)) * 0.3f) + aside * (0.045f * side);
    m_cut = true;
}

void Game::sceneStep(float dt) {
    SceneRun& s = m_scene;
    if (m_state != State::Scene || !s.scene) return;
    dt = std::min(dt, 0.1f);
    s.time += dt, s.said += dt;
    m_vehicle.setDarkness(std::max(m_sky.night, m_weather.view().rain > 0.3f ? 0.3f : 0.0f));
    for (auto& [who, b] : s.people) b.update(dt, [this](DVec3 p) { return floorAt(p); });
    const auto& menu = m_controls.menu;
    const StoryChoice* choice = m_tale.stage == Tale::Stage::After ? &storyMissions()[size_t(m_tale.mission)].choice : nullptr;
    if (choice && !choice->greek) choice = nullptr;
    const bool next = menu.accept || m_controls.pressed(Action::Use) || m_controls.mouse.pressed;
    auto over = [&] {
        if (choice && !s.choosing) {
            s.choosing = true, s.said = 0, s.option = 0;
            return;
        }
        const Tale::Stage stage = m_tale.stage;
        endScene();
        if (stage == Tale::Stage::Before) beginMission();
        else if (stage == Tale::Stage::After) storyReward();
        else { // the story is told
            m_tale = Tale();
            m_story.ended = true;
            save();
            enter(State::Paused);
            m_ui.open(UIManager::Page::StoryDone);
        }
    };
    if (s.choosing) {
        if (menu.y || menu.x) s.option ^= 1, m_audio.cue(Cue::Move);
        if (s.said > 0.5f && (menu.accept || m_controls.pressed(Action::Use) || (m_controls.mouse.pressed && m_ui.storyPick >= 0))) {
            if (m_controls.mouse.pressed && m_ui.storyPick >= 0) s.option = m_ui.storyPick;
            m_story.set(choice->flag, s.option == 0);
            log::info("story: chosen %d", s.option);
            m_audio.cue(Cue::Accept);
            choice = nullptr;
            over();
        }
        return;
    }
    if (menu.back && s.time > 0.6f) { // the whole scene
        m_audio.cue(Cue::Back);
        return over();
    }
    const std::string now = text(s.scene->lines[s.line]);
    size_t letters = 0;
    for (const char c : now) letters += (uint8_t(c) & 0xC0) != 0x80;
    const float enough = s.voiced > 0 ? s.voiced + 0.65f : 1.6f + float(letters) * 0.062f;
    if ((next && s.said > 0.35f) || s.said > enough + (s.line == 0 ? 1.2f : 0.0f)) {
        if (s.line + 1 < s.scene->lines.size()) s.line++, s.said = 0, sceneShot();
        else over();
    }
}

void Game::sceneCamera(float) {
    const SceneRun& s = m_scene;
    Camera& c = m_input.camera;
    if (!s.scene) return;
    c.position = s.eye + s.drift * std::min(s.said, 12.0f);
    c.forward = normalize(Vec3(s.look - c.position));
    c.up = {0, 1, 0};
    c.fovY = radians(s.fov);
    c.zNear = 0.1f;
}

void Game::showScene() {
    if (!m_scene.scene) return;
    m_moving.insert(m_moving.end(), m_scene.cars.begin(), m_scene.cars.end());
}

void Game::sceneLamps(DVec3 origin) { // a soft lamp beside the camera, as a film would have
    if (!m_scene.scene || m_scene.people.empty() || m_sky.night < 0.05f) return;
    const Camera& c = m_input.camera;
    const Vec3 right = normalize(cross(c.forward, {0, 1, 0}));
    const float away = clamp(length(Vec3(m_scene.look - c.position)), 1, 6);
    for (int k = 0; k < 2; k++) {
        Lamp l;
        l.position = c.position + right * (k ? -1.3f : 1.5f) + Vec3{0, 0.9f, 0} + c.forward * (away * 0.15f) - origin;
        l.range = 14;
        l.colour = (k ? Vec3{0.45f, 0.62f, 1.0f} * 0.40f : Vec3{1.0f, 0.87f, 0.72f}) * (0.115f * (0.6f + away * away * 0.22f)) * m_sky.night;
        m_input.lamps.push_back(l);
    }
}

// ------------------------------------------------------------ for the flat picture
void Game::fillStory(StoryView& v) const {
    v.known = m_garage.mode() != GarageSystem::Mode::None;
    v.mission = m_tale.mission;
    if (m_state == State::Scene && m_scene.scene) {
        const SceneRun& s = m_scene;
        const StoryLine& l = s.scene->lines[s.line];
        v.scene = true;
        v.speaker = nameOf(l.who), v.text = text(l), v.colour = storyPerson(l.who).colour;
        v.age = s.said, v.open = saturate(s.time * 2.5f);
        if (m_tale.stage == Tale::Stage::Before && m_tale.mission >= 0) {
            const int k = storyChapterOf(m_tale.mission);
            const StoryChapter& c = storyChapters()[size_t(k)];
            const StoryMission& q = storyMissions()[size_t(m_tale.mission)];
            v.card = tr(q.greek, q.english);
            v.cardText = tr("ΚΕΦΑΛΑΙΟ ", "CHAPTER ") + std::to_string(k + 1) + "   ·   " + tr(c.greek, c.english);
            v.cardAge = s.time;
        }
        if (s.choosing) {
            const StoryChoice& q = storyMissions()[size_t(m_tale.mission)].choice;
            v.choosing = true, v.chosen = s.option;
            v.question = tr(q.greek, q.english), v.option[0] = tr(q.first, q.firstEnglish), v.option[1] = tr(q.second, q.secondEnglish);
        }
        return;
    }
    if (!storyRuns()) return;
    const Tale& t = m_tale;
    const StoryMission& q = storyMissions()[size_t(t.mission)];
    v.playing = true;
    v.title = tr(q.greek, q.english), v.goal = tr(q.goal, q.goalEnglish);
    v.radioWho = t.radioWho, v.radioText = t.radioText, v.radioColour = t.radioColour, v.radioAge = t.said;
    switch (q.kind) {
        case StoryKind::Drive:
            if (t.limit > 0) v.value = clockText(std::max(t.limit - t.time, 0.0f)), v.warn = t.limit - t.time < t.limit * 0.2f;
            break;
        case StoryKind::Tail:
            v.value = wayText(t.gap), v.bar = std::max(t.close, t.far), v.warn = true;
            if (t.close > 0.02f) v.goal = tr("Πολύ κοντά! Μείνε πιο πίσω", "Too close! Fall back");
            else if (t.far > 0.02f) v.goal = tr("Τον χάνεις! Πήγαινε πιο κοντά", "You are losing him! Get closer");
            break;
        case StoryKind::Catch: v.value = wayText(t.gap), v.bar = t.near, v.warn = false; break;
        case StoryKind::Skill: {
            const double got = m_skill.total - t.points;
            v.value = format("%.0f / %d", got, q.points), v.bar = float(got / double(std::max(q.points, 1)));
            v.goal += "   ·   " + clockText(std::max(t.limit - t.time, 0.0f));
            break;
        }
        default: break;
    }
}

void Game::storyCommands() {
    m_script.add("story", [this](const Script::Arguments& a) { // number of a mission [0: without its scene]
        startStory(int(Script::number(a, 0)), Script::number(a, 1, 1) > 0);
        m_ui.black(0);
    });
    m_script.add("story_list", [this](const Script::Arguments&) { // does every mission fit on this map?
        for (size_t i = 0; i < storyMissions().size(); i++) {
            const StoryMission& q = storyMissions()[i];
            double x = q.toX, z = q.toZ;
            if (x == 0 && q.kind == StoryKind::Drive)
                if (const gr::Venue* v = m_world.places().nearest(VenueKind::Workshop, {-27906, 0, 49904})) x = v->x, z = v->z;
            if (x == 0) {
                log::info("story %zu %s: %s", i, q.id, m_map.covers(q.x, q.z) ? "covered" : "NOT ON THE MAP");
                continue;
            }
            const Route r = findRoute(m_map, q.x, q.z, x, z);
            log::info("story %zu %s: %s %.0f m, calm %.0f s, %zu turns, ends %.0f m from the wish", i, q.id, r.found ? "way" : "NO WAY", double(r.length), double(r.time), r.turns.size(), r.found ? std::hypot(r.end.x - x, r.end.z - z) : 0.0);
        }
    });
    m_script.add("story_way", [this](const Script::Arguments& a) { // x z x z: how long that way is
        const Route r = findRoute(m_map, Script::real(a, 0), Script::real(a, 1), Script::real(a, 2), Script::real(a, 3));
        log::info("way %.0f %.0f to %.0f %.0f: %s %.0f m, calm %.0f s, ends at %.0f %.0f", Script::real(a, 0), Script::real(a, 1), Script::real(a, 2), Script::real(a, 3), r.found ? "found" : "NONE", double(r.length), double(r.time), r.end.x, r.end.z);
    });
    m_script.add("story_shops", [this](const Script::Arguments& a) { // x z: workshops near there
        for (const gr::Venue& v : m_map.core().venues)
            if (v.kind == 2 && std::hypot(v.x - Script::real(a, 0), v.z - Script::real(a, 1)) < 6000) log::info("workshop at %.0f %.0f, %.0f m", v.x, v.z, std::hypot(v.x - Script::real(a, 0), v.z - Script::real(a, 1)));
    });
    m_script.add("story_next", [this](const Script::Arguments&) { m_controls.menu.accept = true; });        // the next line
    m_script.add("story_skip", [this](const Script::Arguments&) { m_controls.menu.back = true; });          // the scene
    m_script.add("story_end", [this](const Script::Arguments& a) { endMission(Script::number(a, 0, 1) > 0, "test"); });
    m_script.add("story_to", [this](const Script::Arguments& a) { while (m_story.next() < int(Script::number(a, 0)) && !m_story.told()) m_story.done(m_story.next()); });
    m_script.add("story_auto", [this](const Script::Arguments& a) { // the test driver follows the way. [km/h] [m/s2]
        m_auto = true, m_autoRoute = nullptr;
        m_autoLimit = Script::number(a, 0, 90), m_autoBend = Script::number(a, 1, 4);
    });
    m_script.add("story_follow", [this](const Script::Arguments& a) { // the test driver takes the road of the other one. [km/h] [m/s2]
        if (m_tale.route) m_testDriver.start(m_map.core(), *m_tale.route, m_vehicle, Script::number(a, 0, 60), Script::number(a, 1, 4));
    });
    auto win = [this](const Script::Arguments&) { // tests: reaches the goal of this mission as quickly as its rules allow
        if (!storyRuns()) return log::warn("no mission runs");
        const StoryMission& q = storyMissions()[size_t(m_tale.mission)];
        const DVec3 end = m_tale.route ? DVec3{m_tale.route->end.x, 0, m_tale.route->end.z} : DVec3{};
        switch (q.kind) {
            case StoryKind::Drive:
                loadWorldAround(end);
                placeOnRoad(end.x, end.z, 0, true);
                break;
            case StoryKind::Race:
            case StoryKind::Duel:
                if (m_missions.phase() != MissionSystem::Phase::Race) return m_script.again();
                m_rivals.clear();
                loadWorldAround(end);
                m_vehicle.reset({end.x, m_world.surface(end.x, end.z).height, end.z}, 0);
                m_navigation.jump(m_tale.route->length - 6);
                break;
            case StoryKind::Tail:
            case StoryKind::Catch: {
                const auto list = m_rivals.positions();
                const auto heard = m_rivals.heard();
                if (list.empty() || heard.empty()) return;
                const float speed = length(heard[0].velocity);
                if (speed > 1 && ++m_waited % 12 == 0) {
                    const Vec3 way = heard[0].velocity * (1 / speed);
                    loadWorldAround(list[0]);
                    m_vehicle.reset(list[0] - way * (q.kind == StoryKind::Tail ? 45.0f : 11.0f), headingOf(way));
                    m_vehicle.roll(speed);
                }
                break;
            }
            case StoryKind::Escape:
                if (!m_tale.hunted) return m_script.again();
                m_police.escaped = true;
                break;
            case StoryKind::Skill: m_skill.total += q.points; break;
        }
    };
    m_script.add("story_win", win);
    m_script.add("story_through", [this, win](const Script::Arguments& a) { // tests: from here to the end, as a player who skips the scenes. [1: always the second answer] [last mission]
        const int last = int(Script::number(a, 1, 99));
        static int won = -1;
        if ((m_story.ended && m_state == State::Paused) || (m_state == State::Paused && m_story.next() > last)) return;
        m_script.again();
        if (m_state == State::Scene && m_scene.scene) {
            if (m_scene.choosing && m_scene.said > 0.7f) m_scene.option = Script::number(a, 0) > 0, m_controls.menu.accept = true;
            else if (!m_scene.choosing && m_scene.time > 0.8f) m_controls.menu.back = true;
        } else if (storyRuns()) {
            const bool waits = m_tale.kind == StoryKind::Race || m_tale.kind == StoryKind::Duel ? m_missions.phase() != MissionSystem::Phase::Race : (m_tale.kind == StoryKind::Escape && !m_tale.hunted);
            const bool chase = m_tale.kind == StoryKind::Tail || m_tale.kind == StoryKind::Catch;
            if (!waits && (won != m_tale.mission || chase)) won = m_tale.mission, win(a);
        } else if (m_state == State::Paused && m_ui.page() == UIManager::Page::StoryDone && !m_story.told()) {
            won = -1;
            m_controls.menu.accept = true;
        } else if (m_state != State::Scene && ++m_waited > 200) {
            m_waited = 0;
            startStory(m_story.next());
        }
    });
    m_script.add("story_state", [this](const Script::Arguments&) {
        log::info("story: %.0f km/h, %.0f m left; stage %d, mission %d, %.0f s of %.0f, gap %.0f, close %.2f far %.2f near %.2f, line %zu, next %d, flags %d, state %d, %zu cars", double(m_vehicle.physics().speed() * 3.6f), double(m_navigation.left()), int(m_tale.stage), m_tale.mission, double(m_tale.time), double(m_tale.limit), double(m_tale.gap), double(m_tale.close),
                  double(m_tale.far), double(m_tale.near), m_scene.line, m_story.next(), m_story.flags(), int(m_state), m_garage.cars().size());
    });
    m_script.add("story_flags", [this](const Script::Arguments& a) { m_story.set(7, false), m_story.set(int(Script::number(a, 0)), true); });
    m_script.add("story_final", [this](const Script::Arguments&) { m_tale.mission = int(storyMissions().size()) - 1, m_tale.stage = Tale::Stage::After, storyReward(); });
}

} // namespace gcs

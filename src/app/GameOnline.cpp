// The other players in the world: their cars, their names, the clock of the room, races against each other
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

namespace {
const char* const kStandIn[] = {"mercedes_c200_coupe_2017", "audi_tt_2008", "mercedes_c200_coupe_2017", "nissan_micra_2014", "mercedes_c200_coupe_2017", "audi_tt_2008", "nissan_patrol_1995"}; // what the mirrors and wet roads show for the detailed cars
static_assert(std::size(kStandIn) >= size_t(CarCatalogue::kDetails));
constexpr float kNear = 70;                                                    // m, from here on the others are solid

uint8_t lampBits(const CarLamps& l, bool horn) {
    using S = online::CarState;
    return uint8_t((l.low > 0.4f ? S::Low : 0) | (l.high > 0.4f ? S::High : 0) | (l.rear > 0.4f ? S::Tail : 0) | (l.brake > 0.4f ? S::Brake : 0) | (l.left > 0 ? S::Left : 0) | (l.right > 0 ? S::Right : 0) | (l.reverse > 0.4f ? S::Reverse : 0) | (horn ? S::Horn : 0));
}
// How far along the way is this place? The nearest point of the line
float alongRoute(const Route& r, double x, double z) {
    double best = 1e18;
    float at = 0;
    for (size_t i = 0; i + 1 < r.points.size(); i++) {
        const double ax = r.points[i].x, az = r.points[i].z, dx = r.points[i + 1].x - ax, dz = r.points[i + 1].z - az, l = dx * dx + dz * dz;
        const double t = l > 0 ? std::clamp(((x - ax) * dx + (z - az) * dz) / l, 0.0, 1.0) : 0, d = sqr(ax + dx * t - x) + sqr(az + dz * t - z);
        if (d < best) best = d, at = lerp(r.along[i], r.along[i + 1], float(t));
    }
    return at;
}
} // namespace

online::CarState Game::ownState() const {
    online::CarState s;
    if (!m_vehicle.ready()) return s;
    const CarPose& p = m_vehicle.pose();
    s.x = p.position.x, s.y = p.position.y, s.z = p.position.z;
    s.turn[0] = p.rotation.x, s.turn[1] = p.rotation.y, s.turn[2] = p.rotation.z, s.turn[3] = p.rotation.w;
    const bool away = m_state != State::Driving && m_state != State::Test;
    if (m_running) {
        const Vec3 v = m_vehicle.velocity();
        s.velocity[0] = v.x, s.velocity[1] = v.y, s.velocity[2] = v.z;
        s.yaw = m_vehicle.physics().yawRate();
    }
    s.steer = p.wheel[0].steer;
    s.throttle = m_vehicle.throttlePedal();
    s.rpm = m_vehicle.physics().engine().rpm();
    s.lamps = lampBits(m_vehicle.lamps(), m_state == State::Driving && m_controls.held(Action::Horn));
    if (away) s.flags |= online::CarState::Away;
    if (away || m_ghost > 0 || m_vehicle.hoist > 0) s.flags |= online::CarState::Ghost;
    if (s.rpm > 100) s.flags |= online::CarState::Running;
    if (m_foot.outside()) {
        s.flags |= online::CarState::OnFoot;
        const Vec3 d = m_foot.feet() - p.position;
        s.foot[0] = d.x, s.foot[1] = d.y, s.foot[2] = d.z, s.heading = m_foot.heading();
    }
    return s;
}

void Game::clearRemotes() {
    for (auto& [id, r] : m_remotes)
        if (r.body != UINT32_MAX) m_vehicle.physicsWorld().removeVehicle(r.body);
    m_remotes.clear();
}

// Every frame, also while the menu is open: the others drive on
void Game::playOnline(float dt) {
    OnlinePlay& o = m_online;
    m_ghost = std::max(m_ghost - dt, 0.0f);
    const bool was = o.on();
    o.client.setLook(packLook(m_shown));
    o.update(ownState(), dt);
    if (o.on() && !was) { // the clock of the room is not the own one
        m_ownClock = m_progress;
        m_ghost = 4;
        m_traffic.clear();
        m_knownWorld = o.client.world;
        m_worldTaken = false;
    }
    if (!o.on()) {
        if (was) {
            m_progress.hour = m_ownClock.hour, m_progress.timeSpeed = m_ownClock.timeSpeed, m_progress.day = m_ownClock.day, m_progress.weather = m_ownClock.weather;
            m_weather.set(Weather(std::clamp(m_progress.weather, 0, int(Weather::Count) - 1)), false);
            clearRemotes();
            endOnlineRace();
        }
        o.tags.clear();
        return;
    }
    shareWorld();

    // ---- the others
    const DVec3 own = m_vehicle.ready() ? m_vehicle.pose().position : m_input.camera.position;
    o.tags.clear();
    for (auto& [id, r] : m_remotes) r.there = false;
    for (const online::Remote& q : o.client.others()) {
        RemoteCar& r = m_remotes[q.id];
        r.there = true;
        if (r.changes != q.lookChanges || r.name != q.name) {
            CarLook look;
            if (!unpackLook(q.look, m_catalogue, look)) look = CarLook{m_catalogue.all()[0].id};
            if (r.body != UINT32_MAX && (look.id != r.look.id || r.name != q.name)) m_vehicle.physicsWorld().removeVehicle(r.body), r.body = UINT32_MAX;
            if (look.id != r.look.id) r.first = true;
            r.changes = q.lookChanges, r.name = q.name, r.look = look;
            const CarOffer& c = m_catalogue.get(look.id);
            r.detail = CarCatalogue::detail(look.id);
            const std::string model = r.detail >= 0 ? m_catalogue.get(kStandIn[r.detail]).model : c.model;
            const auto& list = m_world.carModels();
            r.model = 0;
            for (size_t i = 0; i < list.size(); i++)
                if (list[i].name == model) r.model = int(i);
        }
        if (!q.seen) {
            r.solid = 0;
            if (r.body != UINT32_MAX) m_vehicle.physicsWorld().removeVehicle(r.body), r.body = UINT32_MAX;
            r.first = true;
            continue;
        }
        remoteCar(r, q, own, dt);
        OnlinePlay::Tag t;
        t.id = q.id, t.name = q.name, t.car = m_catalogue.get(r.look.id).title;
        t.place = r.pose.position + Vec3{0, 1.95f, 0};
        if (q.now.flags & online::CarState::OnFoot) t.place = r.pose.position + Vec3{q.now.foot[0], q.now.foot[1] + 2.05f, q.now.foot[2]};
        t.far = length(t.place - m_input.camera.position);
        const Vec3 f = rotate(r.pose.rotation, {0, 0, -1});
        t.heading = std::atan2(f.x, -f.z);
        t.away = q.now.flags & online::CarState::Away;
        for (const auto& d : o.client.race().drivers) t.racing |= d.id == q.id && !d.out && !d.time && o.client.race().phase >= online::Race::Countdown && o.client.race().phase <= online::Race::Run;
        const uint32_t h = hash32(uint32_t(q.id) * 2654435761u + 7);
        t.colour = Vec3{0.35f + 0.65f * float(h & 255) / 255, 0.45f + 0.55f * float(h >> 8 & 255) / 255, 0.55f + 0.45f * float(h >> 16 & 255) / 255};
        o.tags.push_back(std::move(t));
    }
    for (auto i = m_remotes.begin(); i != m_remotes.end();) {
        if (!i->second.there) {
            if (i->second.body != UINT32_MAX) m_vehicle.physicsWorld().removeVehicle(i->second.body);
            i = m_remotes.erase(i);
        } else {
            ++i;
        }
    }

    // ---- wishes from the menu
    if (o.goTo >= 0) {
        const online::Remote* q = o.client.find(uint8_t(o.goTo));
        o.goTo = -1;
        if (q && q->seen && m_map.covers(q->now.x, q->now.z)) {
            const Quat turn{q->now.turn[0], q->now.turn[1], q->now.turn[2], q->now.turn[3]};
            const Vec3 f = rotate(turn, {0, 0, -1});
            m_missions.cancel(m_navigation);
            go(q->now.x - double(f.x) * 14, q->now.z - double(f.z) * 14, degrees(std::atan2(f.x, -f.z)), true); // behind that car
            m_ghost = 5;
            enter(State::Driving);
        } else {
            m_ui.message(tr("Αυτό το μέρος δεν υπάρχει στον χάρτη σου", "This place is not in your map"));
        }
    }
    if (o.wayTo >= 0) {
        if (const online::Remote* q = o.client.find(uint8_t(o.wayTo)); q && q->seen && !m_missions.active() && !m_race.on) {
            m_navigation.go(q->now.x, q->now.z, q->name);
            enter(State::Driving);
        }
        o.wayTo = -1;
    }
    onlineRace(dt);
}

void Game::shareWorld() {
    online::World& w = m_online.client.world;
    if (!m_online.client.haveWorld()) return;
    const bool changed = m_worldTaken && m_online.client.owner() && (std::fabs(wrapAngle((m_progress.hour - m_knownWorld.hour) * kPi / 12)) > 0.02f || m_progress.timeSpeed != m_knownWorld.speed || m_progress.day != int(m_knownWorld.day) || m_progress.weather != int(m_knownWorld.weather));
    if (changed) { // the owner has moved something in the menu
        w = {m_progress.hour, m_progress.timeSpeed, uint16_t(m_progress.day), uint8_t(m_progress.weather)};
        m_online.client.setWorld(w);
    } else {
        const int weather = std::min<int>(w.weather, int(Weather::Count) - 1);
        if (!m_worldTaken || weather != m_progress.weather) m_weather.set(Weather(weather), false);
        m_progress.hour = w.hour, m_progress.timeSpeed = w.speed, m_progress.day = std::clamp<int>(w.day, 1, 365), m_progress.weather = weather;
    }
    m_worldTaken = true;
    m_knownWorld = {m_progress.hour, m_progress.timeSpeed, uint16_t(m_progress.day), uint8_t(m_progress.weather)};
}

void Game::remoteCar(RemoteCar& r, const online::Remote& q, DVec3 own, float dt) {
    using S = online::CarState;
    const S& s = q.now;
    const CarData& data = m_catalogue.get(r.look.id).data;
    const TrafficModel& model = m_world.carModels()[size_t(r.model)];
    CarPose& p = r.pose;
    const DVec3 before = p.position;
    p.position = {s.x, s.y, s.z};
    p.rotation = normalize(Quat{s.turn[0], s.turn[1], s.turn[2], s.turn[3]});
    if (length(p.position - before) > 12) r.first = true;
    const Vec3 x = rotate(p.rotation, {1, 0, 0}), y = rotate(p.rotation, {0, 1, 0}), z = rotate(p.rotation, {0, 0, 1}), v{s.velocity[0], s.velocity[1], s.velocity[2]};
    const float speed = -dot(v, z);
    r.speed = speed;
    r.spin = std::fmod(r.spin + speed * dt / data.axle[0].tyre.radius, 2 * kPi);
    p.steering = clamp(s.steer * data.steeringRatio, -data.steeringLock, data.steeringLock);
    for (int i = 0; i < 4; i++) {
        CarPose::Wheel& w = p.wheel[i];
        w.centre = r.detail >= 0 ? m_detailed[r.detail].wheelCentre(i) : Vec3{};
        w.steer = i < 2 ? clamp(s.steer, -0.7f, 0.7f) : 0;
        w.spin = r.spin, w.speed = speed / data.axle[0].tyre.radius;
    }
    auto blink = [&](bool lit, float& since) { // -1 is the dark half of the blinking
        since = lit ? 0.0f : since + dt;
        return lit ? 1.0f : (since < 0.5f ? -1.0f : 0.0f);
    };
    CarLamps& l = r.lamps;
    l = CarLamps();
    l.low = s.lamps & S::Low ? 1.0f : 0.0f, l.high = s.lamps & S::High ? 1.0f : 0.0f, l.rear = s.lamps & S::Tail ? 1.0f : 0.0f, l.brake = s.lamps & S::Brake ? 1.0f : 0.0f, l.reverse = s.lamps & S::Reverse ? 1.0f : 0.0f;
    l.day = s.flags & S::Running ? (l.low > 0 ? 0.45f : 1.0f) : 0.0f;
    l.left = blink(s.lamps & S::Left, r.left), l.right = blink(s.lamps & S::Right, r.right);

    MovingCar& o = r.shown;
    o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
    o.model = r.model;
    o.position = p.position;
    o.x = x, o.y = y, o.z = z;
    if (r.first) o.before = o.position, o.beforeX = x, o.beforeY = y, o.beforeZ = z;
    if (r.detail >= 0) {
        o.paint = carPaints(r.look.id)[size_t(std::clamp(r.look.paint, 0, int(carPaints(r.look.id).size()) - 1))].colour;
        o.onlyReflected = true;
        CarRenderer::State& d = r.state;
        d.paint = std::min(r.look.paint, int(carPaints(r.look.id).size()) - 1), d.leather = std::min(r.look.leather, int(carLeathers(r.look.id).size()) - 1);
        d.tuning = r.look.tuning;
        d.before = r.first ? p : d.pose;
        d.pose = p;
        d.lamps = l;
        const float far = length(p.position - m_input.camera.position);
        d.level = far < 18 ? 1 : 2;
    } else {
        o.paint = streetPaints()[size_t(std::clamp(r.look.paint, 0, int(streetPaints().size()) - 1))].colour;
        o.onlyReflected = false;
    }
    o.random = float(hash32(uint32_t(q.id) + 91) & 255) / 255;
    o.spin = -r.spin, o.steer = p.wheel[0].steer, o.steering = p.steering;
    o.head = std::max(l.low, l.high), o.tail = l.rear, o.brake = l.brake, o.left = std::max(l.left, 0.0f), o.right = std::max(l.right, 0.0f);
    r.first = false;

    // The person beside the car
    if (s.flags & S::OnFoot) {
        const DVec3 feet = p.position + Vec3{s.foot[0], s.foot[1], s.foot[2]};
        if (!r.person.there() || length(r.person.feet() - feet) > 8) r.person.place(m_people, q.id & 1 ? "woman" : "dealer", feet, s.heading, "idle");
        r.steps -= dt;
        if (length(r.person.feet() - feet) > 0.45f && r.steps <= 0) r.steps = 0.25f, r.person.go({feet}, s.heading, "idle");
        r.person.update(dt, [&](DVec3 at) { return floorAt(at); });
    } else {
        r.person.clear();
    }

    // Solid when both really drive here
    PhysicsWorld& physics = m_vehicle.physicsWorld();
    const float far = length(p.position - own);
    const bool ghost = (s.flags & S::Ghost) || m_ghost > 0 || !m_vehicle.ready() || (m_state != State::Driving && !(m_state == State::Test && m_running));
    r.solid = ghost ? 0 : r.solid + dt;
    const bool wanted = r.solid > 0.5f && far < (r.body == UINT32_MAX ? kNear : kNear + 20) && (r.body != UINT32_MAX || far > 5.5f); // never inside of each other
    if (wanted && r.body == UINT32_MAX) {
        if (r.detail >= 0) {
            const Vec3 front = m_detailed[r.detail].wheelCentre(1), rear = m_detailed[r.detail].wheelCentre(3);
            r.body = physics.addVehicle({-data.half.x, 0, data.front}, {data.half.x, data.half.y, data.rear}, front, rear, data.axle[0].tyre.radius);
        } else {
            r.body = physics.addVehicle(model.lo, model.hi, model.front, model.rear, model.radius);
        }
    } else if (!wanted && r.body != UINT32_MAX) {
        physics.removeVehicle(r.body);
        r.body = UINT32_MAX;
    }
    if (r.body != UINT32_MAX) physics.guideVehicle(r.body, p.position, p.rotation, v);
}

void Game::drawRemotes(int pass, DVec3 origin) { // 0 surfaces, 1 shadow, 2 light, 3 glass: the detailed ones, with the models of the game
    for (int k = 0; k < CarCatalogue::kDetails; k++) {
        CarRenderer::State own;
        bool any = false;
        for (auto& [id, r] : m_remotes) {
            if (r.detail != k || !r.there || !r.drawn) continue;
            if (!any) own = m_detailed[k].state(), any = true;
            m_detailed[k].setState(r.state);
            if (pass == 0) m_detailed[k].drawSurfaces(origin);
            else if (pass == 1) m_detailed[k].drawShadow(origin);
            else if (pass == 2) m_detailed[k].drawLit(origin);
            else m_detailed[k].drawGlass(origin);
        }
        if (any) m_detailed[k].setState(own);
    }
}

// ---------------------------------------------------------------- races between players
void Game::endOnlineRace() {
    if (m_race.on) m_navigation.stay(false), m_navigation.stop();
    m_race = OnlineRace();
    m_online.order.clear();
    m_online.raceWay = 0;
    m_online.racePossible = true;
}

void Game::onlineRace(float dt) {
    using online::Race;
    OnlinePlay& o = m_online;
    const Race& race = o.client.race();
    // A new offer from the menu: the way is searched on another thread, then the room hears of it
    if (o.race != OnlinePlay::Wish::None) {
        const bool near = o.race == OnlinePlay::Wish::Near;
        o.race = OnlinePlay::Wish::None;
        DVec3 to{};
        std::string name = tr("Κοντινός αγώνας", "Race nearby");
        if (!near && m_navigation.route()) to = {m_navigation.route()->end.x, 0, m_navigation.route()->end.z}, name = m_navigation.name();
        const DVec3 from = player();
        auto search = std::make_shared<RaceSearch>();
        m_raceOffer = search;
        m_jobs.add([search, near, from, to, name, map = &m_map, seed = uint32_t(m_time * 1000)] {
            Route best;
            for (uint32_t i = 0; i < (near ? 14u : 1u); i++) {
                DVec3 goal = to;
                if (near) {
                    const uint32_t h = hash32(seed + i * 77);
                    const double a = double(h & 0xFFFF) / 65536 * 6.2831853, d = 1400 + double(h >> 16) / 65536 * 1400;
                    goal = {from.x + std::cos(a) * d, 0, from.z + std::sin(a) * d};
                    if (!map->covers(goal.x, goal.z)) continue;
                }
                Route r = findRoute(*map, from.x, from.z, goal.x, goal.z);
                if (!r.found || r.length < 700 || r.length > (near ? 6500 : 40000)) continue;
                if (!best.found || std::fabs(r.length - 3000) < std::fabs(best.length - 3000)) best = std::move(r);
                if (best.length > 2200 && best.length < 4500) break;
            }
            std::lock_guard lock(search->mutex);
            search->route = std::make_shared<Route>(std::move(best));
            search->name = name;
        });
        m_ui.message(tr("Βρίσκω τη διαδρομή του αγώνα…", "Finding the way for the race…"));
    }
    if (m_raceOffer) {
        std::shared_ptr<Route> r;
        {
            std::lock_guard lock(m_raceOffer->mutex);
            r = m_raceOffer->route;
        }
        if (r) {
            if (r->found && !r->points.empty()) {
                const Route::Point& a = r->points[std::min<size_t>(1, r->points.size() - 1)];
                o.client.offerRace(a.x, a.z, r->end.x, r->end.z, m_raceOffer->name);
                m_missions.cancel(m_navigation);
            } else {
                m_ui.message(tr("Δεν βρέθηκε διαδρομή για αγώνα από εδώ", "There is no way for a race from here"));
            }
            m_raceOffer.reset();
        }
    }

    if (race.phase == Race::None) {
        if (m_race.on || m_race.search) endOnlineRace();
        return;
    }
    // The same race, but every player searches the way on the own map
    if (m_race.startX != race.startX || m_race.endX != race.endX || m_race.startZ != race.startZ) {
        endOnlineRace();
        m_race.startX = race.startX, m_race.startZ = race.startZ, m_race.endX = race.endX;
        o.racePossible = m_map.covers(race.startX, race.startZ) && m_map.covers(race.endX, race.endZ);
        if (o.racePossible) {
            m_race.search = std::make_shared<RaceSearch>();
            m_jobs.add([search = m_race.search, map = &m_map, x0 = race.startX, z0 = race.startZ, x1 = race.endX, z1 = race.endZ] {
                auto r = std::make_shared<Route>(findRoute(*map, x0, z0, x1, z1));
                std::lock_guard lock(search->mutex);
                search->route = r;
            });
        }
        m_audio.cue(Cue::Accept);
    }
    if (m_race.search && !m_race.route) {
        std::lock_guard lock(m_race.search->mutex);
        if (m_race.search->route) {
            m_race.route = m_race.search->route;
            if (!m_race.route->found) o.racePossible = false;
            else o.raceWay = m_race.route->length;
        }
    }
    const bool mine = o.client.inRace();
    if (race.phase == Race::Gather && !mine && o.racePossible && o.raceWay > 0 && m_controls.pressed(Action::Join) && m_state == State::Driving) {
        o.client.joinRace();
        m_missions.cancel(m_navigation);
        m_audio.cue(Cue::Accept);
    }
    // To the start: two rows, the first who came in stands in front
    if (race.phase == Race::Countdown && mine && !m_race.on && m_race.route && m_race.route->found) {
        m_race.on = true;
        const Route& r = *m_race.route;
        int place = 0;
        const int n = int(race.drivers.size());
        for (int i = 0; i < n; i++)
            if (int(race.drivers[size_t(i)].id) == o.client.id()) place = i;
        const float s = std::min(5.0f + 8.5f * float(n - 1 - place), r.length * 0.4f);
        size_t i = 0;
        while (i + 2 < r.along.size() && r.along[i + 1] < s) i++;
        const float t = saturate((s - r.along[i]) / std::max(r.along[i + 1] - r.along[i], 0.01f));
        const double dx = r.points[i + 1].x - r.points[i].x, dz = r.points[i + 1].z - r.points[i].z, l = std::hypot(dx, dz) + 1e-9;
        double x = r.points[i].x + dx * double(t), z = r.points[i].z + dz * double(t);
        float distance = 0, on = 0, wide = 3;
        gr::Edge g;
        if (const int e = m_map.core().nearest(x, z, 12, distance, on, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY)); e >= 0 && m_map.core().edge(uint32_t(e), int(x), int(z), g)) wide = g.hw;
        const double side = double(std::clamp(wide - 1.3f, 0.0f, 1.7f)) * (place & 1 ? 1 : -1);
        x += -dz / l * side, z += dx / l * side;
        if (m_state != State::Driving && m_state != State::Test) enter(State::Driving);
        if (std::hypot(x - m_vehicle.pose().position.x, z - m_vehicle.pose().position.z) > 300) loadWorldAround({x, 0, z}, 0, 1, true);
        seatAgain();
        m_vehicle.reset({x, 0, z}, std::atan2(float(dx / l), float(-dz / l)));
        m_vehicle.startEngine();
        m_vehicle.heard.clear();
        m_audio.moved(), m_particles.clear(), m_effects.reset(), m_view.cut();
        m_ui.black(1);
        m_cut = true;
        m_ghost = 0;
        m_lastTick = SDL_GetTicksNS();
        m_navigation.take(m_race.route, race.title);
        m_navigation.stay(true);
        log::info("online race: place %d of %d, %.0f m", place + 1, n, double(r.length));
    }
    if (race.phase == Race::Run && mine && m_race.on) {
        const double left = std::hypot(m_vehicle.pose().position.x - race.endX, m_vehicle.pose().position.z - race.endZ);
        m_race.tell -= dt;
        if ((left < 20 || (m_navigation.left() < 10 && left < 60)) && m_race.tell <= 0) m_race.tell = 0.5f, o.client.finishRace();
    }
    // Who is where
    m_race.look -= dt;
    if (m_race.route && m_race.route->found && m_race.look <= 0 && race.phase >= Race::Countdown) {
        m_race.look = 0.3f;
        o.order.clear();
        const float me = alongRoute(*m_race.route, m_vehicle.pose().position.x, m_vehicle.pose().position.z);
        for (const Race::Driver& d : race.drivers) {
            OnlinePlay::Order q;
            q.name = d.name, q.done = d.time > 0, q.time = d.time, q.own = int(d.id) == o.client.id();
            if (d.out) q.gap = -1e7f;
            else if (d.time) q.gap = 1e7f - float(d.time);
            else if (!q.own) {
                const online::Remote* c = o.client.find(d.id);
                q.gap = c && c->seen ? alongRoute(*m_race.route, c->now.x, c->now.z) - me : -1e6f;
            }
            o.order.push_back(q);
        }
        std::stable_sort(o.order.begin(), o.order.end(), [](const OnlinePlay::Order& a, const OnlinePlay::Order& b) { return a.gap > b.gap; });
    }
    if (race.phase == Race::Results && m_race.on) {
        m_navigation.stay(false), m_navigation.stop();
        m_race.on = false;
        int place = 0;
        for (size_t i = 0; i < race.drivers.size(); i++)
            if (int(race.drivers[i].id) == o.client.id() && race.drivers[i].time) place = int(i) + 1;
        if (place && race.drivers.size() > 1) { // the prize: every driver behind counts
            const double prize = std::ceil(double(int(race.drivers.size()) - place + 1) * (60 + 90 * double(o.raceWay) / 1000) / 10) * 10;
            m_garage.earn(prize, tr("Αγώνας online", "Online race"));
            m_ui.message(format("%d%s  ", place, place == 1 ? tr("ος! Νίκησες", "st! You win").c_str() : tr("ος", ". place").c_str()) + (m_garage.career() ? "+" + euro(prize) : ""), 6);
        }
    }
}

bool Game::raceHold() const { // the cars wait for the start
    return m_race.on && m_online.client.race().phase == online::Race::Countdown;
}

} // namespace gcs

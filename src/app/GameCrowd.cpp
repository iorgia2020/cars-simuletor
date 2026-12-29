// The people around the player: drivers and passengers of the other cars, those who walk in the towns, drivers who get out after a crash
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <chrono>

namespace gcs {

namespace {
double flat(DVec3 a, DVec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
constexpr uint32_t kDrivers = 0x20000000u, kWalkers = 0x30000000u;
} // namespace

const char* driverVoice(bool woman, uint32_t dice) { return woman ? "driver3" : (dice & 1 ? "driver2" : "driver1"); }
const char* walkerVoice(bool woman, uint32_t dice) { return woman ? (dice & 1 ? "walker4" : "walker3") : (dice & 1 ? "walker2" : "walker1"); }

const TrafficModel* Game::modelOf(const MovingCar& c) const { return c.model >= 0 ? &m_world.carModels()[size_t(c.model)] : nullptr; }

Walkers::Around Game::surroundingsOfWalkers() {
    Walkers::Around a;
    const VehiclePhysics& p = m_vehicle.physics();
    a.net = m_traffic.net();
    a.eye = m_input.camera.position, a.look = m_input.camera.forward;
    a.car = p.position(), a.carVelocity = p.velocity(), a.carForward = rotate(p.rotation(), {0, 0, -1});
    a.carHalf = (p.data().rear - p.data().front) * 0.5f, a.carWide = p.data().half.x;
    a.drives = !m_foot.outside(), a.feet = m_foot.feet();
    a.fine = m_catalogue.get(m_shown.id).price >= 30000 || m_shown.tuning[Tune::Kit] > 0;
    a.horn = m_controls.held(Action::Horn);
    for (const MovingCar& c : m_moving) a.cars.push_back({c.position, Vec3(c.position - c.before) * (1 / std::max(m_step, 0.01f))});
    a.ground = [this](DVec3& q) {
        const GroundHit h = m_vehicle.world().ray(q + Vec3{0, 1.3f, 0}, {0, -3.0f, 0});
        if (h.hit) q.y += 1.3 - double(h.distance);
        return bool(h.hit);
    };
    a.blocked = [this](DVec3 from, Vec3 way) { return bool(m_vehicle.world().ray(from, way).hit); };
    a.says = [this](uint32_t number, bool woman, Moment m) { say(walkerVoice(woman, number), m, AudioScene::Talk::World, kWalkers + number); };
    return a;
}

void Game::crowd(float dt) {
    if (m_state == State::Menu || !m_vehicle.ready()) return m_walkers.clear(), m_angry.clear();
    if (m_state == State::Paused) return;
    const auto begin = std::chrono::steady_clock::now();
    const float hour = m_progress.hour, town = saturate(m_around.town * 1.5f);
    Walkers::Around a = surroundingsOfWalkers();
    const bool quiet = m_state == State::Scene || m_missions.closedRoad() || m_state == State::Shop;
    a.many = quiet ? 0 : (m_state == State::Test ? m_peopleTest : m_settings.driving.people) * peopleOfHour(hour) * lerp(0.65f, 1.0f, town) * (m_weather.view().rain > 0.3f ? 0.3f : 1.0f);
    a.jump = m_cut && flat(a.eye, m_crowdEye) > 60;
    m_crowdEye = a.eye;
    if (m_state == State::Scene) m_walkers.clear();
    else m_walkers.update(a, dt);
    m_traffic.people = m_walkers.onRoad();
    crashes(dt);
    for (const Angry& q : m_angry) m_traffic.people.push_back(q.person.feet());
    m_occupants.update(m_moving, m_input.camera.position, player(), dt);
    m_crowdTime += (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begin).count() - m_crowdTime) * 0.05f;
}

// Somebody hit another car: its driver gets out, looks at the damage, tells the player what it was worth, gets in again and drives on
void Game::crashes(float dt) {
    const DVec3 me = player();
    const auto all = m_traffic.crashed();
    if (m_state == State::Driving || m_state == State::Test)
        for (const TrafficSystem::Crashed& c : all) {
            if (c.rest < 1.4f || flat(c.car->position, me) > 40 || m_angry.size() >= 3) continue;
            if (std::find(m_stranded.begin(), m_stranded.end(), c.number) != m_stranded.end()) continue;
            if (std::any_of(m_angry.begin(), m_angry.end(), [&](const Angry& q) { return q.number == c.number; })) continue;
            const TrafficModel* t = modelOf(*c.car);
            if (!t) continue;
            const Quat turn = fromAxes(c.car->x, c.car->y, c.car->z);
            Angry q;
            q.number = c.number, q.who = c.car->who;
            for (const float side : {-1.0f, 1.0f}) { // beside the door, where there is room
                DVec3 at = c.car->position + rotate(turn, {side * (std::max(std::fabs(t->lo.x), t->hi.x) + 0.42f), 0.2f, t->eye.z - 0.05f});
                const GroundHit h = m_vehicle.world().ray(at + Vec3{0, 0.8f, 0}, {0, -2.2f, 0});
                if (!h.hit || h.distance < 0.35f || m_vehicle.world().ray(at + Vec3{0, 0.8f, 0}, rotate(turn, {side * 0.4f, 0, 0})).hit) continue;
                at.y += 0.8 - double(h.distance);
                q.door = at, q.side = side;
                break;
            }
            if (q.side == 0) { // shut in: only shouts
                q.stage = Angry::Stage::Back, q.time = 0;
            }
            const int person = m_occupants.driver(q.who, c.car->driver);
            q.woman = isWoman(m_people, person);
            const Vec3 out = rotate(turn, {q.side, 0, 0});
            if (q.side != 0) q.person.place(m_people, m_people.person(person).name, q.door, std::atan2(out.x, -out.z), q.woman ? "idle_f" : "idle");
            q.person.dress(clothes(hash32(q.who * 2654435761u)));
            q.person.feel(-0.7f);
            m_angry.push_back(q);
            m_vehicleHits++;
        }
    for (size_t i = m_angry.size(); i-- > 0;) {
        Angry& q = m_angry[i];
        const auto car = std::find_if(all.begin(), all.end(), [&](const TrafficSystem::Crashed& c) { return c.number == q.number; });
        q.time += dt;
        auto gone = [&] { m_occupants.away(q.who, false), m_angry.erase(m_angry.begin() + ptrdiff_t(i)); };
        if (q.number >= 9000 && q.said == 9) { // line_up
            q.person.update(dt, [this](DVec3 p) { return floorAt(p); });
            continue;
        }
        if (car == all.end() && q.time > 0.5f && q.stage != Angry::Stage::Back) { // was hit again, or is no longer there
            if (q.time > 6) gone();
            continue;
        }
        const DVec3 face = m_foot.outside() ? m_foot.feet() + Vec3{0, 1.62f, 0} : m_vehicle.pose().position + Vec3{0, 1.15f, 0};
        const uint32_t number = kDrivers + q.number;
        switch (q.stage) {
            case Angry::Stage::Opens:
                m_traffic.doors(q.number, saturate(q.time / 0.7f) * (q.side < 0 ? 1.0f : 0.0f));
                if (q.time > 0.75f) {
                    q.stage = Angry::Stage::Out, q.time = 0;
                    m_occupants.away(q.who, true);
                }
                break;
            case Angry::Stage::Out:
                q.person.face(&face), q.person.watch(&face);
                if (q.time > 0.5f && !q.said) q.said = 1, say(driverVoice(q.woman, q.number), Moment::Crashed, AudioScene::Talk::World, number, 1.2f);
                if (q.time > 7.5f && q.said == 1) q.said = 2, q.person.feel(-0.1f), q.person.gesture("shrug"), say(driverVoice(q.woman, q.number), Moment::Calm, AudioScene::Talk::World, number);
                if (q.time > 11.5f || flat(me, q.door) > 60) q.stage = Angry::Stage::In, q.time = 0, q.person.face(nullptr), q.person.watch(nullptr);
                break;
            case Angry::Stage::In:
                m_occupants.away(q.who, false);
                m_traffic.doors(q.number, saturate(1 - q.time / 0.7f) * (q.side < 0 ? 1.0f : 0.0f));
                if (q.time > 0.8f) q.stage = Angry::Stage::Back, q.time = 0;
                break;
            case Angry::Stage::Back: // drives on when the way is free
                if (q.time > 1.6f) {
                    const bool goes = m_traffic.resume(q.number);
                    if (!goes) m_stranded.push_back(q.number); // waits for the breakdown service
                    log::info("crash: the driver of car %u %s", q.number, goes ? "drives on" : "cannot drive on");
                    gone();
                    continue;
                }
                break;
        }
        if (q.stage == Angry::Stage::Out && q.person.there()) q.person.update(dt, [this](DVec3 p) { return floorAt(p); });
    }
    // Somebody waits behind the player
    m_impatient -= dt;
    if (m_impatient <= 0 && !m_foot.outside() && m_state == State::Driving)
        for (const TrafficSystem::Waiting& w : m_traffic.waiting())
            if (w.time > 8) {
                m_impatient = 25;
                m_waitingVoice = w.position + Vec3{0, 1.1f, 0};
                const bool woman = isWoman(m_people, m_occupants.driver(w.number + 0x01000000u));
                say(driverVoice(woman, w.number), Moment::Waiting, AudioScene::Talk::World, 4, 1.3f);
                break;
            }
}

int Game::legendPerson(int legend) const { // see legendVoice()
    static const char* const others[] = {nullptr, nullptr, "master", "saleswoman", "dealer", nullptr, nullptr, nullptr};
    static const Who who[] = {Who::Dina, Who::Tasos, Who::Nobody, Who::Nobody, Who::Nobody, Who::Rea, Who::Leonidas, Who::Aris};
    const size_t k = size_t(legend) % 8;
    return m_people.person(others[k] ? others[k] : storyPerson(who[k]).model);
}

Bystander* Game::inCrowd(uint32_t number) {
    if (number >= kWalkers) return m_walkers.find(number - kWalkers);
    if (number >= kDrivers)
        for (Angry& q : m_angry)
            if (q.number == number - kDrivers && q.person.there()) return &q.person;
    return nullptr;
}

void Game::showCrowd() {
    m_occupants.each([&](uint32_t number, const PersonView& v) { m_peoplePicture.add(number, v); });
    for (const Walkers::Walker& w : m_walkers.all()) {
        PersonView v = w.body.view();
        v.tall = w.tall;
        m_peoplePicture.add(kWalkers + w.number, v);
    }
    for (const Angry& q : m_angry)
        if (q.stage == Angry::Stage::Out && q.person.there()) m_peoplePicture.add(kDrivers + q.number, q.person.view());
}

void Game::crowdCommands() {
    m_script.add("people", [this](const Script::Arguments& a) { // share 0..1; without a number: a report
        if (!a.empty()) return void(m_peopleTest = m_settings.driving.people = Script::number(a, 0));
        log::info("%s; %d people in cars, %d drivers are out, %.2f ms", m_walkers.check(surroundingsOfWalkers()).c_str(), m_occupants.count(), int(m_angry.size()), double(m_crowdTime));
    });
    m_script.add("town_walk", [this](const Script::Arguments&) { // where they are, for pictures
        for (const Walkers::Walker& w : m_walkers.all()) {
            const Vec3 d = Vec3(w.body.feet() - m_input.camera.position);
            log::info("  %u %s %.1f m, %.1f %.1f %.1f, %s", w.number, m_people.person(w.body.person()).name.c_str(), double(length(d)), w.body.feet().x, w.body.feet().y, w.body.feet().z, w.crossing ? "crosses" : (w.stands ? "stands" : "walks"));
        }
    });
    m_script.add("see_walker", [this](const Script::Arguments& a) { // metres, degrees, field of view, height, 1: of two who talk, 2: at the telephone, 3: with a telephone in the hand: the camera before the nearest one
        const Walkers::Walker* best = nullptr;
        for (const Walkers::Walker& w : m_walkers.all())
            if ((Script::number(a, 4) <= 0 || (Script::number(a, 4) == 1 && w.partner && w.stands) || (Script::number(a, 4) == 2 && w.phones) || (Script::number(a, 4) == 3 && w.texts)) && (!best || flat(w.body.feet(), m_input.camera.position) < flat(best->body.feet(), m_input.camera.position))) best = &w;
        if (!best) return log::warn("nobody walks here");
        m_portrait = {int(kWalkers + best->number), Script::number(a, 1, 25), Script::number(a, 0, 3.4f), Script::number(a, 2, 36), Script::number(a, 3, 0)};
        m_cut = true;
    });
    m_script.add("scare", [this](const Script::Arguments& a) { // tests: the car drives at the nearest walker, m/s
        const Walkers::Walker* best = nullptr;
        const float v = Script::number(a, 0, 10);
        float h = 0;
        DVec3 at;
        for (const Walkers::Walker& w : m_walkers.all()) // one with a free way before
            for (const float turn : {0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.6f, -1.6f}) {
                const float q = w.body.heading() + kPi + turn;
                const Vec3 f{std::sin(q), 0, -std::cos(q)}, r{std::cos(q), 0, std::sin(q)};
                const DVec3 from = w.body.feet() - f * (v * 1.3f + 4);
                bool free = !best;
                for (const float x : {-1.0f, 0.0f, 1.0f}) free = free && !m_vehicle.world().ray(from + r * x + Vec3{0, 0.8f, 0}, f * (v * 1.3f + 7)).hit;
                if (free) best = &w, h = q, at = from;
            }
        if (!best) return log::warn("nobody walks here with a free way before");
        m_vehicle.reset({at.x, floorAt(at), at.z}, h);
        m_vehicle.roll(v);
        m_scared = best->number;
        m_cameraOnCar = m_running = true;
    });
    m_script.add("scared", [this](const Script::Arguments&) {
        if (const Bystander* b = m_walkers.find(m_scared)) {
            const CarPose& p = m_vehicle.pose();
            const Vec3 d = rotate(conjugate(p.rotation), Vec3(b->feet() - p.position));
            log::info("walker %u: %.2f m beside the car, %.2f m behind its middle", m_scared, double(d.x), double(d.z));
        }
    });
    m_script.add("line_up", [this](const Script::Arguments& a) { // first person, how many: they stand in a row beside the player's car
        const int first = int(Script::number(a, 0)), n = int(Script::number(a, 1, 5));
        const CarPose& p = m_vehicle.pose();
        const Vec3 f = rotate(p.rotation, {0, 0, -1}), r = rotate(p.rotation, {1, 0, 0});
        m_angry.clear();
        for (int i = 0; i < n; i++) {
            Angry q;
            q.stage = Angry::Stage::Out, q.number = 9000 + uint32_t(i), q.said = 9;
            const DVec3 at = p.position + f * 5.5f + r * (0.62f * (float(i) - float(n - 1) * 0.5f));
            const int person = (first + i) % m_people.people();
            q.person.place(m_people, m_people.person(person).name, {at.x, floorAt(at), at.z}, std::atan2(-f.x, f.z), isWoman(m_people, person) ? "idle_f" : "idle");
            q.time = -1e6f;
            m_angry.push_back(q);
        }
        m_portrait = {int(kDrivers + 9000 + uint32_t(n / 2)), Script::number(a, 2, 0), Script::number(a, 3, 2.6f), Script::number(a, 4, 46), Script::number(a, 5, 0)};
        m_cut = true;
    });
    m_script.add("see_driver", [this](const Script::Arguments& a) { // metres, degrees, field of view, height: the camera before the nearest other car
        const MovingCar* best = nullptr;
        for (const MovingCar& c : m_moving)
            if (c.who && (!best || flat(c.position, m_input.camera.position) < flat(best->position, m_input.camera.position))) best = &c;
        if (!best) return log::warn("no car is near");
        m_portrait = {0, Script::number(a, 1, -60), Script::number(a, 0, 2.6f), Script::number(a, 2, 36), Script::number(a, 3, 0), best->who};
        m_cut = true;
        log::info("driver of %s, %.1f m away", modelOf(*best)->name.c_str(), flat(best->position, m_input.camera.position));
    });
    m_script.add("bump", [this](const Script::Arguments& a) { // tests: the nearest other car is hit at so many m/s
        double near = 1e9;
        const MovingCar* best = nullptr;
        for (const MovingCar& c : m_traffic.cars())
            if (const double d = flat(c.position, m_vehicle.pose().position); d < near) near = d, best = &c;
        if (!best) return;
        const Vec3 f = best->z * -1.0f;
        const float v = Script::number(a, 0, 8);
        m_vehicle.reset(best->position - f * (5.2f + v * 0.25f), std::atan2(f.x, -f.z));
        m_vehicle.roll(v + length(Vec3(best->position - best->before)) / std::max(m_step, 0.01f));
        m_cameraOnCar = m_running = true;
        log::info("bump: car %u at %.0f m", best->who, near);
    });
}

} // namespace gcs

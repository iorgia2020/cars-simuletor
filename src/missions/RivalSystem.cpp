#include "missions/RivalSystem.h"
#include "core/Log.h"
#include "traffic/RoadLanes.h"
#include "ui/Language.h"

namespace gcs {

namespace {
constexpr float kPi2 = 2 * kPi;
float cube(float v) { return v * v * v; }
constexpr float kStep = 2; // m between two points of the line
const char* const kNames[][2] = {{"Νίκος", "Nikos"}, {"Ελένη", "Eleni"}, {"Γιάννης", "Giannis"}, {"Μαρία", "Maria"}, {"Στέλιος", "Stelios"}, {"Κατερίνα", "Katerina"},
                                 {"Μανώλης", "Manolis"}, {"Δήμητρα", "Dimitra"}, {"Θανάσης", "Thanasis"}, {"Ειρήνη", "Eirini"}, {"Πέτρος", "Petros"}, {"Σοφία", "Sofia"}};
} // namespace

void RivalSystem::clear() {
    if (m_physics)
        for (Rival& r : m_rivals)
            if (r.body != UINT32_MAX) m_physics->removeVehicle(r.body);
    m_rivals.clear();
    m_hurry = 1;
    m_drawn.clear();
    m_line.clear();
    m_running = false;
    m_clock = m_player = 0;
    m_index = 0;
}

void RivalSystem::line(const MapFile& map, const Route& way, int count, const std::string& playersCar, float pace, uint32_t seed, PhysicsWorld& physics, const Champion* champion) {
    clear();
    m_physics = &physics;
    if (way.points.size() < 2) return;
    const gr::Core& core = map.core();
    // The middle of the road, with the width of the road at each point
    double rest = 0;
    float low = -1, high = 1;
    for (size_t i = 0; i + 1 < way.points.size(); i++) {
        const Route::Point &a = way.points[i], &b = way.points[i + 1];
        const double dx = b.x - a.x, dz = b.z - a.z, l = std::hypot(dx, dz);
        if (l < 1e-6) continue;
        float distance = 0, on = 0, wantLow = low, wantHigh = high;
        const double mx = (a.x + b.x) * 0.5, mz = (a.z + b.z) * 0.5;
        const int e = core.nearest(mx, mz, 12, distance, on, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY));
        gr::Edge g;
        if (e >= 0 && core.edge(uint32_t(e), int(mx), int(mz), g) && g.p.size() > 1) {
            float open = std::clamp(std::min(g.hw - 1.25f, std::max(std::fabs(rightLane(g, false)), std::fabs(rightLane(g, true))) + 0.6f), 0.2f, 5.0f);
            wantLow = -open, wantHigh = open;
            if (const int parked = gr::parking(g)) { // keep clear of the parked cars
                gr::V3 d = g.p.back() - g.p.front();
                float best = 1e9f;
                for (size_t k = 0; k + 1 < g.p.size(); k++) {
                    const double qx = int(mx), qz = int(mz);
                    const float r = std::hypot(float(qx + double(g.p[k].x + g.p[k + 1].x) * 0.5 - mx), float(qz + double(g.p[k].z + g.p[k + 1].z) * 0.5 - mz));
                    if (r < best) best = r, d = g.p[k + 1] - g.p[k];
                }
                const bool same = double(d.x) * dx + double(d.z) * dz > 0;
                if (parked & (same ? 1 : 2)) wantHigh = std::min(wantHigh, g.hw - 3.0f);
                if (parked & (same ? 2 : 1)) wantLow = std::max(wantLow, 3.0f - g.hw);
            }
        }
        for (double t = rest; t < l; t += kStep) {
            low = std::max(wantLow, low - 0.08f), high = std::min(wantHigh, high + 0.08f); // a wider road opens slowly
            m_line.push_back({a.x + dx * t / l, a.z + dz * t / l, 0, 0, low, high, 0, 0});
        }
        rest = std::fmod(rest - l, double(kStep));
        if (rest < 0) rest += kStep;
    }
    const size_t n = m_line.size();
    if (n < 20) return clear();
    for (size_t i = n - 1; i-- > 0;) m_line[i].left = std::max(m_line[i].left, m_line[i + 1].left - 0.08f), m_line[i].right = std::min(m_line[i].right, m_line[i + 1].right + 0.08f);
    for (Point& p : m_line)
        if (p.right < p.left + 0.1f) { // hardly wider than a car
            const float middle = (p.left + p.right) * 0.5f;
            p.left = middle - 0.05f, p.right = middle + 0.05f;
        }
    for (int round = 0; round < 14; round++)
        for (size_t i = 1; i + 1 < n; i++) {
            m_line[i].x += (m_line[i - 1].x + m_line[i + 1].x - 2 * m_line[i].x) * 0.3;
            m_line[i].z += (m_line[i - 1].z + m_line[i + 1].z - 2 * m_line[i].z) * 0.3;
        }
    for (size_t i = 0; i < n; i++) {
        const Point &a = m_line[i ? i - 1 : 0], &b = m_line[std::min(i + 1, n - 1)];
        const double dx = b.x - a.x, dz = b.z - a.z, l = std::hypot(dx, dz) + 1e-9;
        m_line[i].rightX = float(-dz / l), m_line[i].rightZ = float(dx / l);
    }
    // The fast line: like a rubber band that is pulled tight between the edges of the road
    for (int round = 0; round < 500; round++)
        for (size_t i = 1; i + 1 < n; i++) {
            Point& p = m_line[i];
            const Point &a = m_line[i - 1], &b = m_line[i + 1];
            const double x = (a.x + a.rightX * double(a.best) + b.x + b.rightX * double(b.best)) * 0.5 - p.x, z = (a.z + a.rightZ * double(a.best) + b.z + b.rightZ * double(b.best)) * 0.5 - p.z;
            p.best = clamp(p.best + (float(x * double(p.rightX) + z * double(p.rightZ)) - p.best) * 1.6f, p.left, p.right);
        }
    for (size_t i = 0; i < n; i++) {
        const size_t a = i > 5 ? i - 5 : 0, b = std::min(i + 5, n - 1);
        auto x = [&](size_t k) { return m_line[k].x + double(m_line[k].rightX * m_line[k].best); };
        auto z = [&](size_t k) { return m_line[k].z + double(m_line[k].rightZ * m_line[k].best); };
        const double x1 = x(i) - x(a), z1 = z(i) - z(a), x2 = x(b) - x(i), z2 = z(b) - z(i);
        m_line[i].bend = float(std::fabs(std::atan2(x1 * z2 - z1 * x2, x1 * x2 + z1 * z2)) / std::max(double(b - a) * kStep * 0.5, 1.0));
    }
    m_length = float(n - 1) * kStep;

    // Drivers: cars that are about as fast as the player's
    Random random{seed | 1};
    std::vector<const CarOffer*> list;
    for (const CarOffer& o : m_cars->all())
        if (!o.model.empty() && o.id != playersCar) list.push_back(&o);
    std::sort(list.begin(), list.end(), [&](const CarOffer* a, const CarOffer* b) { return std::fabs(std::log(a->t100 / pace)) < std::fabs(std::log(b->t100 / pace)); });
    if (champion) {
        if (!champion->car.empty()) list.insert(list.begin(), &m_cars->get(champion->car));
    }
    const auto& models = m_world->carModels();
    const uint32_t first = random.next() % uint32_t(std::size(kNames));
    count = std::clamp(count, 1, std::min(kMost, int(list.size())));
    for (int i = 0; i < count; i++) {
        const CarOffer& o = *list[size_t(i)];
        Rival r;
        const Champion* own = champion && !champion->name.empty() && i == 0 ? champion : nullptr; // this one has a name
        const bool story = champion && champion->even;
        uint32_t who = (first + uint32_t(i) * 5) % uint32_t(std::size(kNames));
        if (champion && champion->even && std::string(kNames[who][1]) == "Stelios") who = (first + uint32_t(count) * 5) % uint32_t(std::size(kNames)); // he is somebody else in the story
        const auto& name = kNames[who];
        r.name = own ? own->name : tr(name[0], name[1]);
        r.car = o.title;
        { // a face that fits the name; numbers of the people as in tools/build_people.py
            const std::string g = name[0];
            const std::string end = g.size() > 2 ? g.substr(g.size() - 2) : "";
            static const int women[] = {1, 4, 9}, men[] = {5, 3, 7, 8, 6};
            r.driver = own && own->person >= 0 ? own->person : (end == "α" || end == "η" || end == "ά" || end == "ή" || end == "ω" ? women[(seed + uint32_t(i)) % 3] : men[(seed + uint32_t(i)) % 5]);
            r.number = 0x02000000u + (hash32(seed) % 60000u) * 16u + uint32_t(i);
        }
        r.cylinders = o.electric ? 0 : o.cylinders;
        bool known = false;
        for (size_t k = 0; k < models.size(); k++)
            if (models[k].name == o.model) r.model = int(k), known = true;
        if (!known) continue;
        const TrafficModel& m = models[size_t(r.model)];
        const auto& paints = streetPaints();
        r.paint = paints[random.next() % uint32_t(paints.size())].colour;
        // Their cars are tuned a little towards the player's, so that it is a race
        if (own && own->paint >= 0) r.paint = paints[size_t(own->paint) % paints.size()].colour;
        const float skill = own ? 1.0f : count > 1 ? float(count - 1 - i) / float(count - 1) : 0.6f; // 1 the best
        const float hundred = std::exp(lerp(std::log(o.t100), std::log(pace), story ? 1.0f : (own ? 0.0f : 0.6f))) * (story ? champion->tuned * (own ? 1.0f : lerp(1.16f, 1.0f, skill)) : (own ? own->tuned : lerp(1.10f, 0.98f, skill)));
        r.power = 27.8f * 27.8f / (2 * hundred * 0.86f);
        r.pull = std::min(27.8f / hundred * 1.7f, 8.0f);
        r.top = o.top / 3.6f * std::min(std::sqrt(o.t100 / hundred), 1.2f);
        if (story) r.top = std::max(r.top, 27.8f * std::pow(9.5f / hundred, 0.33f) * 1.75f); // no car of the story is slower on a straight than the player's need be
        const float brave = champion ? clamp(champion->skill - (own ? 0.0f : (1 - skill) * 0.22f), 0.02f, 1) : 0;
        const bool set = own || story;
        r.courage = set ? lerp(5.5f, 9.2f, brave) : lerp(5.4f, 8.0f, skill) * random.range(0.97f, 1.03f);
        r.brakes = lerp(5.5f, 7.5f, skill);
        r.base = m.rear.z - m.front.z, r.half = (m.hi.z - m.lo.z) * 0.5f, r.wide = m.hi.x, r.radius = m.radius;
        r.speeds.resize(n);
        for (size_t k = 0; k < n; k++) r.speeds[k] = std::min(r.top, std::sqrt(r.courage / std::max(m_line[k].bend, 1e-4f)));
        // Nobody drives a street without a mistake at the limit: a time that a good human can beat
        float ideal = 0;
        for (float v : r.speeds) ideal += kStep / std::max(v * 0.92f, 2.0f);
        // Story: a share of the time of a calm driver, as the medals of the races against the clock (gold 0.58, silver 0.72)
        const float careful = clamp(ideal / (way.time * (story ? lerp(0.94f, 0.62f, brave) : lerp(0.82f, 0.63f, skill)) * std::pow(clamp(pace / 7.5f, 0.5f, 2), 0.12f)), 0.45f, 1);
        for (float& v : r.speeds) v = std::min(v * (own && !story ? lerp(0.62f, 0.93f, brave) : careful), champion ? champion->most : 200.0f);
        for (size_t k = n - 1; k-- > 0;) r.speeds[k] = std::min(r.speeds[k], std::sqrt(sqr(r.speeds[k + 1]) + 2 * r.brakes * kStep));
        if (story) { // not faster than somebody of this skill should be on this road
            const float aim = std::min(way.time * lerp(0.80f, 0.56f, brave) * std::pow(clamp(pace / 7.5f, 0.5f, 2), 0.12f), way.length / lerp(12.5f, 17.0f, brave));
            float t = 0;
            for (int round = 0; round < 3; round++) {
                float v = 0;
                t = 0;
                for (size_t k = 0; k < n; k++) v = std::min(std::sqrt(v * v + 2 * std::min(r.pull, r.power / std::max(v, 1.0f)) * kStep), r.speeds[k]), t += kStep / std::max(v, 0.5f);
                if (t >= aim * 0.99f || round == 2) break;
                for (float& q : r.speeds) q *= t / aim;
            }
            log::info("story race: %s needs %.0f s, a calm driver %.0f s, share %.2f, %.0f km/h", r.name.c_str(), double(t), double(way.time), double(t / way.time), double(way.length / t * 3.6f));
        }
        r.s = r.start = 9.0f + float(i) * 8.0f;
        r.side = clamp((i & 1 ? 1.0f : -1.0f) * 1.7f, m_line[5].left, m_line[5].right);
        r.patience = random.range(0.05f, 0.35f); // until it reacts to the start
        r.shown.model = -1;
        r.shown.random = random.unit();
        m_rivals.push_back(std::move(r));
    }
    for (Rival& r : m_rivals) settle(r, 1);
    log::info("race: %d rivals on %.2f km", int(m_rivals.size()), double(m_length / 1000));
}

DVec3 RivalSystem::at(float s, float side) const {
    const float q = clamp(s / kStep, 0, float(m_line.size()) - 1.001f);
    const size_t i = size_t(q);
    const double t = double(s / kStep - float(i)); // straight on beyond the end
    const Point &a = m_line[i], &b = m_line[i + 1];
    return {a.x + (b.x - a.x) * t + double(lerp(a.rightX, b.rightX, float(std::min(t, 1.0))) * side), 0, a.z + (b.z - a.z) * t + double(lerp(a.rightZ, b.rightZ, float(std::min(t, 1.0))) * side)};
}
Vec3 RivalSystem::along(float s) const {
    const size_t i = size_t(clamp(s / kStep, 0, float(m_line.size()) - 1.001f));
    return {m_line[i].rightZ, 0, -m_line[i].rightX};
}
float RivalSystem::bestAt(float s) const {
    const float q = clamp(s / kStep, 0, float(m_line.size()) - 1.001f);
    const size_t i = size_t(q);
    return lerp(m_line[i].best, m_line[i + 1].best, q - float(i));
}

void RivalSystem::find(DVec3 p, size_t& index, float& s, float& side) const {
    auto away = [&](size_t i) { return sqr(float(m_line[i].x - p.x)) + sqr(float(m_line[i].z - p.z)); };
    const size_t from = index > 30 ? index - 30 : 0, to = std::min(index + 60, m_line.size());
    float best = 1e18f;
    for (size_t i = from; i < to; i++)
        if (float d = away(i); d < best) best = d, index = i;
    if (best > sqr(60.0f)) // far from where it was: look everywhere
        for (size_t i = 0; i < m_line.size(); i++)
            if (float d = away(i); d < best) best = d, index = i;
    const Point& q = m_line[index];
    const float dx = float(p.x - q.x), dz = float(p.z - q.z);
    s = float(index) * kStep + dx * q.rightZ - dz * q.rightX;
    side = dx * q.rightX + dz * q.rightZ;
}

void RivalSystem::drive(Rival& r, size_t number, float playerSide, float playerSpeed, bool wet, float dt) {
    const size_t i = std::min(size_t(std::max(r.s, 0.0f) / kStep), m_line.size() - 1), soon = std::min(i + size_t(r.v * 0.15f / kStep) + 1, m_line.size() - 1);
    float wish = std::min(r.speeds[i], r.speeds[soon]) * (wet ? 0.84f : 1.0f);
    wish *= m_hurry;
    if (!m_running || r.finished) wish = 0;
    if (m_running && m_clock < r.patience) wish = 0;
    // Others in front: past them where there is room, otherwise behind them
    float goal = bestAt(r.s + r.v * 0.35f), limit = 1e9f, clear = 1e9f;
    const float low = m_line[i].left, high = m_line[i].right;
    float avoid = 0;
    bool besides = false;
    auto look = [&](float s, float side, float v, float half, float wide) {
        const float gap = s - r.s - half - r.half, need = wide + r.wide + 0.35f;
        const float apart = side - r.side;
        if (gap > 0 && gap < 8 + r.v * 1.1f && gap < clear) {
            clear = gap;
            if (std::fabs(side - goal) < need) { // its place is on my line
                const float left = side - need, right = side + need;
                const bool canLeft = left > low - 0.4f, canRight = right < high + 0.4f;
                if (canLeft || canRight) avoid = canLeft && (!canRight || std::fabs(left - r.side) < std::fabs(right - r.side)) ? left : right, besides = true;
            }
            if (std::fabs(apart) < need - 0.1f) limit = std::min(limit, std::max(v + (gap - 2.0f - r.v * 0.12f) * 1.3f, 0.0f));
        } else if (gap <= 0 && s > r.s - half - r.half - 0.5f) { // beside me: keep off
            if (std::fabs(apart) < need + 0.4f) avoid = side + (apart > 0 ? -1.0f : 1.0f) * (need + 0.25f), besides = true;
        }
    };
    for (size_t k = 0; k < m_rivals.size(); k++)
        if (k != number && !m_rivals[k].out) look(m_rivals[k].s, m_rivals[k].side, m_rivals[k].v, m_rivals[k].half, m_rivals[k].wide);
    look(m_player, playerSide, playerSpeed, 2.35f, 0.95f);
    if (r.finished) goal = high;              // to the side after the finish
    if (r.s < r.start + 40 && !besides) goal = lerp(r.side, goal, saturate((r.s - r.start) / 40));
    if (besides) goal = clamp(avoid, low - 0.3f, high + 0.3f);
    wish = std::min(wish, limit);
    const float before = r.v;
    if (wish > r.v) {
        const float most = std::min(r.pull, r.power / std::max(r.v, 1.0f)) * (1 - cube(saturate(r.v / r.top))) * (wet ? 0.8f : 1.0f);
        r.v = std::min(r.v + most * dt, wish);
    } else {
        r.v = std::max(r.v - r.brakes * (r.finished ? 0.45f : 1.25f) * (wet ? 0.75f : 1.0f) * dt, wish);
    }
    r.a = damp(r.a, (r.v - before) / std::max(dt, 1e-4f), 0.08f, dt);
    // Sideways as fast as the front wheels allow
    const float fastest = std::min(0.4f + r.v * 0.09f, 3.2f) * saturate(r.v / 3), wanted = clamp((goal - r.side) * 1.8f, -fastest, fastest);
    r.sideSpeed = approach(r.sideSpeed, wanted, 7 * dt);
    r.side += r.sideSpeed * dt;
    r.s += r.v * dt;
    if (!r.finished && m_running && r.s > m_length - 14) r.finished = true, r.time = m_clock;
}

void RivalSystem::settle(Rival& r, float dt) {
    const Vec3 way = along(r.s);
    const Vec3 right{-way.z, 0, way.x};
    Vec3 f = normalize(way + right * (r.v > 0.5f ? clamp(r.sideSpeed / r.v, -0.3f, 0.3f) : 0.0f));
    const DVec3 middle = at(r.s, r.side);
    // Direction: from the line itself, smooth over the wheelbase
    const DVec3 ahead = at(r.s + r.base * 0.8f, r.side), behind = at(r.s - r.base * 0.8f, r.side);
    Vec3 line{float(ahead.x - behind.x), 0, float(ahead.z - behind.z)};
    if (length(line) > 0.5f) f = normalize(normalize(line) + right * (r.v > 0.5f ? clamp(r.sideSpeed / r.v, -0.3f, 0.3f) : 0.0f));
    float yaw = std::atan2(f.x, -f.z);
    const float old = r.yaw;
    r.yaw = r.placed ? r.yaw + wrapAngle(yaw - r.yaw) * (1 - std::exp(-dt * 14)) : yaw;
    f = {std::sin(r.yaw), 0, -std::cos(r.yaw)};
    auto height = [&](DVec3 p, float guess, bool known) {
        if (known && m_physics) {
            const GroundHit h = m_physics->ray({p.x, double(guess) + 1.2, p.z}, {0, -4, 0}, false);
            if (h.hit && h.distance > 0.3f) return guess + 1.2f - h.distance;
        }
        const float ground = float(m_world->surface(p.x, p.z).height);
        return ground == ground ? ground : guess; // inside of a tunnel there is no ground
    };
    const bool own = r.body == UINT32_MAX; // its own body must not be in the way of the ray
    const float a = height(middle + f * (r.base * 0.5f), r.height + (r.placed ? dot(r.forward, {0, 1, 0}) * r.base * 0.5f : 0), r.placed && own), b = height(middle - f * (r.base * 0.5f), r.height - (r.placed ? dot(r.forward, {0, 1, 0}) * r.base * 0.5f : 0), r.placed && own);
    const float mid = (a + b) * 0.5f;
    r.height = r.placed ? damp(r.height, mid, 0.03f, dt) : mid;
    Vec3 forward = normalize(Vec3{f.x * r.base, a - b, f.z * r.base});
    r.forward = r.placed ? normalize(lerp(r.forward, forward, 1 - std::exp(-dt * 12))) : forward;
    r.up = normalize(cross(cross(r.forward, {0, 1, 0}), r.forward));
    r.position = {middle.x, double(r.height), middle.z};
    const float turning = wrapAngle(r.yaw - old) / std::max(dt, 1e-4f);
    r.steer = damp(r.steer, r.v > 1 ? clamp(std::atan(turning * r.base / r.v), -0.5f, 0.5f) : 0, 0.08f, dt);
    r.lean = damp(r.lean, clamp(turning * r.v * 0.0045f, -0.05f, 0.05f), 0.12f, dt);
    r.dive = damp(r.dive, clamp(-r.a * 0.0035f, -0.03f, 0.03f), 0.10f, dt);
    r.spin = std::fmod(r.spin - r.v * dt / r.radius, kPi2);
    r.placed = true;
}

void RivalSystem::update(const VehicleSystem& player, bool night, bool wet, float dt) {
    m_drawn.clear();
    if (m_rivals.empty() || m_line.empty()) return;
    dt = std::min(dt, 0.1f);
    if (m_running) m_clock += dt;
    float side = 0;
    find(player.physics().position(), m_index, m_player, side);
    const float speed = dot(player.velocity(), along(m_player));
    for (size_t i = 0; i < m_rivals.size(); i++) {
        Rival& r = m_rivals[i];
        if (r.body != UINT32_MAX && !r.free && m_physics->vehicleWasHit(r.body)) {
            r.free = true;
            r.away = 0;
            m_physics->letGo(r.body);
        }
        if (r.free) { // an ordinary body until it can go on
            const PhysicsWorld::Motion m = m_physics->vehicle(r.body);
            r.forward = rotate(m.rotation, {0, 0, -1});
            r.up = rotate(m.rotation, {0, 1, 0});
            r.position = m.position - rotate(m.rotation, m_physics->vehicleCentre(r.body));
            r.v = std::max(dot(m.velocity, r.forward), 0.0f);
            r.a = -1, r.lean = r.dive = 0;
            r.spin = std::fmod(r.spin - r.v * dt / r.radius, kPi2);
            r.away += dt;
            size_t index = size_t(clamp(r.s / kStep, 0, float(m_line.size() - 1)));
            find(r.position, index, r.s, r.side);
            const bool right = r.up.y > 0.85f, ahead = dot(r.forward, along(r.s)) > 0.80f, onRoad = r.side > m_line[index].left - 4 && r.side < m_line[index].right + 4;
            const float still = length(m.velocity);
            if (r.away > 0.45f && right && onRoad && ((ahead && length(m.spin) < 1.2f) || (still < 0.6f && r.away > 2.5f))) {
                m_physics->removeVehicle(r.body);
                r.body = UINT32_MAX;
                r.free = false;
                r.yaw = std::atan2(r.forward.x, -r.forward.z);
                r.height = float(r.position.y);
                r.sideSpeed = 0;
            } else if (r.away > 6 && still < 0.5f) {
                r.out = true; // it stays where it is
            }
        } else if (!r.out) {
            if (r.back > 0) { // backwards, away from the pile
                r.v = approach(r.v, -2.2f, 3 * dt);
                r.a = 0;
                r.back += r.v * dt;
                r.s = std::max(r.s + r.v * dt, 0.0f);
                r.side += clamp((clamp(r.side, m_line[size_t(r.s / kStep)].left, m_line[size_t(r.s / kStep)].right) - r.side), -0.5f, 0.5f) * dt;
                if (r.back <= 0 || r.s <= 0) r.back = r.v = 0;
            } else {
                drive(r, i, side, speed, wet, dt);
            }
            settle(r, dt);
        }
        if (!std::isfinite(r.position.x + r.position.y + r.position.z) || !std::isfinite(r.v + r.s + r.side + r.yaw + r.height + r.sideSpeed + dot(r.forward, r.forward) + dot(r.up, r.up))) { // never let such a number go on to the sound, the picture and the others
            log::warn("race: %s was nowhere: v %.1f s %.1f side %.1f yaw %.2f height %.1f sideways %.2f, forward %.2f %.2f %.2f, free %d back %.1f stuck %.1f after %.1f s, dt %.4f", r.car.c_str(), double(r.v), double(r.s), double(r.side), double(r.yaw), double(r.height), double(r.sideSpeed), double(r.forward.x), double(r.forward.y), double(r.forward.z), int(r.free), double(r.back), double(r.stuck), double(m_clock), double(dt));
            if (r.body != UINT32_MAX) m_physics->removeVehicle(r.body), r.body = UINT32_MAX;
            r.free = r.placed = false;
            r.v = r.a = r.sideSpeed = r.lean = r.dive = r.spin = r.steer = r.height = r.back = r.stuck = 0;
            if (!std::isfinite(r.s)) r.s = std::max(m_player - 30, r.start);
            r.side = 0;
            r.forward = along(r.s), r.up = {0, 1, 0};
            settle(r, 1);
        }
        // Pressed against another car: nobody gets on like this
        if (m_running && !r.finished && !r.out && r.back <= 0 && m_clock > 4 && r.v < 0.7f) r.stuck += dt;
        else r.stuck = std::max(r.stuck - 2 * dt, 0.0f);
        if (r.stuck > 4 && r.up.y > 0.85f) {
            if (r.body != UINT32_MAX) m_physics->removeVehicle(r.body), r.body = UINT32_MAX;
            if (r.free) r.yaw = std::atan2(r.forward.x, -r.forward.z), r.height = float(r.position.y), r.free = false;
            r.stuck = 0, r.v = 0, r.sideSpeed = 0;
            r.back = 7;
        }
        if (!r.free) { // a body while it is close to the player's car
            const float distance = length(r.position - player.pose().position);
            const TrafficModel& m = m_world->carModels()[size_t(r.model)];
            if (r.body == UINT32_MAX && r.back <= 0 && distance < 60 && distance > 5.2f) r.body = m_physics->addVehicle(m.lo, m.hi, m.front, m.rear, m.radius);
            if (r.body != UINT32_MAX && distance > 80) m_physics->removeVehicle(r.body), r.body = UINT32_MAX;
            if (r.body != UINT32_MAX) {
                const Vec3 z = -r.forward, x = normalize(cross(r.up, z)), y = cross(z, x);
                m_physics->guideVehicle(r.body, r.position, fromAxes(x, y, z), r.forward * r.v);
            }
        }
        // For the picture
        MovingCar& o = r.shown;
        const bool first = o.model < 0;
        o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
        o.model = r.model;
        o.position = r.position;
        Vec3 z = -r.forward, x = normalize(cross(r.up, z)), y = normalize(cross(z, x) + x * r.lean);
        z = normalize(z + y * r.dive);
        x = normalize(cross(y, z));
        o.x = x, o.y = y, o.z = z;
        if (first) o.before = o.position, o.beforeX = x, o.beforeY = y, o.beforeZ = z;
        o.paint = r.paint;
        o.spin = r.spin;
        o.steer = r.steer;
        o.head = o.tail = night || wet ? 1.0f : 0.0f;
        o.brake = r.a < -0.8f || r.v < 0.05f ? 1.0f : 0.0f;
        o.left = o.right = r.out && std::fmod(m_clock, 0.72f) < 0.38f ? 1.0f : 0.0f;
        o.steering = damp(o.steering, clamp(r.steer * 13, -7.0f, 7.0f), 0.05f, dt);
        o.who = r.number;
        o.driver = r.driver;
        m_drawn.push_back(o);
    }
}

int RivalSystem::place() const {
    int p = 1;
    for (const Rival& r : m_rivals) p += r.finished || (!r.out && r.s > m_player);
    return p;
}
std::string RivalSystem::name(int place) const {
    std::vector<const Rival*> order;
    for (const Rival& r : m_rivals) order.push_back(&r);
    std::sort(order.begin(), order.end(), [](const Rival* a, const Rival* b) { return a->finished && b->finished ? a->time < b->time : (a->finished != b->finished ? a->finished : (a->out != b->out ? b->out : a->s > b->s)); });
    const int own = this->place();
    if (place == own || place < 1 || place > count()) return "";
    return order[size_t(place < own ? place - 1 : place - 2)]->name;
}
float RivalSystem::gap(int place) const {
    std::vector<float> s;
    for (const Rival& r : m_rivals) s.push_back(r.out ? -1e6f : (r.finished ? m_length + 1e3f - r.time : r.s));
    std::sort(s.begin(), s.end(), std::greater<>());
    const int own = this->place();
    if (place == own || place < 1 || place > count()) return 0;
    return s[size_t(place < own ? place - 1 : place - 2)] - m_player;
}
std::vector<DVec3> RivalSystem::positions() const {
    std::vector<DVec3> p;
    for (const Rival& r : m_rivals) p.push_back(r.position);
    return p;
}
std::vector<RivalSystem::Heard> RivalSystem::heard() const {
    std::vector<Heard> h;
    for (const Rival& r : m_rivals) h.push_back({r.position, r.forward * r.v, std::fabs(r.v), r.top, r.cylinders});
    return h;
}
std::string RivalSystem::report() const {
    std::string t = format("race %.1f s, player at %.0f of %.0f m, place %d;", double(m_clock), double(m_player), double(m_length), place());
    for (const Rival& r : m_rivals) t += format(" %s (%s) %.0f m %.0f km/h %+.1f m%s;", r.name.c_str(), r.car.c_str(), double(r.s), double(r.v * 3.6f), double(r.side), r.finished ? format(" finished %.1f s", double(r.time)).c_str() : (r.free ? " hit" : (r.out ? " out" : "")));
    return t;
}

} // namespace gcs

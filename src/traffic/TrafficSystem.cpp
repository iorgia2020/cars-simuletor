#include "traffic/TrafficSystem.h"
#include "core/Log.h"

namespace gcs {

namespace {
constexpr float kRadius = 780, kPi2 = 6.2831853f;
Vec3 flat(Vec3 v) { return normalize(Vec3{v.x, 0, v.z}); }
float flatLength(Vec3 v) { return std::sqrt(v.x * v.x + v.z * v.z); }
Vec3 rightOf(Vec3 f) { return normalize(Vec3{-f.z, 0, f.x}); }

// Cars per kilometre of lane at midday
float densityOf(const Lane& l) {
    static const float n[8] = {10, 10, 17, 14, 11, 3, 3.5f, 0.3f};
    float d = n[std::min(l.roadClass, 7)];
    if (l.flags & gr::F_URBAN) d *= 1.6f;
    if (l.number > 0) d *= 0.6f;
    if (l.width < 2.2f) d *= 0.15f;
    return d;
}
float ofHour(float h) { // share of the traffic of midday
    static const float n[25] = {.28f, .18f, .12f, .10f, .14f, .30f, .62f, 1.05f, 1.15f, 1, .95f, .95f, 1, 1.05f, 1.1f, 1.1f, 1.1f, 1.15f, 1.15f, 1.05f, .95f, .8f, .62f, .42f, .28f};
    int i = std::clamp(int(h), 0, 23);
    return lerp(n[i], n[i + 1], h - float(i));
}
} // namespace

void TrafficSystem::init(Jobs& jobs, WorldManager& world) { m_jobs = &jobs, m_world = &world; }

void TrafficSystem::destroy() {
    m_cars.clear();
    m_net.reset();
    m_next.reset();
}

void TrafficSystem::clear() {
    while (!m_cars.empty()) remove(m_cars.size() - 1);
    m_fresh = true;
    m_net.reset();
    m_places.clear();
}

void TrafficSystem::remove(size_t i) {
    if (m_cars[i].body != UINT32_MAX && m_physics) m_physics->removeVehicle(m_cars[i].body);
    if (i + 1 < m_cars.size()) m_cars[i] = std::move(m_cars.back());
    m_cars.pop_back();
}

void TrafficSystem::refresh(DVec3 eye) { // the roads around, again and again
    {
        std::lock_guard lock(m_mutex);
        if (m_next) {
            double dx = m_next->x - eye.x, dz = m_next->z - eye.z;
            if (dx * dx + dz * dz < 400.0 * 400) m_net = m_next, m_placesHour = -1;
            m_next.reset();
        }
    }
    if (m_loading && !m_net) return;
    double dx = m_net ? m_net->x - eye.x : 1e9, dz = m_net ? m_net->z - eye.z : 0;
    if (m_loading || dx * dx + dz * dz < 170.0 * 170) return;
    m_loading = true;
    m_jobs->add([this, eye] {
        auto net = RoadLanes::load(m_world->map().core(), eye.x, eye.z, kRadius);
        std::lock_guard lock(m_mutex);
        m_next = net;
        m_loading = false;
    });
}

LanePlace TrafficSystem::ahead(const Car& c, float metres) const {
    size_t i = c.at;
    float s = c.s + metres;
    while (s > c.path[i]->length && i + 1 < c.path.size()) s -= c.path[i++]->length;
    while (s < 0 && i > 0) s += c.path[--i]->length;
    return c.path[i]->at(s);
}

void TrafficSystem::extend(Car& c, float metres) { // the driver decides about the next junctions
    float left = -c.s;
    for (size_t i = c.at; i < c.path.size(); i++) left += c.path[i]->length;
    for (int guard = 0; left < metres && guard < 24; guard++) {
        const Lane& last = *c.path.back();
        std::vector<RoadLanes::Exit> all = m_net->exits(last);
        float sum = 0;
        for (auto& e : all) sum += e.weight * (e.road->edge.cls <= last.roadClass ? 1.6f : 1.0f);
        if (sum <= 0) return; // a dead end or the border of the known roads
        float pick = m_random.unit() * sum;
        const RoadLanes::Exit* way = &all.back();
        for (auto& e : all) {
            pick -= e.weight * (e.road->edge.cls <= last.roadClass ? 1.6f : 1.0f);
            if (pick <= 0) {
                way = &e;
                break;
            }
        }
        const auto& lanes = way->road->lanes[way->back ? 1 : 0];
        int n = int(lanes.size()), k = std::min(last.number, n - 1);
        if (way->angle > 0.6f) k = 0;
        else if (way->angle < -0.6f) k = n - 1;
        else if (last.count < n && last.number == last.count - 1 && last.count > 1) k = n - 1;
        LanePointer turn = RoadLanes::turn(last, *lanes[size_t(k)]);
        left += turn->length + lanes[size_t(k)]->length;
        c.path.push_back(turn);
        c.path.push_back(lanes[size_t(k)]);
    }
}

void TrafficSystem::lights(Lane& l) {
    if (l.signal >= 0 || l.turning) return;
    LanePlace end = l.at(l.length);
    auto cell = m_world->nearCell(int(std::floor(end.position.x / kCellSize[0])), int(std::floor(end.position.z / kCellSize[0])));
    if (!cell || !cell->source) return;
    l.signal = 0;
    Vec3 f = flat(end.forward), r = rightOf(f);
    const std::vector<float>& q = cell->source->sig;
    for (size_t i = 0; i + 7 < q.size(); i += 8) {
        Vec3 d = DVec3{cell->x + double(q[i]), double(q[i + 1]), cell->z + double(q[i + 2])} - end.position;
        float along = dot(d, f), side = dot(d, r);
        if (q[i + 3] * f.x + q[i + 4] * f.z < 0.85f || std::fabs(side) > 9 || along > 9 || along < -26 || std::fabs(d.y) > 4) continue;
        l.signal = q[i + 5] > 0.5f ? 2 : 1;
        l.stop = clamp(l.length + along - 0.6f, l.length * 0.3f, l.length);
    }
    if (l.signal) return;
    for (const InstanceGroup& g : cell->groups) {
        if (g.kind != gr::I_STOP && g.kind != gr::I_YIELD) continue;
        for (size_t i = 0; i + 15 < g.data.size(); i += 16) {
            const float* m = &g.data[i];
            Vec3 d = DVec3{cell->x + double(m[3]), double(m[7]), cell->z + double(m[11])} - end.position;
            float along = dot(d, f), side = dot(d, r);
            if (along > 6 || along < -16 || side < 0 || side > 8 || m[2] * f.x + m[10] * f.z < 0.8f) continue;
            l.giveWay = true;
        }
    }
}

void TrafficSystem::findJunction(Car& c) {
    c.turn = 0;
    c.node = 0;
    c.toNode = 1e6f;
    c.red = false;
    if (c.free || !m_net) return;
    float way = -c.s;
    for (size_t i = c.at; i + 1 < c.path.size() && way < 160; i++) {
        way += c.path[i]->length;
        if (!c.path[i + 1]->turning) continue;
        if (c.path[i]->turning) continue;
        auto arms = m_net->arms.find(c.path[i]->to);
        bool junction = arms != m_net->arms.end() && arms->second.size() > 2;
        lights(*c.path[i]);
        if (!junction && c.path[i]->signal <= 0) continue;
        c.turn = i + 1;
        c.node = c.path[i]->to;
        c.toNode = way - c.overhang;
        m_near[c.node].push_back(int(&c - m_cars.data()));
        return;
    }
}

bool TrafficSystem::mayDrive(Car& c, int index, double time, float dt) {
    const Lane &from = *c.path[c.turn - 1], &way = *c.path[c.turn];
    const float toStop = c.toNode - (from.length - from.stop);
    bool light = from.signal > 0;
    if (light) {
        int state = PropSystem::signal(time, from.signal == 2 ? 1.0f : 0.0f);
        if (toStop < -1.5f) state = 2; // already over the line
        if (state == 0 || (state == 1 && toStop > 0 && c.v * c.v < 2 * 3.2f * toStop)) {
            c.red = true;
            return false;
        }
    }
    if (c.toNode < -0.5f && c.at + 1 == c.turn && c.allowed) return true; // the bonnet is in the junction already
    const float arrive = std::max(c.toNode, 0.0f) / std::max(c.v, 2.5f) + (c.v < 2 ? 1.4f : 0.0f), leave = arrive + (way.length + 5) / std::max(c.v, 5.0f);
    auto rank = [&](const Lane& l) {
        if (l.flags & gr::F_ROUND) return -5;
        if (light) return 0;
        return l.roadClass * 2 + (l.flags & gr::F_LINK ? 1 : 0) + (l.giveWay ? 14 : 0);
    };
    const int own = rank(from);
    const Vec3 f = flat(from.at(from.length).forward);
    const bool patient = c.wait < 9 + c.hurry * 4;
    auto near = m_near.find(c.node);
    if (near != m_near.end())
        for (int k : near->second) {
            if (k == index) continue;
            const Car& o = m_cars[size_t(k)];
            const Lane &theirs = *o.path[o.turn - 1], &path = *o.path[o.turn];
            if (theirs.edge == from.edge && theirs.back == from.back) continue; // in front of or behind this car
            if (o.red) continue;
            bool inside = o.allowed && o.toNode < 0.5f;
            if (!inside) {
                if (!patient) continue;
                Vec3 g = flat(theirs.at(theirs.length).forward);
                int other = rank(theirs);
                bool first = other < own;
                if (other == own) first = way.angle < -0.6f && path.angle > -0.6f && dot(f, g) < -0.6f ? true : !light && dot(g, rightOf(f)) < -0.5f;
                if (!first) continue;
                if (o.v < 0.6f && (o.toNode > 5 || o.wait > c.wait + 1)) continue; // it waits for something itself
                if (o.toNode / std::max(o.v, 1.5f) > leave + 1.2f) continue;
            }
            if (RoadLanes::cross(way, path, 0)) return false;
        }
    for (const Car& o : m_cars) { // cars that are in the junction now
        if (&o == &c || o.free || !o.path[o.at]->turning || o.path[o.at]->to != c.node) continue;
        const Lane& path = *o.path[o.at];
        if (o.at > 0 && o.path[o.at - 1]->edge == from.edge && o.path[o.at - 1]->back == from.back) continue;
        if (RoadLanes::cross(way, path, o.s - o.base - o.overhang) && c.wait < 24) return false;
    }
    if (!m_bodies.empty() && m_bodies[0].car < 0) { // the player comes
        const Body& p = m_bodies[0];
        Vec3 d = way.at(way.length * 0.5f).position - p.position;
        float distance = flatLength(d), v = flatLength(p.velocity);
        if (distance < 9 && patient && dot(p.forward, f) < 0.7f) return false;
        if (v > 2 && dot(flat(d), p.velocity) > 0.8f * v && distance / v < leave + 1.5f && dot(p.forward, f) < 0.75f) {
            bool right = dot(p.forward, rightOf(f)) < -0.5f, oncoming = dot(p.forward, f) < -0.6f;
            if ((oncoming && way.angle < -0.6f) || (!oncoming && !light && (right || own > 9 || way.angle < -0.6f))) return false;
        }
    }
    if (c.turn + 1 < c.path.size() && way.length < 40) // never stop in the middle: is there room behind the junction?
        for (const Car& o : m_cars)
            if (&o != &c && !o.free && o.path[o.at] == c.path[c.turn + 1] && o.v < 1.2f && o.s - o.base - o.overhang * 2 < c.half * 2 + 0.8f && c.wait < 20) return false;
    (void)dt;
    return true;
}

float TrafficSystem::headway(const Car& c, int index, float& speed, bool& oncoming, float shift) const {
    const float reach = clamp(c.v * c.v / 4.4f + c.v * 1.6f + 10, 14, 170);
    struct Point {
        Vec3 p, d;
        float s;
    };
    Point way[48];
    int n = 0;
    float step = clamp(reach / 40, 2.2f, 5);
    for (float s = 0; s < reach && n < 48; s += step) {
        LanePlace q = ahead(c, s);
        Vec3 r = rightOf(q.forward);
        way[n++] = {q.position + r * shift - c.position, q.forward, s};
    }
    float best = 1e6f;
    speed = 0;
    for (const Body& b : m_bodies) {
        if (b.car == index) continue;
        Vec3 d = b.position - c.position;
        if (std::fabs(d.x) > reach + 8 || std::fabs(d.z) > reach + 8 || std::fabs(d.y) > 5 + reach * 0.12f) continue;
        float nearest = 1e9f;
        int at = 0;
        for (int i = 0; i < n; i++) {
            Vec3 e = d - way[i].p;
            float l = e.x * e.x + e.z * e.z;
            if (l < nearest) nearest = l, at = i;
        }
        const Point& q = way[at];
        Vec3 e = d - q.p, f = flat(q.d);
        if (std::fabs(e.y) > 2.6f) continue;
        float along = dot(e, f), side = dot(e, rightOf(f)), same = dot(flat(b.forward), f), turned = std::sqrt(std::max(1 - same * same, 0.0f));
        if (at == 0 && along < 0) continue; // beside or behind the front axle
        if (at == n - 1 && along > step) continue;
        float half = b.wide * std::fabs(same) + b.half * turned, back = b.half * std::fabs(same) + b.wide * turned;
        bool towards = same < -0.5f;
        if (std::fabs(side) > half + c.wide + (towards ? 0.02f : 0.22f)) continue;
        float gap = q.s + along - back - c.overhang;
        if (gap < -b.half) continue;
        if (b.car >= 0 && b.car > index && c.blocked > 5 && m_cars[size_t(b.car)].blocked > 5) continue; // both wait for each other: one of them begins
        if (gap < best) {
            best = gap;
            speed = dot(b.velocity, f);
            oncoming = towards && speed < -0.5f;
        }
    }
    return best;
}

void TrafficSystem::changeLane(Car& c, int index, float gap, float speed) {
    LanePointer now = c.path[c.at];
    if (now->turning || now->count < 2 || now->flags & gr::F_TOLL || now->length - c.s < 45 || c.s < 8 || c.v < 4 || std::fabs(c.shift) > 0.4f || !m_net) return;
    auto road = m_net->numbers.find(now->edge);
    if (road == m_net->numbers.end()) return;
    const auto& lanes = m_net->roads[size_t(road->second)].lanes[now->back ? 1 : 0];
    if (size_t(now->number) >= lanes.size()) return;
    int goal = now->number;
    const float turn = c.at + 1 < c.path.size() && now->length - c.s < 160 ? c.path[c.at + 1]->angle : 0;
    if (turn > 0.6f) goal = std::max(goal - 1, 0);
    else if (turn < -0.6f) goal = std::min(goal + 1, now->count - 1);
    else if (gap < 14 + c.v * 2.2f && speed < c.v0() * 0.86f) goal = std::min(goal + 1, now->count - 1);
    else if (now->number > 0) goal = now->number - 1;
    if (goal == now->number || size_t(goal) >= lanes.size()) return;
    const LanePointer& other = lanes[size_t(goal)];
    const float s = c.s / now->length * other->length;
    LanePlace p = other->at(s), old = now->at(c.s);
    for (const Body& b : m_bodies) { // is there room?
        if (b.car == index) continue;
        Vec3 d = b.position - p.position;
        if (std::fabs(d.y) > 4) continue;
        float along = dot(d, p.forward), side = dot(d, rightOf(p.forward)), closing = dot(b.velocity, p.forward) - c.v;
        if (std::fabs(side) > 2.4f) continue;
        float front = along - b.half - c.overhang, rear = -along - b.half - c.base - c.overhang;
        if (along > -c.base * 0.5f ? front < 5 + c.v * 0.7f + std::max(-closing, 0.0f) * 3.5f : rear < 4 + std::max(closing, 0.0f) * 4) return;
        if (goal < now->number && along > 0 && along < 20 + c.v * 3 && closing < -1) return; // back to the right only when the lane is free
    }
    c.shift += dot(old.position - p.position, rightOf(p.forward));
    c.path.resize(c.at + 1);
    c.path[c.at] = other;
    c.s = s;
    c.change = goal > now->number ? -2.6f : 2.6f; // indicator to the left or to the right
    c.allowed = false;
    extend(c, 60 + c.v * 6);
}

void TrafficSystem::drive(Car& c, int index, double time, float dt) {
    c.age += dt;
    extend(c, 40 + c.v * 6);
    // Bends ahead
    const float comfort = 2.1f;
    // The attention changes slowly: nobody holds the same speed for minutes
    float goal = c.v0() * (1 + 0.045f * std::sin(c.age * 0.13f + c.mood) + 0.025f * std::sin(c.age * 0.41f + c.mood * 1.7f));
    {
        float way = -c.s;
        for (size_t i = c.at; i < c.path.size() && way < c.v * c.v / 3 + 25; i++) {
            const Lane& l = *c.path[i];
            for (size_t k = 0; k < l.points.size(); k++) {
                float d = way + l.along[k];
                if (d < -4) continue;
                goal = std::min(goal, std::sqrt(sqr(l.speed[k] * std::min(c.hurry, 1.1f)) + 2 * 1.7f * std::max(d - 2, 0.0f)));
            }
            way += l.length;
        }
        if (m_rain) goal *= 0.88f;
    }
    float lead = 0, a = c.power * (1 - std::pow(c.v / std::max(goal, 1.0f), 4.0f));
    a = std::max(a, -3.4f);
    bool oncoming = false;
    float gap = headway(c, index, lead, oncoming, c.shift);
    auto follow = [&](float free, float speed, float space) {
        float want = space + std::max(c.v * c.distance + c.v * (c.v - speed) / (2 * std::sqrt(c.power * comfort)), 0.0f);
        a = std::min(a, c.power * (1 - std::pow(c.v / std::max(goal, 1.0f), 4.0f) - sqr(want / std::max(free, 0.2f))));
    };
    if (gap < 1e5f) follow(gap, std::max(lead, 0.0f), 1.9f);
    bool held = false;
    if (c.turn) {
        const Lane& from = *c.path[c.turn - 1];
        float room = c.toNode - (from.length - from.stop);
        if (c.at < c.turn && c.toNode < c.v * c.v / 3 + 34) {
            bool was = c.allowed;
            c.allowed = mayDrive(c, index, time, dt);
            if (was && !c.allowed && !c.red && c.v * c.v > 2 * 5.5f * std::max(room, 0.1f)) c.allowed = true; // too late to stop
        } else if (c.at < c.turn) {
            c.allowed = true;
        }
        if (!c.allowed) {
            held = true;
            float free = std::max(room, 0.05f);
            if (c.v > 0.3f) a = std::min(a, -c.v * c.v / (2 * free) * 1.02f + std::max(1.6f - c.v * c.v / (2 * free), 0.0f));
            else a = std::min(a, free > 1.2f ? 0.6f : -1.0f);
        }
    } else {
        c.allowed = true;
    }
    // Nobody starts at the same moment as the car in front or the light: it takes a while to notice it
    if (c.v < 0.25f && a > 0.05f) {
        c.start += dt;
        if (c.start < c.slow) a = std::min(a, 0.0f);
    } else if (c.v > 1 || a <= 0) c.start = 0;
    a = clamp(a, -8.5f, c.power);
    c.a = damp(c.a, a, a < c.a ? 0.06f : 0.22f, dt);
    float before = c.v;
    c.v = std::max(c.v + c.a * dt, 0.0f);
    if (c.v < 0.12f && c.a <= 0.02f) c.v = 0;
    float way = (before + c.v) * 0.5f * dt;
    c.s += way;
    m_way += double(way);
    c.spin = std::fmod(c.spin - way / 0.34f, kPi2);
    // On to the next lane
    while (c.s > c.path[c.at]->length && c.at + 1 < c.path.size()) {
        if (!c.path[c.at]->turning && c.path[c.at + 1]->turning && c.path[c.at]->signal > 0 && PropSystem::signal(time, c.path[c.at]->signal == 2 ? 1.0f : 0.0f) == 0 && c.v > 1 && c.red) m_ranRed++;
        c.s -= c.path[c.at++]->length;
    }
    float behind = c.s;
    for (size_t i = 0; i < c.at; i++) behind += c.path[i]->length;
    while (c.at > 0 && behind - c.path[0]->length > c.base + 4) {
        behind -= c.path[0]->length;
        c.path.pop_front();
        c.at--;
    }
    // Waiting
    c.wait = held && c.v < 1 && !c.red ? c.wait + dt : c.v > 2 ? 0 : c.wait;
    c.blocked = c.v < 0.5f && !held && gap < 6 && lead < 0.3f ? c.blocked + dt : c.v > 2.5f ? 0 : c.blocked;
    // Around something that does not move: when nobody comes
    float wish = 0;
    if (oncoming && gap < 30 && std::fabs(c.shift) < 0.6f) wish = 0.35f; // a narrow street: closer to the right
    const Lane& here = *c.path[c.at];
    if (c.blocked > 3.5f || std::fabs(c.shiftGoal) > 1.5f) {
        float speed = 0;
        bool other = false;
        for (float side : {-2.9f, 2.4f}) {
            if (side > 0 && here.number == 0) continue;
            float free = headway(c, index, speed, other, side);
            if (free > (other ? 60 : 22) && !(here.flags & gr::F_TOLL)) {
                wish = side;
                break;
            }
        }
        if (std::fabs(c.shiftGoal) > 1.5f && wish == 0) { // beside it: stay there until the own lane is free
            float free = headway(c, index, speed, other, 0);
            if (free < 16) wish = c.shiftGoal;
        } else if (std::fabs(c.shiftGoal) > 1.5f && wish != 0 && headway(c, index, speed, other, 0) > 24) {
            wish = 0;
            c.blocked = 0;
        }
    }
    c.shiftGoal = wish;
    // ... nor exactly the middle of the lane
    const float drift = wish == 0 && !c.path[c.at]->turning && c.v > 4 ? std::min((c.path[c.at]->width - 2 * c.wide) * 0.22f, 0.20f) * (0.6f * std::sin(c.age * 0.21f + c.mood * 2) + 0.4f * std::sin(c.age * 0.53f + c.mood)) : 0.0f;
    float pull = clamp((c.shiftGoal + std::max(drift, -0.2f) - c.shift) * 1.1f - c.shiftSpeed * 2.1f, -2.0f, 2.0f);
    c.shiftSpeed += pull * dt;
    float most = 0.05f + c.v * 0.22f;
    c.shiftSpeed = clamp(c.shiftSpeed, -most, most);
    c.shift += c.shiftSpeed * dt;
    // Lanes and indicators
    float to = c.change;
    c.change = to > 0 ? std::max(to - dt, 0.0f) : std::min(to + dt, 0.0f);
    if (c.change == 0 && (c.number + uint32_t(c.age * 2)) % 3 == 0) changeLane(c, index, gap, lead);
    c.indicator = c.change > 0 ? 1 : c.change < 0 ? -1 : 0;
    if (c.turn && c.at <= c.turn && c.turn < c.path.size() && c.toNode < 45 && std::fabs(c.path[c.turn]->angle) > 0.6f) c.indicator = c.path[c.turn]->angle > 0 ? 1 : -1;
    // The horn: somebody stands in the way for a long time
    c.honk -= dt;
    if (c.blocked > 6 && gap < 5 && !m_bodies.empty() && m_bodies[0].car < 0 && flatLength(m_bodies[0].position - c.position) < 12 && c.honk < -7) c.honk = 0.5f + 0.5f * m_random.unit();
}

void TrafficSystem::settle(Car& c, float dt) {
    LanePlace front = ahead(c, 0), rear = ahead(c, -c.base);
    DVec3 f = front.position + rightOf(front.forward) * c.shift, r = rear.position + rightOf(rear.forward) * (c.shift - c.shiftSpeed * (c.v > 0.5f ? c.base / c.v : 0.0f));
    Vec3 up{0, 1, 0};
    Vec3 d = f - m_player;
    if (d.x * d.x + d.z * d.z < 230.0f * 230.0f) { // the real surface of the road
        for (DVec3* p : {&f, &r}) {
            SurfacePoint q = m_world->surface(p->x, p->z);
            if (q.loaded && std::fabs(q.height - p->y) < 0.7) {
                p->y = q.height;
                if (q.normal.y > 0.8f) up = up + (q.normal - Vec3{0, 1, 0}) * 0.5f;
            }
        }
    }
    Vec3 forward = normalize(f - r);
    c.position = r + (f - r) * 0.5f;
    if (c.slip.x != 0 || c.slip.z != 0 || c.slipTurn != 0) { // on the way back to the lane
        const float k = std::exp2(-c.v * dt / 3.5f);
        c.slip = c.slip * k, c.slipTurn *= k;
        if (length(c.slip) < 0.01f && std::fabs(c.slipTurn) < 0.002f) c.slip = {}, c.slipTurn = 0;
        c.position = c.position + c.slip;
        forward = rotate(axisAngle({0, 1, 0}, c.slipTurn), forward);
    }
    float turned = std::atan2(front.forward.x * forward.z - front.forward.z * forward.x, dot(front.forward, forward)); // steering angle of the front wheels
    c.steer = damp(c.steer, clamp(-turned * 1.6f, -0.55f, 0.55f), 0.08f, dt);
    Vec3 old = c.forward;
    float yawing = (old.x * forward.z - old.z * forward.x) / std::max(dt, 1e-4f);
    c.lean = damp(c.lean, clamp(yawing * c.v * 0.0035f, -0.03f, 0.03f), 0.25f, dt);
    c.dive = damp(c.dive, clamp(-c.a * 0.0035f, -0.02f, 0.03f), 0.2f, dt);
    c.forward = forward;
    c.up = normalize(up);
    c.velocity = forward * c.v;
}

bool TrafficSystem::place(DVec3 eye, Vec3 look, bool anywhere, float hour) {
    if (m_places.empty()) return false;
    float at = m_random.unit() * m_places.back().second;
    auto it = std::lower_bound(m_places.begin(), m_places.end(), at, [](const auto& a, float v) { return a.second < v; });
    if (it == m_places.end()) return false;
    LanePointer lane = it->first;
    const float s = m_random.unit() * lane->length;
    LanePlace p = lane->at(s);
    Vec3 d = p.position - eye;
    float distance = flatLength(d);
    if (distance < 26 || distance > kRadius - 60) return false;
    if (!anywhere) { // never in front of the eyes
        bool seen = dot(flat(d), flat(look)) > 0.55f;
        if (distance < (seen ? (lane->flags & gr::F_URBAN ? 330.0f : 560.0f) : 110.0f)) return false;
    }
    const std::vector<TrafficModel>& models = m_world->carModels();
    Car c;
    c.number = ++m_number;
    float sum = 0;
    for (const TrafficModel& m : models) sum += m.often;
    float pick = m_random.unit() * sum;
    for (size_t i = 0; i < models.size() && pick > 0; i++) c.model = int(i), pick -= models[i].often;
    const TrafficModel& m = models[size_t(c.model)];
    static const Vec3 paints[12] = {{.72f, .72f, .70f}, {.72f, .72f, .70f}, {.72f, .72f, .70f}, {.42f, .43f, .44f}, {.42f, .43f, .44f}, {.13f, .135f, .14f}, {.13f, .135f, .14f}, {.02f, .02f, .022f}, {.03f, .07f, .20f}, {.32f, .02f, .02f}, {.30f, .26f, .20f}, {.05f, .16f, .30f}};
    c.paint = paints[m_random.next() % 12];
    c.plate = m_random.unit();
    c.base = m.rear.z - m.front.z;
    c.overhang = m.front.z - m.lo.z;
    c.half = (m.hi.z - m.lo.z) * 0.5f;
    c.wide = std::min(m.front.x + 0.14f, 0.95f);
    c.hurry = m_random.range(0.84f, 1.12f);
    c.distance = m_random.range(0.9f, 1.7f);
    c.power = m_random.range(1.5f, 2.4f);
    c.slow = m_random.range(0.35f, 1.25f), c.mood = m_random.range(0, 100);
    c.path.push_back(lane);
    c.s = s;
    extend(c, 80);
    c.position = p.position;
    c.forward = p.forward;
    float room = 1e6f, lead = 0;
    for (const Body& b : m_bodies) {
        Vec3 e = b.position - p.position;
        float l = flatLength(e);
        if (l < 9 || (l < 16 && dot(flat(b.forward), p.forward) > 0.7f)) return false;
    }
    bool oncoming = false;
    float want = std::min(lane->limit, lane->speed[0]) * c.hurry;
    c.v = want;
    room = headway(c, -2, lead, oncoming, 0);
    if (room < 1e5f) c.v = std::min(want, std::max(room - 6, 0.0f) / 1.8f);
    if (lane->length - s < 25) c.v = std::min(c.v, 6.0f);
    settle(c, 0.1f);
    c.lean = c.dive = 0;
    m_bodies.push_back({c.position, c.forward, c.velocity, c.half, c.wide, int(m_cars.size())});
    m_cars.push_back(std::move(c));
    (void)hour;
    return true;
}

void TrafficSystem::populate(DVec3 eye, Vec3 look, float density, float hour, float dt) {
    if (m_placesHour < 0 || std::fabs(m_placesHour - hour) > 0.5f) {
        m_placesHour = hour;
        m_places.clear();
        float sum = 0;
        for (const auto& r : m_net->roads)
            for (const auto& way : r.lanes)
                for (const LanePointer& l : way) {
                    Vec3 d = l->at(l->length * 0.5f).position - eye;
                    float far = flatLength(d);
                    if (l->length < 6 || far > kRadius - 60) continue;
                    sum += densityOf(*l) * l->length * 0.001f * (l->flags & gr::F_URBAN && far > 520 ? 0.3f : 1.0f);
                    m_places.push_back({l, sum});
                }
    }
    if (m_places.empty()) return;
    int want = std::min(int(m_places.back().second * ofHour(hour) * density * 2), int(6 + 184 * density));
    if (density < 0.02f) want = 0;
    if (m_fresh) {
        int lit = 0;
        for (const auto& l : m_places) {
            lights(*l.first);
            lit += l.first->signal > 0;
        }
        log::info("traffic: %d roads, %d lanes, %d of them end at traffic lights, %d cars wanted", int(m_net->roads.size()), int(m_places.size()), lit, want);
        for (int i = 0; i < want * 12 && int(m_cars.size()) < want; i++) place(eye, look, true, hour);
        m_fresh = false;
        return;
    }
    m_fill = std::min(m_fill + dt * 30, 6.0f);
    while (m_fill > 1) {
        m_fill -= 1;
        if (int(m_cars.size()) < want) place(eye, look, false, hour);
    }
    if (int(m_cars.size()) > want) // too many: the ones nobody sees
        for (size_t i = 0; i < m_cars.size(); i++) {
            Vec3 d = m_cars[i].position - eye;
            if (flatLength(d) > 140 && dot(flat(d), flat(look)) < 0.3f) {
                remove(i);
                break;
            }
        }
}

void TrafficSystem::update(DVec3 eye, Vec3 look, VehicleSystem* player, float density, float hour, double time, float night, bool rain, float dt) {
    m_player = eye;
    m_night = night;
    m_rain = rain;
    m_physics = player ? &player->physicsWorld() : nullptr;
    refresh(eye);
    m_drawn.clear();
    if (!m_net) return;

    // Cars that were hit move by themselves
    for (Car& c : m_cars) {
        if (c.body == UINT32_MAX || !m_physics) continue; // no physics: the camera of a test flies alone
        if (!c.free && m_physics->vehicleWasHit(c.body)) {
            c.free = true;
            c.rest = 0;
            m_physics->letGo(c.body);
        }
        if (!c.free) continue;
        PhysicsWorld::Motion m = m_physics->vehicle(c.body);
        c.forward = rotate(m.rotation, {0, 0, -1});
        c.up = rotate(m.rotation, {0, 1, 0});
        c.position = m.position - rotate(m.rotation, m_physics->vehicleCentre(c.body));
        c.velocity = m.velocity;
        c.v = dot(m.velocity, c.forward);
        c.spin = std::fmod(c.spin - c.v * dt / 0.34f, kPi2);
        c.lean = c.dive = 0;
        c.rest = length(m.velocity) < 0.3f ? c.rest + dt : 0;
    }
    m_bodies.clear();
    if (player && player->ready()) {
        const CarPose& p = player->pose();
        m_bodies.push_back({p.position, rotate(p.rotation, {0, 0, -1}), player->velocity(), 2.40f, 0.95f, -1});
        if (player->walker) m_bodies.push_back({*player->walker, {0, 0, -1}, {}, 0.45f, 0.45f, -1}); // a person on the road
    }
    for (const DVec3& p : people) m_bodies.push_back({p, {0, 0, -1}, {}, 0.6f, 0.6f, -2});
    for (size_t i = 0; i < m_cars.size(); i++) {
        const Car& c = m_cars[i];
        m_bodies.push_back({c.position, c.forward, c.velocity, c.half, c.wide, int(i)});
    }
    m_near.clear();
    for (Car& c : m_cars) findJunction(c);
    for (size_t i = 0; i < m_cars.size(); i++)
        if (!m_cars[i].free) {
            drive(m_cars[i], int(i), time, dt);
            settle(m_cars[i], dt);
        }

    // Away with cars that are far away, at the end of the known roads or stuck where nobody looks
    for (size_t i = m_cars.size(); i-- > 0;) {
        const Car& c = m_cars[i];
        Vec3 d = c.position - eye;
        float distance = flatLength(d);
        bool seen = dot(flat(d), flat(look)) > 0.5f && distance < 400;
        bool end = !c.free && c.at + 1 >= c.path.size() && c.path[c.at]->length - c.s < 4;
        bool stuck = c.blocked > 30 || c.wait > 40 || (c.free && c.rest > 40);
        if (end && !seen) m_lost++;
        if (distance > kRadius + 40 || (!seen && distance > 60 && (end || stuck)) || (end && distance > 200)) remove(i);
    }
    populate(eye, look, density, hour, dt);

    // Bodies for the physics, only close to the player
    if (m_physics)
        for (Car& c : m_cars) {
            float distance = flatLength(c.position - eye);
            const TrafficModel& m = m_world->carModels()[size_t(c.model)];
            if (c.body == UINT32_MAX && distance < 70) c.body = m_physics->addVehicle(m.lo, m.hi, m.front, m.rear, m.radius);
            if (c.body != UINT32_MAX && distance > 95 && !c.free) {
                m_physics->removeVehicle(c.body);
                c.body = UINT32_MAX;
            }
            if (c.body != UINT32_MAX && !c.free) {
                Vec3 z = -c.forward, x = normalize(cross(c.up, z)), y = cross(z, x);
                m_physics->guideVehicle(c.body, c.position, fromAxes(x, y, z), c.velocity);
            }
        }

    // For the picture
    const float dark = std::max(night > 0.12f ? 1.0f : 0.0f, rain ? 1.0f : 0.0f);
    for (Car& c : m_cars) {
        MovingCar& o = c.shown;
        const bool first = o.model < 0;
        o.before = o.position, o.beforeX = o.x, o.beforeY = o.y, o.beforeZ = o.z;
        o.model = c.model;
        o.position = c.position;
        Vec3 z = -c.forward, x = normalize(cross(c.up, z));
        Vec3 y = normalize(cross(z, x) + x * c.lean);
        z = normalize(z + y * c.dive);
        x = normalize(cross(y, z));
        o.x = x, o.y = y, o.z = z;
        if (first) o.before = o.position, o.beforeX = x, o.beforeY = y, o.beforeZ = z;
        o.paint = c.paint;
        o.random = c.plate;
        o.spin = c.spin;
        o.steer = c.steer;
        o.steering = damp(o.steering, clamp(c.steer * 13, -7.0f, 7.0f), 0.05f, dt);
        o.who = c.number + 0x01000000u;
        bool blink = std::fmod(time + double(c.plate), 0.72) < 0.38;
        o.head = dark;
        o.tail = dark;
        o.brake = c.free ? 1.0f : c.a < -0.55f || c.v < 0.05f ? 1.0f : 0.0f;
        o.left = blink && (c.free || c.indicator < 0) ? 1.0f : 0.0f;
        o.right = blink && (c.free || c.indicator > 0) ? 1.0f : 0.0f;
        m_drawn.push_back(o);
    }
}

void TrafficSystem::collectLamps(const std::vector<MovingCar>& cars, DVec3 centre, DVec3 origin, std::vector<Lamp>& out) const {
    if (m_night < 0.1f) return;
    std::vector<std::pair<float, const MovingCar*>> near;
    for (const MovingCar& c : cars) {
        float d = flatLength(c.position - centre);
        if (d < 130) near.push_back({d, &c});
    }
    std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < near.size() && i < 24; i++) {
        const MovingCar& c = *near[i].second;
        Lamp l;
        l.position = c.position + c.y * 0.66f - c.z * 2.25f - origin;
        l.range = 42;
        l.colour = Vec3{1.0f, 0.95f, 0.86f} * 13.0f;
        l.direction = normalize(-c.z - c.y * 0.10f);
        l.cone = 0.90f;
        l.softness = 0.09f;
        out.push_back(l);
        l.position = c.position + c.y * 0.75f + c.z * 2.15f - origin;
        l.range = 5;
        l.colour = Vec3{1.0f, 0.03f, 0.01f} * (0.05f + 0.22f * c.brake);
        l.direction = normalize(c.z - c.y * 0.2f);
        l.cone = 0.1f;
        l.softness = 0.8f;
        out.push_back(l);
    }
}

std::vector<TrafficSystem::Heard> TrafficSystem::heard(DVec3 ear, float radius) const {
    std::vector<Heard> out;
    for (const Car& c : m_cars) {
        Vec3 d = c.position - ear;
        if (dot(d, d) > radius * radius) continue;
        out.push_back({c.position, c.velocity, std::fabs(c.v), c.honk > 0, c.number});
    }
    std::sort(out.begin(), out.end(), [&](const Heard& a, const Heard& b) { return length(a.position - ear) < length(b.position - ear); });
    return out;
}

std::vector<TrafficSystem::Crashed> TrafficSystem::crashed() const {
    std::vector<Crashed> list;
    for (const Car& c : m_cars)
        if (c.free && c.rest > 0 && c.up.y > 0.85f) list.push_back({c.number, c.rest, &c.shown});
    return list;
}

void TrafficSystem::doors(uint32_t number, float open) {
    for (Car& c : m_cars)
        if (c.number == number) c.shown.open[0] = open, c.rest = std::min(c.rest, 20.0f); // stays while somebody is out
}

bool TrafficSystem::resume(uint32_t number) {
    for (Car& c : m_cars) {
        if (c.number != number || !c.free || !m_net) continue;
        LanePointer best;
        float at = 0, near = 7.0f;
        const DVec3 axle = c.position + c.forward * (c.base * 0.5f);
        for (const auto& r : m_net->roads)
            for (const auto& way : r.lanes)
                for (const LanePointer& l : way) {
                    if (l->length < 12) continue;
                    for (float s = 2; s < l->length - 4; s += 3) {
                        const LanePlace p = l->at(s);
                        const Vec3 d = axle - p.position;
                        if (std::fabs(d.x) > 9 || std::fabs(d.z) > 9 || std::fabs(d.y) > 2.5f) continue;
                        const float far = flatLength(d) + (1 - dot(flat(p.forward), flat(c.forward))) * 6;
                        if (dot(flat(p.forward), flat(c.forward)) > 0.2f && far < near) near = far, best = l, at = s + dot(d, p.forward);
                    }
                }
        if (!best) return false;
        const DVec3 place = c.position;
        const Vec3 forward = flat(c.forward);
        if (c.body != UINT32_MAX && m_physics) m_physics->removeVehicle(c.body);
        c.body = UINT32_MAX;
        c.free = false, c.rest = c.v = c.a = c.wait = c.blocked = c.shift = c.shiftSpeed = c.shiftGoal = 0;
        c.path.clear();
        c.path.push_back(best);
        c.at = 0, c.s = clamp(at, 0.5f, best->length - 0.5f), c.turn = 0;
        c.allowed = false, c.red = false;
        extend(c, 80);
        c.slip = {}, c.slipTurn = 0;
        settle(c, 0.02f);
        const Vec3 now = flat(c.forward);
        c.slip = Vec3(place - c.position), c.slip.y = 0;
        c.slipTurn = std::atan2(now.z * forward.x - now.x * forward.z, dot(now, forward));
        c.position = place, c.forward = forward;
        return true;
    }
    return false;
}

std::vector<TrafficSystem::Waiting> TrafficSystem::waiting() const {
    std::vector<Waiting> list;
    for (const Car& c : m_cars)
        if (!c.free && c.blocked > 4 && !m_bodies.empty() && m_bodies[0].car == -1) {
            const Vec3 d = m_bodies[0].position - c.position;
            if (flatLength(d) < 11 && dot(flat(d), flat(c.forward)) > 0.8f) list.push_back({c.number, c.blocked, c.position});
        }
    return list;
}

TrafficReport TrafficSystem::report() const {
    TrafficReport r;
    r.cars = int(m_cars.size());
    r.ranRed = m_ranRed;
    r.lost = m_lost;
    r.kilometres = m_way * 0.001;
    for (size_t i = 0; i < m_cars.size(); i++) {
        const Car& c = m_cars[i];
        r.meanSpeed += c.v / float(m_cars.size());
        r.waiting += c.v < 0.5f;
        r.atRed += c.red;
        r.hit += c.free;
        if (!c.free) {
            SurfacePoint q = m_world->surface(c.position.x, c.position.z);
            r.offRoad += q.loaded && q.toRoad > 0.3f && std::fabs(q.height - c.position.y) < 1;
        }
        for (size_t k = i + 1; k < m_cars.size(); k++) { // rectangles that touch
            const Car& o = m_cars[k];
            Vec3 d = o.position - c.position;
            if (std::fabs(d.y) > 2 || flatLength(d) > c.half + o.half) continue;
            Vec3 axes[4] = {flat(c.forward), rightOf(c.forward), flat(o.forward), rightOf(o.forward)};
            bool apart = false;
            for (Vec3 n : axes) {
                float a = c.half * std::fabs(dot(axes[0], n)) + (c.wide - 0.1f) * std::fabs(dot(axes[1], n)), b = o.half * std::fabs(dot(axes[2], n)) + (o.wide - 0.1f) * std::fabs(dot(axes[3], n));
                apart = apart || std::fabs(dot(d, n)) > a + b;
            }
            r.overlaps += !apart;
        }
    }
    return r;
}

} // namespace gcs

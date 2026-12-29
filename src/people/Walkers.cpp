#include "people/Walkers.h"
#include "core/Log.h"
#include "people/Occupants.h"
#include "world/map/CellBuilder.h"

namespace gcs {

namespace {
constexpr float kNear = 34, kFar = 92, kCorner = 6;
double flat(DVec3 a, DVec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
float headingOf(Vec3 d) { return std::atan2(d.x, -d.z); }
Vec3 level(Vec3 v) { return normalize(Vec3{v.x, 0, v.z}); }
float ofHour(float h) { // share of the people of midday
    static const float n[25] = {.16f, .08f, .05f, .04f, .05f, .12f, .30f, .62f, .85f, .95f, 1, 1, 1, .95f, .8f, .6f, .6f, .8f, 1, 1.1f, 1.1f, .95f, .65f, .35f, .16f};
    const int i = std::clamp(int(h), 0, 23);
    return lerp(n[i], n[i + 1], h - float(i));
}
} // namespace

float peopleOfHour(float hour) { return ofHour(hour); }

bool Walkers::strip(const RoadLanes& net, int road, bool left, float s, float off, Strip& out) {
    const gr::Edge& e = net.roads[size_t(road)].edge;
    const float pave = gr::walk(e, left ? -1.0f : 1.0f);
    // Old quarters and villages have streets without pavements: there they walk at the edge
    const bool only = e.cls == gr::PEDES; // a street for people: they walk everywhere
    const bool lane = only || (pave < 1.1f && e.fl & gr::F_URBAN && e.cls >= gr::RESID && e.hw >= 2.1f && !(e.fl & (gr::F_ONEWAY | gr::F_LINK) && e.hw < 2.5f));
    if ((pave < 1.1f && !lane) || e.p.size() < 2) return false;
    s = clamp(s, 0, e.len_);
    size_t i = 0;
    while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
    const float t = (s - e.s[i]) / std::max(e.s[i + 1] - e.s[i], 1e-3f);
    const Vec3 a{e.p[i].x, e.p[i].y, e.p[i].z}, b{e.p[i + 1].x, e.p[i + 1].y, e.p[i + 1].z};
    const Vec3 along = level(b - a), right{-along.z, 0, along.x}, p = a + (b - a) * t;
    const float middle = std::min(pave * 0.5f, 1.7f), room = only ? std::min(e.hw * 0.35f, 1.6f) : (lane ? 0.15f : std::min(middle - 0.35f, 1.2f));
    const float side = (only ? std::min(e.hw * 0.45f, 3.0f) : (lane ? e.hw - 0.45f : e.hw + middle)) + clamp(off, -room, room);
    const Vec3 q = p + right * (left ? -side : side);
    out.place = {std::floor(net.x) + double(q.x), double(q.y), std::floor(net.z) + double(q.z)};
    out.along = along;
    out.room = only ? std::max(e.hw, 0.9f) : (lane ? 0.9f : pave);
    return true;
}

Walkers::Walker* Walkers::partnerOf(const Walker& w) {
    if (w.partner)
        for (Walker& o : m_all)
            if (o.number == w.partner) return &o;
    return nullptr;
}

Bystander* Walkers::find(uint32_t number) {
    for (Walker& w : m_all)
        if (w.number == number) return &w.body;
    return nullptr;
}

std::vector<DVec3> Walkers::onRoad() const {
    std::vector<DVec3> list;
    for (const Walker& w : m_all)
        if (w.crossing) list.push_back(w.body.feet());
    return list;
}

bool Walkers::enter(const Around& a, bool anywhere) {
    const RoadLanes& net = *a.net;
    // A road near the eye by chance, long ones and those that are only for people more often
    if (m_near.empty()) return false;
    const float dice = m_random.unit() * m_near.back().second;
    const int road = std::lower_bound(m_near.begin(), m_near.end(), dice, [](const std::pair<int, float>& q, float v) { return q.second < v; })->first;
    const gr::Edge& e = net.roads[size_t(road)].edge;
    if (e.len_ < 18 || !(e.fl & gr::F_URBAN || e.cls == gr::PEDES) || e.fl & (gr::F_BRIDGE | gr::F_TUNNEL | gr::F_ROUND) || e.cls <= gr::TRUNK) return false;
    const bool left = m_random.next() & 1;
    Walker w;
    w.road = road, w.left = left, w.back = m_random.next() & 1;
    w.s = m_random.range(kCorner, e.len_ - kCorner);
    w.off = m_random.range(-0.6f, 0.6f);
    Strip q;
    if (!strip(net, road, left, w.s, w.off, q)) return false;
    const double far = flat(q.place, a.eye);
    const bool seen = dot(level(Vec3(q.place - a.eye)), level(a.look)) > 0.35f;
    if (far > kFar - 6 || far < (anywhere ? 5.0 : (seen ? 58.0 : 20.0))) return false;
    if (!a.ground(q.place)) return false;
    // Not inside a house or a kiosk: the way from the road above parked cars must be free, and there must be room around
    const gr::Edge& r = e;
    const Vec3 right{-q.along.z, 0, q.along.x}, out = right * (left ? -1.0f : 1.0f);
    if (a.blocked(q.place + Vec3{0, 2.1f, 0} - out * (r.hw * 0.6f + q.room * 0.5f), out * (r.hw * 0.6f + q.room * 0.5f))) return false;
    for (int k = 0; k < 4; k++)
        if (a.blocked(q.place + Vec3{0, 0.9f, 0}, Vec3{std::sin(float(k) * kPi / 2), 0, std::cos(float(k) * kPi / 2)} * 0.42f)) return false;
    for (const Walker& o : m_all)
        if (flat(o.body.feet(), q.place) < 3) return false;
    auto person = [&] { // the one that is seen least often now
        const auto& list = everydayPeople(*m_data);
        std::vector<int> uses(list.size(), 0);
        for (const Walker& o : m_all)
            for (size_t i = 0; i < list.size(); i++) uses[i] += o.body.person() == list[i];
        int best = *std::min_element(uses.begin(), uses.end());
        size_t i = m_random.next() % list.size();
        while (uses[i] != best) i = (i + 1) % list.size();
        return list[i];
    };
    const bool pair = m_random.unit() < 0.30f && q.room > 1.7f, stands = m_random.unit() < (pair ? 0.5f : 0.16f);
    const float way = headingOf(q.along * (w.back ? -1.0f : 1.0f));
    auto make = [&](Walker& v, DVec3 at, float heading) {
        v.number = ++m_number;
        const int who = person();
        v.body.place(*m_data, m_data->person(who).name, at, heading, isWoman(*m_data, who) ? "idle_f" : "idle");
        v.body.dress(clothes(m_random.next()));
        v.pace = m_random.range(0.85f, 1.5f), v.tall = m_random.range(0.95f, 1.045f);
        v.body.pace(v.pace);
        v.stands = stands;
        v.wait = m_random.range(12, 45);
        v.said = m_random.range(1, 5);
    };
    if (stands && !pair) { // the back to the houses, looks at the street
        make(w, q.place, headingOf(out * -1.0f) + m_random.range(-0.5f, 0.5f));
        const float u = m_random.unit();
        w.phones = u < 0.25f, w.texts = !w.phones && u < 0.60f;
        w.body.phone(w.phones);
        if (w.texts) w.body.act(isWoman(*m_data, w.body.person()) ? "text_f" : "text");
        m_all.push_back(w);
        return true;
    }
    if (!pair) {
        make(w, q.place, way);
        w.phones = m_random.unit() < 0.16f;
        w.body.phone(w.phones);
        m_all.push_back(w);
        return true;
    }
    Walker v = w;
    const Vec3 beside = stands ? q.along * 0.95f : out * 0.72f;
    DVec3 other = q.place + beside;
    if (!a.ground(other) || a.blocked(q.place + Vec3{0, 0.9f, 0}, beside * 1.5f)) return false;
    make(w, q.place, stands ? headingOf(beside) : way);
    make(v, other, stands ? headingOf(beside * -1.0f) : way);
    v.pace = w.pace;
    v.body.pace(v.pace);
    v.leads = false;
    w.partner = v.number, v.partner = w.number;
    m_all.push_back(w), m_all.push_back(v);
    return true;
}

// The next points of the way
void Walkers::plan(Walker& w, const Around& a) {
    const RoadLanes& net = *a.net;
    Walker* mate = partnerOf(w);
    if (w.road < 0 || size_t(w.road) >= net.roads.size()) return;
    const gr::Edge& e = net.roads[size_t(w.road)].edge;
    const float step = 3.2f, next = w.s + (w.back ? -step : step);
    auto send = [&](DVec3 p, Vec3 along, float room) {
        w.body.lead(p);
        if (!mate) return;
        const Vec3 right{-along.z, 0, along.x};
        DVec3 q = p + right * ((w.left ? -1.0f : 1.0f) * (room > 1.7f ? 0.72f : 0.0f)) - level(Vec3(p - w.body.feet())) * (room > 1.7f ? 0.0f : 0.95f);
        if (!a.ground(q)) q = p;
        mate->body.lead(q);
        mate->road = w.road, mate->left = w.left, mate->back = w.back, mate->s = w.s;
    };
    w.crossing = false;
    if (mate) mate->crossing = false;
    if (next > kCorner && next < e.len_ - kCorner) {
        w.off = clamp(w.off + m_random.range(-0.18f, 0.18f), -0.8f, 0.8f);
        const DVec3 from = w.body.last();
        for (const float aside : {0.0f, 0.55f, -0.55f, 1.0f, -1.0f}) { // round trees, lamps and bins
            Strip q;
            if (!strip(net, w.road, w.left, next, w.off + aside, q)) break;
            if (!a.ground(q.place) || std::fabs(q.place.y - from.y) > 1.2) continue;
            if (a.blocked(from + Vec3{0, 0.75f, 0}, Vec3(q.place - from))) continue;
            w.off += aside * 0.7f, w.s = next;
            return send(q.place, q.along, q.room);
        }
        w.back = !w.back; // no way through
        w.wait = -0.5f;
        return;
    }
    // At the corner: round it, across the street when nobody comes, or back
    const uint32_t node = w.back ? e.a : e.b;
    const auto arms = net.ways.find(node);
    struct End {
        int road;
        bool left, back;
        float s;
        DVec3 place;
        Vec3 along;
        float room, weight;
        bool crosses;
    };
    std::vector<End> ends;
    const DVec3 from = w.body.last();
    if (arms != net.ways.end())
        for (const RoadLanes::Arm& arm : arms->second)
            for (const bool left : {false, true}) {
                const gr::Edge& o = net.roads[size_t(arm.road)].edge;
                if ((arm.road == w.road && left == w.left) || !(o.fl & gr::F_URBAN || o.cls == gr::PEDES) || o.cls <= gr::TRUNK || o.len_ < 14) continue;
                Strip q;
                const float s = arm.start ? kCorner : o.len_ - kCorner;
                if (!strip(net, arm.road, left, s, 0, q) || !a.ground(q.place)) continue;
                const float far = float(flat(q.place, from));
                if (far > 19 || std::fabs(q.place.y - from.y) > 1.5 || a.blocked(from + Vec3{0, 0.75f, 0}, Vec3(q.place - from))) continue;
                // Does the straight line touch a road? The middle of it tells
                bool crosses = false;
                for (const RoadLanes::Arm& b : arms->second) {
                    const gr::Edge& g = net.roads[size_t(b.road)].edge;
                    if (g.cls == gr::PEDES) continue;
                    const size_t n = g.p.size();
                    const auto &p0 = b.start ? g.p[0] : g.p[n - 1], &p1 = b.start ? g.p[1] : g.p[n - 2];
                    const DVec3 base{std::floor(net.x) + double(p0.x), 0, std::floor(net.z) + double(p0.z)};
                    const Vec3 d = level({p1.x - p0.x, 0, p1.z - p0.z});
                    for (const float t : {0.35f, 0.5f, 0.65f}) {
                        const Vec3 m = Vec3(from + Vec3(q.place - from) * t - base);
                        const float along = m.x * d.x + m.z * d.z, side = std::fabs(m.x * d.z - m.z * d.x);
                        crosses |= along > -1 && along < 25 && side < g.hw - 0.2f;
                    }
                }
                ends.push_back({arm.road, left, !arm.start, s, q.place, q.along, q.room, crosses ? 0.35f : 1.0f, crosses});
            }
    float sum = 0.12f;
    for (End& q : ends) {
        if (q.crosses) // is the street free?
            for (const auto& [place, velocity] : a.cars) {
                const DVec3 middle = from + Vec3(q.place - from) * 0.5f;
                const double d = flat(place, middle);
                if (d < 7 || (length(velocity) > 1.5f && d < 45 && dot(Vec3(middle - place), velocity) > 0)) q.weight = 0;
            }
        if (q.crosses && a.drives && flat(a.car, from) < 55 && length(a.carVelocity) > 1.5f) q.weight = 0;
        sum += q.weight;
    }
    float pick = m_random.unit() * sum;
    for (const End& q : ends)
        if ((pick -= q.weight) <= 0 && q.weight > 0) {
            w.road = q.road, w.left = q.left, w.back = q.back, w.s = q.s, w.off = 0;
            w.crossing = q.crosses;
            if (mate) mate->crossing = q.crosses;
            return send(q.place, q.along, q.room);
        }
    w.back = !w.back;
    w.wait = -m_random.range(0.5f, 3);
}

void Walkers::update(const Around& a, float dt) {
    if (a.jump) clear();
    m_quiet = std::max(m_quiet - dt, 0.0f);
    std::erase_if(m_all, [&](const Walker& w) { return flat(w.body.feet(), a.eye) > kFar + 8 || std::fabs(w.body.feet().y - a.eye.y) > 60; });
    if (!a.net || a.net->roads.empty()) return;
    if (a.net != m_net || a.net->roads.size() != m_netRoads || a.net->x != m_netX || flat(a.eye, m_nearEye) > 20) {
        m_net = a.net, m_netRoads = a.net->roads.size(), m_netX = a.net->x, m_nearEye = a.eye;
        m_near.clear();
        const float x = float(a.eye.x - std::floor(a.net->x)), z = float(a.eye.z - std::floor(a.net->z));
        float sum = 0;
        for (size_t r = 0; r < a.net->roads.size(); r++) {
            const gr::Edge& e = a.net->roads[r].edge;
            if (e.x0 > x + kFar || e.x1 < x - kFar || e.z0 > z + kFar || e.z1 < z - kFar) continue;
            float inside = 0; // metres of it that are near
            for (size_t i = 0; i + 1 < e.p.size(); i++)
                if (std::hypot((e.p[i].x + e.p[i + 1].x) * 0.5f - x, (e.p[i].z + e.p[i + 1].z) * 0.5f - z) < kFar + 20) inside += e.s[i + 1] - e.s[i];
            if (inside < 6) continue;
            m_near.push_back({int(r), sum += inside * (e.cls == gr::PEDES ? 1.8f : 1.0f)});
        }
    }
    const int want = int(a.many * 40);
    m_wait -= dt;
    if (int(m_all.size()) < want && (m_wait <= 0 || a.jump)) {
        m_wait = 0.12f;
        const bool first = m_all.empty();
        for (int i = 0; i < (first ? 1500 : 60) && int(m_all.size()) < want; i++)
            if (enter(a, first) && !first) break;
    }
    if (int(m_all.size()) > want + 2)
        for (size_t i = 0; i < m_all.size(); i++)
            if (flat(m_all[i].body.feet(), a.eye) > 40 && dot(Vec3(m_all[i].body.feet() - a.eye), a.look) < 0) {
                m_all.erase(m_all.begin() + ptrdiff_t(i));
                break;
            }
    const float fast = length(a.carVelocity);
    auto ground = [&](DVec3 p) { return a.ground(p) ? p.y : p.y; };
    for (size_t i = 0; i < m_all.size(); i++) {
        Walker& w = m_all[i];
        const DVec3 at = w.body.feet();
        const bool woman = isWoman(*m_data, w.body.person());
        w.fright = std::max(w.fright - dt, 0.0f), w.admire = std::max(w.admire - dt, 0.0f);
        if (w.wait < 0) w.wait = std::min(w.wait + dt, 0.0f);
        // The player's car: will it touch me in the next moments?
        const Vec3 d = Vec3(at - a.car), across{-a.carForward.z, 0, a.carForward.x};
        const float along = dot(d, a.carForward), side = dot(d, across);
        if (a.drives || fast > 1) {
            const float speed = dot(a.carVelocity, a.carForward), ahead = speed >= 0 ? along - a.carHalf : -along - a.carHalf;
            const bool path = std::fabs(side) < a.carWide + 0.75f && ahead > -2 * a.carHalf && ahead < std::max(fast * 1.35f, 1.0f) && fast > 1.8f && std::fabs(d.y) < 2.5f;
            if (path && w.fright <= 0) { // jumps to the side
                const float to = side < 0 ? -1.0f : 1.0f;
                DVec3 safe = at + across * (to * (a.carWide + 1.9f - std::fabs(side)));
                if (a.blocked(at + Vec3{0, 0.8f, 0}, Vec3(safe - at))) safe = at + across * (-to * (a.carWide + 1.9f + std::fabs(side)));
                a.ground(safe);
                w.body.phone(false), w.phones = w.texts = false; // drops it into the pocket
                w.body.go({safe}, headingOf(Vec3(a.car - safe)), woman ? "idle_f" : "idle");
                w.body.pace(4.6f);
                w.fright = 3.2f, w.crossing = false;
                w.body.feel(-0.8f);
                if (m_quiet <= 0) a.says(w.number, woman, Moment::Scared), m_quiet = 3.5f;
            }
            if (std::fabs(along) < a.carHalf + 0.25f && std::fabs(side) < a.carWide + 0.25f && std::fabs(d.y) < 1.6f) { // never under the car
                DVec3 beside = at + across * ((side < 0 ? -1.0f : 1.0f) * (a.carWide + 0.30f - std::fabs(side)));
                a.ground(beside);
                w.body.shove(beside);
            }
        }
        if (w.fright > 0 && w.fright < 0.2f && w.body.arrived()) { // goes on
            w.fright = 0;
            w.body.pace(w.pace), w.body.feel(0.12f);
            if (Walker* m = partnerOf(w)) m->partner = 0, w.partner = 0, m->leads = true, w.leads = true;
            w.stands = false;
        }
        // Where the eyes go
        const double toCar = flat(at, a.car), toFeet = a.drives ? 1e9 : flat(at, a.feet);
        const DVec3 face = a.feet + Vec3{0, 1.62f, 0}, bonnet = a.car + Vec3{0, 0.9f, 0};
        Walker* mate = partnerOf(w);
        const DVec3 other = mate ? mate->body.mouth() : DVec3{};
        const bool listens = mate && (mate->body.speaks() || w.body.speaks());
        w.body.listens(mate && mate->body.speaks());
        if (w.texts && w.fright <= 0 && toFeet > 1.8) w.body.watch(nullptr); // only sees the screen
        else if (toFeet < 4.5) w.body.watch(&face);
        else if (w.fright > 0 || (toCar < 11 && (a.fine || a.horn) && w.admire < 6)) w.body.watch(&bonnet);
        else if (mate && (listens || std::fmod(double(w.wait) + double(w.number), 7.0) < 3)) w.body.watch(&other);
        else w.body.watch(nullptr);
        if (w.phones && toFeet < 7 && m_quiet <= 0 && (w.said -= dt) < 0) w.said = m_random.range(10, 22), a.says(w.number, woman, Moment::Phone), m_quiet = 4;
        if (toFeet < 2.3 && !w.greeted && m_quiet <= 0 && !listens && !w.phones) { // the player comes past
            w.greeted = true;
            if (hash32(w.number * 71u) % 100 < 65) a.says(w.number, woman, Moment::Hello), m_quiet = 6;
        }
        if (toCar < 7.5 && a.drives && a.fine && fast < 9 && w.admire <= 0 && m_quiet <= 0) {
            w.admire = 40;
            if (hash32(w.number * 37u) % 100 < 45) a.says(w.number, woman, Moment::Admires), m_quiet = 14;
        }
        if (mate && w.leads && flat(at, a.feet) < 9 && !a.drives && !listens && (w.said -= dt) < 0) { // two who talk
            w.said = m_random.range(9, 18);
            a.says(w.number, woman, Moment::Chat), m_quiet = 5;
            mate->said = 5.0f;
        }
        if (mate && !w.leads && w.said > 0 && w.said < 20 && !listens && flat(at, a.feet) < 11 && (w.said -= dt) <= 0) a.says(w.number, woman, Moment::Answer), w.said = 99, m_quiet = 4, mate->body.gesture(hash32(w.number + uint32_t(m_number)) & 1 ? "laugh" : "nod");
        // The way
        if (w.stands) {
            w.wait -= dt;
            if (w.wait <= 0.05f && w.fright <= 0 && flat(at, a.feet) > 8) {
                w.stands = false, w.wait = 0;
                if (mate) mate->stands = false, mate->wait = 0;
            }
        } else if (w.leads && w.fright <= 0 && w.wait >= 0 && w.body.ways() < 2) plan(w, a);
        if (!w.leads && !mate) w.leads = true; // the other one is gone
        if (toFeet < 0.75) { // makes room
            const Vec3 away = level(Vec3(at - a.feet));
            DVec3 beside = at + away * float(0.75 - toFeet);
            if (!a.blocked(at + Vec3{0, 0.8f, 0}, away * 0.6f) && a.ground(beside)) w.body.shove(beside);
        }
        w.body.update(dt, ground);
    }
}

std::string Walkers::check(const Around& a) const {
    int inside = 0, sunk = 0, road = 0, walk = 0, stand = 0;
    for (const Walker& w : m_all) {
        DVec3 p = w.body.feet();
        const double y = p.y;
        if (a.ground(p) && std::fabs(p.y - y) > 0.12) sunk++;
        bool shut = true;
        for (int k = 0; k < 4; k++) shut = shut && a.blocked(w.body.feet() + Vec3{0, 0.9f, 0}, Vec3{std::sin(float(k) * kPi / 2), 0, std::cos(float(k) * kPi / 2)} * 0.5f);
        inside += shut, road += w.crossing;
        (w.stands ? stand : walk)++;
    }
    return format("walkers: %d, %d walk, %d stand, %d cross a street, %d not on the ground, %d inside something", int(m_all.size()), walk, stand, road, sunk, inside);
}

} // namespace gcs

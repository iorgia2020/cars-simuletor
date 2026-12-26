#include "navigation/NavigationSystem.h"

namespace gcs {

namespace {
constexpr uint32_t kNotForCars = (1u << gr::TRACK) | (1u << gr::PEDES) | (1u << gr::RUNWAY);
}

const std::vector<uint32_t>& roadGroups(const MapFile& map) {
    static const std::vector<uint32_t> groups = [&] {
        const gr::Core& c = map.core();
        std::vector<uint32_t> up(c.NN);
        for (uint32_t i = 0; i < c.NN; i++) up[i] = i;
        auto root = [&](uint32_t i) {
            while (up[i] != i) i = up[i] = up[up[i]];
            return i;
        };
        for (uint32_t e = 0; e < c.NE; e++)
            if (!(kNotForCars >> c.ecl[e] & 1)) up[root(c.ea[e])] = root(c.eb[e]);
        for (uint32_t i = 0; i < c.NN; i++) up[i] = root(i);
        return up;
    }();
    return groups;
}

Route findRoute(const MapFile& map, double x, double z, double targetX, double targetZ) {
    Route r;
    const gr::Core& c = map.core();
    float distance = 0, s0 = 0, s1 = 0, length = 0, time = 0;
    int e0 = c.nearest(x, z, 250, distance, s0, kNotForCars), e1 = c.nearest(targetX, targetZ, 900, distance, s1, kNotForCars);
    std::vector<int32_t> path;
    if (e0 < 0 || e1 < 0 || roadGroups(map)[c.ea[size_t(e0)]] != roadGroups(map)[c.ea[size_t(e1)]] || !c.route(uint32_t(e0), s0, uint32_t(e1), s1, path, length, time) || path.empty()) return r;
    std::string before;
    for (size_t i = 0; i < path.size(); i++) {
        if (path[i] >= 0x40000000) return Route(); // a ferry
        uint32_t e = uint32_t(std::abs(path[i])) - 1;
        bool forward = path[i] > 0;
        gr::Edge edge;
        int ox = int(c.nx[c.ea[e]] * 0.1), oz = int(c.nz[c.ea[e]] * 0.1);
        if (!c.edge(e, ox, oz, edge) || edge.p.size() < 2) continue;
        std::vector<Route::Point> p;
        for (const auto& q : edge.p) p.push_back({ox + double(q.x), oz + double(q.z)});
        std::vector<float> s(p.size(), 0);
        for (size_t k = 1; k < p.size(); k++) s[k] = s[k - 1] + float(std::hypot(p[k].x - p[k - 1].x, p[k].z - p[k - 1].z));
        // Only a part of the first and of the last road
        float from = 0, to = s.back();
        if (i == 0) (forward ? from : to) = clamp(s0, 0, s.back());
        if (i + 1 == path.size()) (forward ? to : from) = clamp(s1, 0, s.back());
        if (to < from) std::swap(from, to);
        auto at = [&](float v) {
            size_t k = 1;
            while (k + 1 < p.size() && s[k] < v) k++;
            float t = s[k] > s[k - 1] ? saturate((v - s[k - 1]) / (s[k] - s[k - 1])) : 0;
            return Route::Point{p[k - 1].x + (p[k].x - p[k - 1].x) * double(t), p[k - 1].z + (p[k].z - p[k - 1].z) * double(t)};
        };
        std::vector<Route::Point> part = {at(from)};
        for (size_t k = 0; k < p.size(); k++)
            if (s[k] > from + 0.5f && s[k] < to - 0.5f) part.push_back(p[k]);
        part.push_back(at(to));
        if (!forward) std::reverse(part.begin(), part.end());
        // A turn: the direction changes where other roads leave
        auto heading = [](Route::Point a, Route::Point b) { return std::atan2(float(b.x - a.x), float(a.z - b.z)); };
        std::string street = map.roadName(e);
        if (!r.points.empty() && part.size() > 1) {
            size_t n = r.points.size(), back = n - 1;
            float way = 0;
            while (back > 0 && way < 12) way += float(std::hypot(r.points[back].x - r.points[back - 1].x, r.points[back].z - r.points[back - 1].z)), back--;
            size_t ahead = 0;
            way = 0;
            while (ahead + 1 < part.size() && way < 12) way += float(std::hypot(part[ahead + 1].x - part[ahead].x, part[ahead + 1].z - part[ahead].z)), ahead++;
            uint32_t node = forward ? c.ea[e] : c.eb[e];
            int roads = 0;
            for (uint32_t k = c.adj0[node]; k < c.adj0[node + 1]; k++) roads += c.ecl[c.adj[k]] <= gr::SERVICE;
            float turn = wrapAngle(heading(part[0], part[ahead]) - heading(r.points[back], r.points[n - 1]));
            bool round = c.efl[e] & gr::F_ROUND, was = i > 0 && (c.efl[uint32_t(std::abs(path[i - 1])) - 1] & gr::F_ROUND);
            if (round && !was) r.turns.push_back({r.along.back(), turn, true, ""});
            else if (was && !round && !r.turns.empty() && r.turns.back().roundabout) r.turns.back().street = street;
            else if (!round && roads > 2 && (std::fabs(turn) > 0.55f || (std::fabs(turn) > 0.30f && street != before && !street.empty()))) r.turns.push_back({r.along.back(), turn, false, street});
        }
        before = street;
        for (const Route::Point& q : part) {
            float step = r.points.empty() ? 0 : float(std::hypot(q.x - r.points.back().x, q.z - r.points.back().z));
            if (!r.points.empty() && step < 0.3f) continue;
            r.along.push_back(r.along.empty() ? 0 : r.along.back() + step);
            r.points.push_back(q);
            r.limit.push_back(c.espd[e] ? c.espd[e] : 50);
            r.covered.push_back((c.efl[e] & (gr::F_BRIDGE | gr::F_TUNNEL | gr::F_LINK | gr::F_ROUND)) != 0);
        }
    }
    if (r.points.size() < 2) return Route();
    r.length = r.along.back();
    r.time = time;
    r.end = r.points.back();
    r.direction = std::atan2(float(r.points[1].x - r.points[0].x), float(r.points[0].z - r.points[1].z));
    r.found = true;
    return r;
}

void NavigationSystem::go(double x, double z, const std::string& name) {
    stop();
    m_active = m_wanted = true;
    m_x = x;
    m_z = z;
    m_name = name;
}
void NavigationSystem::take(std::shared_ptr<const Route> route, const std::string& name) {
    stop();
    m_active = true;
    m_route = std::move(route);
    m_x = m_route->end.x;
    m_z = m_route->end.z;
    m_name = name;
}
void NavigationSystem::stop() {
    m_active = m_failed = m_stay = m_wanted = false;
    m_route.reset();
    m_search.reset(); // a search that still runs writes into its own copy
    m_segment = 0;
    m_at = m_beside = m_lost = 0;
}

void NavigationSystem::search(DVec3 from) {
    auto s = std::make_shared<Search>();
    m_search = s;
    const MapFile* map = m_map;
    double tx = m_x, tz = m_z;
    m_jobs->add([s, map, from, tx, tz] {
        auto r = std::make_shared<Route>(findRoute(*map, from.x, from.z, tx, tz));
        std::lock_guard lock(s->mutex);
        s->result = r;
    });
}

const Turn* NavigationSystem::next() const {
    if (!m_route) return nullptr;
    for (const Turn& t : m_route->turns)
        if (t.at > m_at + 4) return &t;
    return nullptr;
}

void NavigationSystem::update(DVec3 car, float dt) {
    if (!m_active) return;
    if (m_wanted && !m_search) {
        m_wanted = false;
        search(car);
    }
    if (m_search) {
        std::shared_ptr<Route> r;
        {
            std::lock_guard lock(m_search->mutex);
            r = m_search->result;
        }
        if (r) {
            m_search.reset();
            if (r->found) {
                m_route = r;
                m_segment = 0;
                m_at = m_lost = 0;
            } else if (!m_route) {
                m_failed = true;
                m_active = false;
                return;
            }
        }
    }
    if (!m_route) return;
    // The nearest place of the line, not far from the last one
    const Route& r = *m_route;
    float best = 1e9f, at = m_at;
    size_t segment = m_segment;
    for (int pass = 0; pass < 2; pass++) {
        size_t from = pass ? 0 : (m_segment > 6 ? m_segment - 6 : 0);
        for (size_t i = from; i + 1 < r.points.size(); i++) {
            if (!pass && r.along[i] > m_at + 260) break;
            double ax = r.points[i].x, az = r.points[i].z, dx = r.points[i + 1].x - ax, dz = r.points[i + 1].z - az, l = dx * dx + dz * dz;
            double t = l > 0 ? std::clamp(((car.x - ax) * dx + (car.z - az) * dz) / l, 0.0, 1.0) : 0;
            float d = float(std::hypot(ax + dx * t - car.x, az + dz * t - car.z));
            if (d < best) best = d, segment = i, at = r.along[i] + float(t) * (r.along[i + 1] - r.along[i]);
        }
        if (best < 60 || m_stay) break; // else somewhere else on the line: the car was put on another road
    }
    m_beside = best;
    if (best < 60) {
        m_segment = segment;
        m_at = at;
        m_lost = 0;
    } else {
        m_lost += dt;
        if (m_lost > 2.5f && !m_stay && !m_search) {
            m_lost = -6;
            search(car);
        }
    }
}

} // namespace gcs

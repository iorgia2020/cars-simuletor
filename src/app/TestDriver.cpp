#include "app/TestDriver.h"
#include "core/Log.h"
#include "traffic/RoadLanes.h"

namespace gcs {

bool TestDriver::start(const WorldManager& map, const VehicleSystem& car, float limit, float bend, float kilometres) {
    m_points.clear();
    m_at = 0;
    m_worst = m_sum = 0;
    const gr::Core& c = const_cast<WorldManager&>(map).map().core();
    DVec3 p = car.pose().position;
    Vec3 f = rotate(car.pose().rotation, {0, 0, -1});
    float distance = 0, along = 0;
    int e = c.nearest(p.x, p.z, 60, distance, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY) | (1 << gr::SERVICE));
    if (e < 0) return false;
    std::vector<Raw> raw;
    uint32_t edge = uint32_t(e);
    int from = -1;
    double length = 0;
    int ox = int(p.x), oz = int(p.z);
    for (int step = 0; step < 4000 && length < double(kilometres) * 1000; step++) {
        gr::Edge g;
        if (!c.edge(edge, ox, oz, g) || g.p.size() < 2) break;
        bool backwards;
        if (from < 0) { // first road: the direction of the car decides
            size_t near = 0;
            float best = 1e18f;
            for (size_t i = 0; i + 1 < g.p.size(); i++) {
                float mx = (g.p[i].x + g.p[i + 1].x) * 0.5f - float(p.x - ox), mz = (g.p[i].z + g.p[i + 1].z) * 0.5f - float(p.z - oz);
                if (mx * mx + mz * mz < best) best = mx * mx + mz * mz, near = i;
            }
            backwards = (g.p[near + 1].x - g.p[near].x) * f.x + (g.p[near + 1].z - g.p[near].z) * f.z < 0;
        } else {
            backwards = int(c.eb[edge]) == from;
        }
        float lane = g.fl & gr::F_ONEWAY ? g.hw * 0.25f : std::min(g.hw * 0.5f, 2.2f);
        size_t n = g.p.size();
        for (size_t i = 0; i < n; i++) {
            const gr::V3& q = g.p[backwards ? n - 1 - i : i];
            Raw r{ox + double(q.x), oz + double(q.z), lane};
            if (!raw.empty()) {
                double dx = r.x - raw.back().x, dz = r.z - raw.back().z, l = std::sqrt(dx * dx + dz * dz);
                if (l < 0.3) continue;
                length += l;
            }
            raw.push_back(r);
        }
        uint32_t node = backwards ? c.ea[edge] : c.eb[edge];
        if (raw.size() < 2) break;
        double ax = raw.back().x - raw[raw.size() - 2].x, az = raw.back().z - raw[raw.size() - 2].z, al = std::sqrt(ax * ax + az * az);
        // The road that goes straight on, if possible the same one
        float best = 1.4f;
        int next = -1;
        for (uint32_t k = c.adj0[node]; k < c.adj0[node + 1]; k++) {
            uint32_t q = c.adj[k];
            if (q == edge || c.ecl[q] >= gr::SERVICE) continue;
            bool fromB = c.eb[q] == node;
            if (fromB && (c.efl[q] & gr::F_ONEWAY)) continue;
            gr::Edge h;
            if (!c.edge(q, ox, oz, h) || h.p.size() < 2) continue;
            const gr::V3 &u = fromB ? h.p[h.p.size() - 1] : h.p[0], &v = fromB ? h.p[h.p.size() - 2] : h.p[1];
            double bx = v.x - u.x, bz = v.z - u.z, bl = std::sqrt(bx * bx + bz * bz);
            float turn = float(std::acos(std::clamp((ax * bx + az * bz) / (al * bl + 1e-9), -1.0, 1.0)));
            float cost = turn + 0.12f * std::fabs(float(c.ecl[q]) - float(c.ecl[edge])) + (c.ename[q] != c.ename[edge] ? 0.10f : 0);
            if (cost < best) best = cost, next = int(q);
        }
        if (next < 0) break;
        from = int(node);
        edge = uint32_t(next);
    }
    return prepare(raw, p, limit, bend);
}

bool TestDriver::start(const gr::Core& map, const Route& route, const VehicleSystem& car, float limit, float bend) {
    m_points.clear();
    m_at = 0;
    m_worst = m_sum = 0;
    std::vector<Raw> raw;
    for (size_t i = 0; i < route.points.size(); i++) {
        const Route::Point &q = route.points[i], &a = route.points[i ? i - 1 : 0], &b = route.points[i ? i : 1];
        float distance = 0, along = 0, lane = 1.8f;
        int e = map.nearest(q.x, q.z, 12, distance, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY));
        gr::Edge g;
        if (e >= 0 && map.edge(uint32_t(e), int(q.x), int(q.z), g)) {
            size_t k = 0;
            float best = 1e9f;
            for (size_t j = 0; j + 1 < g.p.size(); j++) {
                float mx = (g.p[j].x + g.p[j + 1].x) * 0.5f - float(q.x - int(q.x)), mz = (g.p[j].z + g.p[j + 1].z) * 0.5f - float(q.z - int(q.z));
                if (mx * mx + mz * mz < best) best = mx * mx + mz * mz, k = j;
            }
            lane = rightLane(g, double(g.p[k + 1].x - g.p[k].x) * (b.x - a.x) + double(g.p[k + 1].z - g.p[k].z) * (b.z - a.z) < 0);
        }
        raw.push_back({q.x, q.z, lane, i < route.limit.size() ? float(route.limit[i]) / 3.6f : 1e3f});
    }
    return prepare(raw, car.pose().position, limit, bend);
}

bool TestDriver::prepare(const std::vector<Raw>& raw, DVec3 p, float limit, float bend) {
    if (raw.size() < 3) return false;

    // Every 2 m, in the right lane, corners of the drawing rounded off
    std::vector<Point> line;
    double rest = 0;
    float lane = raw[0].offset;
    for (size_t i = 0; i + 1 < raw.size(); i++) {
        double dx = raw[i + 1].x - raw[i].x, dz = raw[i + 1].z - raw[i].z, l = std::sqrt(dx * dx + dz * dz);
        for (double t = rest; t < l; t += 2) {
            lane = lerp(lane, raw[i].offset, 0.05f);
            line.push_back({raw[i].x + dx * t / l, raw[i].z + dz * t / l, lane, raw[i].cap});
        }
        rest = std::fmod(rest - l, 2.0);
        if (rest < 0) rest += 2;
    }
    auto smooth = [&](int rounds) {
        for (int r = 0; r < rounds; r++)
            for (size_t i = 1; i + 1 < line.size(); i++) {
                line[i].x += (line[i - 1].x + line[i + 1].x - 2 * line[i].x) * 0.3;
                line[i].z += (line[i - 1].z + line[i + 1].z - 2 * line[i].z) * 0.3;
            }
    };
    smooth(12);
    std::vector<Point> shifted = line;
    for (size_t i = 0; i < line.size(); i++) {
        const Point &a = line[i ? i - 1 : 0], &b = line[std::min(i + 1, line.size() - 1)];
        double dx = b.x - a.x, dz = b.z - a.z, l = std::sqrt(dx * dx + dz * dz) + 1e-9;
        shifted[i].x -= dz / l * double(line[i].speed);
        shifted[i].z += dx / l * double(line[i].speed);
    }
    line = shifted;
    smooth(10);
    // Speed: what the bends allow, braking early enough
    for (size_t i = 0; i < line.size(); i++) {
        size_t a = i > 5 ? i - 5 : 0, b = std::min(i + 5, line.size() - 1);
        double x1 = line[i].x - line[a].x, z1 = line[i].z - line[a].z, x2 = line[b].x - line[i].x, z2 = line[b].z - line[i].z;
        double turn = std::fabs(std::atan2(x1 * z2 - z1 * x2, x1 * x2 + z1 * z2)), way = std::max((b - a) * 1.0, 1.0);
        line[i].speed = std::min(std::min(limit / 3.6f, line[i].cap), float(std::sqrt(double(bend) * way / std::max(turn, 1e-4))));
    }
    if (!line.empty()) line.back().speed = 0;
    for (size_t i = line.size() - 1; i-- > 0;) line[i].speed = std::min(line[i].speed, std::sqrt(sqr(line[i + 1].speed) + 2 * 0.62f * bend * 2.0f));
    m_points = line;
    // Begin where the car is
    double best = 1e18;
    for (size_t i = 0; i < m_points.size(); i++) {
        double dx = m_points[i].x - p.x, dz = m_points[i].z - p.z;
        if (dx * dx + dz * dz < best) best = dx * dx + dz * dz, m_at = i;
        if (i > 400 && best < 100) break;
    }
    log::info("test driver: %.2f km of road, starts %.1f m from the line", double(m_points.size()) * 0.002, std::sqrt(best));
    return true;
}

DriverInput TestDriver::drive(const VehicleSystem& car, float dt) {
    DriverInput d;
    if (m_points.empty()) return d;
    const VehiclePhysics& p = car.physics();
    DVec3 q = p.position();
    auto away = [&](size_t i) { return std::sqrt((m_points[i].x - q.x) * (m_points[i].x - q.x) + (m_points[i].z - q.z) * (m_points[i].z - q.z)); };
    while (m_at + 1 < m_points.size() && away(m_at + 1) < away(m_at)) m_at++;
    m_worst = std::max(m_worst, float(away(m_at)));
    float v = std::max(p.speed(), 0.0f), ahead = 4.5f + v * 0.42f;
    size_t aim = std::min(m_at + size_t(ahead / 2) + 1, m_points.size() - 1);
    Vec3 to{float(m_points[aim].x - q.x), 0, float(m_points[aim].z - q.z)};
    Vec3 local = rotate(conjugate(p.rotation()), to);
    float l2 = local.x * local.x + local.z * local.z, base = p.data().wheelbase;
    float curve = 2 * local.x / std::max(l2, 1.0f);
    float steer = std::atan(base * curve) * (1 + sqr(v / 27)); // a little more at speed: the tyres need slip
    d.wheel = true;
    d.digital = false;
    d.wheelRange = p.data().steeringLock;
    d.steer = clamp(steer * p.data().steeringRatio / d.wheelRange, -1, 1);
    size_t soon = std::min(m_at + size_t(v * 0.25f / 2), m_points.size() - 1);
    float wish = std::min(m_points[m_at].speed, m_points[soon].speed), error = wish - v;
    m_sum = clamp(m_sum + error * dt * 0.1f, -0.1f, 0.3f);
    float push = error * 0.22f + m_sum;
    d.throttle = clamp(push, 0, 1);
    d.brake = error < -0.4f ? clamp(-error * 0.13f, 0, 0.8f) : 0;
    if (m_at + 3 >= m_points.size()) d.throttle = 0, d.brake = v > 0.5f ? 0.5f : 0.2f; // the end: stop and stay
    // Something is in the way: a few metres back, then on
    m_stuck = std::fabs(p.speed()) < 0.3f && d.throttle > 0.3f ? m_stuck + dt : 0;
    if (m_stuck > 2.5f) m_back = 3.2f, m_stuck = 0;
    if (m_back > 0) {
        m_back -= dt;
        d.throttle = 0;
        d.brake = m_back > 0.4f ? 0.55f : 0;
        d.steer = -0.25f * d.steer;
    }
    return d;
}

} // namespace gcs

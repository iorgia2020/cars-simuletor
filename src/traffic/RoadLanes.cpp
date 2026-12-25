#include "traffic/RoadLanes.h"

namespace gcs {

namespace {
Vec3 vec(gr::V3 v) { return {v.x, v.y, v.z}; }
Vec3 flat(Vec3 v) { return normalize(Vec3{v.x, 0, v.z}); }

float limitOf(const gr::Core& map, const gr::Edge& e) { // m/s
    static const float typical[8] = {120, 90, 70, 60, 50, 45, 38, 20};
    float v = typical[std::min<int>(e.cls, 7)];
    if (e.fl & gr::F_URBAN && e.cls >= gr::PRIMARY) v = std::min(v, 50.0f);
    if (e.id < map.NE && map.espd[e.id]) v = map.espd[e.id];
    if (e.fl & gr::F_LINK) v = std::min(v, 50.0f);
    if (e.fl & gr::F_ROUND) v = std::min(v, 32.0f);
    if (e.fl & gr::F_TOLL) v = std::min(v, 28.0f);
    if (e.hw < 2.4f) v = std::min(v, 35.0f);
    return v / 3.6f;
}

// Middle of every lane in metres to the right of the middle of the road, seen in the direction of travel; the right lane first.
// The same arithmetic as the lane marks in RoadSurface.cpp and the islands in Tolls.cpp
std::vector<float> lanesOf(const gr::Edge& e, bool back, float& width) {
    const float hw = e.hw;
    const bool one = e.fl & gr::F_ONEWAY;
    if (one && bool(e.fl & gr::F_REVERSE) != back) return {};
    std::vector<float> out;
    if (e.fl & gr::F_TOLL) {
        const float island = 1.6f;
        const int lanes = std::max(1, int(std::floor((2 * hw - 0.4f + island) / (3.1f + island))));
        width = (2 * hw - float(lanes - 1) * island) / float(lanes);
        for (int i = lanes - 1; i >= 0; i--) {
            float o = -hw + width * 0.5f + float(i) * (width + island); // the island to the left of a lane decides about its direction
            if (one || i * 2 >= lanes) out.push_back(o);
        }
        return out;
    }
    int parked = gr::parking(e);
    if (back) parked = (parked & 1 ? 2 : 0) | (parked & 2 ? 1 : 0);
    const float left = -hw + (parked & 2 ? 2.0f : 0.15f), right = hw - (parked & 1 ? 2.0f : 0.15f);
    if (one) {
        if (e.cls == gr::MOTORWAY && !(e.fl & gr::F_LINK) && hw >= 4.5f) {
            int n = std::max(1, int(std::floor((2 * hw - 1.4f) / 3.75f)));
            if (2 * hw - 0.8f - float(n) * 3.75f < 1.2f && n > 2) n--;
            width = 3.75f;
            for (int k = n - 1; k >= 0; k--) out.push_back(-hw + 0.8f + 3.75f * (float(k) + 0.5f));
            return out;
        }
        int n = std::max(1, int(std::floor((2 * hw - 0.4f) / 3.1f)));
        if (parked) n = std::max(1, int(std::floor((right - left) / 2.7f)));
        const float a = parked ? left : -hw, b = parked ? right : hw;
        width = (b - a) / float(n);
        for (int k = n - 1; k >= 0; k--) out.push_back(a + (b - a) * (float(k) + 0.5f) / float(n));
        return out;
    }
    if (hw > 6.2f && !(parked & 1)) {
        width = hw * 0.5f;
        return {hw * 0.74f, hw * 0.25f};
    }
    const float middle = (left + right) * 0.5f, edge = e.cls <= gr::TRUNK ? hw - 1.0f : right; // parked cars push the traffic over
    width = clamp(edge - middle, 1.6f, 3.6f);
    return {(middle + edge) * 0.5f};
}
} // namespace

float rightLane(const gr::Edge& road, bool back) {
    float width = 0;
    std::vector<float> lanes = lanesOf(road, back, width);
    return lanes.empty() ? 0 : lanes.front();
}

LanePlace Lane::at(float s) const {
    LanePlace p;
    if (points.size() < 2) return p;
    size_t i = size_t(std::upper_bound(along.begin(), along.end(), s) - along.begin());
    i = std::clamp<size_t>(i, 1, points.size() - 1) - 1;
    Vec3 a = points[i], b = points[i + 1];
    float l = std::max(along[i + 1] - along[i], 1e-3f), t = (s - along[i]) / l; // beyond the ends straight on
    Vec3 q = a + (b - a) * t;
    p.position = {x + double(q.x), double(q.y), z + double(q.z)};
    p.forward = normalize(b - a);
    return p;
}

void Lane::finish() {
    along.assign(points.size(), 0);
    for (size_t i = 1; i < points.size(); i++) along[i] = along[i - 1] + std::max(gcs::length(points[i] - points[i - 1]), 1e-3f);
    length = along.back();
    speed.assign(points.size(), limit);
    for (size_t i = 1; i + 1 < points.size(); i++) {
        Vec3 a = flat(points[i] - points[i - 1]), b = flat(points[i + 1] - points[i]);
        float turn = std::fabs(std::atan2(a.x * b.z - a.z * b.x, a.x * b.x + a.z * b.z)), way = std::max((along[i + 1] - along[i - 1]) * 0.5f, 1.5f);
        if (turn > 0.004f) speed[i] = std::min(speed[i], std::max(std::sqrt(2.4f * way / turn), 3.2f));
    }
}

std::shared_ptr<RoadLanes> RoadLanes::load(const gr::Core& map, double x, double z, float radius) {
    auto net = std::make_shared<RoadLanes>();
    net->x = x, net->z = z, net->radius = radius;
    const int ox = int(std::floor(x)), oz = int(std::floor(z));
    std::vector<gr::Edge> edges;
    map.edges_in(ox, oz, -radius, -radius, radius, radius, edges);
    for (gr::Edge& e : edges) {
        if (e.cls > gr::LIVING || e.fl & (gr::F_PRIVATE | gr::F_DRIVE | gr::F_UNPAVED) || e.hw < 1.5f || e.p.size() < 2 || e.len_ < 0.5f) continue;
        net->numbers[e.id] = int(net->roads.size());
        net->arms[e.a].push_back({int(net->roads.size()), true});
        net->arms[e.b].push_back({int(net->roads.size()), false});
        net->roads.push_back({std::move(e), {}});
    }
    auto leaving = [&](Arm arm) { // direction of a road away from the junction
        const gr::Edge& e = net->roads[size_t(arm.road)].edge;
        const float want = std::min(8.0f, e.len_ * 0.5f);
        size_t n = e.p.size(), i = 1;
        if (arm.start) {
            while (i + 1 < n && e.s[i] < want) i++;
            return flat(vec(e.p[i]) - vec(e.p[0]));
        }
        while (i + 1 < n && e.s[n - 1] - e.s[n - 1 - i] < want) i++;
        return flat(vec(e.p[n - 1 - i]) - vec(e.p[n - 1]));
    };
    auto cut = [&](int road, bool start) { // how far before the junction a lane ends
        const gr::Edge& e = net->roads[size_t(road)].edge;
        const std::vector<Arm>& all = net->arms[start ? e.a : e.b];
        if (all.size() < 2) return 0.0f;
        Vec3 own = leaving({road, start});
        float most = 2.5f;
        for (const Arm& arm : all) {
            if (arm.road == road) continue;
            Vec3 d = leaving(arm);
            float c = dot(own, d), s = std::sqrt(std::max(1 - c * c, 0.0f));
            if (c < -0.86f) continue; // straight on
            most = std::max(most, (net->roads[size_t(arm.road)].edge.hw + e.hw * std::fabs(c)) / std::max(s, 0.45f));
        }
        return std::min({most, 15.0f, e.len_ * 0.42f});
    };
    for (size_t r = 0; r < net->roads.size(); r++) {
        Road& road = net->roads[r];
        const gr::Edge& e = road.edge;
        const float first = cut(int(r), true), last = e.len_ - cut(int(r), false), limit = limitOf(map, e);
        // Points of the middle line: every bend, and at least every 8 m
        std::vector<float> stations{first};
        for (size_t i = 0; i < e.p.size(); i++) {
            float s = std::min(e.s[i], last);
            if (s < first + 0.4f) continue;
            float from = stations.back();
            int n = std::max(1, int(std::ceil((s - from) / 8)));
            if (s - from < 0.4f) continue;
            for (int k = 1; k <= n; k++) stations.push_back(from + (s - from) * float(k) / float(n));
        }
        if (stations.size() < 2) stations.push_back(std::max(last, first + 0.3f));
        std::vector<Vec3> middle, side;
        size_t i = 0;
        for (float s : stations) {
            while (i + 2 < e.p.size() && e.s[i + 1] < s) i++;
            float t = (s - e.s[i]) / std::max(e.s[i + 1] - e.s[i], 1e-3f);
            middle.push_back(vec(e.p[i]) + (vec(e.p[i + 1]) - vec(e.p[i])) * t);
        }
        for (size_t k = 0; k < middle.size(); k++) {
            Vec3 d = flat(middle[std::min(k + 1, middle.size() - 1)] - middle[k ? k - 1 : 0]);
            side.push_back({-d.z, 0, d.x});
        }
        for (int back = 0; back < 2; back++) {
            float width = 3;
            std::vector<float> offsets = lanesOf(e, back != 0, width);
            for (size_t k = 0; k < offsets.size(); k++) {
                auto l = std::make_shared<Lane>();
                l->edge = e.id;
                l->from = back ? e.b : e.a;
                l->to = back ? e.a : e.b;
                l->back = back != 0;
                l->number = int(k);
                l->count = int(offsets.size());
                l->roadClass = e.cls;
                l->flags = e.fl;
                l->width = width;
                l->limit = limit;
                l->x = ox, l->z = oz;
                for (size_t q = 0; q < middle.size(); q++) {
                    size_t w = back ? middle.size() - 1 - q : q;
                    l->points.push_back(middle[w] + side[w] * (back ? -offsets[k] : offsets[k]));
                }
                l->finish();
                l->stop = l->length;
                road.lanes[back].push_back(l);
            }
        }
    }
    return net;
}

std::vector<RoadLanes::Exit> RoadLanes::exits(const Lane& lane) const {
    std::vector<Exit> out;
    auto at = arms.find(lane.to);
    if (at == arms.end() || lane.points.size() < 2) return out;
    static const float busy[8] = {40, 22, 16, 11, 7, 2.5f, 1.6f, 0.2f};
    Vec3 in = flat(lane.points.back() - lane.points[lane.points.size() - 2]);
    for (const Arm& arm : at->second) {
        const Road& r = roads[size_t(arm.road)];
        if (r.edge.id == lane.edge) continue;
        const auto& way = r.lanes[arm.start ? 0 : 1];
        if (way.empty()) continue;
        const Lane& next = *way[0];
        Vec3 d = flat(next.points[std::min<size_t>(1, next.points.size() - 1)] - next.points[0]);
        float angle = std::atan2(in.x * d.z - in.z * d.x, dot(in, d));
        if (std::fabs(angle) > 2.6f) continue;
        float w = busy[std::min<int>(r.edge.cls, 7)] * float(way.size());
        if (std::fabs(angle) < 0.6f) w *= 2.6f;
        if (r.edge.fl & gr::F_LINK && !(lane.flags & gr::F_LINK)) w *= 0.12f;
        if (r.edge.hw < 2.2f && !(r.edge.fl & gr::F_ONEWAY)) w *= 0.05f; // two cars cannot pass each other there
        auto end = arms.find(next.to);
        if (end != arms.end() && end->second.size() < 2 && double(r.edge.len_) < 150) w *= 0.02f; // dead end
        out.push_back({&r, !arm.start, angle, w});
    }
    return out;
}

LanePointer RoadLanes::turn(const Lane& a, const Lane& b) {
    auto l = std::make_shared<Lane>();
    l->edge = b.edge;
    l->from = l->to = a.to;
    l->turning = true;
    l->roadClass = a.roadClass;
    l->flags = a.flags & b.flags;
    l->width = std::min(a.width, b.width);
    l->limit = std::min(a.limit, b.limit);
    l->x = a.x, l->z = a.z;
    Vec3 p = a.points.back(), q = b.points.front() + Vec3{float(b.x - a.x), 0, float(b.z - a.z)};
    Vec3 u = normalize(p - a.points[a.points.size() - 2]), v = normalize(b.points[1] - b.points[0]);
    float way = gcs::length(q - p), angle = std::atan2(u.x * v.z - u.z * v.x, u.x * v.x + u.z * v.z), half = std::fabs(angle) * 0.5f;
    l->angle = angle;
    float reach = half > 0.05f && half < 1.4f ? way * (4.0f / 3.0f) * std::tan(half * 0.5f) / (2 * std::sin(half)) : way / 3; // like an arc
    int n = std::clamp(int(way / 1.3f), 2, 16);
    if (way < 0.05f) q = p + u * 0.05f;
    Vec3 c = p + u * reach, d = q - v * reach;
    for (int i = 0; i <= n; i++) {
        float t = float(i) / float(n), s = 1 - t;
        l->points.push_back(p * (s * s * s) + c * (3 * s * s * t) + d * (3 * s * t * t) + q * (t * t * t));
    }
    l->finish();
    return l;
}

bool RoadLanes::cross(const Lane& a, const Lane& b, float fromB) {
    Vec3 move{float(b.x - a.x), 0, float(b.z - a.z)};
    for (size_t i = 0; i < b.points.size(); i++) {
        if (b.along[i] < fromB) continue;
        Vec3 q = b.points[i] + move;
        for (const Vec3& p : a.points) {
            float dx = p.x - q.x, dz = p.z - q.z;
            if (dx * dx + dz * dz < 2.3f * 2.3f && std::fabs(p.y - q.y) < 3) return true;
        }
    }
    return false;
}

} // namespace gcs

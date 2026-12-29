#include "traffic/RoadLanes.h"
#include "world/RoadSystem.h"
#include <numeric>

namespace gcs {

void RoadSystem::init(Device& device, GraphicsPipeline& pipelines, MapFile& map) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_map = &map;
    PipelineDesc d;
    d.vs = "world_vs";
    d.ps = "road_ps";
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    m_road = pipelines.graphics("road", d);
    d.ps = "mark_ps";
    m_mark = pipelines.graphics("road marks", d);
    d.ps = "envroad_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.twoSided = true;
    m_roadEnvironment = pipelines.graphics("road in reflections", d);
}

void RoadSystem::beginDrawing(Pass pass, Layer layer) {
    m_pipelines->use(pass == Pass::Environment ? m_roadEnvironment : (layer == Layer::Mark ? m_mark : m_road));
}

void RoadSystem::draw(GeometryPool& pool, const WorldCell& c, Layer layer, Vec3 offset) {
    const MeshRange& r = c.mesh[int(layer)];
    if (!r) return;
    DrawPush p;
    p.offset = offset;
    p.flags = c.level <= 1 ? 1 : 0;
    p.bias = c.level < 2 ? 0.0f : 0.004f; // far roads lie on coarse ground
    if (layer == Layer::Mark) p.bias += 0.0012f;
    m_device->push(&p, sizeof p);
    pool.draw(r);
}

RoadPoint RoadSystem::nearest(double x, double z, float radius) const {
    RoadPoint r;
    float distance = 0, along = 0;
    int e = m_map->core().nearest(x, z, radius, distance, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY) | (1 << gr::SERVICE));
    if (e < 0) return r;
    gr::Edge edge;
    int ox = int(std::floor(x)), oz = int(std::floor(z));
    if (!m_map->core().edge(uint32_t(e), ox, oz, edge) || edge.p.size() < 2) return r;
    float best = 1e18f;
    for (size_t i = 0; i + 1 < edge.p.size(); i++) {
        Vec3 a{edge.p[i].x, edge.p[i].y, edge.p[i].z}, b{edge.p[i + 1].x, edge.p[i + 1].y, edge.p[i + 1].z};
        Vec3 d = b - a, q{float(x - ox) - a.x, 0, float(z - oz) - a.z};
        float l = d.x * d.x + d.z * d.z, t = l > 0 ? saturate((q.x * d.x + q.z * d.z) / l) : 0;
        Vec3 p = a + d * t;
        float m = sqr(p.x - float(x - ox)) + sqr(p.z - float(z - oz));
        if (m < best) {
            best = m;
            r.x = ox + double(p.x);
            r.height = p.y;
            r.z = oz + double(p.z);
            r.direction = normalize(Vec3{d.x, 0, d.z});
        }
    }
    r.found = true;
    r.edge = uint32_t(e);
    r.distance = std::sqrt(best);
    r.halfWidth = edge.hw;
    const bool against = (edge.fl & gr::F_ONEWAY) && (edge.fl & gr::F_REVERSE);
    r.lane = rightLane(edge, against);
    r.laneBack = against || (edge.fl & gr::F_ONEWAY) ? r.lane : rightLane(edge, true);
    r.oneWay = edge.fl & gr::F_ONEWAY;
    if (r.oneWay && edge.fl & gr::F_REVERSE) r.direction = -r.direction; // the way the traffic goes
    r.tunnel = edge.fl & gr::F_TUNNEL;
    r.bridge = edge.fl & gr::F_BRIDGE;
    r.name = m_map->roadName(uint32_t(e));
    return r;
}

NetworkReport RoadSystem::validate() const {
    const gr::Core& c = m_map->core();
    NetworkReport r;
    r.junctions = c.NN;
    r.roads = c.NE;
    std::vector<uint32_t> group(c.NN);
    std::iota(group.begin(), group.end(), 0u);
    auto find = [&](uint32_t n) {
        while (group[n] != n) n = group[n] = group[group[n]];
        return n;
    };
    for (uint32_t e = 0; e < c.NE; e++) {
        if (c.ea[e] >= c.NN || c.eb[e] >= c.NN) {
            r.brokenLinks++;
            continue;
        }
        r.kilometres += double(c.elen[e]) / 1000;
        group[find(c.ea[e])] = find(c.eb[e]);
        // A road must not be shorter than the straight line between its two ends
        double dx = (c.nx[c.ea[e]] - c.nx[c.eb[e]]) * 0.1, dz = (c.nz[c.ea[e]] - c.nz[c.eb[e]]) * 0.1;
        if (std::sqrt(dx * dx + dz * dz) > double(c.elen[e]) * 1.02 + 1.5) r.brokenLinks++;
    }
    std::vector<double> length(c.NN, 0);
    for (uint32_t e = 0; e < c.NE; e++)
        if (c.ea[e] < c.NN) length[find(c.ea[e])] += double(c.elen[e]) / 1000;
    for (uint32_t n = 0; n < c.NN; n++) {
        uint32_t degree = c.adj0[n + 1] - c.adj0[n];
        if (degree == 1) r.deadEnds++;
        if (degree > 2) r.crossings++;
        if (group[n] == n && length[n] > 0) r.groups++;
        r.connectedKilometres = std::max(r.connectedKilometres, length[n]);
    }
    return r;
}

} // namespace gcs

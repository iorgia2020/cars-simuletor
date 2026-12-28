#include "world/Places.h"
#include "core/Files.h"
#include "core/Log.h"
#include "render/Renderer.h"
#include "world/TerrainSystem.h"

namespace gcs {

void Places::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, MapFile& map) {
    m_device = &device, m_pipelines = &pipelines, m_map = &map;
    Bytes list;
    if (files::read(files::data("map/venues.bin"), list)) map.core().set_venues(list);
    if (Bytes rocks; files::read(files::data("map/rocks.bin"), rocks)) map.core().set_rocks(rocks);
    std::erase_if(map.core().venues, [&](const gr::Venue& v) { return !map.covers(v.x, v.z); }); // an edition with a part of Greece
    map.core().venueSquares.clear();
    for (size_t i = 0; i < map.core().venues.size(); i++) map.core().venueSquares.emplace(gr::Core::venueKey(map.core().venues[i].x, map.core().venues[i].z), int(i));
    if (map.core().venues.empty()) log::warn("no dealers and workshops: map/venues.bin is missing");
    if (files::read(files::data("map/stations.bin"), list) && list.size() >= 8 && !memcmp(list.data(), "GCPS", 4)) {
        uint32_t n;
        memcpy(&n, list.data() + 4, 4);
        m_stations.resize(std::min(size_t(n), (list.size() - 8) / sizeof(Station)));
        memcpy(m_stations.data(), list.data() + 8, m_stations.size() * sizeof(Station));
        std::erase_if(m_stations, [&](const Station& s) { return !map.covers(double(s.x), double(s.z)); });
    }
    m_sign = assets.texture("places_a");
    m_murals = assets.texture("murals_a");
    for (int k = 0; k < 2; k++) {
        Kind& q = m_kinds[k];
        q.source = std::make_unique<Model>(AssetManager::model(k ? "places/workshop" : "places/dealer"));
        q.lo = {1e9f, 1e9f, 1e9f}, q.hi = q.lo * -1.0f;
        for (const ModelPart& p : q.source->parts) {
            if (p.name[0] == '@') q.marks[p.name.substr(1)] = {p.lo, p.extra[0]};
            else if (p.name[0] == '#') q.blocks.push_back({p.lo, p.hi});
            else q.lo = minv(q.lo, p.lo), q.hi = maxv(q.hi, p.hi);
        }
    }
    m_toolSource = std::make_unique<Model>(AssetManager::model("places/nozzle"));
    m_thingSource = std::make_unique<Model>(AssetManager::model("places/things"));
    PipelineDesc d;
    d.vs = "place_vs", d.ps = "place_ps";
    d.targets = Renderer::surfaceFormats();
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    d.twoSided = true;
    m_solid[int(Pass::Main)] = pipelines.graphics("dealers and workshops", d);
    d.ps = "envplace_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_solid[int(Pass::Environment)] = pipelines.graphics("dealers and workshops in reflections", d);
    d.ps = "placeglass_ps";
    d.blend = Blend::Filter;
    d.depth = DepthMode::Read;
    m_glass = pipelines.graphics("glass of dealers and workshops", d);
    d.blend = Blend::Opaque;
    d.depth = DepthMode::Write;
    d.vs = "placeshadow_vs", d.ps = nullptr;
    d.targets.clear();
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    m_solid[int(Pass::Shadow)] = pipelines.graphics("dealers and workshops, shadow", d);
}

void Places::upload(GeometryPool& geometry) {
    for (Kind& k : m_kinds) {
        if (!k.source) continue;
        const Model& m = *k.source;
        for (const ModelPart& p : m.parts) {
            if (!p.indexCount) continue;
            Mesh& to = p.name.starts_with("lift") ? k.lift : k.body;
            (p.name.ends_with("_glass") ? to.glass : to.solid) = geometry.add(&m.vertices[p.firstVertex], p.vertexCount, &m.indices[p.firstIndex], p.indexCount);
        }
        k.source.reset();
    }
    if (m_toolSource) {
        const Model& m = *m_toolSource;
        for (const ModelPart& p : m.parts)
            if (p.indexCount) (p.name == "lift" ? m_hose : m_nozzle) = geometry.add(&m.vertices[p.firstVertex], p.vertexCount, &m.indices[p.firstIndex], p.indexCount);
        m_toolSource.reset();
    }
    if (m_thingSource) {
        const Model& m = *m_thingSource;
        static const char* const names[size_t(Thing::Count)] = {"coin", "camera", "gate_speed", "gate_drift", "bar", "bar_left", "bar_right"};
        for (const ModelPart& p : m.parts)
            for (size_t k = 0; k < std::size(names); k++)
                if (p.name == names[k]) m_thing[k] = geometry.add(&m.vertices[p.firstVertex], p.vertexCount, &m.indices[p.firstIndex], p.indexCount);
        m_thingSource.reset();
    }
}

Vec3 Places::local(const gr::Venue& v, DVec3 p) const {
    const float s = std::sin(v.yaw), c = std::cos(v.yaw), x = float(p.x - v.x), z = float(p.z - v.z);
    return {x * c - z * s, float(p.y - double(v.y)), x * s + z * c};
}

DVec3 Places::world(const gr::Venue& v, Vec3 q) const {
    const float s = std::sin(v.yaw), c = std::cos(v.yaw);
    return {v.x + double(q.x * c + q.z * s), double(v.y + q.y), v.z + double(q.z * c - q.x * s)};
}

VenueSpot Places::spot(const gr::Venue& v, const char* name) const {
    const auto& marks = kind(v).marks;
    auto it = marks.find(name);
    if (it == marks.end()) fatal(format("no place called %s in the building", name));
    return {world(v, it->second.first), wrapAngle(kPi - v.yaw - it->second.second)};
}

void Places::addSolids(const WorldCell& cell, std::vector<Vec3>& out) const {
    if (cell.level != 0) return;
    static const int faces[6][4] = {{0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    std::vector<const gr::Venue*> list;
    m_map->core().venues_near(cell.x + cell.size * 0.5, cell.z + cell.size * 0.5, cell.size * 0.5f, list);
    for (const gr::Venue* v : list) {
        if (std::floor(v->x / cell.size) != std::floor(cell.x / cell.size + 0.5) || std::floor(v->z / cell.size) != std::floor(cell.z / cell.size + 0.5)) continue; // it belongs to one square
        for (const auto& [lo, hi] : kind(*v).blocks) {
            Vec3 c[8];
            for (int i = 0; i < 8; i++) {
                const DVec3 p = world(*v, {i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z});
                c[i] = {float(p.x - cell.x), float(p.y), float(p.z - cell.z)};
            }
            for (const auto& f : faces)
                for (int k : {0, 1, 2, 0, 2, 3}) out.push_back(c[f[k]]);
        }
    }
}

void Places::update(DVec3 centre, float dt) {
    m_near.clear();
    m_map->core().venues_near(centre.x, centre.z, 1100, m_near);
    std::sort(m_near.begin(), m_near.end(), [&](const gr::Venue* a, const gr::Venue* b) { return std::hypot(a->x - centre.x, a->z - centre.z) < std::hypot(b->x - centre.x, b->z - centre.z); });
    m_before = m_height;
    const float step = 0.22f * dt;
    m_height += clamp(m_wanted - m_height, -step, step);
}

void Places::each(DVec3 origin, const Frustum& frustum, bool glass, GeometryPool& geometry) const {
    for (const gr::Venue* v : m_near) {
        const Kind& k = kind(*v);
        const Vec3 at = DVec3{v->x, double(v->y), v->z} - origin;
        if (!frustum.sphere(at + Vec3{0, 3, 0}, 26)) continue;
        Push p;
        p.offset = at;
        p.sine = std::sin(v->yaw), p.cosine = std::cos(v->yaw);
        p.sign = m_sign->srv, p.spare[0] = m_murals->srv;
        for (const Mesh* m : {&k.body, &k.lift}) {
            const MeshRange& r = glass ? m->glass : m->solid;
            if (!r) continue;
            if (m == &k.lift && v == m_liftOf) p.lift = m_height, p.liftBefore = m_before;
            m_device->push(&p, sizeof p);
            geometry.draw(r);
        }
    }
}

void Places::draw(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry) const {
    if (m_near.empty() && m_tools.empty() && (things.empty() || pass == Pass::Environment)) return;
    m_pipelines->use(m_solid[int(pass)]);
    const Frustum frustum = Frustum::from(view.viewProj);
    each(origin, frustum, false, geometry);
    for (const Shown& t : things) {
        const MeshRange& mesh = m_thing[size_t(t.thing)];
        const Vec3 at = t.place - origin;
        if (pass == Pass::Environment || !mesh || !frustum.sphere(at + Vec3{0, 2, 0}, 3)) continue;
        Push p;
        p.offset = at;
        p.sign = m_sign->srv, p.spare[0] = m_murals->srv;
        p.mode = 3;
        p.turn = {t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w};
        p.lamps = t.light;
        p.sine = t.step.x, p.liftBefore = t.step.y, p.cosine = t.step.z;
        m_device->push(&p, sizeof p);
        geometry.draw(mesh);
    }
    for (const Tool& t : m_tools) {
        Push p;
        p.offset = t.place - origin;
        p.sign = m_sign->srv, p.spare[0] = m_murals->srv;
        p.mode = t.hose ? 2 : 1;
        p.turn = t.turn;
        m_device->push(&p, sizeof p);
        geometry.draw(t.hose ? m_hose : m_nozzle);
    }
}

void Places::drawGlass(DVec3 origin, GeometryPool& geometry) const {
    if (m_near.empty()) return;
    geometry.bind();
    m_pipelines->use(m_glass);
    Frustum all;
    for (Vec4& p : all.plane) p = {0, 0, 0, 1};
    each(origin, all, true, geometry);
}

void Places::nozzle(DVec3 place, Quat q, DVec3 pump) {
    const DVec3 end = place + rotate(q, {0, 0.02f, 0.10f});
    const Vec3 way = end - pump;
    const float far = length(way), slack = std::sqrt(std::max(sqr(5.2f) - far * far, 0.04f)) * 0.42f; // the hose is long enough for the other side of the car
    m_tools = {{place, {q.x, q.y, q.z, q.w}, false}, {pump, Vec4(way, std::min(slack, 0.92f)), true}};
}

const gr::Venue* Places::nearest(VenueKind kind, DVec3 from) const {
    const gr::Venue* best = nullptr;
    double least = 1e18;
    for (const gr::Venue& v : m_map->core().venues) {
        const double d = (v.x - from.x) * (v.x - from.x) + (v.z - from.z) * (v.z - from.z);
        if (v.kind == int(kind) && d < least) least = d, best = &v;
    }
    return best;
}

bool Places::nearestFuel(DVec3 from, DVec3& at) const {
    double best = 1e18;
    for (const Station& s : m_stations) {
        const double d = (s.x - from.x) * (s.x - from.x) + (s.z - from.z) * (s.z - from.z);
        if (d < best) best = d, at = {double(s.x), double(s.y), double(s.z)};
    }
    return best < 1e17;
}

const gr::Venue* Places::inside(DVec3 p, float margin) const {
    for (const gr::Venue* v : m_near) {
        const Vec3 q = local(*v, p);
        if (std::fabs(q.x) < v->half() - 0.4f + margin && std::fabs(q.z) < v->deep() * 0.5f + margin && q.y > -1.5f && q.y < 5.4f) return v;
    }
    return nullptr;
}

const gr::Venue* Places::on(DVec3 p) const {
    for (const gr::Venue* v : m_near)
        if (v->distance(p.x, p.z, 1.5f) < 0) return v;
    return nullptr;
}

void Places::collectLamps(DVec3 centre, DVec3 origin, std::vector<Lamp>& out) const { // for cars and people; the building has its light stored
    for (const gr::Venue* v : m_near) {
        if (std::hypot(v->x - centre.x, v->z - centre.z) > 90) continue;
        const int nx = v->kind == 1 ? 4 : 3;
        for (int i = 0; i < nx; i++)
            for (int j = 0; j < 2; j++) {
                Lamp l;
                l.position = world(*v, {(float(i) + 0.5f) / float(nx) * v->half() * 1.9f - v->half() * 0.95f, 4.15f, j ? 3.4f : -3.2f}) - origin;
                l.range = 8.5f;
                l.colour = Vec3{1.0f, 0.93f, 0.84f} * 9.0f;
                l.cone = 0.10f;
                l.softness = 0.70f;
                out.push_back(l);
            }
    }
}

void Places::room(DVec3 centre, DVec3 origin, Vec4& room, Vec4& axis) const {
    room = axis = {};
    if (m_near.empty()) return;
    const gr::Venue* v = m_near[0];
    if (std::hypot(v->x - centre.x, v->z - centre.z) > 200) return;
    const Vec3 at = DVec3{v->x, double(v->y), v->z} - origin;
    room = Vec4(at, v->half() - 0.5f);
    axis = {std::sin(v->yaw), std::cos(v->yaw), v->deep() * 0.5f, v->kind == 1 ? 0.55f : 0.32f};
}

} // namespace gcs

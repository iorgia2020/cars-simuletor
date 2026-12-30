#include "world/WorldManager.h"
#include "core/Log.h"
#include "render/OcclusionMap.h"
#include <cstring>
#include <map>

namespace gcs {

namespace {
constexpr int kChunk = 64;

void convert(const gr::Mesh& m, MeshData& out, bool faceUp) { // faceUp: painted lines, always seen from above
    size_t n = m.nv();
    if (m.i.empty() || !n) return;
    out.vertices.resize(n);
    out.lo = {1e9f, 1e9f, 1e9f};
    out.hi = {-1e9f, -1e9f, -1e9f};
    for (size_t i = 0; i < n; i++) {
        Vertex& v = out.vertices[i];
        memcpy(v.position, &m.v[i * 3], 12);
        float turn = faceUp && m.n[i * 3 + 1] < 0 ? -1.0f : 1.0f;
        packNormal(m.n[i * 3] * turn, m.n[i * 3 + 1] * turn, m.n[i * 3 + 2] * turn, v.normal);
        memcpy(v.colour, &m.c[i * 4], 4);
        memcpy(v.uv0, &m.uv[i * 2], 8);
        memcpy(v.uv1, &m.uv2[i * 2], 8);
        Vec3 p{v.position[0], v.position[1], v.position[2]};
        out.lo = minv(out.lo, p);
        out.hi = maxv(out.hi, p);
    }
    out.indices.resize(m.i.size());
    for (size_t i = 0; i + 2 < m.i.size(); i += 3) { // the map builder turns its triangles the other way round
        out.indices[i] = uint32_t(m.i[i]);
        out.indices[i + 1] = uint32_t(m.i[i + 2]);
        out.indices[i + 2] = uint32_t(m.i[i + 1]);
        if (!faceUp) continue;
        const float *a = out.vertices[out.indices[i]].position, *b = out.vertices[out.indices[i + 1]].position, *c = out.vertices[out.indices[i + 2]].position;
        if ((b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]) < 0) std::swap(out.indices[i + 1], out.indices[i + 2]);
    }
}
} // namespace

void WorldManager::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, Jobs& jobs, MapFile& map) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_jobs = &jobs;
    m_map = &map;
    m_geometry.init(device);
    m_instances.init(device, 1 << 20);
    m_materials.init(device, assets);
    m_terrain.init(device, pipelines, map);
    m_roads.init(device, pipelines, map);
    m_water.init(device, pipelines, assets);
    m_plants.init(device, pipelines, assets);
    m_grass.init(device, pipelines);
    m_buildings.init(device, pipelines);
    m_props.init(device, pipelines, assets);
    m_places.init(device, pipelines, assets, map);
    m_landmarks.init(device, pipelines, jobs, map);
    setViewDistance(1);
}

void WorldManager::destroy() {
    m_landmarks.close();
    m_exhibition.reset();
    m_shown.clear();
    m_waiting.clear();
    m_done.clear();
    m_slots.clear();
    m_terrain.destroy();
    m_plants.destroy();
    m_grass.destroy();
    m_props.destroy();
    m_geometry.destroy();
    m_instances.destroy();
}

void WorldManager::setViewDistance(float v) {
    v = clamp(v, 0.3f, 2.0f);
    const float reach[kDetailLevels] = {0, 280 + 90 * v, 700 + 350 * v, 2200 + 1100 * v, 11000 + 5000 * v};
    std::copy(std::begin(reach), std::end(reach), m_reach);
    m_viewDistance = 50000 + 50000 * v;
}

float WorldManager::distance(int level, int column, int row) const {
    double s = kCellSize[level];
    double a = std::max({column * s - m_centre.x, m_centre.x - (column + 1) * s, 0.0}), b = std::max({row * s - m_centre.z, m_centre.z - (row + 1) * s, 0.0});
    return float(std::sqrt(a * a + b * b));
}

// True when this square, or finer squares in its place, can be drawn. Coarse squares stay until all the finer ones are there.
bool WorldManager::cover(int level, int column, int row) {
    float d = distance(level, column, row);
    if (level > 0 && d < m_reach[level]) {
        int k = kCellSize[level] / kCellSize[level - 1];
        bool all = true;
        for (int a = 0; a < k; a++)
            for (int b = 0; b < k; b++)
                if (!cover(level - 1, column * k + a, row * k + b)) all = false;
        m_covered[key(level, column, row)] = all;
        if (all) { // this square stays in memory all the same: it takes the place of the finer ones as soon as the player drives away from them
            auto own = m_slots.find(key(level, column, row));
            if (own != m_slots.end()) own->second.seen = m_turn;
            else m_wishes.push_back({d / float(kCellSize[level]) + 6.0f, level, column, row});
            return true;
        }
    }
    m_wanted++;
    auto it = m_slots.find(key(level, column, row));
    if (it == m_slots.end()) {
        m_wishes.push_back({d / float(kCellSize[level]) + (level > 2 ? 0.0f : 0.3f), level, column, row});
        return false;
    }
    it->second.seen = m_turn;
    if (it->second.state != 2) return false;
    m_ready++;
    return true;
}

// Share of a square that can be drawn, by itself or by finer ones
float WorldManager::share(int level, int column, int row) const {
    auto covered = m_covered.find(key(level, column, row));
    if (covered != m_covered.end() && covered->second) return 1;
    auto it = m_slots.find(key(level, column, row));
    if (it != m_slots.end() && it->second.state == 2) return 1;
    return level > 0 ? finer(level, column, row) : 0;
}
float WorldManager::finer(int level, int column, int row) const {
    const int k = kCellSize[level] / kCellSize[level - 1];
    float sum = 0;
    for (int a = 0; a < k; a++)
        for (int b = 0; b < k; b++) sum += share(level - 1, column * k + a, row * k + b);
    return sum / float(k * k);
}

void WorldManager::show(int level, int column, int row) {
    auto covered = m_covered.find(key(level, column, row));
    // one small square that is still being made must not turn the whole land around it into bare hills
    if (covered != m_covered.end() && (covered->second || (level > 1 && (distance(level, column, row) <= 0 ? m_fineHere : finer(level, column, row) > 0.7f)))) {
        int k = kCellSize[level] / kCellSize[level - 1];
        for (int a = 0; a < k; a++)
            for (int b = 0; b < k; b++) show(level - 1, column * k + a, row * k + b);
        return;
    }
    auto it = m_slots.find(key(level, column, row));
    if (it != m_slots.end() && it->second.state == 2) {
        it->second.seen = m_turn;
        m_shown.push_back(it->second.cell);
    } else if (level > 0) { // still being made: the smaller squares that are there already are better than a hole
        int k = kCellSize[level] / kCellSize[level - 1];
        for (int a = 0; a < k; a++)
            for (int b = 0; b < k; b++) show(level - 1, column * k + a, row * k + b);
    }
}

void WorldManager::request(int level, int column, int row) {
    auto cell = std::make_shared<WorldCell>();
    cell->level = level;
    cell->column = column;
    cell->row = row;
    cell->size = float(kCellSize[level]);
    cell->x = double(column) * kCellSize[level];
    cell->z = double(row) * kCellSize[level];
    m_slots[key(level, column, row)] = {cell, 1, m_turn};
    m_running++;
    m_jobs->add([this, cell] {
        build(*cell);
        std::lock_guard lock(m_doneMutex);
        m_done.push_back(cell);
    });
}

void WorldManager::build(WorldCell& cell) {
    std::shared_ptr<gr::Cell> built = m_map->core().build(cell.level, cell.column, cell.row, 7);
    gr::Cell2& c = *static_cast<gr::Cell2*>(built.get());
    const gr::Mesh* source[] = {&c.ground, &c.road, &c.mark, &c.wall, &c.roof, &c.detail, &c.rail, &c.water};
    for (int l = 0; l <= int(Layer::Water); l++) convert(*source[l], cell.data[l], l == int(Layer::Mark));
    if (!c.labs.empty()) buildSigns(c, m_props.font(), [this](uint32_t n) { return m_map->text(n); }, cell.data[int(Layer::Sign)], cell.data[int(Layer::Letter)]);

    for (auto& kind : c.inst) {
        const std::vector<float>& t = kind.second.t;
        uint32_t n = uint32_t(t.size() / 16);
        if (!n) continue;
        // Neighbours next to each other in memory: every chunk covers a small area
        std::map<int, std::vector<std::pair<uint32_t, uint32_t>>> orders; // by variant
        float scale = 1023.0f / cell.size;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t x = uint32_t(clamp(t[i * 16 + 3] * scale, 0, 1023)), z = uint32_t(clamp(t[i * 16 + 11] * scale, 0, 1023)), m = 0;
            for (uint32_t b = 0; b < 10; b++) m |= ((x >> b) & 1) << (b * 2) | ((z >> b) & 1) << (b * 2 + 1);
            orders[PropSystem::isProp(kind.first) ? m_props.variant(kind.first, &t[i * 16]) : m_plants.variant(kind.first, t[i * 16 + 12])].push_back({m, i});
        }
        for (auto& [variant, order] : orders) {
            std::sort(order.begin(), order.end());
            InstanceGroup g;
            g.kind = kind.first;
            g.variant = variant;
            g.count = uint32_t(order.size());
            g.data.resize(order.size() * 16);
            for (uint32_t i = 0; i < g.count; i++) memcpy(&g.data[i * 16], &t[order[i].second * 16], 64);
            for (uint32_t first = 0; first < g.count; first += kChunk) {
                InstanceChunk q;
                q.first = first;
                q.count = std::min<uint32_t>(kChunk, g.count - first);
                Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
                for (uint32_t i = first; i < first + q.count; i++) {
                    Vec3 p{g.data[i * 16 + 3], g.data[i * 16 + 7], g.data[i * 16 + 11]};
                    lo = minv(lo, p);
                    hi = maxv(hi, p);
                }
                q.centre = (lo + hi) * 0.5f;
                q.radius = length(hi - lo) * 0.5f; // of the places; the size of the objects is added when they are drawn
                g.chunks.push_back(q);
            }
            cell.groups.push_back(std::move(g));
        }
    }
    if (cell.level == 0) {
        cell.lamps = c.lights;
        cell.windows = c.glow;
        GroundMesh ground, structure;
        for (Layer l : {Layer::Ground, Layer::Road}) {
            const MeshData& d = cell.data[int(l)];
            uint32_t first = uint32_t(ground.points.size());
            for (const Vertex& v : d.vertices) ground.points.push_back({v.position[0], v.position[1], v.position[2]});
            for (uint32_t i : d.indices) ground.indices.push_back(first + i);
        }
        for (size_t i = 0; i + 8 < c.col.size(); i += 9)
            for (size_t k = 0; k < 9; k += 3) {
                structure.indices.push_back(uint32_t(structure.points.size()));
                structure.points.push_back({c.col[i + k], c.col[i + k + 1], c.col[i + k + 2]});
            }
        std::vector<Vec3> solids;
        for (const InstanceGroup& g : cell.groups) m_props.addSolids(g, solids);
        m_places.addSolids(cell, solids);
        m_landmarks.addSolids(cell, solids);
        for (Vec3 p : solids) {
            structure.indices.push_back(uint32_t(structure.points.size()));
            structure.points.push_back(p);
        }
        if (!ground.indices.empty()) cell.landShape = PhysicsWorld::makeShape(ground);
        if (!structure.indices.empty()) cell.structureShape = PhysicsWorld::makeShape(structure);
        cell.land.resize(32 * 32);
        gr::Terrain kinds(&m_map->core(), c.ox - 8, c.oz - 8, c.ox + c.size + 8, c.oz + c.size + 8);
        for (int j = 0; j < 32; j++)
            for (int i = 0; i < 32; i++) cell.land[size_t(j) * 32 + size_t(i)] = uint8_t(kinds.cls(c.ox + i * 8 + 4, c.oz + j * 8 + 4));
        for (gr::Mesh* m : {&c.ground, &c.road, &c.mark, &c.deck, &c.wall, &c.roof, &c.detail, &c.rail, &c.water}) *m = gr::Mesh();
        c.inst.clear();
        cell.source = std::static_pointer_cast<gr::Cell2>(built);
    }

    // The picture of the ground is shared by the squares inside of it
    int size = kCellSize[cell.level];
    Key k = cell.level <= 2 ? key(5, int(std::floor(double(cell.column) * size / gr::T)), int(std::floor(double(cell.row) * size / gr::T)))
                            : key(cell.level, cell.column, cell.row);
    {
        std::lock_guard lock(m_pictureMutex);
        cell.picture = m_pictures[k].lock();
    }
    if (!cell.picture) {
        auto fresh = m_terrain.makePicture(cell.level, cell.column, cell.row);
        std::lock_guard lock(m_pictureMutex);
        cell.picture = m_pictures[k].lock(); // another thread may have been faster
        if (!cell.picture) m_pictures[k] = cell.picture = fresh;
    }
}

bool WorldManager::upload(WorldCell& cell) {
    if (cell.picture) m_terrain.upload(*cell.picture);
    for (int l = 0; l < kLayers; l++) {
        MeshData& d = cell.data[l];
        cell.mesh[l] = m_geometry.add(d.vertices.data(), uint32_t(d.vertices.size()), d.indices.data(), uint32_t(d.indices.size()));
        cell.lo[l] = d.lo;
        cell.hi[l] = d.hi;
        d = MeshData();
    }
    for (InstanceGroup& g : cell.groups) {
        g.first = m_instances.add(g.data.data(), g.count);
        if (cell.level > 1) g.data = {}; // far away the level of detail is chosen per chunk
    }
    return true;
}

void WorldManager::remove(WorldCell& cell) {
    for (MeshRange& r : cell.mesh) m_geometry.remove(r);
    for (InstanceGroup& g : cell.groups) m_instances.remove(g.first, g.count);
    if (cell.picture && cell.picture.use_count() == 1) m_terrain.release(*cell.picture);
    cell.picture.reset();
}

void WorldManager::update(DVec3 centre, Vec3 velocity, uint64_t budget) {
    m_centre = centre + velocity * 1.2f; // where the player will be soon
    m_turn++;
    m_wishes.clear();
    m_covered.clear();
    m_wanted = m_ready = 0;
    const int top = kDetailLevels - 1;
    int r = int(std::ceil(m_viewDistance / kCellSize[top])), a = int(std::floor(m_centre.x / kCellSize[top])), b = int(std::floor(m_centre.z / kCellSize[top]));
    for (int i = -r; i <= r; i++)
        for (int j = -r; j <= r; j++)
            if (distance(top, a + i, b + j) < m_viewDistance) cover(top, a + i, b + j);
    { // the fine land under the player goes before everything else
        const auto ready = [&](int l) {
            auto it = m_slots.find(key(l, int(std::floor(m_centre.x / kCellSize[l])), int(std::floor(m_centre.z / kCellSize[l]))));
            return it != m_slots.end() && it->second.state == 2;
        };
        m_fineHere = ready(0) || ready(1);
    }
    m_shown.clear();
    for (int i = -r; i <= r; i++)
        for (int j = -r; j <= r; j++)
            if (distance(top, a + i, b + j) < m_viewDistance) show(top, a + i, b + j);
    if (m_onlyExhibits) m_shown.clear();
    if (m_exhibition) {
        for (InstanceGroup& g : m_exhibition->groups)
            if (g.first == kNone) g.first = m_instances.add(g.data.data(), g.count);
        m_shown.push_back(m_exhibition);
    }

    std::sort(m_wishes.begin(), m_wishes.end(), [](const Wish& p, const Wish& q) { return p.priority < q.priority; });
    for (const Wish& w : m_wishes) {
        if (m_running >= m_jobs->threads() + 2) break;
        request(w.level, w.column, w.row);
    }

    {
        std::lock_guard lock(m_doneMutex);
        m_running -= int(m_done.size());
        for (auto& c : m_done) m_waiting.push_back(std::move(c));
        m_done.clear();
    }
    std::sort(m_waiting.begin(), m_waiting.end(), [&](const auto& p, const auto& q) {
        return distance(p->level, p->column, p->row) / p->size < distance(q->level, q->column, q->row) / q->size;
    });
    uint64_t start = m_device->uploadedThisFrame();
    size_t done = 0;
    while (done < m_waiting.size() && m_device->uploadedThisFrame() - start < budget) {
        WorldCell& c = *m_waiting[done++];
        auto it = m_slots.find(key(c.level, c.column, c.row));
        if (it == m_slots.end()) continue;
        upload(c);
        it->second.state = 2;
    }
    m_waiting.erase(m_waiting.begin(), m_waiting.begin() + std::ptrdiff_t(done));

    for (auto it = m_slots.begin(); it != m_slots.end();) {
        if (it->second.state == 2 && it->second.seen < m_turn - 90) {
            remove(*it->second.cell);
            it = m_slots.erase(it);
        } else {
            ++it;
        }
    }
    { // is the fine land there where the player is?
        const DVec3 there = m_centre;
        m_centre = centre;
        const bool fine = std::any_of(m_shown.begin(), m_shown.end(), [&](const auto& c) { return c->level < 2 && distance(c->level, c->column, c->row) <= 0; });
        m_centre = there;
        if (!fine) {
            m_bare++;
        }
    }
    m_statistics.squares = int(m_slots.size());
    m_statistics.waiting = int(m_wishes.size() + m_waiting.size()) + m_running;
}

void WorldManager::beginFrame() {
    m_geometry.beginFrame();
    m_instances.beginFrame();
    m_plants.beginFrame(m_geometry);
    m_props.beginFrame(m_geometry);
    m_places.upload(m_geometry);
    if (!m_onlyExhibits) m_landmarks.update(m_centre, m_geometry);
    int squares = m_statistics.squares, waiting = m_statistics.waiting;
    m_statistics = {};
    m_statistics.squares = squares;
    m_statistics.waiting = waiting;
}

void WorldManager::draw(Pass pass, const ViewConstants& view, DVec3 origin, const OcclusionMap* hidden) {
    Frustum frustum = Frustum::from(view.viewProj);
    std::vector<SquareInView> items;
    for (auto& c : m_shown) {
        if (pass == Pass::Shadow && c->level > 1) continue;
        Vec3 o = DVec3{c->x, 0, c->z} - origin;
        Vec3 near{clamp(view.eye.x, o.x, o.x + c->size), view.eye.y, clamp(view.eye.z, o.z, o.z + c->size)};
        items.push_back({c.get(), o, length(near - view.eye)});
    }
    std::sort(items.begin(), items.end(), [](const SquareInView& p, const SquareInView& q) { return p.distance < q.distance; }); // near ones first hide the rest

    auto shown = [&](uint32_t layer) { return !(m_hiddenLayers >> layer & 1); };
    auto each = [&](Layer layer, auto&& f) {
        if (!shown(uint32_t(layer))) return;
        for (const SquareInView& i : items) {
            int l = int(layer);
            if (!i.cell->mesh[l]) continue;
            Vec3 lo = i.cell->lo[l] + i.offset, hi = i.cell->hi[l] + i.offset;
            if (!frustum.box(lo, hi)) continue;
            if (hidden && hidden->hides(lo, hi)) {
                m_statistics.hiddenSquares++;
                continue;
            }
            f(i);
            m_statistics.drawCalls++;
            m_statistics.triangles += i.cell->mesh[l].indices / 3;
        }
    };
    m_geometry.bind();
    if (pass == Pass::Main) m_materials.bind();
    m_terrain.beginDrawing(pass);
    each(Layer::Ground, [&](const SquareInView& i) { m_terrain.draw(m_geometry, *i.cell, i.offset); });
    for (Layer l : {Layer::Wall, Layer::Roof, Layer::Detail, Layer::Rail}) {
        if (pass == Pass::Shadow && l == Layer::Rail && view.lodScale > 0.09f) continue; // thinner than a pixel of the shadow map
        m_buildings.beginDrawing(pass, l);
        each(l, [&](const SquareInView& i) { m_buildings.draw(m_geometry, *i.cell, l, i.offset); });
    }
    if (pass != Pass::Shadow || view.lodScale < 0.2f) m_places.draw(pass, view, origin, m_geometry);
    if (!m_onlyExhibits) m_landmarks.draw(pass, view, origin, m_geometry, hidden, m_statistics.drawCalls, m_statistics.triangles);
    if (shown(kProps)) {
        m_props.draw(pass, view, items, m_geometry, m_instances, hidden, m_statistics);
        m_props.drawMoving(pass, view, origin, m_geometry, m_instances, hidden, m_statistics);
    }
    if (pass != Pass::Shadow || view.lodScale < 0.09f) {
        m_props.beginSigns(pass, Layer::Sign);
        each(Layer::Sign, [&](const SquareInView& i) { m_props.drawSigns(m_geometry, *i.cell, Layer::Sign, i.offset); });
    }
    if (pass == Pass::Shadow) {
        if (shown(kPlants)) m_plants.draw(pass, view, items, m_geometry, m_instances, hidden, m_statistics);
        return;
    }
    if (shown(kFarHouses)) m_buildings.drawFar(pass, view, items, m_instances, hidden, m_statistics);
    m_geometry.bind();
    m_roads.beginDrawing(pass, Layer::Road);
    each(Layer::Road, [&](const SquareInView& i) { m_roads.draw(m_geometry, *i.cell, Layer::Road, i.offset); });
    if (pass == Pass::Main) {
        m_roads.beginDrawing(pass, Layer::Mark);
        each(Layer::Mark, [&](const SquareInView& i) { m_roads.draw(m_geometry, *i.cell, Layer::Mark, i.offset); });
    }
    if (shown(kPlants)) m_plants.draw(pass, view, items, m_geometry, m_instances, hidden, m_statistics);
    if (pass == Pass::Main && shown(kPlants) && shown(kGrass) && !m_onlyExhibits)
        m_grass.draw(view, origin, [&](int a, int b) { return nearCell(a, b).get(); }, m_statistics);
    if (pass == Pass::Main) {
        m_geometry.bind();
        m_props.beginSigns(pass, Layer::Letter);
        each(Layer::Letter, [&](const SquareInView& i) { m_props.drawSigns(m_geometry, *i.cell, Layer::Letter, i.offset); });
    }
}

void WorldManager::drawGlass(DVec3 origin) {
    m_props.drawGlass(m_geometry, m_instances);
    m_places.drawGlass(origin, m_geometry);
}

void WorldManager::exhibit(DVec3 first, Vec3 step, const std::vector<int>& kinds) {
    if (m_exhibition)
        for (InstanceGroup& g : m_exhibition->groups)
            if (g.first != kNone) m_instances.remove(g.first, g.count);
    m_exhibition = std::make_shared<WorldCell>();
    WorldCell& c = *m_exhibition;
    c.size = float(kCellSize[0]);
    c.x = std::floor(first.x) - 128;
    c.z = std::floor(first.z) - 128;
    for (size_t i = 0; i < kinds.size(); i++) {
        DVec3 p = first + step * float(i);
        InstanceGroup g;
        g.kind = kinds[i] % 100;
        g.variant = kinds[i] / 100 % 5;
        g.pictures = kinds[i] >= 500;
        g.count = 1;
        g.data = {1, 0, 0, float(p.x - c.x), 0, 1, 0, float(surface(p.x, p.z).height), 0, 0, 1, float(p.z - c.z), 0.5f, 0.5f, 0, 0};
        if (PropSystem::isProp(g.kind)) { // variant: number of the car, turned to be seen from the front side
            static const Vec3 colours[] = {{0.72f, 0.72f, 0.70f}, {0.42f, 0.43f, 0.44f}, {0.03f, 0.07f, 0.20f}, {0.32f, 0.02f, 0.02f}, {0.02f, 0.02f, 0.022f}, {0.13f, 0.135f, 0.14f}};
            g.variant = kinds[i] / 100;
            g.pictures = false;
            float turn = std::atan2(step.z, -step.x) + (PropSystem::isParked(g.kind) ? radians(-35.0f) : 0.0f); // their front (-z) looks to the camera
            g.data[0] = g.data[10] = std::cos(turn);
            g.data[2] = std::sin(turn);
            g.data[8] = -g.data[2];
            Vec3 k = PropSystem::isParked(g.kind) || g.kind == gr::I_FUEL || g.kind == gr::I_TOTEM ? colours[i % 6] : g.kind == gr::I_BIN ? Vec3{0.016f, 0.105f, 0.040f} : Vec3{g.kind == gr::I_LIMIT ? 50.0f : 1.0f, 0, 0};
            g.data[12] = k.x, g.data[13] = k.y, g.data[14] = k.z;
        }
        InstanceChunk q;
        q.centre = {g.data[3], g.data[7], g.data[11]};
        q.count = 1;
        g.chunks.push_back(q);
        c.groups.push_back(std::move(g)); // goes to the graphics card in the next update
    }
}

void WorldManager::drawWater(const ViewConstants& view, DVec3 origin, float wind) {
    { // which land around is dry: calculated beside, again and again
        const DVec3 eye = origin + Vec3(view.eye);
        const bool far = !m_dry || std::hypot(m_dry->x - eye.x, m_dry->z - eye.z) > 250;
        if (far && !m_dryWorks.exchange(true)) {
            m_jobs->add([this, eye] {
                auto d = std::make_shared<DryAround>();
                d->x = std::floor(eye.x / 8) * 8, d->z = std::floor(eye.z / 8) * 8;
                const int half = int(WaterSystem::DryLand::kSide * WaterSystem::DryLand::kStep) / 2;
                gr::Terrain t(&m_map->core(), int(d->x) - half, int(d->z) - half, int(d->x) + half, int(d->z) + half);
                for (int i = 0; i < WaterSystem::DryLand::kSide * WaterSystem::DryLand::kSide; i++) {
                    float water = 126, level = 0;
                    t.shore(d->x - half + (i % WaterSystem::DryLand::kSide + 0.5) * 8, d->z - half + (i / WaterSystem::DryLand::kSide + 0.5) * 8, water, level);
                    if (water > 10 || level > 0.5f) d->land.bits[i >> 5] |= 1u << (i & 31);
                }
                // Underpasses beside a river or a harbour
                for (const LowRoad& r : lowRoads(d->x, d->z, float(half) - 20))
                    for (float a = -14; a <= 14; a += 7)
                        for (float b = -14; b <= 14; b += 7) {
                            const int u = int((r.x + double(a) - d->x + half) / 8), v = int((r.z + double(b) - d->z + half) / 8), i = v * WaterSystem::DryLand::kSide + u;
                            if (u >= 0 && v >= 0 && u < WaterSystem::DryLand::kSide && v < WaterSystem::DryLand::kSide) d->land.bits[i >> 5] |= 1u << (i & 31);
                        }
                std::lock_guard lock(m_dryMutex);
                m_dryNext = d;
                m_dryWorks = false;
            });
        }
        {
            std::lock_guard lock(m_dryMutex);
            if (m_dryNext) m_dry = std::move(m_dryNext), m_dryNext = nullptr;
        }
        static const WaterSystem::DryLand none;
        if (m_dry) m_dry->land.place = {float(m_dry->x - 1024 - origin.x), float(m_dry->z - 1024 - origin.z), 8, 1};
        if (view.eye.y < 3000) m_water.drawSea(wind, m_dry ? m_dry->land : none);
    }
    Frustum frustum = Frustum::from(view.viewProj);
    m_geometry.bind();
    m_water.beginLakes();
    for (auto& c : m_shown) {
        int l = int(Layer::Water);
        Vec3 o = DVec3{c->x, 0, c->z} - origin;
        if (c->mesh[l] && frustum.box(c->lo[l] + o, c->hi[l] + o)) m_water.drawLake(m_geometry, *c, o, wind);
    }
}

std::vector<WorldManager::LowRoad> WorldManager::lowRoads(double x, double z, float radius) const {
    std::vector<LowRoad> list;
    const int ox = int(std::floor(x)), oz = int(std::floor(z)), reach = int(radius) + 8;
    std::vector<gr::Edge> edges;
    m_map->core().edges_in(ox, oz, -radius, -radius, radius, radius, edges);
    gr::Terrain t(&m_map->core(), ox - reach, oz - reach, ox + reach, oz + reach);
    for (const gr::Edge& e : edges)
        for (size_t i = 0; i + 1 < e.p.size(); i++) {
            const int n = std::max(1, int((e.s[i + 1] - e.s[i]) / 8));
            for (int k = 0; k < n; k++) {
                const float f = float(k) / float(n), px = lerp(e.p[i].x, e.p[i + 1].x, f), py = lerp(e.p[i].y, e.p[i + 1].y, f), pz = lerp(e.p[i].z, e.p[i + 1].z, f);
                if (py > 0.35f || std::fabs(px) > radius || std::fabs(pz) > radius) continue;
                float water = 126, level = 0;
                t.shore(double(ox) + double(px), double(oz) + double(pz), water, level);
                list.push_back({double(ox) + double(px), double(oz) + double(pz), py, water, e.id});
            }
        }
    return list;
}

std::shared_ptr<WorldCell> WorldManager::nearCell(int column, int row) const {
    auto it = m_slots.find(key(0, column, row));
    return it != m_slots.end() && it->second.state == 2 ? it->second.cell : nullptr;
}

SurfacePoint WorldManager::surface(double x, double z) const {
    SurfacePoint s;
    auto cell = nearCell(int(std::floor(x / kCellSize[0])), int(std::floor(z / kCellSize[0])));
    if (!cell || !cell->source || cell->source->h.empty()) {
        gr::Terrain t(&m_map->core(), int(std::floor(x)) - 40, int(std::floor(z)) - 40, int(std::floor(x)) + 40, int(std::floor(z)) + 40);
        float water, level;
        s.height = t.shore(x, z, water, level);
        return s;
    }
    const gr::Cell2& c = *cell->source;
    s.loaded = true;
    { // the same triangles that are drawn
        float u = float(x - c.ox) / float(c.step), v = float(z - c.oz) / float(c.step);
        int n = c.n, a = std::clamp(int(u), 0, n - 2), b = std::clamp(int(v), 0, n - 2);
        float fu = u - float(a), fv = v - float(b), dx, dz;
        const float* q = &c.h[size_t(b) * size_t(n) + size_t(a)];
        if (fu >= fv) {
            dx = q[1] - q[0];
            dz = q[n + 1] - q[1];
        } else {
            dx = q[n + 1] - q[n];
            dz = q[n] - q[0];
        }
        s.height = q[0] + dx * fu + dz * fv;
        s.normal = normalize(Vec3{-dx / float(c.step), 1, -dz / float(c.step)});
    }
    if (!c.sd.empty()) {
        float u = float(x - c.ox) / c.st + float(c.latm), v = float(z - c.oz) / c.st + float(c.latm);
        int a = std::clamp(int(u), 0, c.latn - 2), b = std::clamp(int(v), 0, c.latn - 2);
        float fu = saturate(u - float(a)), fv = saturate(v - float(b));
        auto at = [&](const std::vector<float>& f) {
            const float* q = &f[size_t(b) * size_t(c.latn) + size_t(a)];
            return lerp(lerp(q[0], q[1], fu), lerp(q[c.latn], q[c.latn + 1], fu), fv);
        };
        s.toRoad = at(c.sd);
        if (!c.mat.empty()) s.material = c.mat[size_t(b + (fv > 0.5f)) * size_t(c.latn) + size_t(a + (fu > 0.5f))];
        if (s.toRoad > 0 && !c.raise.empty()) s.height += at(c.raise); // pavements
    }
    return s;
}

bool WorldManager::isWhite(DVec3 p) const {
    const auto& core = m_map->core();
    const int i = int(std::floor(p.x / gr::T)) - gr::I0, j = int(std::floor(p.z / gr::T)) - gr::J0;
    return i >= 0 && j >= 0 && i < gr::NI && j < gr::NJ && core.style[size_t(j) * gr::NI + size_t(i)] == 2;
}

Surroundings WorldManager::surroundings(DVec3 p) const {
    Surroundings s;
    const int reach = 260;
    gr::Terrain t(&m_map->core(), int(std::floor(p.x)) - reach, int(std::floor(p.z)) - reach, int(std::floor(p.x)) + reach, int(std::floor(p.z)) + reach);
    auto look = [&](double x, double z, float way) {
        float water, level;
        t.shore(x, z, water, level);
        if (water < 126 && level < 0.5f) s.sea = std::min(s.sea, std::max(way + water, 0.0f));
    };
    look(p.x, p.z, 0);
    for (int ring = 1; ring <= 2 && s.sea > 1000; ring++)
        for (int k = 0; k < 8; k++) look(p.x + std::cos(double(k) * kPiD / 4) * 118 * ring, p.z + std::sin(double(k) * kPiD / 4) * 118 * ring, 118.0f * float(ring));
    if (auto c = nearCell(int(std::floor(p.x / kCellSize[0])), int(std::floor(p.z / kCellSize[0]))); c && !c->land.empty()) {
        int trees = 0, town = 0;
        for (uint8_t k : c->land) {
            trees += k == 5 || k == 6 || k == 7 || k == 10 || k == 15 || k == 16;
            town += k == 11 || k == 12 || k == 18;
        }
        s.trees = std::min(float(trees) / float(c->land.size()) * 2, 1.0f);
        s.town = float(town) / float(c->land.size());
    }
    RoadPoint r = m_roads.nearest(p.x, p.z, 14);
    if (r.found && r.tunnel && r.distance < r.halfWidth + 1) s.tunnel = 1;
    return s;
}

std::vector<WorldManager::Found> WorldManager::findObjects(int kind, DVec3 near) const {
    std::vector<Found> out;
    for (auto& c : m_shown) {
        if (c->level != 0) continue;
        for (const InstanceGroup& g : c->groups)
            for (size_t i = 0; g.kind == kind && i + 15 < g.data.size(); i += 16) {
                const float* m = &g.data[i];
                out.push_back({{c->x + m[3], double(m[7]), c->z + m[11]}, std::atan2(m[2], m[10]), format("%.2f %.2f %.2f, model %d", double(m[12]), double(m[13]), double(m[14]), g.variant)});
            }
        if (kind >= 100 && c->source)
            for (const gr::Cell::Lab& l : c->source->labs)
                if (l.kind == kind - 100) out.push_back({{c->x + l.p.x, double(l.p.y), c->z + l.p.z}, l.yaw, m_map->text(l.name)});
    }
    auto far = [&](const Found& f) { return (f.place.x - near.x) * (f.place.x - near.x) + (f.place.z - near.z) * (f.place.z - near.z); };
    std::sort(out.begin(), out.end(), [&](const Found& a, const Found& b) { return far(a) < far(b); });
    return out;
}

void WorldManager::collectLamps(DVec3 centre, DVec3 origin, float radius, std::vector<Lamp>& out) const {
    for (auto& c : m_shown) {
        if (c->level != 0) continue;
        for (size_t i = 0; i + 3 < c->windows.size(); i += 4) {
            const float* q = &c->windows[i];
            Vec3 d = DVec3{c->x + q[0], double(q[1]), c->z + q[2]} - centre;
            if (dot(d, d) > 70 * 70) continue;
            Lamp l;
            l.position = centre + d - origin;
            l.range = 9;
            l.colour = Vec3{1.0f, 0.87f, 0.66f} * 0.55f;
            l.direction = normalize(Vec3{std::sin(q[3]), -0.18f, std::cos(q[3])});
            l.cone = 0.02f;
            l.softness = 0.95f;
            out.push_back(l);
        }
        for (size_t i = 0; i + 3 < c->lamps.size(); i += 4) {
            const float* q = &c->lamps[i];
            DVec3 p{c->x + q[0], double(q[1]), c->z + q[2]};
            Vec3 d = p - centre;
            if (dot(d, d) > radius * radius) continue;
            Lamp l;
            l.position = p - origin;
            const bool tall = q[3] > 1.3f;
            const uint32_t quarter = hash32(uint32_t(int(std::floor(p.x / 700))) * 73856093u ^ uint32_t(int(std::floor(p.z / 700))) * 19349663u); // the lamps of a quarter are of one kind
            l.range = tall ? 38.0f : 27.0f;
            l.colour = (quarter % 5 < 3 ? Vec3{1.0f, 0.87f, 0.68f} : Vec3{1.0f, 0.68f, 0.37f}) * (tall ? 6.0f : 3.7f); // new white ones, old orange ones
            l.cone = 0.12f;
            l.softness = 0.55f;
            out.push_back(l);
        }
    }
    Vec3 eye = centre - origin;
    std::sort(out.begin(), out.end(), [&](const Lamp& a, const Lamp& b) { return dot(a.position - eye, a.position - eye) < dot(b.position - eye, b.position - eye); });
}

} // namespace gcs

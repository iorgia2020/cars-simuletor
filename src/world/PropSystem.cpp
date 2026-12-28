#include "world/PropSystem.h"
#include "core/Log.h"
#include "render/OcclusionMap.h"
#include "world/WorldManager.h"
#include <algorithm>
#include <cstring>
#include <map>

namespace gcs {

namespace {
constexpr int kMore = 90, kLast = 101, kKinds = 40 + kLast - kMore + 1, // things up to 39 and those from 90 on; the numbers between them are plants
     kCarNumbers = 64; // materials from this number on belong to the cars
enum : uint32_t { kIsCar = 1 };
constexpr uint32_t kIsMoving = 2; // its numbers are in the lists of the frame

uint32_t hashOf(float x, float z) {
    uint32_t h = uint32_t(int(x * 16)) * 374761393u + uint32_t(int(z * 16)) * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}
} // namespace

struct PropSystem::DrawConstants { // must match struct PropDraw in shaders/prop.hlsl
    uint32_t lists, objects, first, squares;
    uint32_t signs, letters, table, flags;
    Vec3 offset;
    float signalTime;
    Vec3 wheels; // height and place of the axles: front z, rear z, y
    float side;  // distance of the wheels from the middle
};

bool PropSystem::isParked(int kind) { return kind == gr::I_PARKED || kind == 30 || kind == 31; }
bool PropSystem::isProp(int kind) { return (kind >= gr::I_LAMP && kind < 40) || (kind >= kMore && kind <= kLast); }
static size_t slot(int kind) { return size_t(kind >= kMore ? kind - kMore + 40 : kind); }

int PropSystem::signal(double time, float way) {
    double t = std::fmod(time + (way > 0.5f ? 0.0 : kSignalCycle * 0.5), kSignalCycle);
    return t < 16 ? 2 : t < 19 ? 1 : 0;
}

int PropSystem::variant(int kind, const float* m) const {
    if (!isParked(kind) || m_cars.empty()) return 0;
    float at = float(hashOf(m[3], m[11]) & 0xFFFF) / 65536.0f * m_oftenAll;
    for (size_t i = 0; i < m_cars.size(); i++) {
        if (at < m_cars[i].often) return int(i);
        at -= m_cars[i].often;
    }
    return 0;
}

void PropSystem::addSolids(const InstanceGroup& g, std::vector<Vec3>& out) const {
    struct Block {
        Vec3 centre, size;
    };
    // The same measures as in tools/build_props.py
    static const std::map<int, std::vector<Block>> blocks = {
        {gr::I_LAMP, {{{0, 3, 0}, {0.13f, 6, 0.13f}}}},
        {gr::I_LAMP_BIG, {{{0, 4, 0}, {0.17f, 8, 0.17f}}}},
        {gr::I_BOLLARD, {{{0, 0.45f, 0}, {0.12f, 0.9f, 0.12f}}}},
        {gr::I_CABINET, {{{0, 0.65f, 0}, {1.1f, 1.3f, 0.46f}}}},
        {gr::I_PLANTER, {{{0, 0.3f, 0}, {1.05f, 0.6f, 0.45f}}}},
        {gr::I_CAFE, {{{0, 0.4f, 0}, {0.7f, 0.8f, 0.7f}}}},
        {gr::I_LITTER, {{{0, 0.45f, 0}, {0.40f, 0.9f, 0.40f}}}},
        {gr::I_STATUE, {{{0, 1.2f, 0}, {1.5f, 2.4f, 1.5f}}}},
        {gr::I_WOODPOLE, {{{0, 1.5f, 0}, {0.26f, 3.4f, 0.26f}}}},
        {gr::I_UMBRELLA, {{{0, 1.1f, 0}, {0.1f, 2.2f, 0.1f}}, {{0.78f, 0.2f, 0.1f}, {0.66f, 0.4f, 1.9f}}, {{-0.78f, 0.2f, 0.1f}, {0.66f, 0.4f, 1.9f}}}},
        {gr::I_TAVERNA, {{{0, 0.4f, 0}, {0.8f, 0.8f, 0.8f}}}},
        {gr::I_LANTERN, {{{0, 1.8f, 0}, {0.36f, 3.6f, 0.36f}}}},
        {gr::I_TROLLEY, {{{0, 3, 0}, {0.28f, 6, 0.28f}}}},
        {gr::I_SIGNAL, {{{0, 1.6f, 0}, {0.12f, 3.2f, 0.12f}}}},
        {gr::I_STOP, {{{0, 1.4f, 0}, {0.07f, 2.8f, 0.07f}}}},
        {gr::I_YIELD, {{{0, 1.4f, 0}, {0.07f, 2.8f, 0.07f}}}},
        {gr::I_LIMIT, {{{0, 1.4f, 0}, {0.07f, 2.8f, 0.07f}}}},
        {gr::I_CURVE, {{{0, 0.8f, 0}, {0.07f, 1.6f, 0.07f}}}},
        {gr::I_BUS, {{{0, 1.2f, 0.66f}, {3.9f, 2.4f, 0.08f}}, {{-1.89f, 1.2f, 0.2f}, {0.08f, 2.4f, 1.0f}}, {{1.89f, 1.2f, 0.18f}, {0.17f, 2.4f, 1.3f}}, {{-0.75f, 0.24f, 0.4f}, {1.9f, 0.48f, 0.38f}}, {{-2.4f, 1.4f, -0.47f}, {0.07f, 2.8f, 0.07f}}}},
        {gr::I_PYLON, {{{-1.4f, 2, -1.4f}, {0.5f, 4, 0.5f}}, {{1.4f, 2, -1.4f}, {0.5f, 4, 0.5f}}, {{-1.4f, 2, 1.4f}, {0.5f, 4, 0.5f}}, {{1.4f, 2, 1.4f}, {0.5f, 4, 0.5f}}}},
        {gr::I_BENCH, {{{0, 0.4f, -0.1f}, {1.78f, 0.8f, 0.5f}}}},
        {gr::I_BIN, {{{0, 0.65f, 0}, {1.35f, 1.3f, 1.05f}}}},
        {gr::I_CROSS, {{{0, 0.8f, 0}, {0.5f, 1.6f, 0.45f}}}},
        {gr::I_KIOSK, {{{0, 1.3f, 0}, {2.4f, 2.6f, 2.2f}}, {{0, 1, 0.95f}, {3.5f, 1.9f, 0.62f}}}},
        {gr::I_KMPOST, {{{0, 0.44f, 0}, {0.30f, 0.88f, 0.14f}}}},
        {gr::I_FUEL, {{{-3.3f, 2.4f, 0}, {0.36f, 4.8f, 0.36f}}, {{3.3f, 2.4f, 0}, {0.36f, 4.8f, 0.36f}}, {{-3.3f, 0.95f, 0}, {3.1f, 1.9f, 0.54f}}, {{3.3f, 0.95f, 0}, {3.1f, 1.9f, 0.54f}}, {{-3.3f, 0, 0}, {3.6f, 0.32f, 1.05f}}, {{3.3f, 0, 0}, {3.6f, 0.32f, 1.05f}}}},
        {gr::I_TOTEM, {{{0, 2.8f, 0}, {1.8f, 5.6f, 0.32f}}}},
        {gr::I_WIND, {{{0, 4, 0}, {3.4f, 8, 3.4f}}}},
        {gr::I_LIGHTHOUSE, {{{0, 4.5f, 0}, {3.6f, 9, 3.6f}}}},
        // trunks
        {gr::I_OLIVE, {{{0, 0.8f, 0}, {0.42f, 1.8f, 0.42f}}}},
        {gr::I_PINE, {{{0, 1, 0}, {0.34f, 2.4f, 0.34f}}}},
        {gr::I_CYPRESS, {{{0, 1, 0}, {0.26f, 2.4f, 0.26f}}}},
        {gr::I_FIR, {{{0, 1, 0}, {0.32f, 2.4f, 0.32f}}}},
        {gr::I_PLANE, {{{0, 1, 0}, {0.42f, 2.4f, 0.42f}}}},
        {gr::I_OAK, {{{0, 1, 0}, {0.36f, 2.4f, 0.36f}}}},
        {gr::I_PALM, {{{0, 1, 0}, {0.36f, 2.4f, 0.36f}}}},
        {gr::I_CITRUS, {{{0, 0.6f, 0}, {0.16f, 1.4f, 0.16f}}}},
        {gr::I_POPLAR, {{{0, 1, 0}, {0.30f, 2.4f, 0.30f}}}},
        {gr::I_TAMARISK, {{{0, 0.8f, 0}, {0.20f, 1.8f, 0.20f}}}},
    };
    std::vector<Block> own;
    const std::vector<Block>* list = nullptr;
    if (isParked(g.kind)) {
        const TrafficModel& c = m_cars[size_t(std::clamp(g.variant, 0, int(m_cars.size()) - 1))];
        float wide = c.front.x * 2 + 0.16f, belt = c.hi.y * 0.62f, length = c.hi.z - c.lo.z, middle = (c.hi.z + c.lo.z) * 0.5f;
        own = {{{0, (0.20f + belt) * 0.5f, middle}, {wide, belt - 0.20f, length - 0.05f}}, {{0, (belt + c.hi.y) * 0.5f, middle + length * 0.06f}, {wide * 0.80f, c.hi.y - belt, length * 0.45f}}};
        for (float z : {c.front.z, c.rear.z}) own.push_back({{0, c.radius * 0.7f, z}, {wide, c.radius * 1.2f, c.radius * 1.6f}});
        list = &own;
    } else if (auto it = blocks.find(g.kind); it != blocks.end()) {
        list = &it->second;
    }
    if (!list) return;
    static const uint8_t faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}}; // corners: bit 0 x, 1 y, 2 z
    for (uint32_t i = 0; i < g.count; i++) {
        const float* m = &g.data[i * 16];
        for (const Block& b : *list) {
            Vec3 q[8];
            for (int k = 0; k < 8; k++) {
                Vec3 p = b.centre + Vec3{b.size.x * (k & 1 ? 0.5f : -0.5f), b.size.y * (k & 2 ? 0.5f : -0.5f), b.size.z * (k & 4 ? 0.5f : -0.5f)};
                q[k] = {m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3], m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7], m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11]};
            }
            for (int f = 0; f < 6; f++) {
                if (g.kind >= gr::I_OLIVE && g.kind < kMore && (f == 2 || f == 3)) continue; // a trunk needs no lower and upper side
                const uint8_t* c = faces[f];
                out.insert(out.end(), {q[c[0]], q[c[1]], q[c[2]], q[c[0]], q[c[2]], q[c[3]]});
            }
        }
    }
}

PropSystem::Thing* PropSystem::thing(int kind, int variant) {
    size_t i = isParked(kind) ? size_t(kKinds) + size_t(variant) : slot(kind);
    return i < m_things.size() && m_things[i].levels ? &m_things[i] : nullptr;
}

void PropSystem::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets) {
    m_device = &device;
    m_pipelines = &pipelines;
    static_assert(sizeof(DrawConstants) == 64 && sizeof(Material) == 48);
    m_lists = device.createFrameBuffer(4u << 20, "lists of street furniture");
    m_font.load();
    m_signs = assets.texture("roadsigns");
    m_letters = assets.texture("signfont");
    m_propSource = std::make_unique<Model>(AssetManager::model("props/props"));
    m_carSource = std::make_unique<Model>(AssetManager::model("props/traffic"));

    Bytes b;
    if (!files::read(files::data("props/traffic.bin"), b) || b.size() < 8) fatal("data/props/traffic.bin is missing. Unpack the whole folder of the game again.");
    uint32_t cars, materials;
    memcpy(&cars, &b[0], 4);
    memcpy(&materials, &b[4], 4);
    const size_t carBytes = 48 + 23 * 4, materialBytes = 8 + 3 * 64 + 20;
    if (b.size() < 8 + cars * carBytes + materials * materialBytes + cars * 40) fatal("data/props/traffic.bin is damaged. Unpack the whole folder of the game again.");
    auto name = [](const uint8_t* p, size_t n) { return std::string(reinterpret_cast<const char*>(p), strnlen(reinterpret_cast<const char*>(p), n)); };
    for (uint32_t i = 0; i < cars; i++) {
        const uint8_t* q = &b[8 + i * carBytes];
        float v[23];
        memcpy(v, q + 48, sizeof v);
        TrafficModel c;
        c.name = name(q, 48);
        c.often = v[0];
        c.front = {v[1], v[2], v[3]};
        c.rear = {v[4], v[5], v[6]};
        c.radius = v[7];
        c.lo = {v[8], v[9], v[10]};
        c.hi = {v[11], v[12], v[13]};
        c.eye = {v[14], v[15], v[16]};
        c.steer = {v[17], v[18], v[19]};
        c.axis = {v[20], v[21], v[22]};
        memcpy(c.hinge, &b[8 + cars * carBytes + materials * materialBytes + i * 40], sizeof c.hinge);
        m_oftenAll += c.often;
        m_cars.push_back(c);
    }
    for (uint32_t i = 0; i < materials; i++) {
        const uint8_t* q = &b[8 + cars * carBytes + i * materialBytes];
        MaterialSource m{};
        float v[5];
        memcpy(&m.kind, q, 4);
        memcpy(&m.lamp, q + 4, 4);
        memcpy(v, q + 200, sizeof v);
        for (size_t k = 0; k < 3; k++)
            if (std::string n = name(q + 8 + k * 64, 64); !n.empty()) m.textures[k] = assets.texture(n);
        m.colour = {v[0], v[1], v[2]};
        m.roughness = v[3];
        m.metal = v[4];
        m_materials.push_back(m);
    }

    m_things.resize(size_t(kKinds) + cars);
    for (const Model* source : {m_propSource.get(), m_carSource.get()})
        for (const ModelPart& p : source->parts) {
            bool car = source == m_carSource.get();
            Thing& t = m_things[car ? size_t(p.extra[0]) + size_t(kKinds) : slot(int(p.extra[0]))];
            if (car) t.car = int(p.extra[0]);
            t.levels = std::max(t.levels, int(p.extra[1]) + 1);
            if (p.extra[1] > 0 || p.extra[2] > 0) continue;
            t.middle = (p.lo + p.hi) * 0.5f;
            t.radius = length(p.hi - p.lo) * 0.5f;
            t.height = std::max(p.hi.y, p.hi.y - p.lo.y); // the lamps on cables hang below their place
            t.wide = std::max(p.hi.x - p.lo.x, p.hi.z - p.lo.z);
        }

    PipelineDesc d;
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    d.vs = "prop_vs";
    d.ps = "prop_ps";
    m_solid[0] = pipelines.graphics("street furniture", d);
    d.twoSided = true;
    m_driving = pipelines.graphics("moving cars", d);
    d.twoSided = false;
    d.vs = "propfixed_vs";
    m_boards[0] = pipelines.graphics("sign boards", d);
    d.vs = "letter_vs";
    d.ps = "letter_ps";
    d.blend = Blend::Decal;
    d.depth = DepthMode::Read;
    m_lettering = pipelines.graphics("letters", d);
    d.blend = Blend::Filter;
    d.vs = "prop_vs";
    d.ps = "propglass_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.twoSided = true;
    m_glass = pipelines.graphics("glass of street furniture", d);
    d.blend = Blend::Opaque;
    d.depth = DepthMode::Write;
    d.twoSided = false;
    d.ps = "envprop_ps";
    m_solid[2] = pipelines.graphics("street furniture in reflections", d);
    d.vs = "propfixed_vs";
    m_boards[2] = pipelines.graphics("sign boards in reflections", d);
    d.targets.clear();
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    d.vs = "propshadow_vs";
    d.ps = nullptr;
    m_solid[1] = pipelines.graphics("street furniture, shadow", d);
    d.vs = "propfixedshadow_vs";
    m_boards[1] = pipelines.graphics("sign boards, shadow", d);
}

void PropSystem::destroy() {
    m_things.clear();
    m_lists = FrameBuffer();
}

void PropSystem::beginFrame(GeometryPool& geometry) {
    m_device->rewind(m_lists);
    m_seen.clear();
    m_movingAt = kNone;
    for (std::unique_ptr<Model>* source : {&m_propSource, &m_carSource}) {
        if (!*source) continue;
        const Model& m = **source;
        for (const ModelPart& p : m.parts) {
            Thing& t = m_things[source == &m_carSource ? size_t(p.extra[0]) + size_t(kKinds) : slot(int(p.extra[0]))];
            (p.extra[2] > 0 ? t.glass : t.mesh)[int(p.extra[1])] = geometry.add(&m.vertices[p.firstVertex], p.vertexCount, &m.indices[p.firstIndex], p.indexCount);
        }
        source->reset();
    }
    std::vector<Material> table;
    for (const MaterialSource& s : m_materials) {
        auto number = [](const Texture* t) { return t ? t->srv : kNone; };
        table.push_back({s.kind, s.lamp, number(s.textures[0]), number(s.textures[1]), number(s.textures[2]), s.colour, s.roughness, s.metal, {}});
    }
    m_table = m_device->write(m_lists, table.data(), table.size() * sizeof(Material));
}

void PropSystem::gather(Thing& t, const InstanceGroup& g, uint32_t square, Vec3 offset, Pass pass, const ViewConstants& view, const Frustum& frustum, const OcclusionMap* hidden) {
    const bool shadow = pass == Pass::Shadow, car = t.car >= 0;
    const float pixel = view.lodScale / std::max(m_detail, 0.3f); // metres at one metre distance; in shadow maps metres of a pixel
    const int last = t.levels - 1;
    float change[kLevels];
    for (int i = 0; i < kLevels; i++) change[i] = 1e9f;
    const float large = clamp(t.height / 8, 1, 10); // coarse steps show later on small things
    change[0] = (car ? 0.013f : 0.014f * large) / pixel;
    change[1] = (car ? 0.050f : 0.060f * large) / pixel;
    if (car) change[2] = 0.15f / pixel;
    float vanish = std::min(t.height / (1.3f * pixel), t.height > 50 ? 14000.0f : t.height > 12 ? 4000.0f : 900.0f);
    int all = -1;
    if (shadow) {
        if (t.height < 1.5f * view.lodScale) return;
        all = std::min(car ? (view.lodScale < 0.03f ? 1 : view.lodScale < 0.12f ? 2 : 3) : (view.lodScale < 0.02f ? 1 : 2), last);
        vanish = 1e9f;
    } else if (pass == Pass::Environment) { // in the reflections only what is large
        if (t.wide < 1.2f && t.height < 4) return;
        all = last;
        vanish = 90;
    }
    if (m_nearest && pass != Pass::Environment) all = 0;
    auto add = [&](uint32_t i, float distance) {
        if (distance > vanish) return;
        int level = all;
        if (level < 0)
            for (level = 0; level < last && distance > change[level];) level++;
        t.list[level].push_back((g.first + i) | square << 20);
    };
    for (const InstanceChunk& c : g.chunks) {
        Vec3 centre = c.centre + offset + Vec3{0, t.middle.y, 0};
        float reach = t.radius + std::max(std::fabs(t.middle.x), std::fabs(t.middle.z));
        if (!frustum.sphere(centre, c.radius + reach)) continue;
        float middle = length(centre - view.eye);
        if (middle - c.radius - reach > vanish) continue;
        if (hidden) {
            Vec3 r{c.radius + reach, c.radius + reach, c.radius + reach};
            if (hidden->hides(centre - r, centre + r)) continue;
        }
        if (g.data.empty()) {
            for (uint32_t i = c.first; i < c.first + c.count; i++) add(i, middle);
            continue;
        }
        for (uint32_t i = c.first; i < c.first + c.count; i++) {
            const float* m = &g.data[i * 16];
            Vec3 p = Vec3{m[3], m[7], m[11]} + offset + Vec3{0, t.middle.y, 0};
            if (!frustum.sphere(p, reach)) continue;
            if (hidden && c.count > 1) {
                Vec3 r{reach, t.height * 0.5f + 0.1f, reach};
                if (hidden->hides(p - r, p + r)) continue;
            }
            add(i, std::max(length(p - view.eye) - t.wide * 0.4f, 0.5f));
        }
    }
}

PropSystem::DrawConstants PropSystem::constants(const Thing* t, uint32_t objects) const {
    DrawConstants d{};
    d.lists = m_lists.srv;
    d.objects = objects;
    d.signs = m_signs->srv;
    d.letters = m_letters->srv;
    d.table = m_table;
    d.signalTime = m_signalTime;
    if (t && t->car >= 0) {
        const TrafficModel& c = m_cars[size_t(t->car)];
        d.flags = kIsCar;
        static const char* const hiddenLamps[] = {"BMW 2 Series Gran Tourer", "VW New Beetle", "Jeep Wrangler", "Toyota Prius"}; // the order of kRearLamp in shaders/prop.hlsl
        for (uint32_t i = 0; i < 4; i++)
            if (c.name == hiddenLamps[i]) d.flags |= (i + 1) << 4;
        d.wheels = {c.front.z, c.rear.z, c.front.y};
        d.side = std::fabs(c.front.x);
    }
    return d;
}

void PropSystem::draw(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics) {
    for (Thing& t : m_things)
        for (auto& l : t.list) l.clear();
    Frustum frustum = Frustum::from(view.viewProj);
    std::vector<Vec4> places;
    for (const SquareInView& q : squares) {
        if (q.cell->level > 3 || places.size() >= 4096) continue;
        uint32_t number = uint32_t(places.size());
        bool used = false;
        for (const InstanceGroup& g : q.cell->groups) {
            if (!isProp(g.kind) || g.first == kNone) continue;
            Thing* t = thing(g.kind, g.variant);
            if (!t) continue;
            gather(*t, g, number, q.offset, pass, view, frustum, hidden);
            used = true;
        }
        if (used) places.push_back({q.offset.x, q.offset.y, q.offset.z, 0});
    }
    if (places.empty()) return;
    uint32_t squaresAt = m_device->write(m_lists, places.data(), places.size() * sizeof(Vec4));
    if (squaresAt == kNone) return;
    geometry.bind();
    objects.bind();
    m_pipelines->use(m_solid[int(pass)]);
    for (Thing& t : m_things)
        for (int k = 0; k < t.levels; k++) {
            if (t.list[k].empty()) continue;
            uint32_t n = uint32_t(t.list[k].size()), first = m_device->write(m_lists, t.list[k].data(), n * sizeof(uint32_t));
            if (first == kNone) return;
            DrawConstants d = constants(&t, objects.srv());
            d.first = first;
            d.squares = squaresAt;
            if (t.mesh[k]) {
                m_device->push(&d, sizeof d);
                geometry.draw(t.mesh[k], n);
                statistics.drawCalls++;
                statistics.drawnObjects += int(n);
                statistics.triangles += uint64_t(t.mesh[k].indices / 3) * n;
            }
            if (pass == Pass::Main && t.glass[k]) m_seen.push_back({&t, k, first, n, squaresAt});
        }
}

void PropSystem::drawMoving(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics) {
    std::vector<const MovingCar*> cars;
    if (m_player) cars.push_back(m_player);
    if (m_moving)
        for (const MovingCar& c : *m_moving) cars.push_back(&c);
    if (cars.empty()) return;
    if (m_movingAt == kNone || length(m_movingOrigin - origin) > 0.1f) { // 64 numbers per car, must match loadThing in shaders/prop.hlsl
        std::vector<float> all;
        all.reserve(cars.size() * 64 + 16);
        const float zero[16] = {};
        uint32_t next = m_device->write(m_lists, zero, 16);
        if (next == kNone) return;
        next += 16;
        if (uint32_t rest = (64 - next % 64) % 64) m_device->write(m_lists, zero, rest);
        for (const MovingCar* car : cars) {
            const MovingCar& c = *car;
            const TrafficModel& model = m_cars[size_t(std::clamp(c.model, 0, int(m_cars.size()) - 1))];
            Vec3 p = c.position - origin, q = c.before - origin;
            float lamps = c.head > 0 ? 1.0f : 0.0f;
            lamps += (c.tail > 0 ? 2.0f : 0.0f) + (c.brake > 0 ? 4.0f : 0.0f) + (c.left > 0 ? 8.0f : 0.0f) + (c.right > 0 ? 16.0f : 0.0f);
            const float* h = model.hinge;
            const float m[64] = {c.x.x, c.y.x, c.z.x, p.x, c.x.y, c.y.y, c.z.y, p.y, c.x.z, c.y.z, c.z.z, p.z, c.paint.x, c.paint.y, c.paint.z, c.random,
                                 c.beforeX.x, c.beforeY.x, c.beforeZ.x, q.x, c.beforeX.y, c.beforeY.y, c.beforeZ.y, q.y, c.beforeX.z, c.beforeY.z, c.beforeZ.z, q.z, c.spin, c.steer, lamps, c.steering,
                                 c.travel[0], c.travel[1], c.travel[2], c.travel[3], model.steer.x, model.steer.y, model.steer.z, 0, model.axis.x, model.axis.y, model.axis.z, 0, car == m_player ? 1.0f : 0.0f, 0, 0, 0,
                                 c.open[0], c.open[1], c.open[2], c.open[3], h[0], h[1], h[2], h[3], c.open[4], h[4], h[5], c.open[5], h[6], h[7], h[8], h[9]};
            all.insert(all.end(), m, m + 64);
        }
        m_movingAt = m_device->write(m_lists, all.data(), all.size() * sizeof(float));
        m_movingOrigin = origin;
        if (m_movingAt == kNone) return;
    }
    Vec4 zero{};
    uint32_t squaresAt = m_device->write(m_lists, &zero, sizeof zero);
    if (squaresAt == kNone) return;
    for (Thing& t : m_things)
        for (auto& l : t.list) l.clear();
    Frustum frustum = Frustum::from(view.viewProj);
    for (size_t i = 0; i < cars.size(); i++) {
        Thing* t = thing(gr::I_PARKED, cars[i]->model);
        if (!t || (cars[i]->onlyReflected && pass != Pass::Environment)) continue;
        InstanceGroup one; // the same choice of the level of detail as for a parked car
        one.first = m_movingAt / 64 + uint32_t(i) * 4;
        one.count = 1;
        Vec3 p = cars[i]->position - origin;
        one.chunks.push_back({p, 0.1f, 0, 1});
        one.data = {cars[i]->x.x, 0, 0, p.x, 0, 0, 0, p.y, 0, 0, 0, p.z, 0, 0, 0, 0};
        m_nearest = std::any_of(std::begin(cars[i]->open), std::end(cars[i]->open), [](float v) { return v > 0; });
        gather(*t, one, 0, Vec3{}, pass, view, frustum, hidden);
        m_nearest = false;
    }
    geometry.bind();
    m_pipelines->use(pass == Pass::Main ? m_driving : m_solid[int(pass)]);
    (void)objects;
    for (Thing& t : m_things)
        for (int k = 0; k < t.levels; k++) {
            if (t.list[k].empty()) continue;
            uint32_t n = uint32_t(t.list[k].size()), first = m_device->write(m_lists, t.list[k].data(), n * sizeof(uint32_t));
            if (first == kNone) return;
            DrawConstants d = constants(&t, m_lists.srv);
            d.flags |= kIsMoving;
            d.first = first;
            d.squares = squaresAt;
            if (t.mesh[k]) {
                m_device->push(&d, sizeof d);
                geometry.draw(t.mesh[k], n);
                statistics.drawCalls++;
                statistics.drawnObjects += int(n);
                statistics.triangles += uint64_t(t.mesh[k].indices / 3) * n;
            }
            if (pass == Pass::Main && t.glass[k]) m_seen.push_back({&t, k, first, n, squaresAt, true});
        }
}

void PropSystem::drawGlass(GeometryPool& geometry, InstancePool& objects) {
    if (m_seen.empty()) return;
    geometry.bind();
    objects.bind();
    m_pipelines->use(m_glass);
    for (const Seen& s : m_seen) {
        DrawConstants d = constants(s.thing, s.moving ? m_lists.srv : objects.srv());
        if (s.moving) d.flags |= kIsMoving;
        d.first = s.first;
        d.squares = s.squares;
        m_device->push(&d, sizeof d);
        geometry.draw(s.thing->glass[s.level], s.count);
    }
}

void PropSystem::beginSigns(Pass pass, Layer layer) { m_pipelines->use(layer == Layer::Letter ? m_lettering : m_boards[int(pass)]); }

void PropSystem::drawSigns(GeometryPool& pool, const WorldCell& cell, Layer layer, Vec3 offset) {
    DrawConstants d = constants(nullptr, 0);
    d.offset = offset;
    m_device->push(&d, sizeof d);
    pool.draw(cell.mesh[int(layer)]);
}

} // namespace gcs

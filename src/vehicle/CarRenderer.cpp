#include "vehicle/CarRenderer.h"
#include "core/Log.h"
#include "render/LightingSystem.h"
#include "render/Renderer.h"

namespace gcs {

namespace {
const char* const kFolder = "cars/bmw_m4_competition_2022/";
const char* const kTextures[] = {"car_leather_n", "car_grain_n",  "car_carbon_a", "car_carbon_n", "car_cloth_n",    "car_carpet_a",
                                 "car_carpet_n",  "badges_a",     "car_tyre_a",   "car_tyre_n",   "car_tyre_side_n", "car_symbols_a"}; // order of CarTexture in shaders/car.hlsl
enum : uint32_t {
#define CAR_MATERIAL(name) kMaterial_##name,
#include "../../shaders/carmaterials.inc"
#undef CAR_MATERIAL
};
constexpr uint32_t kRim = kMaterial_RIM;
uint32_t materialOf(const Vertex& v) { return reinterpret_cast<const uint8_t*>(&v)[17]; } // second byte of the colour
} // namespace

const std::vector<CarPaint>& carPaints() { // colours of the G82 as BMW calls them
    static const std::vector<CarPaint> list = {
        {"Portimao Blue Metallic", {0.004f, 0.050f, 0.235f}, 0.80f, {0.002f, 0.010f, 0.060f}, 0.36f},
        {"Isle of Man Green Metallic", {0.004f, 0.120f, 0.062f}, 0.80f, {0.001f, 0.022f, 0.020f}, 0.36f},
        {"Sao Paulo Yellow", {0.720f, 0.530f, 0.006f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Toronto Red Metallic", {0.300f, 0.006f, 0.010f}, 0.78f, {0.050f, 0.001f, 0.004f}, 0.36f},
        {"Alpine White", {0.800f, 0.810f, 0.800f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Black Sapphire Metallic", {0.010f, 0.011f, 0.014f}, 0.70f, {0.004f, 0.005f, 0.008f}, 0.36f},
        {"Skyscraper Grey Metallic", {0.180f, 0.190f, 0.200f}, 0.80f, {0.045f, 0.052f, 0.060f}, 0.38f},
        {"Dravit Grey Metallic", {0.110f, 0.100f, 0.085f}, 0.82f, {0.030f, 0.026f, 0.020f}, 0.36f},
        {"Tanzanite Blue Metallic", {0.004f, 0.014f, 0.060f}, 0.80f, {0.001f, 0.003f, 0.016f}, 0.36f},
    };
    return list;
}
const std::vector<CarLeather>& carLeathers() {
    static const std::vector<CarLeather> list = {
        {"Kyalami Orange", {0.300f, 0.085f, 0.022f}},
        {"Black", {0.018f, 0.0175f, 0.017f}},
        {"Silverstone", {0.420f, 0.410f, 0.390f}},
        {"Yas Marina Blue", {0.045f, 0.135f, 0.230f}},
    };
    return list;
}

void CarRenderer::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_geometry = &geometry;
    m_model = AssetManager::model(std::string(kFolder) + "car");
    for (const char* t : kTextures) m_textures.push_back(assets.texture(t));
    static const char* const wheels[4] = {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"};
    for (const ModelPart& s : m_model.parts) {
        if (!s.indexCount) continue;
        Part p;
        p.source = &s;
        p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
        if (s.name == "body_glass") p.kind = Kind::Glass;
        if (s.name == "steering") p.kind = Kind::Steering;
        for (int w = 0; w < 4; w++)
            if (s.name == wheels[w]) {
                p.kind = Kind::Wheel;
                p.wheel = w;
                m_wheelCentre[w] = p.pivot;
            }
        if (p.kind != Kind::Wheel) {
            m_parts.push_back(p);
            continue;
        }
        // The rim is a part of its own: other rims can take its place
        Part rim = p;
        rim.place = Tune::Wheels;
        for (uint32_t i = 0; i + 2 < s.indexCount; i += 3) {
            const uint32_t* t = &m_model.indices[s.firstIndex + i];
            auto& to = materialOf(m_model.vertices[s.firstVertex + t[0]]) == kRim ? rim.indices : p.indices;
            to.insert(to.end(), t, t + 3);
        }
        m_parts.push_back(p);
        m_parts.push_back(rim);
    }
    m_extra = AssetManager::model(std::string(kFolder) + "tuning"); // made by tools/build_tuning.py
    static const struct { const char* name; Tune place; int option; } extras[] = {
        {"splitter", Tune::Splitter, 1}, {"skirts", Tune::Skirts, 1}, {"lip", Tune::Spoiler, 1}, {"wing", Tune::Spoiler, 2}, {"diffuser", Tune::Diffuser, 1}};
    for (const ModelPart& s : m_extra.parts) {
        Part p;
        p.source = &s;
        p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
        for (const auto& e : extras)
            if (s.name == e.name) p.place = e.place, p.option = e.option;
        for (int w = 0; w < 4; w++)
            if (s.name.starts_with("rim") && s.name.ends_with(wheels[w] + 5)) p.kind = Kind::Wheel, p.wheel = w, p.place = Tune::Wheels, p.option = s.name[3] - '0';
        if (p.place == Tune::Count) fatal("tuning.gcm has a part that this version does not know: " + s.name);
        m_parts.push_back(p);
    }
    m_axis = markerDirection("steering_axis");

    PipelineDesc d;
    d.vs = "car_vs";
    d.ps = "carsurface_ps";
    d.targets = Renderer::surfaceFormats();
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    m_surfacePipe = pipelines.graphics("car surfaces", d);
    d.ps = "car_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.depth = DepthMode::Read;
    m_litPipe = pipelines.graphics("car", d);
    d.ps = "carglass_ps";
    d.blend = Blend::Filter;
    m_glassPipe = pipelines.graphics("car glass", d);
    PipelineDesc s;
    s.vs = "carshadow_vs";
    s.depthFormat = DXGI_FORMAT_D32_FLOAT;
    s.depth = DepthMode::Write;
    s.vertices = VertexKind::Mesh;
    s.twoSided = true;
    s.clampDepth = true;
    m_shadowPipe = pipelines.graphics("car shadow", s);
}

void CarRenderer::upload() {
    if (m_uploaded) return;
    for (Part& p : m_parts) {
        const Model& m = p.source >= m_model.parts.data() && p.source < m_model.parts.data() + m_model.parts.size() ? m_model : m_extra;
        const uint32_t* indices = p.indices.empty() ? &m.indices[p.source->firstIndex] : p.indices.data();
        p.mesh = m_geometry->add(&m.vertices[p.source->firstVertex], p.source->vertexCount, indices, p.indices.empty() ? p.source->indexCount : uint32_t(p.indices.size()));
    }
    m_uploaded = true;
}

Vec3 CarRenderer::marker(const std::string& name) const {
    for (const ModelPart& p : m_model.parts)
        if (p.name == "@" + name) return p.lo;
    log::warn("the car has no place called %s", name.c_str());
    return {};
}
Vec3 CarRenderer::markerDirection(const std::string& name) const {
    for (const ModelPart& p : m_model.parts)
        if (p.name == "@" + name) return {p.extra[0], p.extra[1], p.extra[2]};
    return {0, 0, 1};
}

void CarRenderer::setPaint(int paint, int leather) {
    m_paint = std::clamp(paint, 0, int(carPaints().size()) - 1);
    m_leather = std::clamp(leather, 0, int(carLeathers().size()) - 1);
}

Mat4 CarRenderer::local(const Part& p, const CarPose& pose) const {
    if (p.kind == Kind::Steering) return translation(p.pivot) * rotation(m_axis, -pose.steering);
    if (p.kind == Kind::Wheel) {
        const CarPose::Wheel& w = pose.wheel[p.wheel];
        return translation(w.centre) * rotation({0, 1, 0}, -w.steer) * rotation({0, 0, 1}, w.camber) * rotation({1, 0, 0}, -w.spin);
    }
    return Mat4();
}

void CarRenderer::update(const CarPose& pose, const CarLamps& lamps, bool cut) {
    m_before = m_first || cut ? pose : m_pose;
    m_pose = pose;
    m_lamps = lamps;
    m_first = false;
    for (Part& p : m_parts) {
        p.now = local(p, m_pose);
        p.before = local(p, m_before);
    }
}

void CarRenderer::bind(const Part& p, DVec3 origin) {
    Constants c{};
    c.world = toMatrix(m_pose.rotation, m_pose.position - origin) * p.now;
    c.previous = toMatrix(m_before.rotation, m_before.position - origin) * p.before;
    const CarPaint& paint = carPaints()[size_t(m_paint)];
    c.paint = Vec4(paint.colour, paint.flakes);
    static const float base[3] = {0, 0.10f, 0.16f}, coat[3] = {0.045f, 0.24f, 0.40f}, tint[4] = {1, 0.62f, 0.32f, 0.10f};
    c.flop = Vec4(paint.flop, paint.roughness + base[m_tuning[Tune::Finish]]);
    c.seat = Vec4(carLeathers()[size_t(m_leather)].colour, m_lamps.screens);
    c.lights = {m_lamps.day, m_lamps.low, m_lamps.high, m_lamps.brake};
    c.lights2 = {m_lamps.rear, m_lamps.reverse, m_lamps.left, m_lamps.right};
    static const Vec3 ambient[6] = {{0.10f, 0.42f, 1.0f}, {0.62f, 0.60f, 0.55f}, {1.0f, 0.03f, 0.02f}, {1.0f, 0.26f, 0.02f}, {0.06f, 0.80f, 0.14f}, {0.50f, 0.06f, 1.0f}};
    c.cabin = Vec4(ambient[m_tuning[Tune::Ambient]], m_lamps.cabin * 0.045f);
    static const Vec4 rims[6] = {{0.075f, 0.077f, 0.082f, 0.9f}, {0.008f, 0.008f, 0.009f, 0.0f}, {0.56f, 0.57f, 0.58f, 1}, {0.62f, 0.40f, 0.13f, 1}, {0.23f, 0.135f, 0.065f, 0.9f}, {0.72f, 0.73f, 0.73f, 0}};
    static const Vec2 rimCoat[6] = {{0.34f, 0.12f}, {0.20f, 0.05f}, {0.32f, 0.10f}, {0.30f, 0.09f}, {0.50f, 0.42f}, {0.42f, 0.07f}}; // roughness below and on the clear coat
    static const Vec3 calipers[5] = {{0.010f, 0.045f, 0.24f}, {0.46f, 0.010f, 0.010f}, {0.75f, 0.46f, 0.010f}, {0.010f, 0.010f, 0.011f}, {0.50f, 0.30f, 0.075f}};
    c.rim = rims[m_tuning[Tune::RimColour]];
    c.rim2 = {rimCoat[m_tuning[Tune::RimColour]].x, rimCoat[m_tuning[Tune::RimColour]].y, coat[m_tuning[Tune::Finish]], tint[m_tuning[Tune::Tint]]};
    c.caliper = Vec4(calipers[m_tuning[Tune::Calipers]], 0);
    c.tips = m_tuning[Tune::Tips] == 0 ? Vec4{0.16f, 0.155f, 0.15f, 0.24f} : (m_tuning[Tune::Tips] == 1 ? Vec4{0.018f, 0.018f, 0.019f, 0.16f} : Vec4{0, 0, 0, -0.20f}); // below 0: burnt titanium
    c.part[0] = p.kind == Kind::Wheel ? 1 : (p.kind == Kind::Steering ? 2 : 0);
    if (p.kind == Kind::Wheel) {
        const CarPose::Wheel& w = m_pose.wheel[p.wheel];
        c.wheel = {smoothstep(12.0f, 45.0f, std::fabs(w.speed)), w.discHeat * w.discHeat * 6.0f, 0, 0};
    }
    for (size_t i = 0; i < m_textures.size(); i++) c.textures[i] = m_textures[i]->srv;
    c.textures[m_textures.size()] = m_dial;
    c.textures[m_textures.size() + 1] = m_middle;
    m_device->setObject(&c, sizeof c);
}

void CarRenderer::drawSurfaces(DVec3 origin) {
    m_geometry->bind();
    m_pipelines->use(m_surfacePipe);
    for (const Part& p : m_parts) {
        if (!drawn(p, false)) continue;
        bind(p, origin);
        m_geometry->draw(p.mesh);
    }
}
void CarRenderer::drawShadow(DVec3 origin) {
    m_geometry->bind();
    m_pipelines->use(m_shadowPipe);
    for (const Part& p : m_parts) {
        if (!drawn(p, false)) continue;
        bind(p, origin);
        m_geometry->draw(p.mesh);
    }
}
void CarRenderer::drawLit(DVec3 origin) {
    m_geometry->bind();
    m_pipelines->use(m_litPipe);
    for (const Part& p : m_parts) {
        if (!drawn(p, false)) continue;
        bind(p, origin);
        m_geometry->draw(p.mesh);
    }
}
void CarRenderer::drawGlass(DVec3 origin) {
    m_geometry->bind();
    m_pipelines->use(m_glassPipe);
    for (const Part& p : m_parts) {
        if (!drawn(p, true)) continue;
        bind(p, origin);
        m_geometry->draw(p.mesh);
    }
}

} // namespace gcs

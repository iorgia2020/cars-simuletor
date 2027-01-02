#include "vehicle/CarRenderer.h"
#include "garage/CarCatalogue.h"
#include "core/Log.h"
#include "render/LightingSystem.h"
#include "render/Renderer.h"
#include <unordered_map>

#include <future>
#include <meshoptimizer.h>

namespace gcs {

namespace {
const char* const kTextures[] = {"car_leather_n", "car_grain_n",  "car_carbon_a", "car_carbon_n", "car_cloth_n",    "car_carpet_a",
                                 "car_carpet_n",  "badges_a",     "car_tyre_a",   "car_tyre_n",   "car_tyre_side_n", "car_symbols_a"}; // order of CarTexture in shaders/car.hlsl
enum : uint32_t {
#define CAR_MATERIAL(name) kMaterial_##name,
#include "../../shaders/carmaterials.inc"
#undef CAR_MATERIAL
};
constexpr uint32_t kRim = kMaterial_RIM, kMirror = kMaterial_MIRROR;
Vec3 least(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 normalOf(const Vertex& v) { // see packNormal
    Vec3 n{float(v.normal[0]) / 32767, float(v.normal[1]) / 32767, 0};
    n.z = 1 - std::fabs(n.x) - std::fabs(n.y);
    if (n.z < 0) {
        const float x = n.x;
        n.x = (1 - std::fabs(n.y)) * (x >= 0 ? 1.0f : -1.0f), n.y = (1 - std::fabs(x)) * (n.y >= 0 ? 1.0f : -1.0f);
    }
    return normalize(n);
}
Vertex between(const Vertex& a, const Vertex& b, float t) {
    Vertex o = a;
    for (int k = 0; k < 3; k++) o.position[k] = lerp(a.position[k], b.position[k], t);
    const Vec3 n = lerp(normalOf(a), normalOf(b), t);
    packNormal(n.x, n.y, n.z, o.normal);
    for (int k : {0, 3}) o.colour[k] = uint8_t(lerp(float(a.colour[k]), float(b.colour[k]), t) + 0.5f);
    for (int k = 0; k < 2; k++) o.uv0[k] = lerp(a.uv0[k], b.uv0[k], t), o.uv1[k] = lerp(a.uv1[k], b.uv1[k], t);
    return o;
}
Vec3 most(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
uint32_t materialOf(const Vertex& v) { return reinterpret_cast<const uint8_t*>(&v)[17]; } // second byte of the colour
} // namespace

const std::vector<CarPaint>& carPaints(const std::string& car) { // colours as BMW calls them
    static const std::vector<CarPaint> e46 = {
        {"Laguna Seca Blue", {0.016f, 0.170f, 0.430f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Phoenix Yellow Metallic", {0.560f, 0.340f, 0.018f}, 0.70f, {0.210f, 0.070f, 0.004f}, 0.36f},
        {"Imola Red", {0.300f, 0.006f, 0.008f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Titanium Silver Metallic", {0.390f, 0.405f, 0.420f}, 0.85f, {0.120f, 0.130f, 0.140f}, 0.36f},
        {"Alpine White", {0.800f, 0.810f, 0.800f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Carbon Black Metallic", {0.007f, 0.010f, 0.024f}, 0.75f, {0.003f, 0.004f, 0.012f}, 0.36f},
        {"Jet Black", {0.008f, 0.008f, 0.009f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Steel Grey Metallic", {0.115f, 0.125f, 0.135f}, 0.82f, {0.034f, 0.038f, 0.044f}, 0.36f},
        {"Mystic Blue Metallic", {0.010f, 0.046f, 0.110f}, 0.80f, {0.002f, 0.010f, 0.030f}, 0.36f},
    };
    if (car == CarCatalogue::kM3) return e46;
    static const std::vector<CarPaint> skyline = { // as Nissan calls them
        {"Bayside Blue Metallic", {0.006f, 0.060f, 0.340f}, 0.72f, {0.004f, 0.016f, 0.110f}, 0.36f},
        {"Midnight Purple III", {0.055f, 0.016f, 0.105f}, 0.86f, {0.006f, 0.040f, 0.090f}, 0.34f},
        {"White Pearl", {0.780f, 0.785f, 0.770f}, 0.18f, {0.560f, 0.570f, 0.600f}, 0.38f},
        {"Black Pearl", {0.009f, 0.009f, 0.011f}, 0.62f, {0.005f, 0.004f, 0.007f}, 0.36f},
        {"Active Red", {0.380f, 0.008f, 0.010f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Sonic Silver Metallic", {0.430f, 0.440f, 0.450f}, 0.86f, {0.130f, 0.138f, 0.150f}, 0.36f},
        {"Athlete Silver Metallic", {0.215f, 0.225f, 0.240f}, 0.84f, {0.060f, 0.066f, 0.076f}, 0.36f},
        {"Millennium Jade Metallic", {0.215f, 0.225f, 0.165f}, 0.82f, {0.050f, 0.060f, 0.040f}, 0.36f},
        {"Silica Breath Metallic", {0.470f, 0.440f, 0.380f}, 0.84f, {0.150f, 0.125f, 0.095f}, 0.36f},
    };
    if (car == CarCatalogue::kSkyline) return skyline;
    static const std::vector<CarPaint> evo = { // as Mitsubishi calls them
        {"Rally Red", {0.420f, 0.010f, 0.008f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Electric Blue Metallic", {0.006f, 0.052f, 0.300f}, 0.76f, {0.003f, 0.014f, 0.095f}, 0.36f},
        {"Wicked White", {0.790f, 0.800f, 0.790f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Graphite Grey Metallic", {0.105f, 0.112f, 0.122f}, 0.82f, {0.030f, 0.034f, 0.040f}, 0.36f},
        {"Apex Silver Metallic", {0.420f, 0.432f, 0.440f}, 0.86f, {0.130f, 0.138f, 0.148f}, 0.36f},
        {"Tarmac Black Metallic", {0.008f, 0.008f, 0.010f}, 0.60f, {0.004f, 0.004f, 0.006f}, 0.36f},
        {"Lightning Yellow", {0.760f, 0.520f, 0.010f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Orange Flame Metallic", {0.640f, 0.150f, 0.006f}, 0.66f, {0.240f, 0.032f, 0.002f}, 0.35f},
        {"British Racing Green", {0.004f, 0.050f, 0.022f}, 0.62f, {0.001f, 0.010f, 0.006f}, 0.36f},
    };
    if (car == CarCatalogue::kEvo) return evo;
    static const std::vector<CarPaint> supra = { // as Toyota calls them
        {"Renaissance Red", {0.430f, 0.007f, 0.009f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Super White", {0.790f, 0.800f, 0.795f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Quicksilver Metallic", {0.360f, 0.365f, 0.375f}, 0.86f, {0.105f, 0.110f, 0.122f}, 0.36f},
        {"Black", {0.008f, 0.008f, 0.009f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Royal Sapphire Pearl", {0.006f, 0.030f, 0.210f}, 0.78f, {0.010f, 0.006f, 0.080f}, 0.35f},
        {"Anthracite Metallic", {0.082f, 0.088f, 0.098f}, 0.82f, {0.024f, 0.028f, 0.034f}, 0.36f},
        {"Baltic Blue Metallic", {0.008f, 0.085f, 0.230f}, 0.80f, {0.002f, 0.022f, 0.078f}, 0.36f},
        {"Deep Jewel Green", {0.004f, 0.058f, 0.040f}, 0.76f, {0.001f, 0.014f, 0.012f}, 0.36f},
        {"Candy Orange", {0.700f, 0.170f, 0.006f}, 0.62f, {0.300f, 0.040f, 0.002f}, 0.35f},
    };
    if (car == CarCatalogue::kSupra) return supra;
    static const std::vector<CarPaint> scania = {
        {"V8 Red", {0.400f, 0.007f, 0.008f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Aegean Blue Metallic", {0.006f, 0.060f, 0.310f}, 0.74f, {0.003f, 0.016f, 0.100f}, 0.36f},
        {"Chalk White", {0.780f, 0.790f, 0.780f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Ebony Black", {0.008f, 0.008f, 0.009f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Silver Metallic", {0.420f, 0.430f, 0.440f}, 0.86f, {0.130f, 0.138f, 0.148f}, 0.36f},
        {"Forest Green", {0.006f, 0.095f, 0.038f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Sun Yellow", {0.770f, 0.500f, 0.008f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Flame Orange Metallic", {0.660f, 0.140f, 0.006f}, 0.66f, {0.250f, 0.032f, 0.002f}, 0.35f},
        {"Royal Purple Metallic", {0.090f, 0.014f, 0.190f}, 0.80f, {0.020f, 0.006f, 0.090f}, 0.35f},
    };
    if (car == CarCatalogue::kScania) return scania;
    static const std::vector<CarPaint> smart = { // four of the factory, then what the tuner mixes
        {"Phat Red", {0.400f, 0.009f, 0.012f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Jack Black", {0.008f, 0.008f, 0.009f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Lite White", {0.780f, 0.790f, 0.780f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Star Blue Metallic", {0.008f, 0.075f, 0.330f}, 0.78f, {0.003f, 0.016f, 0.095f}, 0.36f},
        {"Bay Grey Metallic", {0.170f, 0.180f, 0.190f}, 0.82f, {0.045f, 0.050f, 0.056f}, 0.36f},
        {"Lemon Yellow", {0.780f, 0.560f, 0.008f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Candy Pink", {0.760f, 0.070f, 0.270f}, 0.35f, {0.300f, 0.040f, 0.200f}, 0.34f},
        {"Acid Green", {0.210f, 0.680f, 0.014f}, 0.0f, {0, 0, 0}, 0.40f},
        {"Orange Flame Metallic", {0.640f, 0.135f, 0.006f}, 0.70f, {0.260f, 0.030f, 0.002f}, 0.34f},
    };
    if (car == CarCatalogue::kSmart) return smart;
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
const std::vector<CarLeather>& carLeathers(const std::string& car) {
    static const std::vector<CarLeather> e46 = {
        {"Black", {0.018f, 0.0175f, 0.017f}},
        {"Imola Red", {0.210f, 0.008f, 0.010f}},
        {"Cinnamon", {0.230f, 0.080f, 0.026f}},
        {"Grey", {0.260f, 0.262f, 0.265f}},
    };
    if (car == CarCatalogue::kM3) return e46;
    static const std::vector<CarLeather> skyline = {
        {"Black", {0.018f, 0.0175f, 0.018f}},
        {"Grey", {0.075f, 0.076f, 0.080f}},
        {"Red", {0.215f, 0.010f, 0.012f}},
        {"Blue", {0.020f, 0.046f, 0.150f}},
    };
    if (car == CarCatalogue::kSkyline) return skyline;
    static const std::vector<CarLeather> evo = { // Recaro: cloth and Alcantara
        {"Black", {0.020f, 0.0195f, 0.020f}},
        {"Red", {0.230f, 0.010f, 0.012f}},
        {"Blue", {0.018f, 0.050f, 0.170f}},
        {"Grey", {0.085f, 0.086f, 0.090f}},
    };
    if (car == CarCatalogue::kEvo) return evo;
    static const std::vector<CarLeather> supra = {
        {"Black", {0.019f, 0.0185f, 0.019f}},
        {"Ivory", {0.460f, 0.400f, 0.300f}},
        {"Red", {0.220f, 0.010f, 0.012f}},
        {"Grey", {0.085f, 0.086f, 0.090f}},
    };
    static const std::vector<CarLeather> scania = {
        {"Black", {0.020f, 0.0195f, 0.019f}},
        {"V8 Red", {0.230f, 0.010f, 0.012f}},
        {"Cognac", {0.260f, 0.100f, 0.034f}},
        {"Grey", {0.240f, 0.242f, 0.246f}},
    };
    if (car == CarCatalogue::kScania) return scania;
    if (car == CarCatalogue::kSupra) return supra;
    static const std::vector<CarLeather> smart = {
        {"Black", {0.018f, 0.0175f, 0.018f}},
        {"Red", {0.260f, 0.012f, 0.014f}},
        {"White", {0.560f, 0.555f, 0.540f}},
        {"Lime", {0.180f, 0.420f, 0.020f}},
    };
    if (car == CarCatalogue::kSmart) return smart;
    static const std::vector<CarLeather> list = {
        {"Kyalami Orange", {0.300f, 0.085f, 0.022f}},
        {"Black", {0.018f, 0.0175f, 0.017f}},
        {"Silverstone", {0.420f, 0.410f, 0.390f}},
        {"Yas Marina Blue", {0.045f, 0.135f, 0.230f}},
    };
    return list;
}

void CarRenderer::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry, const std::string& car) {
    m_car = car;
    const std::string folder = "cars/" + car + "/";
    m_device = &device;
    m_pipelines = &pipelines;
    m_geometry = &geometry;
    m_model = AssetManager::model(folder + "car");
    for (const char* t : kTextures) m_textures.push_back(assets.texture(t));
    static const char* const signs[] = {"car_symbols_a", "e46_symbols_a", "r34_symbols_a", "smart_symbols_a", "evo_symbols_a", "supra_symbols_a", "scania_symbols_a"};
    m_kind = std::max(CarCatalogue::detail(car), 0);
    m_textures.back() = assets.texture(signs[m_kind]); // its own signs
    m_signs2 = assets.texture("e46_symbols_a");
    static const char* const wheels[4] = {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"};
    for (const ModelPart& s : m_model.parts) m_pieces |= s.name == "door_l";
    static const struct { const char* name; CarPiece piece; float most; } hinges[] = {{"@hinge_hood", CarPiece::Hood, 0.95f}, {"@hinge_trunk", CarPiece::Trunk, -1.15f}, {"@hinge_door_l", CarPiece::DoorLeft, -1.10f}, {"@hinge_door_r", CarPiece::DoorRight, 1.10f}, {"@hinge_door_rl", CarPiece::RearDoorLeft, -1.15f}, {"@hinge_door_rr", CarPiece::RearDoorRight, 1.15f}};
    for (const ModelPart& s : m_model.parts) {
        if (s.name == "@hinge_hood_2") m_hinge2[int(CarPiece::Hood)] = {true, s.lo, {s.extra[0], s.extra[1], s.extra[2]}, -1.05f};
        if (s.name == "@hinge_trunk_2") m_hinge2[int(CarPiece::Trunk)] = {true, s.lo, {s.extra[0], s.extra[1], s.extra[2]}, 1.50f};
    }
    for (const ModelPart& s : m_model.parts)
        for (const auto& h : hinges)
            if (s.name == h.name) m_hinge[int(h.piece)] = {true, s.lo, {s.extra[0], s.extra[1], s.extra[2]}, h.most};
    for (const ModelPart& s : m_model.parts) {
        if (!s.indexCount) continue;
        if (m_pieces) {
            named(s);
            continue;
        }
        Part p;
        p.source = &s;
        p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
        if (s.name == "body_glass") p.kind = Kind::Glass;
        if (s.name == "steering") p.kind = Kind::Steering;
        if (s.name == "hood_lining") p.piece = CarPiece::Hood; // tools/build_bay.py
        for (int w = 0; w < 4; w++)
            if (s.name == wheels[w]) {
                p.kind = Kind::Wheel;
                p.wheel = w;
                m_wheelCentre[w] = p.pivot;
            }
        if (s.name.starts_with("left_door") || s.name.starts_with("right_door")) { // tools/cut_doors.py
            p.piece = s.name[0] == 'l' ? CarPiece::DoorLeft : CarPiece::DoorRight;
            if (s.name.ends_with("_glass")) p.kind = Kind::Glass;
            m_hinge[int(p.piece)] = {true, {p.piece == CarPiece::DoorLeft ? -0.845f : 0.845f, 0.55f, -0.715f}, {p.piece == CarPiece::DoorLeft ? 0.03f : -0.03f, 1, 0}, p.piece == CarPiece::DoorLeft ? -1.10f : 1.10f};
            m_parts.push_back(p);
            continue;
        }
        if (s.name == "body" || p.kind == Kind::Glass) {
            cut(p);
            continue;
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
    m_axis = markerDirection("steering_axis");
    m_pipeZ = marker("exhaust_1").z - 0.12f;
    for (const ModelPart& q : m_model.parts)
        if (q.name.starts_with("@exhaust_")) m_pipes.push_back(q.lo);
    m_dialAxis = markerDirection("dials");
    pipes(pipelines);
    if (m_pieces) return extras(folder);
    m_hinge[int(CarPiece::Hood)] = {true, {0, 0.95f, -0.80f}, {1, 0, 0}, 1.12f};
    m_hinge[int(CarPiece::Trunk)] = {true, {0, 1.02f, 1.74f}, {1, 0, 0}, -1.05f};
    extras(folder);
}

void CarRenderer::initDials(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, GeometryPool& geometry) {
    m_device = &device, m_pipelines = &pipelines, m_geometry = &geometry;
    m_pieces = true, m_kind = 1; // the print is lit like that of the M3
    m_model = AssetManager::model("cars/dials"); // made by tools/build_dials.py; names: car/part
    for (const char* t : kTextures) m_textures.push_back(assets.texture(t));
    for (const ModelPart& s : m_model.parts) {
        const size_t cut = s.name.find('/');
        const std::string car = s.name.substr(0, cut), name = s.name.substr(cut + 1);
        size_t set = size_t(std::find(m_sets.begin(), m_sets.end(), car) - m_sets.begin());
        if (set == m_sets.size()) m_sets.push_back(car), m_setAxis.push_back({0, 0, 1});
        if (name == "@") m_setAxis[set] = {s.extra[0], s.extra[1], s.extra[2]};
        if (!s.indexCount) continue;
        Part p;
        p.source = &s;
        p.set = int(set);
        p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
        if (name.ends_with("_glass")) p.kind = Kind::Glass;
        if (name.starts_with("needle")) p.kind = Kind::Needle, p.wheel = name[6] - '0';
        m_parts.push_back(p);
    }
    pipes(pipelines);
}

bool CarRenderer::showDials(const std::string& car) {
    const auto it = std::find(m_sets.begin(), m_sets.end(), car);
    if (it == m_sets.end()) return false;
    if (m_set != int(it - m_sets.begin())) m_first = true;
    m_set = int(it - m_sets.begin());
    m_dialAxis = m_setAxis[size_t(m_set)];
    return true;
}

void CarRenderer::extras(const std::string& folder) { // parts that can be mounted
    static const char* const wheels[4] = {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"};
    m_extra = AssetManager::model(folder + "tuning"); // made by tools/build_tuning.py
    static const struct { const char* name; Tune place; int option; CarPiece piece; } extras[] = {
        {"splitter", Tune::Splitter, 1, CarPiece::FrontBumper}, {"skirts", Tune::Skirts, 1, CarPiece::Body}, {"lip", Tune::Spoiler, 1, CarPiece::Trunk}, {"wing", Tune::Spoiler, 2, CarPiece::Trunk}, {"diffuser", Tune::Diffuser, 1, CarPiece::RearBumper},
        {"canards", Tune::Bumper, 1, CarPiece::FrontBumper}, {"cooler1", Tune::Cooler, 1, CarPiece::Body}, {"cooler2", Tune::Cooler, 2, CarPiece::Body}, {"super", Tune::Charger, 1, CarPiece::Body}, {"turbo", Tune::Charger, 2, CarPiece::Body}, {"turbos", Tune::Charger, 3, CarPiece::Body},
        {"swap1", Tune::Swap, 1, CarPiece::Body}, {"swap2", Tune::Swap, 2, CarPiece::Body}, {"swap3", Tune::Swap, 3, CarPiece::Body}, {"swap4", Tune::Swap, 4, CarPiece::Body}, {"swap5", Tune::Swap, 5, CarPiece::Body}, {"swap6", Tune::Swap, 6, CarPiece::Body},
        // tools/build_smart_parts.py
        {"kit1_f", Tune::Kit, 1, CarPiece::FrontBumper}, {"kit1_s", Tune::Kit, 1, CarPiece::Body}, {"kit1_r", Tune::Kit, 1, CarPiece::RearBumper}, {"kit1_h", Tune::Kit, 1, CarPiece::Hood}, {"kit1_t", Tune::Kit, 1, CarPiece::Trunk},
        {"kit2_f", Tune::Kit, 2, CarPiece::FrontBumper}, {"kit2_s", Tune::Kit, 2, CarPiece::Body}, {"kit2_r", Tune::Kit, 2, CarPiece::RearBumper}, {"kit2_h", Tune::Kit, 2, CarPiece::Hood}, {"kit2_t", Tune::Kit, 2, CarPiece::Trunk}, {"kit2_b", Tune::Kit, 2, CarPiece::Body},
        {"doors1_l", Tune::DoorSound, 1, CarPiece::DoorLeft}, {"doors1_r", Tune::DoorSound, 1, CarPiece::DoorRight}, {"doors2_l", Tune::DoorSound, 2, CarPiece::DoorLeft}, {"doors2_r", Tune::DoorSound, 2, CarPiece::DoorRight},
        {"boot1", Tune::BootSound, 1, CarPiece::Body}, {"boot2", Tune::BootSound, 2, CarPiece::Body}, {"front1", Tune::NoseSound, 1, CarPiece::Hood}, {"roof1", Tune::RoofSound, 1, CarPiece::Body}, {"roof2", Tune::RoofSound, 2, CarPiece::Body},
        {"wing2", Tune::Spoiler, 3, CarPiece::Body}, {"neon", Tune::Neon, -1, CarPiece::Body}};
    for (const ModelPart& s : m_extra.parts) {
        if (s.name.starts_with("@hole_")) { // where a loudspeaker stands in a panel
            for (const auto& e : extras)
                if (s.name.substr(6) == e.name) m_holes.push_back({e.place, e.option, e.piece, Vec4(s.lo, s.extra[3])});
            continue;
        }
        Part p;
        p.source = &s;
        p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
        for (const auto& e : extras)
            if (s.name == e.name) p.place = e.place, p.option = e.option, p.piece = e.piece;
        if (m_kind == 3 && p.place == Tune::Spoiler) p.piece = CarPiece::Body; // on its roof, above the rear window
        p.second = m_kind == 3 && p.piece == CarPiece::Trunk;                  // names on the lower flap
        if (const size_t a = s.name.find('_'); m_kind == 6 && a != std::string::npos) // the lorry: place_option, then where it hangs
            for (int k = kLorryTunes; k < kTunes; k++)
                if (s.name.substr(0, a) == tunePlace(Tune(k)).id) {
                    static const struct { const char* end; CarPiece piece; } ends[] = {{"_h", CarPiece::Hood}, {"_f", CarPiece::FrontBumper}, {"_dl", CarPiece::DoorLeft}, {"_dr", CarPiece::DoorRight}, {"_ml", CarPiece::MirrorLeft}, {"_mr", CarPiece::MirrorRight}};
                    p.place = Tune(k), p.option = s.name[a + 1] - '0';
                    for (const auto& e : ends)
                        if (s.name.ends_with(e.end)) p.piece = e.piece;
                    for (int w = 0; w < 4; w++)
                        if (Tune(k) == Tune::Nuts && s.name.ends_with(wheels[w] + 5)) p.kind = Kind::Wheel, p.wheel = w;
                }
        for (int w = 0; w < 4; w++)
            if (s.name.starts_with("rim") && s.name.ends_with(wheels[w] + 5)) p.kind = Kind::Wheel, p.wheel = w, p.place = Tune::Wheels, p.option = s.name[3] - '0';
        if (p.place == Tune::Count) fatal("tuning.gcm has a part that this version does not know: " + s.name);
        m_parts.push_back(p);
    }
    // Where the mirrors are: left, inside, right
    Vec3 low[3], high[3];
    int found[3] = {};
    for (const ModelPart& q : m_model.parts)
        for (uint32_t i = 0; i < q.vertexCount && !q.name.starts_with("wheel"); i++) {
            const Vertex& v = m_model.vertices[q.firstVertex + i];
            if (materialOf(v) != kMirror) continue;
            const Vec3 at{v.position[0], v.position[1], v.position[2]};
            const int k = at.x < -0.5f ? 0 : (at.x > 0.5f ? 2 : 1);
            if (!found[k]++) low[k] = high[k] = at;
            low[k] = {std::min(low[k].x, at.x), std::min(low[k].y, at.y), std::min(low[k].z, at.z)}, high[k] = {std::max(high[k].x, at.x), std::max(high[k].y, at.y), std::max(high[k].z, at.z)};
        }
    for (int k = 0; k < 3; k++) {
        m_mirror[k] = Vec4((low[k] + high[k]) * 0.5f, found[k] ? 1.0f : 0.0f);
        log::info("%s: mirror %d at %.2f %.2f %.2f, %d corners, size %.2f %.2f %.2f", m_car.c_str(), k, double(m_mirror[k].x), double(m_mirror[k].y), double(m_mirror[k].z), found[k], double(high[k].x - low[k].x), double(high[k].y - low[k].y), double(high[k].z - low[k].z));
    }
}

void CarRenderer::named(const ModelPart& s) {
    static const struct { const char* name; CarPiece piece; } pieces[] = {{"door_l", CarPiece::DoorLeft}, {"door_r", CarPiece::DoorRight}, {"door_rl", CarPiece::RearDoorLeft}, {"door_rr", CarPiece::RearDoorRight}, {"hood", CarPiece::Hood}, {"trunk", CarPiece::Trunk}, {"bumper_f", CarPiece::FrontBumper}, {"bumper_r", CarPiece::RearBumper}, {"mirror_l", CarPiece::MirrorLeft}, {"mirror_r", CarPiece::MirrorRight}};
    static const char* const wheels[4] = {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"};
    Part p;
    p.source = &s;
    p.pivot = {s.extra[0], s.extra[1], s.extra[2]};
    const bool glass = s.name.ends_with("_glass");
    const std::string name = glass ? s.name.substr(0, s.name.size() - 6) : s.name;
    if (glass) p.kind = Kind::Glass;
    if (name == "steering") p.kind = Kind::Steering;
    static const char* const needles[4] = {"needle_speed", "needle_rpm", "needle_fuel", "needle_oil"};
    for (int k = 0; k < 4; k++)
        if (name == needles[k]) p.kind = Kind::Needle, p.wheel = k;
    for (const auto& q : pieces)
        if (name == q.name) p.piece = q.piece;
    static const struct { const char* name; Tune place; CarPiece piece; } factory[] = {{"splitter_0", Tune::Splitter, CarPiece::FrontBumper}, {"spoiler_0", Tune::Spoiler, CarPiece::Trunk}, {"diffuser_0", Tune::Diffuser, CarPiece::RearBumper}, {"skirts_0", Tune::Skirts, CarPiece::Body}, {"cooler_0", Tune::Cooler, CarPiece::Body}, {"boot_0", Tune::BootSound, CarPiece::Body}};
    for (const auto& q : factory) // goes when another one is mounted
        if (name == q.name) p.place = m_kind == 3 && q.place != Tune::BootSound ? Tune::Kit : q.place, p.piece = q.piece;
    if (name == "hood_2" || name == "trunk_2") p.piece = name[0] == 'h' ? CarPiece::Hood : CarPiece::Trunk, p.second = true;
    for (int w = 0; w < 4; w++)
        if (name == wheels[w]) p.kind = Kind::Wheel, p.wheel = w, m_wheelCentre[w] = p.pivot;
    if (p.kind == Kind::Wheel) { // the rim is a part of its own
        Part rim = p;
        rim.place = Tune::Wheels;
        for (uint32_t i = 0; i + 2 < s.indexCount; i += 3) {
            const uint32_t* t = &m_model.indices[s.firstIndex + i];
            const uint32_t m = materialOf(m_model.vertices[s.firstVertex + t[0]]);
            auto& to = m == kRim || (m_kind > 1 && (m == kMaterial_CHROME || m == kMaterial_REFLECTOR || m == kMaterial_BADGE || m == kMaterial_SYMBOL)) ? rim.indices : p.indices; // nuts and letters too
            to.insert(to.end(), t, t + 3);
        }
        m_parts.push_back(rim);
    }
    if (p.kind == Kind::Body && p.place == Tune::Count && !p.second) {
        Vec3 lo = s.lo, hi = s.hi;
        m_middleOf[int(p.piece)] = (lo + hi) * 0.5f, m_halfOf[int(p.piece)] = (hi - lo) * 0.5f;
    }
    m_parts.push_back(p);
}

void CarRenderer::pipes(GraphicsPipeline& pipelines) {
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

// ------------------------------------------------------------ the pieces of the body
Mat4 CarRenderer::hanging(CarPiece piece, const CarOpen& open, bool second) const {
    auto about = [](Vec3 p, Vec3 axis, float a) { return translation(p) * rotation(axis, a) * translation(p * -1.0f); };
    if (second) { // the lower flap folds down first, then the upper one goes up; the cover of the engine only when both are out of its way
        const Hinge& q = m_hinge2[int(piece)];
        const float way = piece == CarPiece::Trunk ? saturate(std::max(open.trunk, open.hood) * 2.5f) : saturate(open.hood * 2 - 1);
        return q.there && way > 0 ? about(q.at, q.axis, way * q.most) : Mat4();
    }
    const Hinge& h = m_hinge[int(piece)];
    const bool loose = m_broken && m_damage.piece[size_t(piece)] == 1, own = m_kind > 1;
    const Vec3 mid = m_middleOf[int(piece)], half = m_halfOf[int(piece)];
    switch (piece) {
    case CarPiece::Hood: return about(h.at, h.axis, std::max(open.hood * h.most, m_broken ? m_damage.hood : 0.0f));
    case CarPiece::Trunk: return about(h.at, h.axis, std::min((m_kind == 3 ? saturate(std::max(open.trunk, open.hood) * 1.6f - 0.6f) : open.trunk) * h.most, m_broken ? -m_damage.trunk : 0.0f));
    case CarPiece::DoorLeft: return h.there && open.door[0] > 0 ? about(h.at, h.axis, open.door[0] * h.most) : Mat4();
    case CarPiece::DoorRight: return h.there && open.door[1] > 0 ? about(h.at, h.axis, open.door[1] * h.most) : Mat4();
    case CarPiece::RearDoorLeft: return h.there && open.rear[0] > 0 ? about(h.at, h.axis, open.rear[0] * h.most) : Mat4();
    case CarPiece::RearDoorRight: return h.there && open.rear[1] > 0 ? about(h.at, h.axis, open.rear[1] * h.most) : Mat4();
    case CarPiece::FrontBumper: return loose ? about(own ? Vec3{m_damage.leanFront * half.x * 0.85f, mid.y + half.y * 0.4f, mid.z} : Vec3{m_damage.leanFront * 0.75f, 0.55f, -1.95f}, {0, 0, 1}, m_damage.leanFront * 0.070f) * translation({0, 0, -0.025f}) : Mat4();
    case CarPiece::RearBumper: return loose ? about(own ? Vec3{m_damage.leanRear * half.x * 0.85f, mid.y + half.y * 0.4f, mid.z} : Vec3{m_damage.leanRear * 0.75f, 0.60f, 2.10f}, {0, 0, 1}, m_damage.leanRear * 0.080f) * translation({0, 0, 0.03f}) : Mat4();
    case CarPiece::MirrorLeft: return hanging(CarPiece::DoorLeft, open) * (loose ? about(own ? mid + Vec3{half.x, -half.y * 0.5f, 0} : Vec3{-0.885f, 0.90f, -0.42f}, {0, 0, 1}, 0.85f) : Mat4());
    case CarPiece::MirrorRight: return hanging(CarPiece::DoorRight, open) * (loose ? about(own ? mid + Vec3{-half.x, -half.y * 0.5f, 0} : Vec3{0.885f, 0.90f, -0.42f}, {0, 0, 1}, -0.85f) : Mat4());
    default: return Mat4();
    }
}

void CarRenderer::cut(const Part& whole) {
    const ModelPart& s = *whole.source;
    const Vertex* v = &m_model.vertices[s.firstVertex];
    const uint32_t* index = &m_model.indices[s.firstIndex];
    auto place = [&](uint32_t i) { return Vec3{v[i].position[0], v[i].position[1], v[i].position[2]}; };
    // What hangs together: corners at the same place are the same corner
    std::vector<uint32_t> root(s.vertexCount);
    std::unordered_map<uint64_t, uint32_t> at;
    at.reserve(s.vertexCount);
    for (uint32_t i = 0; i < s.vertexCount; i++) {
        const Vec3 p = place(i);
        auto cell = [](float x) { return uint64_t(int64_t(std::lround(x * 10000)) + 100000) & 0x1FFFFF; };
        root[i] = at.try_emplace(cell(p.x) | cell(p.y) << 21 | cell(p.z) << 42, i).first->second;
    }
    auto find = [&](uint32_t i) {
        while (root[i] != i) i = root[i] = root[root[i]];
        return i;
    };
    for (uint32_t i = 0; i + 2 < s.indexCount; i += 3) {
        const uint32_t a = find(index[i]);
        root[find(index[i + 1])] = a;
        root[find(index[i + 2])] = find(a);
    }
    struct Box { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; };
    std::unordered_map<uint32_t, Box> boxes;
    for (uint32_t i = 0; i < s.indexCount; i++) {
        Box& b = boxes[find(index[i])];
        b.lo = least(b.lo, place(index[i])), b.hi = most(b.hi, place(index[i]));
    }
    // Triangles are divided where the edges of the bumpers are
    struct Triangle { uint32_t corner[3], part; };
    std::vector<Vertex> all(v, v + s.vertexCount);
    std::vector<Triangle> list;
    list.reserve(s.indexCount / 3 + 4000);
    for (uint32_t i = 0; i + 2 < s.indexCount; i += 3) list.push_back({{index[i], index[i + 1], index[i + 2]}, find(index[i])});
    auto divide = [&](int axis, float value, float zFrom, float zTo) {
        const size_t count = list.size();
        for (size_t i = 0; i < count; i++) {
            const Triangle t = list[i];
            const float z = all[t.corner[0]].position[2];
            if (z < zFrom || z > zTo || all[t.corner[0]].colour[2] > 127) continue;
            float d[3];
            int above = 0;
            for (int k = 0; k < 3; k++) d[k] = all[t.corner[k]].position[axis] - value, above += d[k] > 0;
            if (above == 0 || above == 3 || std::min({std::fabs(d[0]), std::fabs(d[1]), std::fabs(d[2])}) < 1e-5f) continue;
            int lone = 0; // the corner that is alone on its side
            for (int k = 0; k < 3; k++)
                if ((d[k] > 0) == (above == 1)) lone = k;
            const uint32_t a = t.corner[lone], b = t.corner[(lone + 1) % 3], c = t.corner[(lone + 2) % 3], ab = uint32_t(all.size()), ac = ab + 1;
            const float da = d[lone], db = d[(lone + 1) % 3], dc = d[(lone + 2) % 3];
            const Vertex one = between(all[a], all[b], da / (da - db)), two = between(all[a], all[c], da / (da - dc));
            all.push_back(one);
            all.push_back(two);
            list[i] = {{a, ab, ac}, t.part};
            list.push_back({{ab, b, c}, t.part});
            list.push_back({{ab, c, ac}, t.part});
        }
    };
    constexpr float kFront = -1.775f, kFrontTop = 0.70f, kRear = 1.80f, kRearTop = 0.66f, kCornerTop = 0.735f, kCorner = 0.6f;
    if (whole.kind == Kind::Body) {
        divide(2, kFront, -2.4f, -1.5f);
        divide(1, kFrontTop, -2.4f, -1.7f);
        divide(2, kRear, 1.6f, 2.5f);
        divide(0, kCorner, 1.7f, 2.5f);
        divide(0, -kCorner, 1.7f, 2.5f);
        divide(1, kRearTop, 1.7f, 2.5f);
        divide(1, kCornerTop, 1.7f, 2.5f);
    }
    auto at3 = [&](uint32_t i) { return Vec3{all[i].position[0], all[i].position[1], all[i].position[2]}; };
    std::vector<Triangle> piece[kPieces];
    for (const Triangle& t : list) {
        const Vec3 c = (at3(t.corner[0]) + at3(t.corner[1]) + at3(t.corner[2])) * (1 / 3.0f);
        const Box& b = boxes[t.part];
        const Vertex& first = all[t.corner[0]];
        const uint32_t m = materialOf(first);
        const bool lamp = (m >= kMaterial_LED_DAY && m <= kMaterial_LAMP_TURN) || m == kMaterial_CHROME || m == kMaterial_HEADGLASS;
        const Vec3 mid = (b.lo + b.hi) * 0.5f;
        CarPiece to = CarPiece::Body;
        if (first.colour[2] > 127) to = CarPiece::Body; // the cabin
        else if (std::fabs(c.x) > 0.875f && c.y > 0.875f && c.z > -0.68f && c.z < -0.12f) to = c.x < 0 ? CarPiece::MirrorLeft : CarPiece::MirrorRight;
        else if (b.lo.y > 0.69f && b.hi.z < -0.70f && b.lo.z < -2.05f && std::fabs(mid.x) < 0.1f && !lamp) to = CarPiece::Hood;
        else if (b.lo.z > 1.65f && b.lo.y > 0.64f && std::fabs(b.lo.x) < 0.63f && std::fabs(b.hi.x) < 0.63f) to = CarPiece::Trunk;
        else if (lamp || m == kMaterial_EXHAUST || m == kMaterial_CALIPER || (b.lo.z > -2.135f && b.hi.z < -1.9f)) to = CarPiece::Body;
        else if (m == kMaterial_PLASTIC && b.hi.x - b.lo.x > 1.0f && b.hi.x - b.lo.x < 1.5f) to = CarPiece::Body; // what is behind the bumpers
        else if (c.z < kFront && c.y < kFrontTop) to = CarPiece::FrontBumper;
        else if (c.z > kRear && c.y < (std::fabs(c.x) > kCorner ? kCornerTop : kRearTop)) to = CarPiece::RearBumper;
        piece[int(to)].push_back(t);
    }
    for (int k = 0; k < kPieces; k++) {
        if (piece[k].empty()) continue;
        Part front = whole, back = whole;
        front.piece = back.piece = CarPiece(k);
        back.inner = true;
        std::unordered_map<uint32_t, uint32_t> number, behind;
        for (const Triangle& t : piece[k]) {
            for (uint32_t c : t.corner) {
                auto [it, fresh] = number.try_emplace(c, uint32_t(front.vertices.size()));
                if (fresh) front.vertices.push_back(all[c]);
                front.indices.push_back(it->second);
            }
            // The back of the metal, black, 2.5 mm behind it: seen through the gaps of a broken car
            const Vertex& f = all[t.corner[0]];
            const uint32_t m = materialOf(f);
            if (whole.kind != Kind::Body || f.colour[2] > 127 || (m != kMaterial_PAINT && m != kMaterial_GLOSS && m != kMaterial_CARBON && m != kMaterial_PLASTIC)) continue;
            if (k == 0 && std::fabs(f.position[2]) < 0.9f) continue;
            for (int c : {0, 2, 1}) {
                auto [it, fresh] = behind.try_emplace(t.corner[c], uint32_t(back.vertices.size()));
                if (fresh) {
                    Vertex w = all[t.corner[c]];
                    const Vec3 n = normalOf(w);
                    w.position[0] -= n.x * 0.0025f, w.position[1] -= n.y * 0.0025f, w.position[2] -= n.z * 0.0025f;
                    packNormal(-n.x, -n.y, -n.z, w.normal);
                    w.colour[0] /= 2, w.colour[1] = uint8_t(kMaterial_PLASTIC), w.colour[3] /= 2;
                    back.vertices.push_back(w);
                }
                back.indices.push_back(it->second);
            }
        }
        if (whole.kind == Kind::Body) {
            Box b;
            for (const Vertex& w : front.vertices) b.lo = least(b.lo, {w.position[0], w.position[1], w.position[2]}), b.hi = most(b.hi, {w.position[0], w.position[1], w.position[2]});
            m_middleOf[k] = (b.lo + b.hi) * 0.5f, m_halfOf[k] = (b.hi - b.lo) * 0.5f;
            if (k == 0) frame(back.vertices, back.indices);
        }
        m_parts.push_back(std::move(front));
        if (!back.indices.empty()) m_parts.push_back(std::move(back));
    }
}

// What stands behind the bumpers and below the hood: crash beams, coolers, the cover of the engine
void CarRenderer::frame(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const {
    auto box = [&](Vec3 lo, Vec3 hi, uint32_t material, int light, float bow = 0) { // bow: how far the middle stands in front of the ends
        const Vec3 mid = (lo + hi) * 0.5f, half = (hi - lo) * 0.5f;
        const int across = bow != 0 ? 12 : 1;
        for (int side = 0; side < 6; side++) {
            const int axis = side / 2;
            const float sign = side & 1 ? 1.0f : -1.0f;
            Vec3 n{axis == 0 ? sign : 0, axis == 1 ? sign : 0, axis == 2 ? sign : 0};
            const Vec3 u = axis == 0 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, w = cross(n, u);
            const int columns = axis == 0 ? 1 : across;
            const uint32_t base = uint32_t(vertices.size());
            for (int c = 0; c <= columns; c++)
                for (int e = -1; e <= 1; e += 2) {
                    const Vec3 q = n + u * (2 * float(c) / float(columns) - 1) + w * float(e);
                    Vertex v{};
                    const float x = mid.x + q.x * half.x;
                    v.position[0] = x, v.position[1] = mid.y + q.y * half.y, v.position[2] = mid.z + q.z * half.z + bow * (1 - q.x * q.x);
                    packNormal(n.x, n.y, n.z, v.normal);
                    v.colour[0] = uint8_t(light), v.colour[1] = uint8_t(material), v.colour[3] = uint8_t(light);
                    v.uv0[0] = x * 2, v.uv0[1] = v.position[1] * 2;
                    vertices.push_back(v);
                }
            for (int c = 0; c < columns; c++) {
                const uint32_t a = base + uint32_t(c) * 2;
                for (uint32_t i : {a, a + 2, a + 3, a, a + 3, a + 1}) indices.push_back(i);
            }
        }
    };
    box({-0.62f, 0.44f, -2.03f}, {0.62f, 0.545f, -1.95f}, kMaterial_ALU, 170, -0.09f); // front beam and its supports
    for (float x : {-0.52f, 0.52f}) box({x - 0.05f, 0.42f, -1.98f}, {x + 0.05f, 0.56f, -1.35f}, kMaterial_ALU, 110);
    box({-0.40f, 0.22f, -1.93f}, {0.40f, 0.67f, -1.89f}, kMaterial_PLASTIC, 70); // cooler
    for (int i = 0; i < 30; i++) box({-0.38f, 0.232f + 0.0145f * float(i), -1.945f}, {0.38f, 0.237f + 0.0145f * float(i), -1.93f}, kMaterial_ALU, 90);
    box({-0.74f, 0.60f, -1.92f}, {0.74f, 0.64f, -0.80f}, kMaterial_PLASTIC, 60); // engine room
    box({-0.24f, 0.64f, -1.66f}, {0.24f, 0.755f, -0.95f}, kMaterial_PLASTIC, 90);
    box({-0.17f, 0.755f, -1.60f}, {0.17f, 0.768f, -1.02f}, kMaterial_CARBON, 90);
    for (float x : {-0.56f, 0.56f}) box({x - 0.10f, 0.64f, -1.55f}, {x + 0.10f, 0.72f, -1.30f}, kMaterial_ALU, 70);
    box({-0.60f, 0.42f, 2.06f}, {0.60f, 0.53f, 2.13f}, kMaterial_ALU, 170, 0.07f); // rear beam, the sheet of the boot behind it
    box({-0.80f, 0.40f, 1.86f}, {0.80f, 0.72f, 1.88f}, kMaterial_PLASTIC, 80);
}

void CarRenderer::reduce() {
    std::vector<std::future<void>> work;
    for (Part& p : m_parts)
        work.push_back(std::async(std::launch::async, [this, &p] {
            const Model& m = p.source >= m_model.parts.data() && p.source < m_model.parts.data() + m_model.parts.size() ? m_model : m_extra;
            const Vertex* v = p.vertices.empty() ? &m.vertices[p.source->firstVertex] : p.vertices.data();
            const size_t vertices = p.vertices.empty() ? p.source->vertexCount : p.vertices.size();
            const uint32_t* index = p.indices.empty() ? &m.indices[p.source->firstIndex] : p.indices.data();
            const size_t count = p.indices.empty() ? p.source->indexCount : p.indices.size();
            if (count < 900) return;
            static const float share[2] = {0.30f, 0.12f}, error[2] = {0.012f, 0.022f};
            // Where the surface bends and how much light reaches it count too: otherwise large triangles carry the shade of a groove across a smooth panel
            struct Look { float normal[3], light[2], bent[2]; };
            static const float weight[7] = {0.7f, 0.7f, 0.7f, 0.9f, 0.9f, 0.25f, 0.25f};
            std::vector<Look> look(vertices);
            for (size_t i = 0; i < vertices; i++) {
                float x = float(v[i].normal[0]) / 32767, y = float(v[i].normal[1]) / 32767;
                const float z = 1 - std::fabs(x) - std::fabs(y), t = std::max(-z, 0.0f);
                x += x >= 0 ? -t : t, y += y >= 0 ? -t : t;
                const Vec3 n = normalize(Vec3{x, y, z});
                look[i] = {{n.x, n.y, n.z}, {float(v[i].colour[0]) / 255, float(v[i].colour[3]) / 255}, {v[i].uv1[0], v[i].uv1[1]}};
            }
            for (int k = 0; k < 2; k++) {
                std::vector<uint32_t>& to = p.lessIndices[k];
                to.resize(count);
                to.resize(meshopt_simplifyWithAttributes(to.data(), index, count, v->position, vertices, sizeof(Vertex), look[0].normal, sizeof(Look), weight, 7, nullptr, std::max<size_t>(size_t(float(count) * share[k]) / 3 * 3, 300), error[k], 0, nullptr));
                if (to.size() < 3) { // too small to be seen from there
                    to.assign(index, index + 3);
                }
                p.lessVertices[k].resize(vertices);
                p.lessVertices[k].resize(meshopt_optimizeVertexFetch(p.lessVertices[k].data(), to.data(), to.size(), v, vertices, sizeof(Vertex)));
            }
        }));
    for (auto& w : work) w.get();
    log::info("%s: %zu triangles, %zu from 14 m, %zu from 38 m", m_car.c_str(), triangles(0), triangles(1), triangles(2));
}

size_t CarRenderer::triangles(int level) const {
    size_t sum = 0;
    for (const Part& p : m_parts) {
        if (p.place != Tune::Count && p.option != 0) continue; // as from the factory
        const size_t all = p.indices.empty() ? p.source->indexCount : p.indices.size();
        sum += level && !p.lessIndices[level - 1].empty() ? p.lessIndices[level - 1].size() : all;
    }
    return sum / 3;
}

void CarRenderer::upload() {
    if (m_uploaded) return;
    for (Part& p : m_parts) {
        const Model& m = p.source >= m_model.parts.data() && p.source < m_model.parts.data() + m_model.parts.size() ? m_model : m_extra;
        const uint32_t* indices = p.indices.empty() ? &m.indices[p.source->firstIndex] : p.indices.data();
        const bool own = !p.vertices.empty();
        p.mesh = m_geometry->add(own ? p.vertices.data() : &m.vertices[p.source->firstVertex], own ? uint32_t(p.vertices.size()) : p.source->vertexCount, indices, p.indices.empty() ? p.source->indexCount : uint32_t(p.indices.size()));
        for (int k = 0; k < 2; k++) {
            if (p.lessIndices[k].empty()) continue;
            p.less[k] = m_geometry->add(p.lessVertices[k].data(), uint32_t(p.lessVertices[k].size()), p.lessIndices[k].data(), uint32_t(p.lessIndices[k].size()));
            p.lessVertices[k] = {}, p.lessIndices[k] = {};
        }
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
    m_paint = std::clamp(paint, 0, int(carPaints(m_car).size()) - 1);
    m_leather = std::clamp(leather, 0, int(carLeathers(m_car).size()) - 1);
}

Mat4 CarRenderer::local(const Part& p, const CarPose& pose, const CarOpen& open, bool earlier) const {
    if (p.kind == Kind::Needle) return translation(p.pivot) * rotation(m_dialAxis, -(earlier ? m_needleBefore : m_needle)[p.wheel]);
    if (p.kind == Kind::Steering) return translation(p.pivot) * rotation(m_axis, -pose.steering);
    if (p.kind == Kind::Wheel) {
        const CarPose::Wheel& w = pose.wheel[p.wheel];
        return translation(w.centre) * rotation({0, 1, 0}, -w.steer) * rotation({0, 0, 1}, w.camber) * rotation({1, 0, 0}, -w.spin);
    }
    return hanging(p.piece, open, p.second);
}

void CarRenderer::update(const CarPose& pose, const CarLamps& lamps, bool cut) {
    m_before = m_first || cut ? pose : m_pose;
    m_pose = pose;
    m_lamps = lamps;
    m_first = false;
    for (Part& p : m_parts) {
        p.now = local(p, m_pose, m_open);
        p.before = local(p, m_before, cut ? m_open : m_openBefore, !cut);
    }
    std::copy(m_needle, m_needle + 8, m_needleBefore);
    m_openBefore = m_open;
}

void CarRenderer::setState(const State& s) {
    m_tuning = s.tuning, m_damage = s.damage, m_broken = s.broken, m_stranger = s.stranger, m_loose = s.loose, m_open = s.open, m_openBefore = s.openBefore;
    m_pose = s.pose, m_before = s.before, m_lamps = s.lamps, m_paint = s.paint, m_leather = s.leather, m_level = s.level, m_bass = s.bass;
    for (Part& p : m_parts) p.now = local(p, m_pose, m_open), p.before = local(p, m_before, m_openBefore);
}

void CarRenderer::bind(const Part& p, const Mat4& world, const Mat4& previous) {
    Constants c{};
    c.world = world;
    c.previous = previous;
    const CarPaint& paint = carPaints(m_car)[size_t(m_paint)];
    c.paint = Vec4(paint.colour, paint.flakes);
    static const float base[3] = {0, 0.10f, 0.16f}, coat[3] = {0.045f, 0.24f, 0.40f}, tint[4] = {1, 0.62f, 0.32f, 0.10f};
    c.flop = Vec4(paint.flop, paint.roughness + base[m_tuning[Tune::Finish]]);
    c.seat = Vec4(carLeathers(m_car)[size_t(m_leather)].colour, m_lamps.screens);
    c.lights = {m_lamps.day, m_lamps.low, m_lamps.high, m_lamps.brake};
    c.lights2 = {m_lamps.rear, m_lamps.reverse, m_lamps.left, m_lamps.right};
    static const Vec3 ambient[6] = {{0.10f, 0.42f, 1.0f}, {0.62f, 0.60f, 0.55f}, {1.0f, 0.03f, 0.02f}, {1.0f, 0.26f, 0.02f}, {0.06f, 0.80f, 0.14f}, {0.50f, 0.06f, 1.0f}};
    c.cabin = Vec4(ambient[m_tuning[Tune::Ambient]], m_lamps.cabin * 0.045f);
    static const Vec4 rims[9] = {{0.075f, 0.077f, 0.082f, 0.9f}, {0.008f, 0.008f, 0.009f, 0.0f}, {0.56f, 0.57f, 0.58f, 1}, {0.62f, 0.40f, 0.13f, 1}, {0.23f, 0.135f, 0.065f, 0.9f}, {0.72f, 0.73f, 0.73f, 0}, {0.86f, 0.87f, 0.88f, 1}, {0.76f, 0.075f, 0.28f, 0}, {0.23f, 0.72f, 0.015f, 0}};
    static const Vec2 rimCoat[9] = {{0.34f, 0.12f}, {0.20f, 0.05f}, {0.32f, 0.10f}, {0.30f, 0.09f}, {0.50f, 0.42f}, {0.42f, 0.07f}, {0.07f, 0.03f}, {0.40f, 0.05f}, {0.40f, 0.05f}}; // roughness below and on the clear coat
    static const Vec3 calipers[5] = {{0.010f, 0.045f, 0.24f}, {0.46f, 0.010f, 0.010f}, {0.75f, 0.46f, 0.010f}, {0.010f, 0.010f, 0.011f}, {0.50f, 0.30f, 0.075f}};
    c.rim = m_kind == 6 && !m_tuning[Tune::RimColour] ? rims[2] : m_kind == 4 && !m_tuning[Tune::RimColour] ? Vec4{0.300f, 0.306f, 0.316f, 0.95f} : rims[m_tuning[Tune::RimColour]]; // the wheels of the Lancer are lighter from the factory
    c.rim2 = {rimCoat[m_tuning[Tune::RimColour]].x, rimCoat[m_tuning[Tune::RimColour]].y, coat[m_tuning[Tune::Finish]], tint[m_tuning[Tune::Tint]]};
    static const Vec3 factoryCalipers[CarCatalogue::kDetails] = {calipers[0], calipers[0], {0.50f, 0.30f, 0.075f}, {0.24f, 0.24f, 0.25f}, calipers[1], {0.22f, 0.22f, 0.23f}, {0.008f, 0.060f, 0.330f}}; // of this car: gold on the Skyline, red on the Lancer
    c.caliper = Vec4(m_tuning[Tune::Calipers] ? calipers[m_tuning[Tune::Calipers]] : factoryCalipers[m_kind], 0);
    c.tips = m_tuning[Tune::Tips] == 0 ? Vec4{0.16f, 0.155f, 0.15f, 0.24f} : (m_tuning[Tune::Tips] == 1 ? Vec4{0.018f, 0.018f, 0.019f, 0.16f} : Vec4{0, 0, 0, -0.20f}); // below 0: burnt titanium
    c.part[0] = p.kind == Kind::Wheel ? 1 : (p.kind == Kind::Steering ? 2 : (p.kind == Kind::Needle ? 3 : 0));
    c.part[2] = uint32_t(m_kind);
    c.part[3] = m_stranger;
    const Vec2 wide = m_kind == 3 ? Vec2() : tunedWider(m_tuning); // the wide arches of the Smart are a part of its kit
    c.kit = {wide.x, wide.y, float(m_tuning[Tune::Hood]), p.piece == CarPiece::Hood ? 1.0f : 0.0f};
    c.kit2 = {m_wheelCentre[0].z, m_wheelCentre[2].z, m_wheelCentre[0].y, m_kind == 3 && m_tuning[Tune::Kit] ? 1.25f : m_pipeZ};
    if (p.kind == Kind::Wheel) {
        const CarPose::Wheel& w = m_pose.wheel[p.wheel];
        c.wheel = {smoothstep(12.0f, 45.0f, std::fabs(w.speed)), w.discHeat * w.discHeat * 6.0f, 0, 0};
    }
    for (size_t i = 0; i < m_textures.size(); i++) c.textures[i] = m_textures[i]->srv;
    c.textures[m_textures.size()] = m_dial;
    c.textures[m_textures.size() + 1] = m_middle;
    c.textures[m_textures.size() + 2] = m_signs2 ? m_signs2->srv : 0;
    std::copy(std::begin(m_mirror), std::end(m_mirror), c.mirror);
    static const Vec4 frames[7] = {{0.420f, 0.430f, 0.440f, 0.85f}, {0.008f, 0.008f, 0.009f, 0}, {}, {0.780f, 0.785f, 0.775f, 0}, {0.620f, 0.390f, 0.115f, 0.80f}, {0.780f, 0.085f, 0.290f, 0}, {0.230f, 0.720f, 0.015f, 0}};
    c.shell = m_tuning[Tune::Frame] == 2 ? c.paint : frames[m_tuning[Tune::Frame]];
    c.neon = Vec4(neonColour(m_tuning, m_seconds, m_bass), m_bass);
    int holes = 0;
    for (const Hole& h : m_holes)
        if (holes < int(std::size(c.hole)) && p.kind == Kind::Body && h.piece == p.piece && mounted(h.place, h.option)) c.hole[holes++] = h.at;
    m_device->setObject(&c, sizeof c);
}

void CarRenderer::drawAll(int pipe, bool glass, DVec3 origin, int level) {
    auto mesh = [&](const Part& p) { return level && p.less[level - 1] ? p.less[level - 1] : p.mesh; };
    m_geometry->bind();
    m_pipelines->use(pipe);
    const Mat4 car = toMatrix(m_pose.rotation, m_pose.position - origin), was = toMatrix(m_before.rotation, m_before.position - origin);
    for (const Part& p : m_parts) {
        if (!drawn(p, glass)) continue;
        if (m_damage.piece[size_t(p.piece)] < 2) {
            bind(p, car * p.now, was * p.before);
            m_geometry->draw(mesh(p));
            continue;
        }
        if (m_loose) // it came off: where it lies now
            for (const LoosePart& l : *m_loose)
                if (l.piece == p.piece) {
                    bind(p, toMatrix(l.rotation, l.position - origin) * translation(l.middle * -1.0f), toMatrix(l.turnedBefore, l.before - origin) * translation(l.middle * -1.0f));
                    m_geometry->draw(mesh(p));
                }
    }
}
void CarRenderer::drawSurfaces(DVec3 origin) { drawAll(m_surfacePipe, false, origin, m_level); }
void CarRenderer::drawShadow(DVec3 origin) { drawAll(m_shadowPipe, false, origin, std::max(m_level, 1)); }
void CarRenderer::drawLit(DVec3 origin) { drawAll(m_litPipe, false, origin, m_level); }
void CarRenderer::drawGlass(DVec3 origin) { drawAll(m_glassPipe, true, origin, m_level); }

} // namespace gcs

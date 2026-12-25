#include "world/VegetationSystem.h"
#include "core/Ini.h"
#include "core/Log.h"
#include "render/OcclusionMap.h"
#include "world/WorldManager.h"
#include <algorithm>
#include <cstring>

namespace gcs {

namespace {
constexpr int kFirst = gr::I_OLIVE, kLast = gr::I_TAMARISK;
const char* const kNames[] = {"olive",   "olive_b", "pine_a", "pine_b", "cypress", "fir",  "plane_a", "plane_b", "oak_a",     "oak_b",      "palm",       "oleander", "tamarisk",
                              "shrub",   "maquis",  "citrus", "vine",   "rock_a",  "rock_b", "reed",  "poplar",  "grove_oak", "grove_pine", "grove_olive"};

struct PlantDraw { // must match struct PlantDraw in shaders/plant.hlsl
    uint32_t lists, objects, first, squares;
    uint32_t colour, normal, flags;
    float reach;
    Vec3 middle;
    float half;
    float height, larger, soft, roughness;
};
static_assert(sizeof(PlantDraw) == 64);
enum : uint32_t { kIsBare = 1, kHasNormals = 2, kIsRock = 4, kIsFruit = 8 };

// Shares of the leaves that are drawn together: from everything down to a fiftieth
float shareOf(int step) { return 1.54f * std::pow(0.70f, float(step)); }

// Plants up to this distance throw the shadows of their leaves, others the shadow of their picture: the sun is not a point, and
// the shadow of a crown is already soft where it reaches the ground
constexpr float kLeafShadows = 36.0f;
} // namespace

bool VegetationSystem::isPlant(int kind) { return kind >= kFirst && kind <= kLast; }

int VegetationSystem::variant(int kind, float a) const {
    if (!isPlant(kind)) return 0;
    size_t n = m_ofKind[size_t(kind - kFirst)].size();
    return n < 2 ? 0 : int(uint32_t(a * 997.0f) % n);
}

void VegetationSystem::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_lists = device.createFrameBuffer(12u << 20, "lists of plants");
    m_ofKind.resize(size_t(kLast - kFirst + 1));
    for (const char* name : kNames) {
        Ini f;
        if (!f.load(files::data(std::string("plants/") + name + ".ini"))) fatal(format("data/plants/%s.ini is missing. Unpack the whole folder of the game again.", name));
        Species s;
        s.name = name;
        s.kind = int(f.need("plant", "kind"));
        std::vector<float> m = f.needAll("plant", "middle", 3);
        s.middle = {m[0], m[1], m[2]};
        s.half = f.need("plant", "half");
        s.height = f.need("plant", "height");
        s.width = f.need("plant", "width");
        s.model = f.flag("plant", "model");
        s.far = assets.texture("plant_" + s.name + "_far");
        s.farNormal = assets.texture("plant_" + s.name + "_far_n");
        if (s.model) {
            s.soft = f.need("plant", "soft");
            s.roughness = f.need("plant", "roughness");
            s.bare = f.flag("plant", "bare");
            s.source = std::make_unique<Model>(AssetManager::model("plants/" + s.name));
            for (const ModelPart& p : s.source->parts) {
                if (p.name == "leaves") {
                    s.leaf = assets.texture(p.material);
                    s.reach = p.extra[0];
                    s.larger = p.extra[2];
                    double area = 0;
                    auto at = [&](uint32_t i) {
                        const float* q = s.source->vertices[p.firstVertex + s.source->indices[p.firstIndex + i]].position;
                        return Vec3{q[0], q[1], q[2]};
                    };
                    for (uint32_t i = 0; i + 2 < p.indexCount; i += 3) area += double(length(cross(at(i + 1) - at(i), at(i + 2) - at(i)))) * 0.5;
                    s.layers = float(area) * 0.5f / (s.height * std::max(s.width, s.height * 0.3f) * 0.6f);
                } else if (p.name.rfind("wood", 0) == 0) {
                    s.bark = assets.texture(p.material);
                    s.barkNormal = textureIfThere(assets, p.material + "_n");
                }
            }
        }
        m_ofKind[size_t(s.kind - kFirst)].push_back(int(m_species.size()));
        m_species.push_back(std::move(s));
    }

    PipelineDesc d;
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    d.vs = "plantwood_vs";
    d.ps = "plantwood_ps";
    m_wood[0] = pipelines.graphics("wood of plants", d);
    d.vs = "plantleaf_vs";
    d.ps = "plantleaf_ps";
    d.twoSided = true;
    m_leaves[0] = pipelines.graphics("leaves", d);
    d.vertices = VertexKind::None;
    d.vs = "plantfar_vs";
    d.ps = "plantfar_ps";
    m_far[0] = pipelines.graphics("far plants", d);
    d.ps = "envplant_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_far[2] = pipelines.graphics("plants in reflections", d);
    d.targets.clear();
    d.clampDepth = true;
    d.depthBias = 0;
    d.slopeBias = 0;
    d.ps = "plantfarshadow_ps";
    m_far[1] = pipelines.graphics("far plants, shadow", d);
    d.ps = "plantfarflat_ps";
    m_farFlat = pipelines.graphics("far plants, coarse shadow", d);
    d.vertices = VertexKind::Mesh;
    d.vs = "plantleaf_vs";
    d.ps = "plantleafshadow_ps";
    m_leaves[1] = pipelines.graphics("leaves, shadow", d);
    d.vs = "plantwood_vs";
    d.ps = nullptr;
    m_wood[1] = pipelines.graphics("wood of plants, shadow", d);
}

void VegetationSystem::beginFrame(GeometryPool& geometry) {
    m_device->rewind(m_lists);
    for (Species& s : m_species) {
        if (!s.source) continue;
        for (const ModelPart& p : s.source->parts) {
            MeshRange r = geometry.add(&s.source->vertices[p.firstVertex], p.vertexCount, &s.source->indices[p.firstIndex], p.indexCount);
            if (p.name == "leaves") s.leaves = r;
            else if (p.name == "fruit") s.fruit = r;
            else if (p.name.rfind("wood", 0) == 0) s.wood[std::clamp(p.name[4] - '0', 0, kWoodLevels - 1)] = r;
        }
        s.source.reset();
    }
}

void VegetationSystem::destroy() {
    m_species.clear();
    m_lists = FrameBuffer();
}

const Texture* VegetationSystem::textureIfThere(AssetManager& assets, const std::string& name) {
    return files::exists(files::data("textures/" + name + ".dds")) ? assets.texture(name) : nullptr;
}

void VegetationSystem::gather(Species& s, const InstanceGroup& g, uint32_t square, Vec3 offset, Pass pass, const ViewConstants& view, const Frustum& frustum, const OcclusionMap* hidden) {
    // Triangles for the size of the plant on the picture
    const float pixel = view.lodScale;                                   // metres at one metre distance
    const bool shadow = pass == Pass::Shadow;                            // there: metres of a pixel, everywhere the same
    const float leaves = float(std::max(s.leaves.indices, 1u)) / 3.0f, wood = float(std::max(s.wood[0].indices, 1u)) / 3.0f;
    const float area = s.height * std::max(s.width, s.height * 0.3f) * 0.6f; // of the crown, m2
    const float wanted = area * 0.33f * m_detail * (shadow ? 0.5f : 1.0f) / (pixel * pixel); // triangles at one metre distance
    const bool leafy = bool(s.leaves);
    // The picture takes over where the leaves would have to grow too much
    const float least = 1.0f / (0.767f * sqr(s.larger));
    float change = leafy ? std::sqrt(wanted / (leaves * least)) : std::sqrt(wanted / 150.0f);
    if (!shadow) change = clamp(change, 25.0f + s.height * 1.5f, 260.0f * std::max(m_detail, 0.5f));
    if (!s.model || pass == Pass::Environment || g.pictures) change = 0;
    const float band = 0.16f;                                                      // over this share of the distance they melt into each other
    const float vanish = shadow ? 1e9f : s.height / ((pass == Pass::Environment ? 2.5f : 1.1f) * pixel) / std::max(1.0f, 0.4f / m_detail); // smaller than a pixel
    const float most = shadow ? clamp(5.0f / s.layers, 0.1f, 0.8f) : 1.54f; // five layers of leaves hold the sun back, more only cost time
    if (shadow && s.height < 1.2f * pixel) return;

    auto add = [&](uint32_t i, float distance) {
        uint32_t object = (g.first + i) | square << 20;
        float d = shadow ? 1.0f : distance;
        float left = !s.model ? 0.0f : (shadow ? (change > 1 && distance < kLeafShadows ? 1.0f : 0.0f) : saturate((change * (1 + band) - d) / (change * band)));
        if (left < 1) s.list[kFarList].push_back({object, uint32_t(left * 255) << 16});
        if (left <= 0) return;
        uint32_t fade = uint32_t(left * 255) << 16;
        float n = wanted / (d * d);
        if (leafy) {
            float share = clamp(n / leaves, std::min(least, most), most);
            int step = clamp(int(std::floor(std::log(share / 1.54f) / std::log(0.70f))), 0, kLeafSteps - 1);
            s.list[kLeafLists + step].push_back({object, uint32_t(share / 1.6f * 65535.0f) | fade});
        }
        float bark = n * (leafy ? 0.6f : 1.0f);
        int level = bark > wood * 0.7f && !shadow ? 0 : bark > 1800 ? 1 : bark > 420 ? 2 : 3;
        if (s.wood[level]) s.list[level].push_back({object, fade});
        if (s.fruit && d < change * 0.6f && !shadow) s.list[kFruitList].push_back({object, fade});
    };

    const float size = std::max(s.height, s.width * 0.5f) * 1.3f;
    for (const InstanceChunk& c : g.chunks) {
        Vec3 centre = c.centre + offset + Vec3{0, s.height * 0.5f, 0};
        float radius = c.radius + size;
        if (!frustum.sphere(centre, radius)) continue;
        float middle = length(centre - view.eye), nearest = std::max(middle - radius, 0.0f);
        if (nearest > vanish) continue;
        if (hidden) {
            Vec3 r{c.radius + s.width * 0.6f, c.radius + size, c.radius + s.width * 0.6f};
            if (hidden->hides(centre - r, centre + r)) continue;
        }
        if (!shadow && nearest > change * (1 + band)) { // all of them are pictures
            for (uint32_t i = c.first; i < c.first + c.count; i++) s.list[kFarList].push_back({(g.first + i) | square << 20, 0});
            continue;
        }
        if (g.data.empty()) { // far squares do not keep the single places
            for (uint32_t i = c.first; i < c.first + c.count; i++) add(i, middle);
            continue;
        }
        for (uint32_t i = c.first; i < c.first + c.count; i++) {
            const float* m = &g.data[i * 16];
            Vec3 p = Vec3{m[3], m[7], m[11]} + offset + Vec3{0, s.height * 0.5f * m[5], 0};
            float wide = std::sqrt(sqr(m[0]) + sqr(m[8])) * s.width, reach = 0.5f * std::sqrt(sqr(wide) + sqr(s.height * m[5])) * 1.06f + 0.2f; // and a little for the wind
            if (!frustum.sphere(p, reach)) continue;
            add(i, std::max(length(p - view.eye) - s.width * 0.25f, 1.0f));
        }
    }
}

void VegetationSystem::draw(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, GeometryPool& geometry, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics) {
    for (Species& s : m_species)
        for (auto& l : s.list) l.clear();
    Frustum frustum = Frustum::from(view.viewProj);
    std::vector<Vec4> places;
    for (const SquareInView& q : squares) {
        if (pass == Pass::Shadow && q.cell->level > 1) continue;
        if (q.cell->level > 2 || places.size() >= 4096) continue;
        uint32_t number = uint32_t(places.size());
        bool used = false;
        for (const InstanceGroup& g : q.cell->groups) {
            if (!isPlant(g.kind) || g.first == kNone) continue;
            const std::vector<int>& of = m_ofKind[size_t(g.kind - kFirst)];
            if (of.empty()) continue;
            gather(m_species[size_t(of[size_t(g.variant) % of.size()])], g, number, q.offset, pass, view, frustum, hidden);
            used = true;
        }
        if (used) places.push_back({q.offset.x, q.offset.y, q.offset.z, 0});
    }
    if (places.empty()) return;
    uint32_t squaresAt = m_device->write(m_lists, places.data(), places.size() * sizeof(Vec4));
    if (squaresAt == kNone) return;

    geometry.bind();
    objects.bind();
    int current = -1;
    auto use = [&](int pipeline) {
        if (pipeline != current) m_pipelines->use(pipeline);
        current = pipeline;
    };
    auto list = [&](const std::vector<Entry>& l, uint32_t& at) {
        at = l.empty() ? kNone : m_device->write(m_lists, l.data(), l.size() * sizeof(Entry));
        return at != kNone;
    };
    const int p = int(pass);
    for (int part = 0; part < 3; part++) // the same pipeline for all kinds
        for (Species& s : m_species) {
            PlantDraw d{};
            d.lists = m_lists.srv;
            d.objects = objects.srv();
            d.squares = squaresAt;
            d.middle = s.middle;
            d.half = s.half;
            d.height = s.height;
            d.reach = s.reach;
            d.larger = pass == Pass::Shadow ? 1.15f : s.larger;
            d.soft = s.soft;
            d.roughness = s.roughness;
            d.flags = (s.bare ? uint32_t(kIsBare) : 0u) | (s.kind == gr::I_ROCK ? uint32_t(kIsRock) : 0u);
            auto drawMesh = [&](MeshRange r, const std::vector<Entry>& l, float share) {
                if (!r || !list(l, d.first)) return;
                r.indices = std::min(r.indices, uint32_t(std::ceil(float(r.indices) / 3.0f * share)) * 3);
                m_device->push(&d, sizeof d);
                geometry.draw(r, uint32_t(l.size()));
                statistics.drawCalls++;
                statistics.drawnObjects += int(l.size());
                statistics.triangles += uint64_t(r.indices / 3) * l.size();
            };
            if (part == 0 && p < 2) {
                d.colour = s.bark ? s.bark->srv : 0;
                d.normal = s.barkNormal ? s.barkNormal->srv : 0;
                if (s.barkNormal) d.flags |= kHasNormals;
                for (int k = 0; k < kWoodLevels; k++)
                    if (!s.list[k].empty()) {
                        use(m_wood[p]);
                        drawMesh(s.wood[k], s.list[k], 1);
                    }
                if (!s.list[kFruitList].empty() && p == 0) {
                    d.colour = s.leaf->srv;
                    d.flags = kIsFruit;
                    use(m_wood[p]);
                    drawMesh(s.fruit, s.list[kFruitList], 1);
                }
            }
            if (part == 1 && p < 2 && s.leaf) {
                d.colour = s.leaf->srv;
                for (int k = 0; k < kLeafSteps; k++)
                    if (!s.list[kLeafLists + k].empty()) {
                        use(m_leaves[p]);
                        drawMesh(s.leaves, s.list[kLeafLists + k], std::min(shareOf(k), 1.0f));
                    }
            }
            if (part == 2 && list(s.list[kFarList], d.first)) {
                d.colour = s.far->srv;
                d.normal = s.farNormal->srv;
                use(pass == Pass::Shadow && view.lodScale > 0.05f ? m_farFlat : m_far[p]);
                m_device->push(&d, sizeof d);
                uint32_t n = uint32_t(s.list[kFarList].size());
                m_device->cmd()->DrawInstanced(6, n, 0, 0);
                statistics.drawCalls++;
                statistics.drawnObjects += int(n);
                statistics.triangles += n * 2;
            }
        }
}

} // namespace gcs

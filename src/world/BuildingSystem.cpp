#include "world/BuildingSystem.h"
#include "render/OcclusionMap.h"
#include "world/WorldManager.h"

namespace gcs {

namespace {
struct BlockDraw { // must match struct Blocks in shaders/block.hlsl
    Vec3 offset;
    uint32_t objects = 0, first = 0, spare[3] = {};
};
constexpr uint32_t kBlockVertices = 48;
} // namespace

void BuildingSystem::init(Device& device, GraphicsPipeline& pipelines) {
    m_device = &device;
    m_pipelines = &pipelines;
    const std::vector<DXGI_FORMAT> surfaces = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    PipelineDesc d;
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    auto make = [&](Pass pass, int kind, const char* name, const char* vs, const char* ps, bool twoSided) {
        d.vs = vs;
        d.ps = ps;
        d.twoSided = twoSided;
        m_pipeline[int(pass)][kind] = pipelines.graphics(name, d);
    };
    d.targets = surfaces;
    make(Pass::Main, kWalls, "walls", "wall_vs", "wall_ps", false);
    make(Pass::Main, kRoofs, "roofs", "world_vs", "roof_ps", false);
    make(Pass::Main, kStructures, "structures", "world_vs", "structure_ps", true);
    make(Pass::Main, kRails, "rails", "world_vs", "structure_ps", true);
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    make(Pass::Environment, kWalls, "walls in reflections", "wall_vs", "envwall_ps", true);
    make(Pass::Environment, kRoofs, "roofs in reflections", "world_vs", "envroof_ps", true);
    make(Pass::Environment, kStructures, "structures in reflections", "world_vs", "envstructure_ps", true);
    make(Pass::Environment, kRails, "rails in reflections", "world_vs", "envstructure_ps", true);
    d.targets.clear();
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    make(Pass::Shadow, kWalls, "walls, shadow", "shadow_vs", nullptr, true);
    m_pipeline[int(Pass::Shadow)][kRoofs] = m_pipeline[int(Pass::Shadow)][kStructures] = m_pipeline[int(Pass::Shadow)][kWalls];
    make(Pass::Shadow, kRails, "rails, shadow", "railshadow_vs", "railshadow_ps", true);

    d = PipelineDesc();
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.twoSided = true;
    d.vs = "block_vs";
    d.ps = "block_ps";
    d.targets = surfaces;
    m_blocks[int(Pass::Main)] = pipelines.graphics("far houses", d);
    d.ps = "envblock_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_blocks[int(Pass::Environment)] = pipelines.graphics("far houses in reflections", d);
}

void BuildingSystem::beginDrawing(Pass pass, Layer layer) {
    int kind = layer == Layer::Wall ? kWalls : layer == Layer::Roof ? kRoofs : layer == Layer::Detail ? kStructures : kRails;
    m_pipelines->use(m_pipeline[int(pass)][kind]);
}

void BuildingSystem::draw(GeometryPool& pool, const WorldCell& c, Layer layer, Vec3 offset) {
    DrawPush p;
    p.offset = offset;
    p.flags = c.level <= 1 ? 1 : 0;
    m_device->push(&p, sizeof p);
    pool.draw(c.mesh[int(layer)]);
}

void BuildingSystem::drawFar(Pass pass, const ViewConstants& view, const std::vector<SquareInView>& squares, InstancePool& objects, const OcclusionMap* hidden, WorldStatistics& statistics) {
    if (pass == Pass::Shadow) return;
    Frustum frustum = Frustum::from(view.viewProj);
    bool begun = false;
    for (const SquareInView& q : squares)
        for (const InstanceGroup& g : q.cell->groups) {
            if (g.kind != gr::I_BOX || g.first == kNone) continue;
            BlockDraw d;
            d.offset = q.offset;
            d.objects = objects.srv();
            uint32_t from = 0, count = 0;
            auto flush = [&] { // neighbouring groups of houses in one call
                if (!count) return;
                if (!begun) {
                    objects.bind();
                    m_pipelines->use(m_blocks[int(pass)]);
                    begun = true;
                }
                d.first = g.first + from;
                m_device->push(&d, sizeof d);
                m_device->cmd()->DrawInstanced(kBlockVertices, count, 0, 0);
                statistics.drawCalls++;
                statistics.drawnObjects += int(count);
                statistics.triangles += uint64_t(count) * kBlockVertices / 3;
                count = 0;
            };
            for (const InstanceChunk& c : g.chunks) {
                Vec3 centre = c.centre + q.offset + Vec3{0, 8, 0}, r{c.radius + 25, c.radius + 25, c.radius + 25};
                bool seen = frustum.sphere(centre, r.x) && !(hidden && hidden->hides(centre - r, centre + r));
                if (!seen) {
                    flush();
                    continue;
                }
                if (!count) from = c.first;
                count += c.count;
            }
            flush();
        }
}

} // namespace gcs

#include "world/WaterSystem.h"

namespace gcs {

namespace {
float waveStrength(float wind) { return clamp(0.45f + wind * 0.11f, 0.45f, 2.2f); }
} // namespace

void WaterSystem::init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_waves = assets.texture("waves");
    PipelineDesc d;
    d.vs = "sea_vs";
    d.ps = "water_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Read;
    d.blend = Blend::Filter;
    m_sea = pipelines.graphics("sea", d);
    d.vs = "lake_vs";
    d.vertices = VertexKind::Mesh;
    m_lake = pipelines.graphics("lakes", d);
}

void WaterSystem::drawSea(float wind, const DryLand& dry) {
    m_pipelines->use(m_sea);
    Push p;
    p.waves = m_waves->srv;
    p.wind = waveStrength(wind);
    m_device->push(&p, sizeof p);
    m_device->setObject(&dry, sizeof dry);
    m_device->cmd()->DrawInstanced(6 * 72 * 128, 1, 0, 0); // rings and sectors as in the shader
}

void WaterSystem::beginLakes() { m_pipelines->use(m_lake); }

void WaterSystem::drawLake(GeometryPool& pool, const WorldCell& c, Vec3 offset, float wind) {
    const MeshRange& r = c.mesh[int(Layer::Water)];
    if (!r) return;
    Push p;
    p.offset = offset;
    p.waves = m_waves->srv;
    p.inland = 1;
    p.wind = waveStrength(wind) * 0.35f;
    m_device->push(&p, sizeof p);
    pool.draw(r);
}

} // namespace gcs

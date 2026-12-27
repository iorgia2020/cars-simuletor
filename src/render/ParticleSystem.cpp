#include "render/ParticleSystem.h"
#include <algorithm>

namespace gcs {

void ParticleSystem::init(Device& device, GraphicsPipeline& pipelines) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_buffer = device.createBuffer(kMost * sizeof(Drawn), false, "particles");
    m_traceBuffer = device.createBuffer(kTraces * 4 * sizeof(TracePoint), false, "tyre traces");
    PipelineDesc d;
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Read;
    d.blend = Blend::Premultiplied;
    d.twoSided = true;
    d.vs = "puff_vs";
    d.ps = "puff_ps";
    m_puffPipe = pipelines.graphics("particles", d);
    d.vs = "rain_vs";
    d.ps = "rain_ps";
    m_rainPipe = pipelines.graphics("rain", d);
    d.vs = "splash_vs";
    d.ps = "splash_ps";
    m_splashPipe = pipelines.graphics("rain on the ground", d);
    d.vs = "trace_vs";
    d.ps = "trace_ps";
    d.blend = Blend::Multiply;
    d.depthBias = 60;
    d.slopeBias = 1.5f;
    m_tracePipe = pipelines.graphics("tyre traces", d);
}

void ParticleSystem::destroy() {
    if (!m_device) return;
    m_device->release(m_buffer);
    m_device->release(m_traceBuffer);
}

void ParticleSystem::clear() {
    m_list.clear();
    m_traces.clear();
    m_nextTrace = 0;
    for (auto& w : m_wheel) w.open = false;
}

void ParticleSystem::add(const Particle& p) {
    if (int(m_list.size()) < kMost) m_list.push_back(p);
}

void ParticleSystem::trace(int track, DVec3 place, Vec3 side, float width, float strength) {
    auto& w = m_wheel[track];
    if (strength < 0.03f) {
        w.open = false;
        return;
    }
    DVec3 left = place + side * (-width * 0.5f), right = place + side * (width * 0.5f);
    if (!w.open) {
        w.open = true;
        w.left = left, w.right = right, w.place = place, w.strength = 0;
        return;
    }
    float way = length(place - w.place);
    if (way < 0.16f) return;
    if (way < 3) {
        Trace t;
        t.left[0] = w.left, t.right[0] = w.right, t.strength[0] = w.strength;
        t.left[1] = left, t.right[1] = right, t.strength[1] = strength;
        if (m_traces.size() < size_t(kTraces)) m_traces.push_back(t);
        else m_traces[m_nextTrace] = t, m_nextTrace = (m_nextTrace + 1) % size_t(kTraces);
    }
    w.left = left, w.right = right, w.place = place, w.strength = strength;
}

void ParticleSystem::update(float dt, const WeatherView& weather) {
    Vec3 wind{weather.windX * weather.wind * 0.45f, 0, weather.windZ * weather.wind * 0.45f};
    for (Particle& p : m_list) {
        p.age += dt;
        float hold = std::exp(-p.drag * dt);
        p.velocity = wind + (p.velocity - wind) * hold;
        p.velocity.y += p.lift * dt;
        p.position = p.position + p.velocity * dt;
        p.size += p.growth * dt;
        p.growth *= std::exp(-1.1f * dt);
        p.turn += (p.seed - 0.5f) * 0.8f * dt;
    }
    std::erase_if(m_list, [](const Particle& p) { return p.age >= p.life; });
}

void ParticleSystem::drawTraces(DVec3 origin) {
    if (m_traces.empty()) return;
    m_points.clear();
    for (const Trace& t : m_traces) {
        if (length(t.left[1] - origin) > 3500) continue;
        for (int k = 0; k < 2; k++) {
            m_points.push_back({t.left[k] - origin, t.strength[k]});
            m_points.push_back({t.right[k] - origin, t.strength[k]});
        }
    }
    if (m_points.empty()) return;
    m_device->copyToBuffer(m_traceBuffer, 0, m_points.data(), m_points.size() * sizeof(TracePoint));
    m_device->transition(m_traceBuffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_device->flushBarriers();
    m_pipelines->use(m_tracePipe);
    Push push;
    push.buffer = m_traceBuffer.srv;
    m_device->push(&push, sizeof push);
    m_device->cmd()->DrawInstanced(6, UINT(m_points.size() / 4), 0, 0);
}

void ParticleSystem::draw(DVec3 origin, DVec3 camera, Vec3 cameraMotion, const WeatherView& w, float roof, bool insideCar) {
    Push push;
    float speed = length(cameraMotion);
    push.motion = speed < 110 ? cameraMotion : Vec3{};
    push.rain = w.rain * (1 - roof);
    push.fall = {w.windX * w.wind * (0.55f + 0.35f * w.gust), -(5.5f + 3.5f * std::sqrt(w.rain)), w.windZ * w.wind * (0.55f + 0.35f * w.gust)};
    push.inside = insideCar ? 1.0f : 0.0f;

    if (!m_list.empty()) { // the farthest first
        m_order.clear();
        for (uint32_t i = 0; i < m_list.size(); i++) m_order.push_back({-length(m_list[i].position - camera), i});
        std::sort(m_order.begin(), m_order.end());
        m_drawn.clear();
        for (auto& o : m_order) {
            const Particle& p = m_list[o.second];
            float t = p.age / p.life;
            Drawn d{};
            d.place = p.position - origin;
            d.size = p.size;
            d.stretch = (p.velocity - push.motion) * 0.010f;
            d.alpha = p.alpha * (p.glow > 0 ? 1.0f : smoothstep(0, 0.10f, t)) * (1 - smoothstep(0.25f, 1.0f, t)) * smoothstep(0.2f, 1.4f, -o.first);
            d.colour[0] = p.colour.x, d.colour[1] = p.colour.y, d.colour[2] = p.colour.z;
            d.turn = p.turn;
            d.seed = p.seed;
            d.glow = p.glow * (1 - 0.7f * t);
            m_drawn.push_back(d);
        }
        m_device->copyToBuffer(m_buffer, 0, m_drawn.data(), m_drawn.size() * sizeof(Drawn));
        m_device->transition(m_buffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_device->flushBarriers();
        m_pipelines->use(m_puffPipe);
        push.buffer = m_buffer.srv;
        m_device->push(&push, sizeof push);
        m_device->cmd()->DrawInstanced(6, UINT(m_drawn.size()), 0, 0);
    }
    if (push.rain > 0.01f) {
        m_pipelines->use(m_splashPipe);
        m_device->push(&push, sizeof push);
        m_device->cmd()->DrawInstanced(6, UINT(400 + 2600 * push.rain), 0, 0);
        m_pipelines->use(m_rainPipe);
        static const float box[3] = {64, 16, 8};
        static const float most[3] = {9000, 9000, 3000};
        for (int k = 0; k < 3; k++) {
            push.layer = uint32_t(k);
            push.box = box[k];
            m_device->push(&push, sizeof push);
            m_device->cmd()->DrawInstanced(6, UINT(most[k] * (0.10f + 0.90f * push.rain)), 0, 0);
        }
    }
}

} // namespace gcs

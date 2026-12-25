#include "render/GraphicsPipeline.h"
#include "core/Files.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include <dxguids/dxguids.h>
#include <atomic>

namespace gcs {

void GraphicsPipeline::init(Device& device) { m_device = &device; }

void GraphicsPipeline::destroy() {
    m_items.clear();
    m_shaders.clear();
}

int GraphicsPipeline::graphics(const std::string& name, const PipelineDesc& desc) {
    Item item;
    item.name = name;
    item.desc = desc;
    item.vs = desc.vs ? desc.vs : "";
    item.ps = desc.ps ? desc.ps : "";
    m_items.push_back(std::move(item));
    return int(m_items.size()) - 1;
}

int GraphicsPipeline::compute(const std::string& shader) {
    Item item;
    item.name = item.vs = shader;
    item.isCompute = true;
    m_items.push_back(std::move(item));
    return int(m_items.size()) - 1;
}

const std::vector<uint8_t>& GraphicsPipeline::shader(const std::string& name) {
    auto& code = m_shaders[name];
    if (code.empty() && !files::read(files::data("shaders/" + name + ".dxil"), code))
        fatal("Λείπει ένα αρχείο του παιχνιδιού. Αποσυμπίεσε ξανά όλο τον φάκελο.\nA file of the game is missing. Unpack the whole folder again.\n\ndata/shaders/" + name + ".dxil");
    return code;
}

void GraphicsPipeline::create(Item& item) {
    ID3D12Device* d3d = m_device->d3d();
    if (item.isCompute) {
        const auto& cs = m_shaders.at(item.vs);
        D3D12_COMPUTE_PIPELINE_STATE_DESC d{};
        d.pRootSignature = m_device->rootSignature();
        d.CS = {cs.data(), cs.size()};
        item.result = d3d->CreateComputePipelineState(&d, IID_PPV_ARGS(item.state.put()));
        return;
    }
    const PipelineDesc& p = item.desc;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
    d.pRootSignature = m_device->rootSignature();
    const auto& vs = m_shaders.at(item.vs);
    d.VS = {vs.data(), vs.size()};
    if (!item.ps.empty()) {
        const auto& ps = m_shaders.at(item.ps);
        d.PS = {ps.data(), ps.size()};
    }
    d.SampleMask = UINT_MAX;
    d.SampleDesc.Count = 1;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.NumRenderTargets = UINT(p.targets.size());
    for (size_t i = 0; i < p.targets.size(); i++) d.RTVFormats[i] = p.targets[i];
    d.DSVFormat = p.depthFormat;

    d.RasterizerState.FillMode = p.wireframe ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
    d.RasterizerState.CullMode = p.twoSided ? D3D12_CULL_MODE_NONE : D3D12_CULL_MODE_BACK;
    d.RasterizerState.FrontCounterClockwise = TRUE;
    d.RasterizerState.DepthBias = p.depthBias;
    d.RasterizerState.SlopeScaledDepthBias = p.slopeBias;
    d.RasterizerState.DepthClipEnable = !p.clampDepth;

    d.DepthStencilState.DepthEnable = p.depth != DepthMode::Off;
    d.DepthStencilState.DepthWriteMask = p.depth == DepthMode::Write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthStencilState.DepthFunc = p.depth == DepthMode::Equal ? D3D12_COMPARISON_FUNC_EQUAL : D3D12_COMPARISON_FUNC_GREATER_EQUAL;

    d.BlendState.IndependentBlendEnable = p.blend == Blend::Decal; // two sources are only allowed for a single target
    for (UINT i = 0; i < 8; i++) {
        D3D12_RENDER_TARGET_BLEND_DESC& b = d.BlendState.RenderTarget[i];
        b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        b.BlendEnable = p.blend != Blend::Opaque;
        b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b.SrcBlend = b.SrcBlendAlpha = D3D12_BLEND_ONE;
        b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_ZERO;
        switch (p.blend) {
        case Blend::Opaque: break;
        case Blend::Alpha:
            b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
            b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
            break;
        case Blend::Premultiplied: b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; break;
        case Blend::Additive: b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_ONE; break;
        case Blend::Multiply:
            b.SrcBlend = D3D12_BLEND_ZERO;
            b.DestBlend = D3D12_BLEND_SRC_COLOR;
            b.SrcBlendAlpha = D3D12_BLEND_ZERO;
            b.DestBlendAlpha = D3D12_BLEND_ONE;
            break;
        case Blend::Filter:
            b.DestBlend = D3D12_BLEND_SRC1_COLOR;
            b.SrcBlendAlpha = D3D12_BLEND_ZERO;
            b.DestBlendAlpha = D3D12_BLEND_ONE;
            break;
        case Blend::Decal:
            b.SrcBlend = D3D12_BLEND_SRC_ALPHA;
            b.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
            b.RenderTargetWriteMask = i == 0 || i == 4 ? D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE : 0;
            break;
        }
    }

    static const D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R16G16_SNORM, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    if (p.vertices == VertexKind::Mesh) d.InputLayout = {layout, UINT(std::size(layout))};
    static const D3D12_INPUT_ELEMENT_DESC flat[] = { // UiDraw::Vertex
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32_UINT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    if (p.vertices == VertexKind::Ui) d.InputLayout = {flat, UINT(std::size(flat))};
    item.result = d3d->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(item.state.put()));
}

void GraphicsPipeline::build(Jobs& jobs, const std::function<void(float)>& progress) {
    std::vector<Item*> todo;
    for (Item& i : m_items)
        if (!i.state) {
            shader(i.vs);
            if (!i.ps.empty()) shader(i.ps);
            todo.push_back(&i);
        }
    // In small groups, so that the loading picture keeps moving
    size_t group = size_t(std::max(jobs.threads(), 1)) * 2;
    for (size_t first = 0; first < todo.size(); first += group) {
        size_t n = std::min(group, todo.size() - first);
        jobs.parallelFor(int(n), [&](int i) { create(*todo[first + size_t(i)]); });
        if (progress) progress(float(first + n) / float(todo.size()));
    }
    for (Item* i : todo)
        if (FAILED(i->result))
            fatal(format("Η κάρτα γραφικών δεν δέχτηκε έναν υπολογισμό γραφικών (%s). Ενημέρωσε τον οδηγό της κάρτας.\n"
                         "The graphics card refused a shader (%s). Update the graphics driver.\n\n%08lx",
                         i->name.c_str(), i->name.c_str(), i->result));
}

} // namespace gcs

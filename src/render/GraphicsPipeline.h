// Loads the compiled shaders and builds the pipeline states of DirectX 12
#pragma once
#include "core/ComPtr.h"
#include "render/Device.h"
#include <map>
#include <string>
#include <vector>

namespace gcs {

class Jobs;

// Filter: the picture behind is multiplied with the second output of the shader. Decal: paint on a surface, only its colour (0) and its own light (4) change
enum class Blend { Opaque, Alpha, Premultiplied, Additive, Multiply, Filter, Decal };
enum class DepthMode { Off, Write, Read, Equal };
enum class VertexKind { None, Mesh, Ui };

struct PipelineDesc {
    const char* vs = nullptr;
    const char* ps = nullptr;                // may be empty: only depth is written
    std::vector<DXGI_FORMAT> targets;
    DXGI_FORMAT depthFormat = DXGI_FORMAT_UNKNOWN;
    DepthMode depth = DepthMode::Off;
    Blend blend = Blend::Opaque;
    VertexKind vertices = VertexKind::None;
    bool twoSided = false;
    bool wireframe = false;
    bool clampDepth = false;                 // shadows: keep what is in front of the near plane
    int depthBias = 0;
    float slopeBias = 0;
};

class GraphicsPipeline {
public:
    void init(Device& device);
    void destroy();
    // Pipelines are described first and built together, in parallel, while the loading picture is shown
    int graphics(const std::string& name, const PipelineDesc& desc);
    int compute(const std::string& shader);
    void build(Jobs& jobs, const std::function<void(float)>& progress);

    ID3D12PipelineState* get(int id) const { return m_items[size_t(id)].state.get(); }
    void use(int id) { m_device->setPipeline(get(id), m_items[size_t(id)].isCompute); }

private:
    struct Item {
        std::string name, vs, ps;
        PipelineDesc desc;
        bool isCompute = false;
        ComPtr<ID3D12PipelineState> state;
        HRESULT result = S_OK;
    };
    const std::vector<uint8_t>& shader(const std::string& name);
    void create(Item& item);

    Device* m_device = nullptr;
    std::vector<Item> m_items;
    std::map<std::string, std::vector<uint8_t>> m_shaders;
};

} // namespace gcs

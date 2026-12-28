#include "render/Device.h"
#include "core/Files.h"
#include "core/Log.h"
#include <d3d12sdklayers.h>
#include <dxguids/dxguids.h>
#include <algorithm>
#include <cstring>

namespace gcs {
namespace {
const D3D12_RESOURCE_STATES kReadState = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

constexpr uint32_t kDescriptors = 65536;
constexpr uint32_t kMaxTimers = 64;
constexpr uint64_t kPageSize = 32ull << 20;

// The DirectX headers return structures in another way for compilers other than Visual C++
#if defined(_MSC_VER)
D3D12_CPU_DESCRIPTOR_HANDLE cpuStart(ID3D12DescriptorHeap* h) { return h->GetCPUDescriptorHandleForHeapStart(); }
D3D12_GPU_DESCRIPTOR_HANDLE gpuStart(ID3D12DescriptorHeap* h) { return h->GetGPUDescriptorHandleForHeapStart(); }
#else
D3D12_CPU_DESCRIPTOR_HANDLE cpuStart(ID3D12DescriptorHeap* h) {
    D3D12_CPU_DESCRIPTOR_HANDLE r;
    h->GetCPUDescriptorHandleForHeapStart(&r);
    return r;
}
D3D12_GPU_DESCRIPTOR_HANDLE gpuStart(ID3D12DescriptorHeap* h) {
    D3D12_GPU_DESCRIPTOR_HANDLE r;
    h->GetGPUDescriptorHandleForHeapStart(&r);
    return r;
}
#endif

D3D12_HEAP_PROPERTIES heapOf(D3D12_HEAP_TYPE type) {
    D3D12_HEAP_PROPERTIES p{};
    p.Type = type;
    p.CreationNodeMask = p.VisibleNodeMask = 1;
    return p;
}

D3D12_RESOURCE_DESC bufferDesc(uint64_t size, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = size;
    d.Height = 1;
    d.DepthOrArraySize = 1;
    d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    d.Flags = flags;
    return d;
}

DXGI_FORMAT depthResource(DXGI_FORMAT f) { return f == DXGI_FORMAT_D16_UNORM ? DXGI_FORMAT_R16_TYPELESS : DXGI_FORMAT_R32_TYPELESS; }
DXGI_FORMAT depthSampled(DXGI_FORMAT f) { return f == DXGI_FORMAT_D16_UNORM ? DXGI_FORMAT_R16_UNORM : DXGI_FORMAT_R32_FLOAT; }

} // namespace

uint32_t Device::bytesPerBlock(DXGI_FORMAT f, uint32_t& block) {
    block = 1;
    switch (f) {
    case DXGI_FORMAT_BC1_UNORM:
    case DXGI_FORMAT_BC1_UNORM_SRGB:
    case DXGI_FORMAT_BC4_UNORM: block = 4; return 8;
    case DXGI_FORMAT_BC3_UNORM:
    case DXGI_FORMAT_BC3_UNORM_SRGB:
    case DXGI_FORMAT_BC5_UNORM:
    case DXGI_FORMAT_BC6H_UF16:
    case DXGI_FORMAT_BC7_UNORM:
    case DXGI_FORMAT_BC7_UNORM_SRGB: block = 4; return 16;
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_R8_UINT: return 1;
    case DXGI_FORMAT_R8G8_UNORM:
    case DXGI_FORMAT_R16_FLOAT:
    case DXGI_FORMAT_R16_UNORM: return 2;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R16G16B16A16_SNORM:
    case DXGI_FORMAT_R32G32_FLOAT: return 8;
    case DXGI_FORMAT_R32G32B32A32_FLOAT: return 16;
    default: return 4;
    }
}

void Device::check(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) return;
    HRESULT reason = m_device ? m_device->GetDeviceRemovedReason() : S_OK;
    if (reason != S_OK)
        fatal(format("Η κάρτα γραφικών σταμάτησε να απαντά. Κλείσε άλλα βαριά προγράμματα και ενημέρωσε τον οδηγό της κάρτας.\n"
                     "The graphics card stopped answering. Close other heavy programs and update the graphics driver.\n\n%s: %08lx / %08lx",
                     what, hr, reason));
    if (hr == E_OUTOFMEMORY)
        fatal(format("Δεν φτάνει η μνήμη. Χαμήλωσε την ποιότητα των γραφικών.\nNot enough memory. Lower the graphics quality.\n\n%s", what));
    fatal(format("DirectX 12: %s (%08lx)", what, hr));
}

Device::~Device() { destroy(); }

void Device::createHeap(CpuHeap& h, D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t count) {
    D3D12_DESCRIPTOR_HEAP_DESC d{type, count, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    check(m_device->CreateDescriptorHeap(&d, IID_PPV_ARGS(h.heap.put())), "CreateDescriptorHeap");
    D3D12_CPU_DESCRIPTOR_HANDLE start = cpuStart(h.heap.get());
    uint32_t step = m_device->GetDescriptorHandleIncrementSize(type);
    for (uint32_t i = count; i-- > 0;) h.free.push_back({start.ptr + SIZE_T(i) * step});
}

bool Device::create(HWND window, uint32_t width, uint32_t height, const DeviceOptions& options, std::string& error) {
    UINT factoryFlags = 0;
    if (options.debugLayer) {
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(debug.put())))) {
            debug->EnableDebugLayer();
            factoryFlags = DXGI_CREATE_FACTORY_DEBUG;
            log::info("DirectX debug layer on");
        } else {
            log::warn("the DirectX debug layer is not installed (Windows feature \"Graphics Tools\")");
        }
    }
    if (FAILED(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(m_factory.put()))) && FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(m_factory.put())))) {
        error = "Το παιχνίδι χρειάζεται Windows 10 ή νεότερα.\nThe game needs Windows 10 or newer.";
        return false;
    }

    // The fastest card that can run the shaders: laptops have two
    ComPtr<IDXGIFactory6> factory6;
    m_factory->QueryInterface(IID_PPV_ARGS(factory6.put()));
    std::string rejected;
    for (UINT i = 0; !m_device; i++) {
        ComPtr<IDXGIAdapter1> adapter;
        HRESULT hr = factory6 ? factory6->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(adapter.put()))
                              : m_factory->EnumAdapters1(i, adapter.put());
        if (FAILED(hr)) break;
        DXGI_ADAPTER_DESC1 d{};
        adapter->GetDesc1(&d);
        std::string name = narrow(d.Description);
        if ((d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) || (options.adapter >= 0 && int(i) != options.adapter)) continue;
        ComPtr<ID3D12Device> device;
        if (FAILED(D3D12CreateDevice(adapter.get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(device.put()))) &&
            FAILED(D3D12CreateDevice(adapter.get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(device.put())))) {
            rejected += name + ": DirectX 12 -\n";
            continue;
        }
        D3D12_FEATURE_DATA_D3D12_OPTIONS o{};
        device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &o, sizeof o);
        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_0};
        bool sm6 = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) && sm.HighestShaderModel >= D3D_SHADER_MODEL_6_0;
        if (!sm6 || o.ResourceBindingTier < D3D12_RESOURCE_BINDING_TIER_3) {
            rejected += name + (sm6 ? ": Resource Binding Tier 3 -\n" : ": Shader Model 6 -\n");
            continue;
        }
        m_device = device;
        m_adapterName = name;
        m_videoMemory = d.DedicatedVideoMemory;
    }
    if (!m_device) {
        error = "Η κάρτα γραφικών ή ο οδηγός της δεν υποστηρίζει αυτά που χρειάζεται το παιχνίδι (DirectX 12, Shader Model 6). "
                "Ενημέρωσε τον οδηγό της κάρτας.\n"
                "The graphics card or its driver does not support what the game needs (DirectX 12, Shader Model 6). Update the graphics driver.\n\n" +
                rejected;
        return false;
    }
    log::info("graphics card: %s, %llu MB", m_adapterName.c_str(), (unsigned long long)(m_videoMemory >> 20));

    if (options.debugLayer) {
        ComPtr<ID3D12InfoQueue> queue;
        if (SUCCEEDED(m_device->QueryInterface(IID_PPV_ARGS(queue.put())))) {
            queue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
            queue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, IsDebuggerPresent());
        }
    }

    D3D12_COMMAND_QUEUE_DESC qd{};
    check(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(m_queue.put())), "CreateCommandQueue");
    m_queue->GetTimestampFrequency(&m_gpuFrequency);
    for (auto& a : m_allocators)
        check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(a.put())), "CreateCommandAllocator");
    check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_allocators[0].get(), nullptr, IID_PPV_ARGS(m_list.put())), "CreateCommandList");
    m_list->Close();
    check(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(m_fence.put())), "CreateFence");
    m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kDescriptors, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    check(m_device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(m_heap.put())), "CreateDescriptorHeap");
    m_heapCpu = cpuStart(m_heap.get());
    m_heapGpu = gpuStart(m_heap.get());
    m_descriptorSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for (uint32_t i = kDescriptors; i-- > 0;) m_freeDescriptors.push_back(i);
    createHeap(m_rtvHeap, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 512);
    createHeap(m_dsvHeap, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 128);

    ComPtr<IDXGIFactory5> factory5;
    BOOL tearing = FALSE;
    if (SUCCEEDED(m_factory->QueryInterface(IID_PPV_ARGS(factory5.put()))))
        factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing);
    m_tearing = tearing != FALSE;

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = width;
    sd.Height = height;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 3;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    sd.Flags = m_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    ComPtr<IDXGISwapChain1> swapChain;
    check(m_factory->CreateSwapChainForHwnd(m_queue.get(), window, &sd, nullptr, nullptr, swapChain.put()), "CreateSwapChain");
    check(swapChain->QueryInterface(IID_PPV_ARGS(m_swapChain.put())), "IDXGISwapChain3");
    m_factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    m_width = width;
    m_height = height;
    acquireBackBuffers();
    createRootSignature();

    D3D12_QUERY_HEAP_DESC qh{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, kMaxTimers * 2 * kFramesInFlight, 0};
    if (SUCCEEDED(m_device->CreateQueryHeap(&qh, IID_PPV_ARGS(m_queries.put())))) {
        D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_READBACK);
        D3D12_RESOURCE_DESC bd = bufferDesc(uint64_t(qh.Count) * 8);
        check(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(m_queryResult.put())),
              "query buffer");
    }
    return true;
}

void Device::createRootSignature() {
    // Ranges of different kinds lie over each other in the one heap, each in its own register space
    D3D12_DESCRIPTOR_RANGE1 ranges[13]{};
    uint32_t n = 0;
    auto add = [&](D3D12_DESCRIPTOR_RANGE_TYPE type, uint32_t space) {
        ranges[n].RangeType = type;
        ranges[n].NumDescriptors = UINT_MAX;
        ranges[n].BaseShaderRegister = 0;
        ranges[n].RegisterSpace = space;
        ranges[n].Flags = D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE;
        ranges[n].OffsetInDescriptorsFromTableStart = 0;
        n++;
    };
    for (uint32_t space = 1; space <= 7; space++) add(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, space);
    for (uint32_t space = 1; space <= 6; space++) add(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, space);

    D3D12_ROOT_PARAMETER1 p[5]{};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    p[0].Constants = {0, 0, 16};
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    p[1].Descriptor = {1, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    p[2].Descriptor = {2, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};
    p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    p[3].DescriptorTable = {n, ranges};
    p[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; // one per object
    p[4].Descriptor = {3, 0, D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE};

    D3D12_STATIC_SAMPLER_DESC s[7]{};
    auto sampler = [&](uint32_t i, D3D12_FILTER filter, D3D12_TEXTURE_ADDRESS_MODE mode, uint32_t aniso) {
        s[i].Filter = filter;
        s[i].AddressU = s[i].AddressV = s[i].AddressW = mode;
        s[i].MaxAnisotropy = aniso;
        s[i].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        s[i].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
        s[i].MaxLOD = D3D12_FLOAT32_MAX;
        s[i].ShaderRegister = i;
    };
    sampler(0, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_WRAP, 8);
    sampler(1, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 1);
    sampler(2, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 1);
    sampler(3, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP, 1);
    sampler(4, D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 1);
    s[4].ComparisonFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL; // reversed depth
    sampler(5, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 8);
    sampler(6, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_WRAP, 1);

    D3D12_VERSIONED_ROOT_SIGNATURE_DESC d{};
    d.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
    d.Desc_1_1 = {5, p, 7, s, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ComPtr<ID3DBlob> blob, message;
    HRESULT hr = D3D12SerializeVersionedRootSignature(&d, blob.put(), message.put());
    if (FAILED(hr)) fatal(std::string("root signature: ") + (message ? static_cast<const char*>(message->GetBufferPointer()) : "?"));
    check(m_device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(m_root.put())), "CreateRootSignature");
}

void Device::acquireBackBuffers() {
    for (UINT i = 0; i < 3; i++) {
        Texture& t = m_backBuffers[i];
        check(m_swapChain->GetBuffer(i, IID_PPV_ARGS(t.resource.put())), "GetBuffer");
        t.desc = {};
        t.desc.width = m_width;
        t.desc.height = m_height;
        t.desc.format = screenFormat();
        t.desc.use = kRenderTarget;
        t.desc.name = "back buffer";
        t.state = D3D12_RESOURCE_STATE_PRESENT;
        if (t.rtv.empty()) {
            t.rtv.push_back(m_rtvHeap.free.back());
            m_rtvHeap.free.pop_back();
        }
        m_device->CreateRenderTargetView(t.resource.get(), nullptr, t.rtv[0]);
    }
}

void Device::resize(uint32_t width, uint32_t height) {
    if ((width == m_width && height == m_height) || width == 0 || height == 0) return;
    waitIdle();
    for (auto& t : m_backBuffers) t.resource.reset();
    check(m_swapChain->ResizeBuffers(3, width, height, screenFormat(), m_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0), "ResizeBuffers");
    m_width = width;
    m_height = height;
    acquireBackBuffers();
    createWide();
}

void Device::createWide() {
    if (m_wide) release(m_wide);
    m_wide = Texture();
    if (!m_hdr) return;
    TextureDesc d;
    d.width = m_width;
    d.height = m_height;
    d.format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    d.use = kRenderTarget;
    d.name = "picture for HDR";
    m_wide = createTexture(d);
}

bool Device::hdrScreen() {
    ComPtr<IDXGIOutput> output;
    ComPtr<IDXGIOutput6> screen;
    DXGI_OUTPUT_DESC1 d{};
    if (!m_swapChain || FAILED(m_swapChain->GetContainingOutput(output.put())) || !output || FAILED(output->QueryInterface(IID_PPV_ARGS(screen.put()))) || FAILED(screen->GetDesc1(&d))) return false;
    if (d.ColorSpace != DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) return false;
    if (d.MaxLuminance > 100) m_peak = std::min(d.MaxLuminance, 4000.0f);
    return true;
}

bool Device::setHdr(bool on, bool evenWithout) {
    if (on && !evenWithout && !hdrScreen()) on = false;
    if (on == m_hdr || !m_swapChain) return m_hdr;
    waitIdle();
    for (auto& t : m_backBuffers) t.resource.reset();
    m_hdr = on;
    const UINT flags = m_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    const auto space = [&] { return m_hdr ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709; };
    HRESULT hr = m_swapChain->ResizeBuffers(3, m_width, m_height, screenFormat(), flags);
    if (SUCCEEDED(hr)) {
        UINT can = 0;
        const bool good = SUCCEEDED(m_swapChain->CheckColorSpaceSupport(space(), &can)) && (can & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT) && SUCCEEDED(m_swapChain->SetColorSpace1(space()));
        if (!good && m_hdr && !evenWithout) hr = E_FAIL;
    }
    if (FAILED(hr) && m_hdr) { // back to an ordinary picture
        m_hdr = false;
        check(m_swapChain->ResizeBuffers(3, m_width, m_height, screenFormat(), flags), "ResizeBuffers");
        m_swapChain->SetColorSpace1(space());
    } else
        check(hr, "ResizeBuffers");
    acquireBackBuffers();
    createWide();
    m_backIndex = m_swapChain->GetCurrentBackBufferIndex();
    log::info("HDR10 %s, brightest white %.0f cd/m2", m_hdr ? "on" : "off", double(m_peak));
    return m_hdr;
}

void Device::waitIdle() {
    if (!m_queue) return;
    m_queue->Signal(m_fence.get(), ++m_fenceValue);
    if (m_fence->GetCompletedValue() < m_fenceValue) {
        m_fence->SetEventOnCompletion(m_fenceValue, m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
}

void Device::destroy() {
    if (!m_device) return;
    waitIdle();
    collectTrash(true);
    for (auto& pages : m_pages) pages.clear();
    for (auto& t : m_backBuffers) t.resource.reset();
    m_swapChain.reset();
    if (m_fenceEvent) CloseHandle(m_fenceEvent);
    m_fenceEvent = nullptr;
    m_queryResult.reset();
    m_queries.reset();
    m_root.reset();
    m_list.reset();
    for (auto& a : m_allocators) a.reset();
    m_fence.reset();
    m_queue.reset();
    m_heap.reset();
    m_rtvHeap.heap.reset();
    m_dsvHeap.heap.reset();
    m_device.reset();
    m_factory.reset();
}

// ------------------------------------------------------------------ one frame

ID3D12GraphicsCommandList* Device::begin() {
    m_slot = uint32_t(m_frame % kFramesInFlight);
    if (m_fence->GetCompletedValue() < m_fenceOfFrame[m_slot]) {
        m_fence->SetEventOnCompletion(m_fenceOfFrame[m_slot], m_fenceEvent);
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }
    if (m_fence->GetCompletedValue() == UINT64_MAX) check(DXGI_ERROR_DEVICE_REMOVED, "fence");
    collectTrash(false);

    // Results of the timers this slot recorded last time
    auto& names = m_queryNames[m_slot];
    if (!names.empty() && m_queryResult) {
        m_timings.clear();
        uint64_t* t = nullptr;
        SIZE_T first = SIZE_T(m_slot) * kMaxTimers * 2 * 8;
        D3D12_RANGE range{first, first + names.size() * 16};
        if (SUCCEEDED(m_queryResult->Map(0, &range, reinterpret_cast<void**>(&t)))) {
            for (size_t i = 0; i < names.size(); i++) {
                uint64_t a = t[first / 8 + i * 2], b = t[first / 8 + i * 2 + 1];
                m_timings.push_back({names[i], b > a ? float(double(b - a) * 1000.0 / double(m_gpuFrequency)) : 0.0f});
            }
            D3D12_RANGE none{0, 0};
            m_queryResult->Unmap(0, &none);
        }
    }
    names.clear();
    m_queryStack.clear();

    m_recording = true;
    auto& pages = m_pages[m_slot];
    for (auto& p : pages) p.used = 0;
    while (pages.size() > 4) pages.pop_back(); // memory of a heavy moment, for example loading
    m_uploaded = 0;

    check(m_allocators[m_slot]->Reset(), "allocator reset");
    check(m_list->Reset(m_allocators[m_slot].get(), nullptr), "list reset");
    ID3D12DescriptorHeap* heap = m_heap.get();
    m_list->SetDescriptorHeaps(1, &heap);
    m_list->SetGraphicsRootSignature(m_root.get());
    m_list->SetComputeRootSignature(m_root.get());
    m_list->SetGraphicsRootDescriptorTable(3, m_heapGpu);
    m_list->SetComputeRootDescriptorTable(3, m_heapGpu);
    m_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_pipeline = nullptr;
    m_bindDirty = 3;
    m_backIndex = m_swapChain->GetCurrentBackBufferIndex();
    return m_list.get();
}

void Device::end(bool vsync) {
    if (m_hdr && convert) {
        transition(m_wide, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        setTargets({&m_backBuffers[m_backIndex]}, nullptr);
        convert(m_wide);
    }
    transition(m_backBuffers[m_backIndex], D3D12_RESOURCE_STATE_PRESENT);
    flushBarriers();
    auto& names = m_queryNames[m_slot];
    if (!names.empty() && m_queries) {
        UINT first = m_slot * kMaxTimers * 2;
        m_list->ResolveQueryData(m_queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, first, UINT(names.size() * 2), m_queryResult.get(), UINT64(first) * 8);
    }
    check(m_list->Close(), "command list");
    m_recording = false;
    ID3D12CommandList* lists[] = {m_list.get()};
    m_queue->ExecuteCommandLists(1, lists);
    for (Buffer* b : m_touched) b->state = D3D12_RESOURCE_STATE_COMMON;
    m_touched.clear();
    HRESULT hr = m_swapChain->Present(vsync ? 1 : 0, !vsync && m_tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    if (FAILED(hr)) check(hr, "Present");
    m_queue->Signal(m_fence.get(), ++m_fenceValue);
    m_fenceOfFrame[m_slot] = m_fenceValue;
    m_frame++;
}

void Device::collectTrash(bool everything) {
    std::lock_guard lock(m_resourceMutex);
    size_t kept = 0;
    for (size_t i = 0; i < m_trash.size(); i++) {
        Trash& t = m_trash[i];
        if (!everything && t.frame + kFramesInFlight > m_frame) {
            if (kept != i) m_trash[kept] = std::move(t);
            kept++;
            continue;
        }
        m_freeDescriptors.insert(m_freeDescriptors.end(), t.descriptors.begin(), t.descriptors.end());
        m_rtvHeap.free.insert(m_rtvHeap.free.end(), t.rtv.begin(), t.rtv.end());
        m_dsvHeap.free.insert(m_dsvHeap.free.end(), t.dsv.begin(), t.dsv.end());
    }
    m_trash.resize(kept);
}

// ------------------------------------------------------------------ resources

uint32_t Device::allocateDescriptor() {
    std::lock_guard lock(m_resourceMutex);
    if (m_freeDescriptors.empty()) fatal("out of descriptors");
    uint32_t i = m_freeDescriptors.back();
    m_freeDescriptors.pop_back();
    return i;
}

Texture Device::createTexture(const TextureDesc& desc, const float* clearColour) {
    Texture t;
    t.desc = desc;
    bool depth = desc.use & kDepth;
    D3D12_RESOURCE_DESC d{};
    d.Dimension = desc.volume ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = desc.width;
    d.Height = desc.height;
    d.DepthOrArraySize = UINT16(desc.layers);
    d.MipLevels = UINT16(desc.mips);
    d.Format = depth ? depthResource(desc.format) : desc.format;
    d.SampleDesc.Count = 1;
    if (desc.use & kRenderTarget) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (depth) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    if (desc.use & kUnordered) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    D3D12_CLEAR_VALUE clear{};
    clear.Format = desc.format;
    if (clearColour) memcpy(clear.Color, clearColour, sizeof clear.Color);
    bool clearable = desc.use & (kRenderTarget | kDepth);
    if (depth) clear.DepthStencil = {0.0f, 0}; // reversed depth: far is 0

    t.state = depth                        ? D3D12_RESOURCE_STATE_DEPTH_WRITE
              : (desc.use & kRenderTarget) ? D3D12_RESOURCE_STATE_RENDER_TARGET
              : (desc.use & kUnordered)    ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS
                                           : D3D12_RESOURCE_STATE_COPY_DEST;
    D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_DEFAULT);
    check(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, t.state, clearable ? &clear : nullptr, IID_PPV_ARGS(t.resource.put())),
          desc.name);
    t.resource->SetName(widen(desc.name).c_str());

    auto makeSrv = [&](uint32_t firstMip, uint32_t mips) {
        D3D12_SHADER_RESOURCE_VIEW_DESC v{};
        v.Format = depth ? depthSampled(desc.format) : desc.format;
        v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        if (desc.volume) {
            v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
            v.Texture3D = {firstMip, mips, 0.0f};
        } else if (desc.cube) {
            v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
            v.TextureCube = {firstMip, mips, 0.0f};
        } else if (desc.array || desc.layers > 1) {
            v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
            v.Texture2DArray = {firstMip, mips, 0, desc.layers, 0, 0.0f};
        } else {
            v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            v.Texture2D = {firstMip, mips, 0, 0.0f};
        }
        uint32_t i = allocateDescriptor();
        m_device->CreateShaderResourceView(t.resource.get(), &v, descriptorCpu(i));
        return i;
    };
    t.srv = makeSrv(0, desc.mips);
    if ((desc.use & (kUnordered | kRenderTarget)) && desc.mips > 1)
        for (uint32_t m = 0; m < desc.mips; m++) t.mipSrv.push_back(makeSrv(m, 1));

    if (desc.use & kUnordered)
        for (uint32_t m = 0; m < desc.mips; m++) {
            D3D12_UNORDERED_ACCESS_VIEW_DESC v{};
            v.Format = desc.format;
            if (desc.volume) {
                v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE3D;
                v.Texture3D = {m, 0, UINT(-1)};
            } else if (desc.cube || desc.array || desc.layers > 1) {
                v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
                v.Texture2DArray = {m, 0, desc.layers, 0};
            } else {
                v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
                v.Texture2D = {m, 0};
            }
            uint32_t i = allocateDescriptor();
            m_device->CreateUnorderedAccessView(t.resource.get(), nullptr, &v, descriptorCpu(i));
            t.uav.push_back(i);
        }

    std::lock_guard lock(m_resourceMutex);
    if (desc.use & kRenderTarget)
        for (uint32_t l = 0; l < desc.layers; l++)
            for (uint32_t m = 0; m < desc.mips; m++) {
                D3D12_RENDER_TARGET_VIEW_DESC v{};
                v.Format = desc.format;
                if (desc.layers > 1 || desc.array) {
                    v.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
                    v.Texture2DArray = {m, l, 1, 0};
                } else {
                    v.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
                    v.Texture2D = {m, 0};
                }
                if (m_rtvHeap.free.empty()) fatal("out of render target views");
                D3D12_CPU_DESCRIPTOR_HANDLE h = m_rtvHeap.free.back();
                m_rtvHeap.free.pop_back();
                m_device->CreateRenderTargetView(t.resource.get(), &v, h);
                t.rtv.push_back(h);
            }
    if (depth)
        for (uint32_t l = 0; l < desc.layers * 2; l++) { // the second half: read-only views
            D3D12_DEPTH_STENCIL_VIEW_DESC v{};
            v.Format = desc.format;
            if (l >= desc.layers) v.Flags = D3D12_DSV_FLAG_READ_ONLY_DEPTH;
            if (desc.layers > 1 || desc.array) {
                v.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
                v.Texture2DArray = {0, l % desc.layers, 1};
            } else {
                v.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
            }
            if (m_dsvHeap.free.empty()) fatal("out of depth views");
            D3D12_CPU_DESCRIPTOR_HANDLE h = m_dsvHeap.free.back();
            m_dsvHeap.free.pop_back();
            m_device->CreateDepthStencilView(t.resource.get(), &v, h);
            t.dsv.push_back(h);
        }
    return t;
}

Buffer Device::createBuffer(uint64_t size, bool unordered, const char* name) {
    Buffer b;
    b.size = (size + 255) & ~255ull;
    D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_RESOURCE_DESC d = bufferDesc(b.size, unordered ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE);
    check(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(b.resource.put())), name);
    b.resource->SetName(widen(name).c_str());
    b.address = b.resource->GetGPUVirtualAddress();
    D3D12_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format = DXGI_FORMAT_R32_TYPELESS;
    v.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    v.Buffer.NumElements = UINT(b.size / 4);
    v.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    b.srv = allocateDescriptor();
    m_device->CreateShaderResourceView(b.resource.get(), &v, descriptorCpu(b.srv));
    if (unordered) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC u{};
        u.Format = DXGI_FORMAT_R32_TYPELESS;
        u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
        u.Buffer.NumElements = UINT(b.size / 4);
        u.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
        b.uav = allocateDescriptor();
        m_device->CreateUnorderedAccessView(b.resource.get(), nullptr, &u, descriptorCpu(b.uav));
    }
    return b;
}

void Device::release(Texture& t) {
    if (!t.resource) return;
    Trash trash;
    trash.frame = m_frame;
    trash.resource = std::move(t.resource);
    if (t.srv != kNone) trash.descriptors.push_back(t.srv);
    trash.descriptors.insert(trash.descriptors.end(), t.mipSrv.begin(), t.mipSrv.end());
    trash.descriptors.insert(trash.descriptors.end(), t.uav.begin(), t.uav.end());
    trash.rtv = std::move(t.rtv);
    trash.dsv = std::move(t.dsv);
    std::lock_guard lock(m_resourceMutex);
    m_trash.push_back(std::move(trash));
    t = {};
}

void Device::release(Buffer& b) {
    if (!b.resource) return;
    m_touched.erase(std::remove(m_touched.begin(), m_touched.end(), &b), m_touched.end());
    Trash trash;
    trash.frame = m_frame;
    trash.resource = std::move(b.resource);
    if (b.srv != kNone) trash.descriptors.push_back(b.srv);
    if (b.uav != kNone) trash.descriptors.push_back(b.uav);
    std::lock_guard lock(m_resourceMutex);
    m_trash.push_back(std::move(trash));
    b = {};
}

Upload Device::upload(uint64_t size, uint64_t alignment) {
    auto& pages = m_pages[m_slot];
    Page* page = nullptr;
    for (auto& p : pages)
        if (((p.used + alignment - 1) & ~(alignment - 1)) + size <= p.size) {
            page = &p;
            break;
        }
    if (!page) {
        Page p;
        p.size = std::max(kPageSize, size);
        D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC d = bufferDesc(p.size);
        check(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(p.resource.put())),
              "upload memory");
        D3D12_RANGE none{0, 0};
        check(p.resource->Map(0, &none, reinterpret_cast<void**>(&p.cpu)), "Map");
        p.gpu = p.resource->GetGPUVirtualAddress();
        pages.push_back(std::move(p));
        page = &pages.back();
    }
    uint64_t at = (page->used + alignment - 1) & ~(alignment - 1);
    page->used = at + size;
    m_uploaded += size;
    return {page->cpu + at, page->gpu + at, page->resource.get(), at};
}

Upload Device::uploadData(const void* data, uint64_t size, uint64_t alignment) {
    Upload u = upload(size, alignment);
    memcpy(u.cpu, data, size_t(size));
    return u;
}

void Device::copyToBuffer(Buffer& target, uint64_t offset, const void* data, uint64_t size) {
    if (size == 0) return;
    if (!m_recording) fatal("copyToBuffer: data for the graphics card can only be sent between begin and end of a frame");
    Upload u = uploadData(data, size, 16);
    transition(target, D3D12_RESOURCE_STATE_COPY_DEST);
    flushBarriers();
    m_list->CopyBufferRegion(target.resource.get(), offset, u.resource, u.offset, size);
}

void Device::copyToTexture(Texture& target, uint32_t mip, uint32_t layer, const void* data, uint32_t rowBytes, uint32_t rows, uint32_t depth) {
    if (!m_recording) fatal("copyToTexture: data for the graphics card can only be sent between begin and end of a frame");
    uint32_t block = 1;
    bytesPerBlock(target.desc.format, block);
    uint32_t pitch = (rowBytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    Upload u = upload(uint64_t(pitch) * rows * depth, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
    const uint8_t* source = static_cast<const uint8_t*>(data);
    for (uint32_t r = 0; r < rows * depth; r++) memcpy(static_cast<uint8_t*>(u.cpu) + size_t(r) * pitch, source + size_t(r) * rowBytes, rowBytes);
    transition(target, D3D12_RESOURCE_STATE_COPY_DEST);
    flushBarriers();
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = target.resource.get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.SubresourceIndex = mip + (target.desc.volume ? 0 : layer * target.desc.mips);
    from.pResource = u.resource;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint.Offset = u.offset;
    uint32_t w = std::max(1u, target.desc.width >> mip), h = std::max(1u, target.desc.height >> mip);
    from.PlacedFootprint.Footprint = {target.desc.format, (w + block - 1) / block * block, (h + block - 1) / block * block, depth, pitch};
    m_list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
}

std::vector<uint8_t> Device::readBack(Texture& t, uint32_t& rowPitch) {
    // Its own small command list, so that it also works between two frames
    uint32_t block = 1, bytes = bytesPerBlock(t.desc.format, block);
    rowPitch = (t.desc.width * bytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    uint64_t size = uint64_t(rowPitch) * t.desc.height;
    ComPtr<ID3D12Resource> buffer;
    D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_READBACK);
    D3D12_RESOURCE_DESC d = bufferDesc(size);
    check(m_device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(buffer.put())), "read back");
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(allocator.put())), "CreateCommandAllocator");
    check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.get(), nullptr, IID_PPV_ARGS(list.put())), "CreateCommandList");
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {t.resource.get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, t.state, D3D12_RESOURCE_STATE_COPY_SOURCE};
    if (t.state != D3D12_RESOURCE_STATE_COPY_SOURCE) list->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = buffer.get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {t.desc.format, t.desc.width, t.desc.height, 1, rowPitch};
    from.pResource = t.resource.get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    if (t.state != D3D12_RESOURCE_STATE_COPY_SOURCE) list->ResourceBarrier(1, &b);
    check(list->Close(), "command list");
    ID3D12CommandList* lists[] = {list.get()};
    m_queue->ExecuteCommandLists(1, lists);
    waitIdle();
    std::vector<uint8_t> out(static_cast<size_t>(size));
    void* p = nullptr;
    check(buffer->Map(0, nullptr, &p), "Map");
    memcpy(out.data(), p, out.size());
    buffer->Unmap(0, nullptr);
    return out;
}

// ------------------------------------------------------------------ states

void Device::transition(Texture& t, D3D12_RESOURCE_STATES state) {
    if (t.state == state) return;
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {t.resource.get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, t.state, state};
    m_barriers.push_back(b);
    t.state = state;
}

void Device::transition(Buffer& buffer, D3D12_RESOURCE_STATES state) {
    if (buffer.state == state) return;
    if (buffer.state == D3D12_RESOURCE_STATE_COMMON) {
        // The first use in a command list changes the state by itself, except for unordered access after nothing: that works too
        m_touched.push_back(&buffer);
    }
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition = {buffer.resource.get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, buffer.state, state};
    m_barriers.push_back(b);
    buffer.state = state;
}

void Device::mipWritten(Texture& t, uint32_t mip) {
    uint32_t layers = t.desc.volume ? 1 : t.desc.layers;
    for (uint32_t l = 0; l < layers; l++) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition = {t.resource.get(), mip + l * t.desc.mips, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kReadState};
        m_barriers.push_back(b);
    }
    flushBarriers();
}

void Device::mipsFinished(Texture& t) { t.state = kReadState; }

ReadBuffer Device::createReadBuffer(uint64_t size, const char* name) {
    ReadBuffer r;
    r.size = (size + 255) & ~uint64_t(255);
    D3D12_HEAP_PROPERTIES heap = heapOf(D3D12_HEAP_TYPE_READBACK);
    D3D12_RESOURCE_DESC d = bufferDesc(r.size * kFramesInFlight);
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(r.resource.put())), name);
    check(r.resource->Map(0, nullptr, reinterpret_cast<void**>(&r.cpu)), name); // stays mapped
    memset(r.cpu, 0, size_t(d.Width));
    return r;
}

FrameBuffer Device::createFrameBuffer(uint64_t size, const char* name) {
    FrameBuffer b;
    b.size = (size + 255) & ~uint64_t(255);
    D3D12_HEAP_PROPERTIES heap = heapOf(D3D12_HEAP_TYPE_UPLOAD);
    D3D12_RESOURCE_DESC d = bufferDesc(b.size * kFramesInFlight);
    check(m_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(b.resource.put())), name);
    D3D12_RANGE nothing{0, 0};
    check(b.resource->Map(0, &nothing, reinterpret_cast<void**>(&b.cpu)), name); // stays mapped
    b.resource->SetName(widen(name).c_str());
    D3D12_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format = DXGI_FORMAT_R32_TYPELESS;
    v.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    v.Buffer.NumElements = UINT(d.Width / 4);
    v.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    b.srv = allocateDescriptor();
    m_device->CreateShaderResourceView(b.resource.get(), &v, descriptorCpu(b.srv));
    return b;
}

uint32_t Device::write(FrameBuffer& b, const void* data, uint64_t bytes) {
    uint64_t place = (b.used + 15) & ~uint64_t(15);
    if (place + bytes > b.size) return kNone;
    memcpy(b.cpu + b.size * m_slot + place, data, size_t(bytes));
    b.used = place + bytes;
    return uint32_t(b.size * m_slot + place);
}

void Device::copyToRead(ReadBuffer& target, Buffer& source, uint64_t bytes) {
    transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE);
    flushBarriers();
    m_list->CopyBufferRegion(target.resource.get(), target.size * m_slot, source.resource.get(), 0, bytes);
}

void Device::copyToRead(ReadBuffer& target, Texture& source, uint32_t mip, uint32_t rowPitch) {
    transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE);
    flushBarriers();
    D3D12_TEXTURE_COPY_LOCATION from{}, to{};
    from.pResource = source.resource.get();
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.SubresourceIndex = mip;
    to.pResource = target.resource.get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Offset = target.size * m_slot;
    to.PlacedFootprint.Footprint = {source.desc.format, std::max(1u, source.desc.width >> mip), std::max(1u, source.desc.height >> mip), 1, rowPitch};
    m_list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
}

void Device::unorderedBarrier(ID3D12Resource* r) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    b.UAV.pResource = r;
    m_barriers.push_back(b);
}

void Device::flushBarriers() {
    if (m_barriers.empty()) return;
    m_list->ResourceBarrier(UINT(m_barriers.size()), m_barriers.data());
    m_barriers.clear();
}

// ------------------------------------------------------------------ binding

void Device::setPipeline(ID3D12PipelineState* pipeline, bool compute) {
    if (pipeline != m_pipeline) m_list->SetPipelineState(pipeline);
    m_pipeline = pipeline;
    m_compute = compute;
    bindRoot(compute);
}

void Device::setViewConstants(D3D12_GPU_VIRTUAL_ADDRESS a) {
    m_constants[1] = a;
    m_bindDirty = 3;
}

void Device::bindRoot(bool compute) {
    uint32_t bit = compute ? 1u : 2u;
    if (!(m_bindDirty & bit)) return;
    m_bindDirty &= ~bit;
    for (UINT i = 0; i < 2; i++)
        if (m_constants[i]) {
            if (compute)
                m_list->SetComputeRootConstantBufferView(1 + i, m_constants[i]);
            else
                m_list->SetGraphicsRootConstantBufferView(1 + i, m_constants[i]);
        }
}

void Device::push(const void* data, uint32_t bytes) {
    if (m_compute)
        m_list->SetComputeRoot32BitConstants(0, bytes / 4, data, 0);
    else
        m_list->SetGraphicsRoot32BitConstants(0, bytes / 4, data, 0);
}

void Device::setObject(const void* data, uint32_t bytes) {
    m_list->SetGraphicsRootConstantBufferView(4, uploadData(data, bytes, 256).gpu);
}

void Device::dispatch(uint32_t x, uint32_t y, uint32_t z) {
    flushBarriers();
    m_list->Dispatch(x, y, z);
}

void Device::setTargets(std::initializer_list<Texture*> colours, Texture* depth, bool readOnlyDepth, uint32_t layer, uint32_t mip) {
    D3D12_CPU_DESCRIPTOR_HANDLE rtv[8]{};
    UINT n = 0;
    uint32_t w = 1, h = 1;
    for (Texture* t : colours) {
        transition(*t, D3D12_RESOURCE_STATE_RENDER_TARGET);
        rtv[n++] = t->rtv[layer * t->desc.mips + mip];
        w = std::max(1u, t->desc.width >> mip);
        h = std::max(1u, t->desc.height >> mip);
    }
    if (depth) {
        transition(*depth, readOnlyDepth ? D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
                                         : D3D12_RESOURCE_STATE_DEPTH_WRITE);
        if (n == 0) {
            w = depth->desc.width;
            h = depth->desc.height;
        }
    }
    flushBarriers();
    m_list->OMSetRenderTargets(n, rtv, FALSE, depth ? &depth->dsv[layer + (readOnlyDepth ? depth->desc.layers : 0)] : nullptr);
    D3D12_VIEWPORT vp{0, 0, float(w), float(h), 0, 1};
    D3D12_RECT rect{0, 0, LONG(w), LONG(h)};
    m_list->RSSetViewports(1, &vp);
    m_list->RSSetScissorRects(1, &rect);
}

void Device::drawFullscreen() {
    flushBarriers();
    m_list->DrawInstanced(3, 1, 0, 0);
}

// ------------------------------------------------------------------ timers

void Device::beginTimer(const char* name) {
    auto& names = m_queryNames[m_slot];
    if (!m_queries || names.size() >= kMaxTimers) {
        m_queryStack.push_back(kNone);
        return;
    }
    uint32_t i = uint32_t(names.size());
    names.push_back(name);
    m_queryStack.push_back(i);
    flushBarriers();
    m_list->EndQuery(m_queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, (m_slot * kMaxTimers + i) * 2);
}

void Device::endTimer() {
    uint32_t i = m_queryStack.back();
    m_queryStack.pop_back();
    if (i != kNone) m_list->EndQuery(m_queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, (m_slot * kMaxTimers + i) * 2 + 1);
}

} // namespace gcs

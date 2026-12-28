// DirectX 12: device, swap chain, command list, memory uploads, textures, buffers and one big descriptor heap.
// Shaders reach every texture and buffer by its number in that heap ("bindless").
#pragma once
#include "core/ComPtr.h"
#include <windows.h>
#include <ole2.h> // must come before d3d12.h with other compilers than Visual C++
#include <d3d12.h>
#include <dxgi1_6.h>
#undef near // leftovers of 16-bit Windows
#undef far
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace gcs {

constexpr uint32_t kFramesInFlight = 2;
constexpr uint32_t kNone = 0xFFFFFFFFu;

enum TextureUse : uint32_t { kSampled = 0, kRenderTarget = 1, kDepth = 2, kUnordered = 4 };

struct TextureDesc {
    uint32_t width = 1, height = 1;
    uint32_t layers = 1; // array size (6 per cube) or, for volumes, the depth
    uint32_t mips = 1;
    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    uint32_t use = kSampled;
    bool volume = false, cube = false, array = false;
    const char* name = "texture";
};

struct Texture {
    ComPtr<ID3D12Resource> resource;
    TextureDesc desc;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    uint32_t srv = kNone;                         // number in the descriptor heap
    std::vector<uint32_t> mipSrv;                 // single mips, for textures that are also written
    std::vector<uint32_t> uav;                    // one per mip
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> rtv; // one per layer and mip: rtv[layer * mips + mip]
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> dsv; // one per layer
    explicit operator bool() const { return bool(resource); }
};

struct Buffer {
    ComPtr<ID3D12Resource> resource;
    uint64_t size = 0;
    D3D12_GPU_VIRTUAL_ADDRESS address = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    uint32_t srv = kNone, uav = kNone; // raw views
    explicit operator bool() const { return bool(resource); }
};

struct Upload { // memory written by the processor and read by the graphics card in this frame
    void* cpu = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
    ID3D12Resource* resource = nullptr;
    uint64_t offset = 0;
};

struct ReadBuffer { // small results of the graphics card for the processor, two frames late
    ComPtr<ID3D12Resource> resource;
    uint8_t* cpu = nullptr;
    uint64_t size = 0; // of one frame
};

struct FrameBuffer { // small data that shaders read by the number of the buffer; written anew by the processor in every frame
    ComPtr<ID3D12Resource> resource;
    uint8_t* cpu = nullptr;
    uint64_t size = 0, used = 0; // of one frame
    uint32_t srv = kNone;
};

struct DeviceOptions {
    bool debugLayer = false;
    int adapter = -1; // -1: the fastest one
};

struct GpuTiming {
    const char* name;
    float milliseconds;
};

class Device {
public:
    ~Device();
    // false and a text for the player when the PC cannot run the game
    bool create(HWND window, uint32_t width, uint32_t height, const DeviceOptions& options, std::string& error);
    void destroy();
    void waitIdle();
    void resize(uint32_t width, uint32_t height);

    ID3D12Device* d3d() const { return m_device.get(); }
    const std::string& adapterName() const { return m_adapterName; }
    uint64_t videoMemory() const { return m_videoMemory; }
    uint32_t width() const { return m_width; }
    uint32_t height() const { return m_height; }
    uint64_t frame() const { return m_frame; }

    // ---- one frame
    ID3D12GraphicsCommandList* begin();
    void end(bool vsync);
    ID3D12GraphicsCommandList* cmd() const { return m_list.get(); }
    ID3D12RootSignature* rootSignature() const { return m_root.get(); }
    Texture& backBuffer() { return m_hdr ? m_wide : m_backBuffers[m_backIndex]; } // what the finished picture and the menu are drawn on

    // ---- screens with HDR10. The picture is made in floating point, 1 is paper white; `convert` turns it into the signal at the end of the frame
    bool hdrScreen(); // the window is on a screen where Windows has switched HDR on
    bool hdr() const { return m_hdr; }
    float peakWhite() const { return m_peak; } // candela per square metre
    bool setHdr(bool on, bool evenWithout = false); // between two frames; evenWithout: for tests on an ordinary screen
    std::function<void(Texture&)> convert;

    // ---- resources
    Texture createTexture(const TextureDesc& desc, const float* clearColour = nullptr);
    Buffer createBuffer(uint64_t size, bool unordered, const char* name);
    void release(Texture& t); // after the frames that still use it
    void release(Buffer& b);
    Upload upload(uint64_t size, uint64_t alignment = 256);
    Upload uploadData(const void* data, uint64_t size, uint64_t alignment = 256);
    void copyToBuffer(Buffer& target, uint64_t offset, const void* data, uint64_t size);
    // rowBytes: bytes of one row of pixels (or of 4x4 blocks) in data
    void copyToTexture(Texture& target, uint32_t mip, uint32_t layer, const void* data, uint32_t rowBytes, uint32_t rows, uint32_t depth = 1);
    uint64_t uploadedThisFrame() const { return m_uploaded; }
    // Copies the texture into memory; waits for the graphics card. Only for screenshots.
    std::vector<uint8_t> readBack(Texture& t, uint32_t& rowPitch);

    FrameBuffer createFrameBuffer(uint64_t size, const char* name);
    void rewind(FrameBuffer& b) { b.used = 0; } // at the start of a frame
    uint32_t write(FrameBuffer& b, const void* data, uint64_t bytes); // place in the buffer for the shader, kNone when it is full
    ReadBuffer createReadBuffer(uint64_t size, const char* name);
    void copyToRead(ReadBuffer& target, Buffer& source, uint64_t bytes);
    void copyToRead(ReadBuffer& target, Texture& source, uint32_t mip, uint32_t rowPitch); // rowPitch: a multiple of 256
    const uint8_t* readable(const ReadBuffer& b) const { return b.cpu ? b.cpu + b.size * m_slot : nullptr; } // before copyToRead of this frame

    // ---- states
    void transition(Texture& t, D3D12_RESOURCE_STATES state);
    void transition(Buffer& b, D3D12_RESOURCE_STATES state);
    void mipWritten(Texture& t, uint32_t mip); // from written to read, for one size of a picture whose other sizes are still written
    void mipsFinished(Texture& t);             // after mipWritten for every size
    void unorderedBarrier(ID3D12Resource* r = nullptr);
    void flushBarriers();

    // ---- binding
    void setPipeline(ID3D12PipelineState* pipeline, bool compute);
    void push(const void* data, uint32_t bytes); // up to 64 bytes, register b0
    void setFrameConstants(D3D12_GPU_VIRTUAL_ADDRESS a) { m_constants[0] = a; m_bindDirty = 3; }
    void setViewConstants(D3D12_GPU_VIRTUAL_ADDRESS a);
    void setObject(const void* data, uint32_t bytes); // register b3, for drawing
    void dispatch(uint32_t x, uint32_t y, uint32_t z);
    void setTargets(std::initializer_list<Texture*> colours, Texture* depth, bool readOnlyDepth = false, uint32_t layer = 0, uint32_t mip = 0);
    void drawFullscreen();

    // ---- time on the graphics card, two frames late
    void beginTimer(const char* name);
    void endTimer();
    const std::vector<GpuTiming>& timings() const { return m_timings; }

    static uint32_t bytesPerBlock(DXGI_FORMAT f, uint32_t& blockSize);

private:
    struct Page {
        ComPtr<ID3D12Resource> resource;
        uint8_t* cpu = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS gpu = 0;
        uint64_t size = 0, used = 0;
    };
    struct Trash {
        uint64_t frame;
        ComPtr<ID3D12Resource> resource;
        std::vector<uint32_t> descriptors;
        std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> rtv, dsv;
    };
    struct CpuHeap {
        ComPtr<ID3D12DescriptorHeap> heap;
        std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> free;
    };

    void createRootSignature();
    void acquireBackBuffers();
    uint32_t allocateDescriptor();
    D3D12_CPU_DESCRIPTOR_HANDLE descriptorCpu(uint32_t i) const { return {m_heapCpu.ptr + SIZE_T(i) * m_descriptorSize}; }
    void collectTrash(bool everything);
    void bindRoot(bool compute);
    void check(HRESULT hr, const char* what);
    void createHeap(CpuHeap& h, D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t count);

    ComPtr<IDXGIFactory4> m_factory;
    ComPtr<ID3D12Device> m_device;
    ComPtr<ID3D12CommandQueue> m_queue;
    ComPtr<IDXGISwapChain3> m_swapChain;
    ComPtr<ID3D12CommandAllocator> m_allocators[kFramesInFlight];
    ComPtr<ID3D12GraphicsCommandList> m_list;
    bool m_recording = false; // between begin and end
    ComPtr<ID3D12Fence> m_fence;
    ComPtr<ID3D12RootSignature> m_root;
    HANDLE m_fenceEvent = nullptr, m_latencyWait = nullptr;
    uint64_t m_fenceValue = 0, m_fenceOfFrame[kFramesInFlight] = {};
    uint64_t m_frame = 0;
    uint32_t m_slot = 0;

    ComPtr<ID3D12DescriptorHeap> m_heap;
    D3D12_CPU_DESCRIPTOR_HANDLE m_heapCpu{};
    D3D12_GPU_DESCRIPTOR_HANDLE m_heapGpu{};
    uint32_t m_descriptorSize = 0;
    std::vector<uint32_t> m_freeDescriptors;
    CpuHeap m_rtvHeap, m_dsvHeap;
    std::mutex m_resourceMutex;
    std::vector<Trash> m_trash;

    std::vector<Page> m_pages[kFramesInFlight];
    uint64_t m_uploaded = 0;

    std::vector<D3D12_RESOURCE_BARRIER> m_barriers;
    std::vector<Buffer*> m_touched; // buffers go back to the common state when the command list ends
    Texture m_backBuffers[3];
    uint32_t m_backIndex = 0, m_width = 0, m_height = 0;
    bool m_tearing = false, m_hdr = false;
    float m_peak = 1000;
    Texture m_wide;
    DXGI_FORMAT screenFormat() const { return m_hdr ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM; }
    void createWide();
    std::string m_adapterName;
    uint64_t m_videoMemory = 0;

    D3D12_GPU_VIRTUAL_ADDRESS m_constants[2] = {};
    uint32_t m_bindDirty = 3;
    bool m_compute = false;
    ID3D12PipelineState* m_pipeline = nullptr;

    ComPtr<ID3D12QueryHeap> m_queries;
    ComPtr<ID3D12Resource> m_queryResult;
    std::vector<const char*> m_queryNames[kFramesInFlight];
    std::vector<uint32_t> m_queryStack;
    std::vector<GpuTiming> m_timings;
    uint64_t m_gpuFrequency = 1;
};

} // namespace gcs

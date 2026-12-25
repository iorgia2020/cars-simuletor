// Vertices and indices of all models in a few large buffers. Loading a map square never creates resources.
#pragma once
#include "render/Device.h"
#include "render/FrameData.h"
#include <map>
#include <memory>

namespace gcs {

struct MeshRange { // one piece of geometry
    uint16_t page = 0xFFFF;
    uint32_t firstVertex = 0, vertices = 0, firstIndex = 0, indices = 0;
    explicit operator bool() const { return page != 0xFFFF; }
};

// Free places in a buffer, neighbours are joined again
class RangeAllocator {
public:
    explicit RangeAllocator(uint32_t size = 0) { reset(size); }
    void reset(uint32_t size);
    uint32_t allocate(uint32_t count); // kNone when nothing fits
    void free(uint32_t offset, uint32_t count);
    uint32_t used() const { return m_used; }

private:
    std::map<uint32_t, uint32_t> m_free; // offset -> count
    uint32_t m_used = 0;
};

class GeometryPool {
public:
    void init(Device& device);
    void destroy();
    MeshRange add(const Vertex* vertices, uint32_t vertexCount, const uint32_t* indices, uint32_t indexCount);
    void remove(MeshRange& r); // the place is used again after the frames in flight
    void beginFrame();
    void bind(); // before drawing: states of the buffers
    void draw(const MeshRange& r, uint32_t instances = 1);
    uint64_t bytes() const;

private:
    struct Page {
        Buffer vertices, indices;
        RangeAllocator freeVertices, freeIndices;
    };
    struct Trash {
        uint64_t frame;
        MeshRange range;
    };
    Device* m_device = nullptr;
    std::vector<std::unique_ptr<Page>> m_pages;
    std::vector<Trash> m_trash;
    int m_bound = -1;
};

// Instances of the map (trees, lamps, windows): 64 bytes each, a 3x4 matrix and four numbers
class InstancePool {
public:
    static constexpr uint32_t kStride = 64;
    void init(Device& device, uint32_t capacity);
    void destroy();
    uint32_t add(const float* data, uint32_t count); // number of the first one, kNone when full
    void remove(uint32_t first, uint32_t count);
    void beginFrame();
    void bind();
    uint32_t srv() const { return m_buffer.srv; }
    uint32_t used() const { return m_free.used(); }

private:
    struct Trash {
        uint64_t frame;
        uint32_t first, count;
    };
    Device* m_device = nullptr;
    Buffer m_buffer;
    RangeAllocator m_free;
    std::vector<Trash> m_trash;
};

} // namespace gcs

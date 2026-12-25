#include "render/GeometryPool.h"
#include "core/Log.h"

namespace gcs {

namespace {
constexpr uint32_t kPageVertices = 1 << 20; // 36 MB
constexpr uint32_t kPageIndices = 3 << 20;  // 12 MB
} // namespace

void RangeAllocator::reset(uint32_t size) {
    m_free.clear();
    if (size) m_free[0] = size;
    m_used = 0;
}

uint32_t RangeAllocator::allocate(uint32_t count) {
    auto best = m_free.end();
    for (auto it = m_free.begin(); it != m_free.end(); ++it) // the smallest hole that is large enough
        if (it->second >= count && (best == m_free.end() || it->second < best->second)) {
            best = it;
            if (it->second == count) break;
        }
    if (best == m_free.end()) return kNone;
    uint32_t offset = best->first, left = best->second - count;
    m_free.erase(best);
    if (left) m_free[offset + count] = left;
    m_used += count;
    return offset;
}

void RangeAllocator::free(uint32_t offset, uint32_t count) {
    m_used -= count;
    auto next = m_free.lower_bound(offset);
    if (next != m_free.end() && offset + count == next->first) {
        count += next->second;
        next = m_free.erase(next);
    }
    if (next != m_free.begin()) {
        auto before = std::prev(next);
        if (before->first + before->second == offset) {
            before->second += count;
            return;
        }
    }
    m_free[offset] = count;
}

void GeometryPool::init(Device& device) { m_device = &device; }

void GeometryPool::destroy() {
    m_pages.clear();
    m_trash.clear();
}

MeshRange GeometryPool::add(const Vertex* vertices, uint32_t vertexCount, const uint32_t* indices, uint32_t indexCount) {
    MeshRange r;
    if (!vertexCount || !indexCount) return r;
    for (size_t p = 0; p <= m_pages.size(); p++) {
        if (p == m_pages.size()) {
            auto page = std::make_unique<Page>();
            uint32_t nv = std::max(kPageVertices, vertexCount), ni = std::max(kPageIndices, indexCount);
            page->vertices = m_device->createBuffer(uint64_t(nv) * sizeof(Vertex), false, "vertices");
            page->indices = m_device->createBuffer(uint64_t(ni) * 4, false, "indices");
            page->freeVertices.reset(nv);
            page->freeIndices.reset(ni);
            m_pages.push_back(std::move(page));
        }
        Page& page = *m_pages[p];
        uint32_t v = page.freeVertices.allocate(vertexCount);
        if (v == kNone) continue;
        uint32_t i = page.freeIndices.allocate(indexCount);
        if (i == kNone) {
            page.freeVertices.free(v, vertexCount);
            continue;
        }
        r.page = uint16_t(p);
        r.firstVertex = v;
        r.vertices = vertexCount;
        r.firstIndex = i;
        r.indices = indexCount;
        m_device->copyToBuffer(page.vertices, uint64_t(v) * sizeof(Vertex), vertices, uint64_t(vertexCount) * sizeof(Vertex));
        m_device->copyToBuffer(page.indices, uint64_t(i) * 4, indices, uint64_t(indexCount) * 4);
        break;
    }
    return r;
}

void GeometryPool::remove(MeshRange& r) {
    if (r) m_trash.push_back({m_device->frame(), r});
    r = MeshRange();
}

void GeometryPool::beginFrame() {
    m_bound = -1;
    size_t keep = 0;
    for (Trash& t : m_trash) {
        if (t.frame + kFramesInFlight < m_device->frame()) {
            m_pages[t.range.page]->freeVertices.free(t.range.firstVertex, t.range.vertices);
            m_pages[t.range.page]->freeIndices.free(t.range.firstIndex, t.range.indices);
        } else {
            m_trash[keep++] = t;
        }
    }
    m_trash.resize(keep);
}

void GeometryPool::bind() {
    m_bound = -1;
    for (auto& p : m_pages) {
        m_device->transition(p->vertices, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
        m_device->transition(p->indices, D3D12_RESOURCE_STATE_INDEX_BUFFER);
    }
    m_device->flushBarriers();
}

void GeometryPool::draw(const MeshRange& r, uint32_t instances) {
    if (!r || !instances) return;
    ID3D12GraphicsCommandList* cmd = m_device->cmd();
    if (m_bound != r.page) {
        const Page& p = *m_pages[r.page];
        D3D12_VERTEX_BUFFER_VIEW v{p.vertices.address, UINT(p.vertices.size), sizeof(Vertex)};
        D3D12_INDEX_BUFFER_VIEW i{p.indices.address, UINT(p.indices.size), DXGI_FORMAT_R32_UINT};
        cmd->IASetVertexBuffers(0, 1, &v);
        cmd->IASetIndexBuffer(&i);
        m_bound = r.page;
    }
    cmd->DrawIndexedInstanced(r.indices, instances, r.firstIndex, INT(r.firstVertex), 0);
}

uint64_t GeometryPool::bytes() const {
    uint64_t n = 0;
    for (auto& p : m_pages) n += p->vertices.size + p->indices.size;
    return n;
}

void InstancePool::init(Device& device, uint32_t capacity) {
    m_device = &device;
    m_buffer = device.createBuffer(uint64_t(capacity) * kStride, false, "instances");
    m_free.reset(capacity);
}

void InstancePool::destroy() {
    m_buffer = Buffer();
    m_trash.clear();
}

uint32_t InstancePool::add(const float* data, uint32_t count) {
    uint32_t first = m_free.allocate(count);
    if (first == kNone) {
        static bool told = false;
        if (!told) log::warn("no more room for objects of the map (%u in use)", m_free.used());
        told = true;
        return kNone;
    }
    m_device->copyToBuffer(m_buffer, uint64_t(first) * kStride, data, uint64_t(count) * kStride);
    return first;
}

void InstancePool::remove(uint32_t first, uint32_t count) {
    if (first != kNone && count) m_trash.push_back({m_device->frame(), first, count});
}

void InstancePool::beginFrame() {
    size_t keep = 0;
    for (Trash& t : m_trash) {
        if (t.frame + kFramesInFlight < m_device->frame())
            m_free.free(t.first, t.count);
        else
            m_trash[keep++] = t;
    }
    m_trash.resize(keep);
}

void InstancePool::bind() {
    m_device->transition(m_buffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_device->flushBarriers();
}

} // namespace gcs

#include "render/OcclusionMap.h"

namespace gcs {

namespace {
constexpr uint32_t kLargest = 256; // pixels per row of the picture that is read back
}

void OcclusionMap::init(Device& device) {
    m_device = &device;
    m_read = device.createReadBuffer(uint64_t(kLargest) * 8 * kLargest, "occlusion");
}

void OcclusionMap::beginFrame(DVec3 camera, DVec3 origin) {
    m_view = m_views[m_device->frame() % kFramesInFlight];
    m_ready = m_view.valid && m_enabled;
    if (!m_ready) return;
    const uint8_t* data = m_device->readable(m_read);
    uint32_t pitch = (m_view.textureWidth * 8 + 255) & ~255u;
    m_levels.resize(1);
    m_levels[0].width = int(m_view.width);
    m_levels[0].height = int(m_view.height);
    m_levels[0].farthest.resize(size_t(m_view.width) * m_view.height);
    for (uint32_t y = 0; y < m_view.height; y++) {
        const float* row = reinterpret_cast<const float*>(data + size_t(y) * pitch);
        for (uint32_t x = 0; x < m_view.width; x++) m_levels[0].farthest[size_t(y) * m_view.width + x] = row[x * 2 + 1];
    }
    while (m_levels.back().width > 2 && m_levels.back().height > 2) {
        const Level& a = m_levels.back();
        Level b;
        b.width = (a.width + 1) / 2;
        b.height = (a.height + 1) / 2;
        b.farthest.resize(size_t(b.width) * size_t(b.height));
        for (int y = 0; y < b.height; y++)
            for (int x = 0; x < b.width; x++) {
                float f = 1e9f;
                for (int k = 0; k < 4; k++)
                    f = std::min(f, a.farthest[size_t(std::min(y * 2 + (k >> 1), a.height - 1)) * size_t(a.width) + size_t(std::min(x * 2 + (k & 1), a.width - 1))]);
                b.farthest[size_t(y) * size_t(b.width) + size_t(x)] = f;
            }
        m_levels.push_back(std::move(b));
    }
    m_shift = origin - m_view.origin;
    m_moved = length(camera - m_view.camera);
    if (m_moved > 60) m_ready = false; // the camera has jumped
}

void OcclusionMap::copy(Texture& pyramid, uint32_t usedWidth, uint32_t usedHeight, const Mat4& viewProj, DVec3 camera, DVec3 origin) {
    uint32_t mip = 0;
    while (mip + 1 < pyramid.desc.mips && (pyramid.desc.width >> mip) > kLargest / 2) mip++;
    View& v = m_views[m_device->frame() % kFramesInFlight];
    v.viewProj = viewProj;
    v.camera = camera;
    v.origin = origin;
    v.textureWidth = pyramid.desc.width >> mip;
    v.width = usedWidth >> mip; // incomplete pixels at the edge are left out
    v.height = usedHeight >> mip;
    v.valid = v.width > 2 && v.height > 2;
    if (v.valid) m_device->copyToRead(m_read, pyramid, mip, (v.textureWidth * 8 + 255) & ~255u);
}

bool OcclusionMap::hides(Vec3 lo, Vec3 hi) const {
    if (!m_ready) return false;
    float grow = m_moved + 0.5f;
    lo = lo + m_shift - Vec3{grow, grow, grow};
    hi = hi + m_shift + Vec3{grow, grow, grow};
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, nearest = 0;
    for (int i = 0; i < 8; i++) {
        Vec4 p = m_view.viewProj * Vec4(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z, 1);
        if (p.w < 0.2f) return false;
        float w = 1 / p.w, x = p.x * w * 0.5f + 0.5f, y = 0.5f - p.y * w * 0.5f;
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y);
        nearest = std::max(nearest, p.z * w);
    }
    if (x0 < 0 || y0 < 0 || x1 > 1 || y1 > 1) return false; // not seen completely last time
    size_t l = 0;
    float size = std::max((x1 - x0) * float(m_levels[0].width), (y1 - y0) * float(m_levels[0].height));
    while (size > 12 && l + 1 < m_levels.size()) {
        size *= 0.5f;
        l++;
    }
    const Level& m = m_levels[l];
    int ax = std::clamp(int(x0 * float(m.width)), 0, m.width - 1), bx = std::clamp(int(x1 * float(m.width)), 0, m.width - 1);
    int ay = std::clamp(int(y0 * float(m.height)), 0, m.height - 1), by = std::clamp(int(y1 * float(m.height)), 0, m.height - 1);
    for (int y = ay; y <= by; y++)
        for (int x = ax; x <= bx; x++)
            if (m.farthest[size_t(y) * size_t(m.width) + size_t(x)] <= nearest) return false;
    return true;
}

} // namespace gcs

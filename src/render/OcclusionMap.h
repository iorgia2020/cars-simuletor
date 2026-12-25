// Finds out what is hidden behind hills and houses: looks into a small depth picture of the frame before last.
#pragma once
#include "render/Device.h"
#include "render/FrameData.h"
#include <vector>

namespace gcs {

class OcclusionMap {
public:
    void init(Device& device);
    void destroy() { m_read = ReadBuffer(); }
    void beginFrame(DVec3 camera, DVec3 origin); // fetches the picture that has arrived
    void copy(Texture& pyramid, uint32_t usedWidth, uint32_t usedHeight, const Mat4& viewProj, DVec3 camera, DVec3 origin); // for a later frame
    bool hides(Vec3 lo, Vec3 hi) const; // box relative to the current origin
    void setEnabled(bool on) { m_enabled = on; }
    bool ready() const { return m_ready; }

private:
    struct View {
        Mat4 viewProj;
        DVec3 camera, origin;
        uint32_t width = 0, height = 0, textureWidth = 0;
        bool valid = false;
    };
    struct Level {
        int width = 0, height = 0;
        std::vector<float> farthest;
    };
    Device* m_device = nullptr;
    ReadBuffer m_read;
    View m_views[kFramesInFlight], m_view;
    std::vector<Level> m_levels;
    Vec3 m_shift; // from the current origin to the old one
    float m_moved = 0;
    bool m_ready = false, m_enabled = true;
};

} // namespace gcs

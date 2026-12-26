// The map page: all of Greece with its real roads, to be moved and zoomed. A place on it can be chosen
#pragma once
#include "core/Jobs.h"
#include "navigation/NavigationSystem.h"
#include "ui/UiDraw.h"
#include "world/MapFile.h"
#include <memory>
#include <mutex>

namespace gcs {

class WorldMap {
public:
    void init(Device& device, Jobs& jobs, const MapFile& map);
    void destroy() { m_picture = Texture(); }
    void show(double x, double z, float metres); // the middle; metres on one pixel
    void move(float dx, float dy, float width) { m_wantX += double(dx * m_metres), m_wantZ += double(dy * m_metres), limit(width); }
    void zoom(float factor, float px, float py); // px, py: pixels from the middle that stay where they are
    void update(float dt, float width, float height);
    void upload(); // inside a frame: the picture that was made on another thread
    void draw(UiDraw& d, float width, float height, float scale, DVec3 car, float heading, const Route* route);
    Vec2 toPixel(double x, double z) const { return {float((x - m_x) / m_metres), float((z - m_z) / m_metres)}; }                   // from the middle
    DVec3 toWorld(float px, float py) const { return {m_x + double(px) * m_metres, 0, m_z + double(py) * m_metres}; }
    float metres() const { return float(m_metres); }
    bool loading() const { return m_loading; }
    const Place* placeAt(float px, float py, float reach) const; // the label or the nearest village that is shown there

private:
    static constexpr int kWidth = 2048, kHeight = 1152;
    struct Picture {
        double x = 0, z = 0, metres = 1; // middle, metres on a pixel
        std::vector<uint8_t> pixels;
    };
    void build(Picture& p) const; // worker thread
    void limit(float width);

    Device* m_device = nullptr;
    Jobs* m_jobs = nullptr;
    const MapFile* m_map = nullptr;
    Texture m_picture;
    double m_x = 0, m_z = 0, m_metres = 300, m_wantX = 0, m_wantZ = 0, m_wantMetres = 300;
    std::shared_ptr<Picture> m_now;
    std::mutex m_mutex;
    std::shared_ptr<Picture> m_next;
    bool m_loading = false;
    struct Label {
        const Place* place;
        Vec2 at; // pixels from the middle
    };
    std::vector<Label> m_labels;
};

} // namespace gcs

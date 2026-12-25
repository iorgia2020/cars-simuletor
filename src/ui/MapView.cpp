#include "ui/MapView.h"

namespace gcs {

namespace {
constexpr int kPixels = 256;
constexpr float kHalf = 2200; // metres around the middle
} // namespace

void MapView::init(Device& device, Jobs& jobs, MapFile& map) {
    m_device = &device;
    m_jobs = &jobs;
    m_map = &map;
    TextureDesc t;
    t.width = t.height = kPixels;
    t.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    t.name = "map picture";
    m_picture = device.createTexture(t);
}

void MapView::build(Piece& p) const {
    const gr::Core& c = m_map->core();
    int ox = int(p.x), oz = int(p.z), r = int(kHalf);
    std::vector<gr::Edge> edges;
    c.edges_in(ox, oz, -kHalf, -kHalf, kHalf, kHalf, edges);
    for (const gr::Edge& e : edges) {
        if (e.cls >= gr::TRACK || e.p.size() < 2) continue;
        Road q;
        q.kind = e.cls;
        q.lo = {1e9f, 1e9f};
        q.hi = {-1e9f, -1e9f};
        Vec2 last{1e9f, 1e9f};
        for (size_t i = 0; i < e.p.size(); i++) {
            Vec2 v{e.p[i].x, e.p[i].z};
            if (i + 1 < e.p.size() && length(v - last) < 7) continue;
            q.p.push_back(v);
            last = v;
            q.lo = {std::min(q.lo.x, v.x), std::min(q.lo.y, v.y)};
            q.hi = {std::max(q.hi.x, v.x), std::max(q.hi.y, v.y)};
        }
        p.roads.push_back(std::move(q));
    }
    std::sort(p.roads.begin(), p.roads.end(), [](const Road& a, const Road& b) { return a.kind > b.kind; }); // large roads on top
    // Sea, land and hills
    gr::Terrain t(&c, ox - r - 60, oz - r - 60, ox + r + 60, oz + r + 60);
    std::vector<float> height(size_t(kPixels) * kPixels), water(size_t(kPixels) * kPixels);
    float step = 2 * kHalf / kPixels;
    for (int j = 0; j < kPixels; j++)
        for (int i = 0; i < kPixels; i++) {
            float level;
            size_t k = size_t(j) * kPixels + size_t(i);
            height[k] = t.shore(ox + double((float(i) + 0.5f) * step - kHalf), oz + double((float(j) + 0.5f) * step - kHalf), water[k], level);
        }
    p.picture.resize(size_t(kPixels) * kPixels * 4);
    for (int j = 0; j < kPixels; j++)
        for (int i = 0; i < kPixels; i++) {
            size_t k = size_t(j) * kPixels + size_t(i);
            auto h = [&](int a, int b) { return height[size_t(std::clamp(b, 0, kPixels - 1)) * kPixels + size_t(std::clamp(a, 0, kPixels - 1))]; };
            float dx = (h(i + 1, j) - h(i - 1, j)) / (2 * step), dz = (h(i, j + 1) - h(i, j - 1)) / (2 * step);
            float light = clamp(1 + (dx + dz) * 1.6f, 0.62f, 1.5f), land = smoothstep(-6, 6, water[k]);
            Vec3 ground = Vec3{34, 41, 47} * light, sea{14, 42, 70}, o = lerp(sea, ground, land);
            uint8_t* q = &p.picture[k * 4];
            q[0] = uint8_t(clamp(o.x, 0, 255));
            q[1] = uint8_t(clamp(o.y, 0, 255));
            q[2] = uint8_t(clamp(o.z, 0, 255));
            q[3] = 255;
        }
}

void MapView::update(DVec3 car) {
    std::shared_ptr<Piece> fresh;
    {
        std::lock_guard lock(m_mutex);
        fresh = std::move(m_next);
        m_next.reset();
    }
    if (fresh) {
        m_device->copyToTexture(m_picture, 0, 0, fresh->picture.data(), kPixels * 4, kPixels);
        m_device->transition(m_picture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        fresh->picture = {};
        m_now = fresh;
        m_loading = false;
    }
    bool need = !m_now || std::max(std::fabs(m_now->x - car.x), std::fabs(m_now->z - car.z)) > double(kHalf) - 1300;
    if (need && !m_loading) {
        m_loading = true;
        auto p = std::make_shared<Piece>();
        p->x = std::floor(car.x);
        p->z = std::floor(car.z);
        m_jobs->add([this, p] {
            build(*p);
            std::lock_guard lock(m_mutex);
            m_next = p;
        });
    }
    if (--m_wait <= 0) { // names: not in every frame
        m_wait = 40;
        float distance = 0, along = 0;
        int e = m_map->core().nearest(car.x, car.z, 30, distance, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY));
        street = e >= 0 ? m_map->roadName(uint32_t(e)) : "";
        double best = 4e8;
        for (const Place& q : m_map->places()) {
            double dx = q.x - car.x, dz = q.z - car.z, d = dx * dx + dz * dz;
            if (d < best) best = d, place = q.name;
        }
    }
}

void MapView::draw(UiDraw& d, float x, float y, float w, float h, DVec3 car, float heading, float metres, float arrow, float alpha) {
    if (!m_now) return;
    d.clip(x, y, w, h);
    float scale = h * 0.62f / metres; // pixels per metre; the car stands in the lower part
    Vec2 centre{x + w * 0.5f, y + h * 0.68f}, at{float(car.x - m_now->x), float(car.z - m_now->z)};
    float half = std::sqrt(w * w + h * h) * 0.75f;
    d.imageTurned(m_picture.srv, centre, half, heading, {0.5f + at.x / (2 * kHalf), 0.5f + at.y / (2 * kHalf)}, half / scale / (2 * kHalf), Colour{1, 1, 1, alpha});
    float cs = std::cos(heading), sn = std::sin(heading), reach = half / scale;
    auto place = [&](Vec2 p) {
        Vec2 q = p - at;
        return Vec2{centre.x + (q.x * cs + q.y * sn) * scale, centre.y + (-q.x * sn + q.y * cs) * scale};
    };
    static const float width[] = {13, 11, 9.5f, 8, 7, 5.5f, 5, 4.5f, 3};
    static const Colour colour[] = {Colour::hex(0xF2A33A), Colour::hex(0xF2B45A), Colour::hex(0xF0D070), Colour::hex(0xF0E3B0), Colour::hex(0xD8DEE4), Colour::hex(0xA4AEB8), Colour::hex(0x98A2AC), Colour::hex(0x8A949E), Colour::hex(0x646E78)};
    for (int pass = 0; pass < 2; pass++) // a dark edge first, then the road
        for (const Road& r : m_now->roads) {
            if (r.lo.x > at.x + reach || r.hi.x < at.x - reach || r.lo.y > at.y + reach || r.hi.y < at.y - reach) continue;
            if (r.kind == gr::SERVICE && scale < 0.12f) continue;
            float t = std::max(width[r.kind] * scale, (r.kind <= gr::SECONDARY ? 3.2f : 1.7f) * h / 260);
            if (pass == 0 && r.kind > gr::TERTIARY) continue;
            Vec2 a = place(r.p[0]);
            for (size_t i = 1; i < r.p.size(); i++) {
                Vec2 b = place(r.p[i]);
                bool visible = std::max(a.x, b.x) > x - 8 && std::min(a.x, b.x) < x + w + 8 && std::max(a.y, b.y) > y - 8 && std::min(a.y, b.y) < y + h + 8;
                if (visible) d.line(a.x, a.y, b.x, b.y, pass ? t : t + h * 0.012f, (pass ? colour[r.kind] : Colour::hex(0x0C1218)).fade(alpha));
                a = b;
            }
        }
    // The car
    Vec2 c = centre;
    d.shadow(c.x - arrow, c.y - arrow, arrow * 2, arrow * 2, Colour{0, 0, 0, 0.55f * alpha}, arrow, arrow * 0.8f);
    d.triangle({c.x, c.y - arrow * 1.15f}, {c.x - arrow * 0.82f, c.y + arrow * 0.85f}, {c.x, c.y + arrow * 0.42f}, Colour::hex(0x59B8FF).fade(alpha));
    d.triangle({c.x, c.y - arrow * 1.15f}, {c.x, c.y + arrow * 0.42f}, {c.x + arrow * 0.82f, c.y + arrow * 0.85f}, Colour::hex(0x2B8DE0).fade(alpha));
    d.noClip();
}

} // namespace gcs

#include "ui/WorldMap.h"
#include "ui/Language.h"

namespace gcs {

namespace {
constexpr double kNode = 0.1; // crossings are stored in decimetres
// The heights every 128 m of the whole region
float coarse(const gr::Core& c, double x, double z) {
    if (c.farHeights.empty()) return 0;
    double u = (x - double(gr::I0) * gr::T) / 128, v = (z - double(gr::J0) * gr::T) / 128;
    if (u < 0 || v < 0 || u >= c.FW - 1 || v >= c.FH - 1) return 0;
    int a = int(u), b = int(v);
    float fu = float(u - a), fv = float(v - b);
    const int16_t* p = &c.farHeights[size_t(b) * size_t(c.FW) + size_t(a)];
    return lerp(lerp(p[0], p[1], fu), lerp(p[c.FW], p[c.FW + 1], fu), fv) * 0.25f;
}

struct Canvas {
    int w, h;
    std::vector<Vec3> p;
    void line(Vec2 a, Vec2 b, float width, Vec3 colour, float alpha) {
        const float r = width * 0.5f + 0.5f;
        int x0 = std::max(int(std::floor(std::min(a.x, b.x) - r)), 0), x1 = std::min(int(std::ceil(std::max(a.x, b.x) + r)), w - 1);
        int y0 = std::max(int(std::floor(std::min(a.y, b.y) - r)), 0), y1 = std::min(int(std::ceil(std::max(a.y, b.y) + r)), h - 1);
        if (x0 > x1 || y0 > y1) return;
        Vec2 d = b - a;
        float l = std::max(d.x * d.x + d.y * d.y, 1e-6f);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                Vec2 q{float(x) + 0.5f - a.x, float(y) + 0.5f - a.y};
                float t = clamp((q.x * d.x + q.y * d.y) / l, 0, 1);
                float k = saturate(r - length(q - d * t)) * alpha;
                if (k > 0) p[size_t(y) * size_t(w) + size_t(x)] = lerp(p[size_t(y) * size_t(w) + size_t(x)], colour, k);
            }
    }
};
} // namespace

void WorldMap::init(Device& device, Jobs& jobs, const MapFile& map) {
    m_device = &device;
    m_jobs = &jobs;
    m_map = &map;
}

void WorldMap::show(double x, double z, float metres) {
    m_x = m_wantX = x;
    m_z = m_wantZ = z;
    m_metres = m_wantMetres = double(metres);
}

void WorldMap::limit(float) {
    const double x0 = double(gr::I0) * gr::T, z0 = double(gr::J0) * gr::T;
    m_wantX = std::clamp(m_wantX, x0, x0 + double(gr::NI) * gr::T);
    m_wantZ = std::clamp(m_wantZ, z0, z0 + double(gr::NJ) * gr::T);
}

void WorldMap::zoom(float factor, float px, float py) {
    double before = m_wantMetres;
    m_wantMetres = std::clamp(m_wantMetres * double(factor), 1.0, 900.0);
    m_wantX += double(px) * (before - m_wantMetres);
    m_wantZ += double(py) * (before - m_wantMetres);
    limit(0);
}

void WorldMap::build(Picture& p) const {
    const gr::Core& c = m_map->core();
    const double left = p.x - p.metres * kWidth * 0.5, top = p.z - p.metres * kHeight * 0.5;
    Canvas q{kWidth, kHeight, std::vector<Vec3>(size_t(kWidth) * kHeight)};
    // Land, hills and sea
    const bool fine = p.metres < 7;
    const int step = fine ? 4 : 1, w = kWidth / step + 1, h = kHeight / step + 1;
    std::vector<float> height(size_t(w) * size_t(h)), land(size_t(w) * size_t(h));
    std::unique_ptr<gr::Terrain> terrain;
    if (fine) terrain = std::make_unique<gr::Terrain>(&c, left - 100, top - 100, left + p.metres * kWidth + 100, top + p.metres * kHeight + 100);
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            size_t k = size_t(j) * size_t(w) + size_t(i);
            double x = left + p.metres * i * step, z = top + p.metres * j * step;
            if (fine) {
                float water, level;
                height[k] = terrain->shore(x, z, water, level);
                land[k] = smoothstep(-8, 8, water);
            } else {
                height[k] = coarse(c, x, z);
                land[k] = smoothstep(0.02f, 0.45f, height[k]);
            }
        }
    const float cell = float(p.metres) * float(step), strong = clamp(std::sqrt(cell / 60), 0.5f, 2.6f);
    auto shade = [&](int i, int j) {
        auto at = [&](int a, int b) { return height[size_t(std::clamp(b, 0, h - 1)) * size_t(w) + size_t(std::clamp(a, 0, w - 1))]; };
        float dx = (at(i + 1, j) - at(i - 1, j)) / (2 * cell), dz = (at(i, j + 1) - at(i, j - 1)) / (2 * cell), y = at(i, j);
        float light = clamp(1 + (dx + dz) * 1.5f * strong, 0.45f, 1.7f);
        Vec3 low{46, 58, 56}, hill{66, 70, 62}, high{98, 98, 96};
        Vec3 ground = (y < 700 ? lerp(low, hill, smoothstep(0, 700, y)) : lerp(hill, high, smoothstep(700, 2000, y))) * light;
        return lerp(Vec3{13, 38, 62}, ground, land[size_t(j) * size_t(w) + size_t(i)]);
    };
    if (!fine) {
        for (int j = 0; j < kHeight; j++)
            for (int i = 0; i < kWidth; i++) q.p[size_t(j) * kWidth + size_t(i)] = shade(i, j);
    } else {
        std::vector<Vec3> rough(size_t(w) * size_t(h));
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) rough[size_t(j) * size_t(w) + size_t(i)] = shade(i, j);
        for (int j = 0; j < kHeight; j++)
            for (int i = 0; i < kWidth; i++) {
                int a = i / step, b = j / step;
                float fx = float(i % step) / float(step), fy = float(j % step) / float(step);
                const Vec3* r = &rough[size_t(b) * size_t(w) + size_t(a)];
                q.p[size_t(j) * kWidth + size_t(i)] = lerp(lerp(r[0], r[1], fx), lerp(r[w], r[w + 1], fx), fy);
            }
    }
    // Roads: the smaller the part that is seen, the smaller the roads that are drawn
    const float m = float(p.metres);
    const int least = m > 330 ? gr::TRUNK : (m > 130 ? gr::PRIMARY : (m > 55 ? gr::SECONDARY : (m > 22 ? gr::TERTIARY : (m > 11 ? gr::UNCLASS : (m > 7 ? gr::LIVING : gr::SERVICE)))));
    static const Vec3 colour[9] = {{250, 170, 62}, {246, 190, 96}, {244, 214, 120}, {240, 228, 180}, {206, 214, 220}, {160, 170, 180}, {146, 156, 166}, {140, 150, 160}, {104, 114, 124}};
    static const float real[9] = {24, 18, 11, 9, 8, 6.5f, 6.5f, 6, 4}, thin[9] = {2.6f, 2.2f, 1.7f, 1.35f, 1.05f, 0.85f, 0.8f, 0.8f, 0.7f};
    auto width = [&](int k) { return std::max(real[k] / m, thin[k] * (m < 40 ? 1.35f : 1.0f)); };
    struct Stroke {
        Vec2 a, b;
        int kind;
    };
    std::vector<Stroke> list;
    if (fine) { // with every bend
        std::vector<gr::Edge> edges;
        const double ox = std::floor(p.x), oz = std::floor(p.z);
        const float rx = m * kWidth * 0.5f, rz = m * kHeight * 0.5f;
        c.edges_in(int(ox), int(oz), -rx, -rz, rx, rz, edges);
        for (const gr::Edge& e : edges) {
            if (e.cls > least) continue;
            for (size_t i = 1; i < e.p.size(); i++)
                list.push_back({{float((ox + e.p[i - 1].x - left) / p.metres), float((oz + e.p[i - 1].z - top) / p.metres)}, {float((ox + e.p[i].x - left) / p.metres), float((oz + e.p[i].z - top) / p.metres)}, e.cls});
        }
    } else {
        for (uint32_t e = 0; e < c.NE; e++) {
            int k = c.ecl[e];
            if (k > least) continue;
            auto place = [&](uint32_t n) { return Vec2{float((double(c.nx[n]) * kNode - left) / p.metres), float((double(c.nz[n]) * kNode - top) / p.metres)}; };
            Vec2 a = place(c.ea[e]), b = place(c.eb[e]);
            if (std::max(a.x, b.x) < -4 || std::min(a.x, b.x) > kWidth + 4 || std::max(a.y, b.y) < -4 || std::min(a.y, b.y) > kHeight + 4) continue;
            list.push_back({a, b, k});
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const Stroke& a, const Stroke& b) { return a.kind > b.kind; });
    for (size_t i = 0; i < list.size();) { // of every kind first the dark edge, then the road
        size_t end = i;
        while (end < list.size() && list[end].kind == list[i].kind) end++;
        const int k = list[i].kind;
        const float t = width(k);
        if (k <= gr::TERTIARY)
            for (size_t j = i; j < end; j++) q.line(list[j].a, list[j].b, t + 1.6f, {14, 20, 26}, 0.75f);
        for (size_t j = i; j < end; j++) q.line(list[j].a, list[j].b, std::max(t, 1.0f), colour[k], std::min(t, 1.0f));
        i = end;
    }
    p.pixels.resize(size_t(kWidth) * kHeight * 4);
    for (size_t i = 0; i < q.p.size(); i++) {
        uint8_t* o = &p.pixels[i * 4];
        o[0] = uint8_t(clamp(q.p[i].x, 0, 255)), o[1] = uint8_t(clamp(q.p[i].y, 0, 255)), o[2] = uint8_t(clamp(q.p[i].z, 0, 255)), o[3] = 255;
    }
}

void WorldMap::upload() {
    std::shared_ptr<Picture> fresh;
    {
        std::lock_guard lock(m_mutex);
        fresh = std::move(m_next);
        m_next.reset();
    }
    if (fresh) {
        if (!m_picture.resource) {
            TextureDesc t;
            t.width = kWidth, t.height = kHeight;
            t.format = DXGI_FORMAT_R8G8B8A8_UNORM;
            t.name = "map of Greece";
            m_picture = m_device->createTexture(t);
        }
        m_device->copyToTexture(m_picture, 0, 0, fresh->pixels.data(), kWidth * 4, kHeight);
        m_device->transition(m_picture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        fresh->pixels = {};
        m_now = fresh;
        m_loading = false;
    }
}

void WorldMap::update(float dt, float width, float height) {
    m_x = m_wantX + (m_x - m_wantX) * std::pow(0.5, double(dt) / 0.05);
    m_z = m_wantZ + (m_z - m_wantZ) * std::pow(0.5, double(dt) / 0.05);
    m_metres = m_wantMetres * std::pow(m_metres / m_wantMetres, std::pow(0.5, double(dt) / 0.05));
    if (m_loading) return;
    // The picture is wider than the screen: a new one is made when the view leaves it or the zoom has changed
    const double wanted = std::max(m_wantMetres * std::max(double(width) / kWidth, double(height) / kHeight) * 1.30, 0.7);
    bool need = !m_now;
    if (m_now) {
        double ratio = m_now->metres / wanted;
        double restX = m_now->metres * kWidth * 0.5 - m_wantMetres * double(width) * 0.5, restZ = m_now->metres * kHeight * 0.5 - m_wantMetres * double(height) * 0.5;
        need = ratio > 1.25 || ratio < 0.8 || std::fabs(m_now->x - m_wantX) > restX || std::fabs(m_now->z - m_wantZ) > restZ;
    }
    if (!need) return;
    m_loading = true;
    auto p = std::make_shared<Picture>();
    p->x = m_wantX, p->z = m_wantZ, p->metres = wanted;
    m_jobs->add([this, p] {
        build(*p);
        std::lock_guard lock(m_mutex);
        m_next = p;
    });
}

void WorldMap::draw(UiDraw& d, float width, float height, float scale, DVec3 car, float heading, const Route* route) {
    const Vec2 middle{width * 0.5f, height * 0.5f};
    Colour sea = Colour::hex(0x0D263E);
    d.fill(0, 0, width, height, sea, sea, sea, sea);
    if (m_now) {
        Vec2 at = middle + toPixel(m_now->x, m_now->z);
        float w = float(m_now->metres / m_metres) * kWidth, h = float(m_now->metres / m_metres) * kHeight;
        d.image(m_picture.srv, at.x - w * 0.5f, at.y - h * 0.5f, w, h);
    }
    if (route && route->points.size() > 1) {
        for (int pass = 0; pass < 2; pass++) {
            Vec2 a = middle + toPixel(route->points[0].x, route->points[0].z);
            for (size_t i = 1; i < route->points.size(); i++) {
                Vec2 b = middle + toPixel(route->points[i].x, route->points[i].z);
                if (length(b - a) < 3 && i + 1 < route->points.size()) continue;
                if (std::max(a.x, b.x) > -9 && std::min(a.x, b.x) < width + 9 && std::max(a.y, b.y) > -9 && std::min(a.y, b.y) < height + 9)
                    d.line(a.x, a.y, b.x, b.y, (pass ? 5 : 9) * scale, pass ? Colour::hex(0x35C8FF) : Colour::hex(0x06283A));
                a = b;
            }
        }
        Vec2 e = middle + toPixel(route->end.x, route->end.z);
        d.disc(e.x, e.y, 13 * scale, Colour::hex(0x06283A));
        d.disc(e.x, e.y, 10 * scale, Colour::hex(0xFFB02E));
        d.disc(e.x, e.y, 4 * scale, Colour::hex(0x0C1218));
    }
    // Names: the important ones first, none over another
    m_labels.clear();
    struct Box {
        float x0, y0, x1, y1;
    };
    std::vector<Box> taken;
    std::vector<const Place*> list;
    const float m = float(m_metres);
    for (const Place& p : m_map->places()) {
        Vec2 q = middle + toPixel(p.x, p.z);
        if (q.x < 0 || q.y < 0 || q.x > width || q.y > height) continue;
        bool city = p.kind == "city", town = p.kind == "town", village = p.kind == "village";
        if (city || (town && m < 420) || (village && m < 60) || (p.kind == "hamlet" && m < 22) || (p.kind == "island" && m < 500 && m > 40)) list.push_back(&p);
    }
    auto rank = [](const Place* p) { return p->weight + (p->kind == "city" ? 1e9f : (p->kind == "town" ? 1e8f : (p->kind == "island" ? 5e7f : 0.0f))); };
    std::sort(list.begin(), list.end(), [&](const Place* a, const Place* b) { return rank(a) > rank(b); });
    for (const Place* p : list) {
        if (m_labels.size() > 130) break;
        const bool city = p->kind == "city", town = p->kind == "town", island = p->kind == "island";
        const float size = (city ? 25 : (town ? 20 : 17)) * scale;
        const Font font = city || town ? Font::Strong : Font::Text;
        const std::string& name = p->title(Language::now);
        Vec2 q = middle + toPixel(p->x, p->z);
        float w = d.width(font, size, name);
        Box b{q.x - w * 0.5f - 6 * scale, q.y - (island ? 0.5f : 1.45f) * size - 4 * scale, q.x + w * 0.5f + 6 * scale, q.y + 7 * scale};
        bool free = true;
        for (const Box& o : taken) free &= b.x0 > o.x1 || b.x1 < o.x0 || b.y0 > o.y1 || b.y1 < o.y0;
        if (!free) continue;
        taken.push_back(b);
        m_labels.push_back({p, q - middle});
        const float y = island ? q.y - size * 0.36f : q.y - size * 1.25f;
        for (Vec2 o : {Vec2{-1.6f, 0}, Vec2{1.6f, 0}, Vec2{0, -1.6f}, Vec2{0, 1.6f}}) d.text(font, size, q.x + o.x * scale, y + o.y * scale, name, Colour::hex(0x0A1016, 0.85f), Align::Centre);
        d.text(font, size, q.x, y, name, island ? Colour::hex(0x9FD0F5) : Colour{1, 1, 1, city ? 1.0f : 0.92f}, Align::Centre);
        if (!island) d.disc(q.x, q.y, (city ? 4.5f : 3) * scale, Colour::hex(0x0A1016)), d.disc(q.x, q.y, (city ? 3 : 1.9f) * scale, Colour{1, 1, 1, 1});
    }
    // The car
    Vec2 c = middle + toPixel(car.x, car.z);
    const float r = 15 * scale, cs = std::cos(heading), sn = std::sin(heading);
    auto turned = [&](float x, float y) { return Vec2{c.x + (x * cs - y * sn) * r, c.y + (x * sn + y * cs) * r}; };
    d.disc(c.x, c.y, r * 1.7f, Colour::hex(0x3AA0FF, 0.22f));
    d.triangle(turned(0, -1.2f), turned(-0.85f, 0.9f), turned(0, 0.45f), Colour::hex(0x8FD0FF));
    d.triangle(turned(0, -1.2f), turned(0, 0.45f), turned(0.85f, 0.9f), Colour::hex(0x3AA0FF));
}

const Place* WorldMap::placeAt(float px, float py, float reach) const {
    const Place* best = nullptr;
    float least = reach;
    for (const Label& l : m_labels) {
        float d = length(l.at + Vec2{0, -8} - Vec2{px, py});
        if (d < least) least = d, best = l.place;
    }
    return best;
}

} // namespace gcs

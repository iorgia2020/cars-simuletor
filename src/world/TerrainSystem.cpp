#include "world/TerrainSystem.h"
#include "core/Log.h"
#include <src/webp/decode.h>
#include <cstring>

namespace gcs {

namespace {
constexpr uint32_t kNearSize = 196, kFarSize = 256, kLandSize = 128; // pixels
const uint8_t kSeaColour[3] = {26, 46, 60};

bool decode(const Bytes& webp, std::vector<uint8_t>& rgb, int& w, int& h) {
    if (webp.empty()) return false;
    uint8_t* p = WebPDecodeRGB(webp.data(), webp.size(), &w, &h);
    if (!p) return false;
    rgb.assign(p, p + size_t(w) * size_t(h) * 3);
    WebPFree(p);
    return true;
}

void bilinear(const std::vector<uint8_t>& rgb, int w, int h, float x, float y, uint8_t* out) {
    x = clamp(x, 0, float(w - 1));
    y = clamp(y, 0, float(h - 1));
    int x0 = std::min(int(x), w - 2), y0 = std::min(int(y), h - 2);
    float fx = x - float(x0), fy = y - float(y0);
    for (int c = 0; c < 3; c++) {
        const uint8_t* p = &rgb[(size_t(y0) * size_t(w) + size_t(x0)) * 3 + size_t(c)];
        const uint8_t* q = p + size_t(w) * 3;
        out[c] = uint8_t(lerp(lerp(p[0], p[3], fx), lerp(q[0], q[3], fx), fy) + 0.5f);
    }
}
} // namespace

void TerrainSystem::init(Device& device, GraphicsPipeline& pipelines, MapFile& map) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_map = &map;
    PipelineDesc d;
    d.vs = "world_vs";
    d.ps = "ground_ps";
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    m_pipeline[int(Pass::Main)] = pipelines.graphics("ground", d);
    d.ps = "envground_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.twoSided = true;
    m_pipeline[int(Pass::Environment)] = pipelines.graphics("ground in reflections", d);
    d.vs = "shadow_vs";
    d.ps = nullptr;
    d.targets = {};
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    m_pipeline[int(Pass::Shadow)] = pipelines.graphics("ground shadow", d);

    auto pool = [&](Pool& p, uint32_t size, uint32_t slices, uint32_t mips, DXGI_FORMAT f, const char* name) {
        TextureDesc t;
        t.width = t.height = size;
        t.layers = slices;
        t.array = true;
        t.mips = mips;
        t.format = f;
        t.name = name;
        p.texture = device.createTexture(t);
        for (uint32_t i = slices; i-- > 0;) p.free.push_back(i);
    };
    pool(m_near, kNearSize, 96, 5, DXGI_FORMAT_R8G8B8A8_UNORM, "satellite near");
    pool(m_land, kLandSize, 96, 1, DXGI_FORMAT_R8_UINT, "kinds of land");
    pool(m_far, kFarSize, 512, 7, DXGI_FORMAT_R8G8B8A8_UNORM, "satellite far");

    if (!decode(map.section("FARCOL"), m_farRgb, m_farWidth, m_farHeight)) log::error("map: the picture of the whole region is missing");
}

void TerrainSystem::destroy() {
    m_near.texture = Texture();
    m_far.texture = Texture();
    m_land.texture = Texture();
}

std::vector<uint8_t> TerrainSystem::farPicture(int column, int row, int squares) const {
    int n = squares * 16;
    std::vector<uint8_t> rgb(size_t(n) * size_t(n) * 3);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int sx = column * 16 + x, sy = row * 16 + y;
            const uint8_t* p = kSeaColour;
            if (sx >= 0 && sy >= 0 && sx < m_farWidth && sy < m_farHeight) p = &m_farRgb[(size_t(sy) * size_t(m_farWidth) + size_t(sx)) * 3];
            memcpy(&rgb[(size_t(y) * size_t(n) + size_t(x)) * 3], p, 3);
        }
    return rgb;
}

std::shared_ptr<GroundPicture> TerrainSystem::makePicture(int level, int column, int row) {
    auto g = std::make_shared<GroundPicture>();
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    int size = kCellSize[level], c = int(std::floor(double(column) * size / gr::T)) - gr::I0, r = int(std::floor(double(row) * size / gr::T)) - gr::J0;
    auto store = [&](uint32_t n) { // enlarges or shrinks to n x n pixels
        g->size = n;
        g->colour.resize(size_t(n) * n * 4);
        for (uint32_t y = 0; y < n; y++)
            for (uint32_t x = 0; x < n; x++) {
                uint8_t* o = &g->colour[(size_t(y) * n + x) * 4];
                if (uint32_t(w) == n)
                    memcpy(o, &rgb[(size_t(y) * n + x) * 3], 3);
                else
                    bilinear(rgb, w, h, (float(x) + 0.5f) * float(w) / float(n) - 0.5f, (float(y) + 0.5f) * float(h) / float(n) - 0.5f, o);
                o[3] = 255;
            }
    };
    if (level <= 2) {
        g->nearby = true;
        if (!decode(m_map->satellitePicture(c, r), rgb, w, h)) {
            rgb = farPicture(c, r, 1);
            w = h = 16;
        }
        store(kNearSize);
        g->land = m_map->landUse(c, r);
        g->tint.resize(size_t(GroundPicture::kTint) * GroundPicture::kTint * 3);
        for (int y = 0; y < GroundPicture::kTint; y++)
            for (int x = 0; x < GroundPicture::kTint; x++) {
                const int a = 2 + (x * 2 + 1) * 192 / (GroundPicture::kTint * 2), b = 2 + (y * 2 + 1) * 192 / (GroundPicture::kTint * 2);
                memcpy(&g->tint[(size_t(y) * GroundPicture::kTint + size_t(x)) * 3], &g->colour[(size_t(b) * kNearSize + size_t(a)) * 4], 3);
            }
    } else if (level == 3) { // four squares side by side
        rgb.resize(size_t(kFarSize) * kFarSize * 3);
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                std::vector<uint8_t> part;
                int pw = 0, ph = 0, inner = 192, border = 2;
                if (!decode(m_map->satellitePicture(c + a, r + b), part, pw, ph)) {
                    part = farPicture(c + a, r + b, 1);
                    pw = ph = inner = 16;
                    border = 0;
                }
                for (int y = 0; y < 128; y++)
                    for (int x = 0; x < 128; x++)
                        bilinear(part, pw, ph, (float(x) + 0.5f) * float(inner) / 128 - 0.5f + float(border), (float(y) + 0.5f) * float(inner) / 128 - 0.5f + float(border),
                                 &rgb[(size_t(y + b * 128) * kFarSize + size_t(x + a * 128)) * 3]);
            }
        w = h = kFarSize;
        store(kFarSize);
    } else {
        rgb = farPicture(c, r, 8);
        w = h = 128;
        store(kFarSize);
    }
    return g;
}

void TerrainSystem::upload(GroundPicture& g) {
    Pool& p = g.nearby ? m_near : m_far;
    if (g.colourSlice != kNone || p.free.empty()) {
        if (g.colourSlice == kNone) log::warn("no more room for satellite pictures");
        return;
    }
    g.colourSlice = p.free.back();
    p.free.pop_back();
    std::vector<uint8_t> level = std::move(g.colour), smaller;
    uint32_t n = g.size;
    for (uint32_t m = 0; m < p.texture.desc.mips; m++) {
        m_device->copyToTexture(p.texture, m, g.colourSlice, level.data(), n * 4, n);
        uint32_t k = std::max(1u, n / 2);
        smaller.resize(size_t(k) * k * 4);
        for (uint32_t y = 0; y < k; y++)
            for (uint32_t x = 0; x < k; x++)
                for (uint32_t c = 0; c < 4; c++) {
                    const uint8_t* q = &level[(size_t(y * 2) * n + x * 2) * 4 + c];
                    smaller[(size_t(y) * k + x) * 4 + c] = uint8_t((q[0] + q[4] + q[n * 4] + q[n * 4 + 4] + 2) / 4);
                }
        level.swap(smaller);
        n = k;
    }
    if (g.nearby && !m_land.free.empty()) {
        g.landSlice = m_land.free.back();
        m_land.free.pop_back();
        m_device->copyToTexture(m_land.texture, 0, g.landSlice, g.land.data(), kLandSize, kLandSize);
        g.land = {};
    }
}

void TerrainSystem::release(GroundPicture& g) { // the slice may still be in use for two frames; it is only written again after the next upload
    if (g.colourSlice != kNone) (g.nearby ? m_near : m_far).free.insert((g.nearby ? m_near : m_far).free.begin(), g.colourSlice);
    if (g.landSlice != kNone) m_land.free.insert(m_land.free.begin(), g.landSlice);
    g.colourSlice = g.landSlice = kNone;
}

void TerrainSystem::beginDrawing(Pass pass) {
    const D3D12_RESOURCE_STATES read = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    for (Texture* t : {&m_near.texture, &m_far.texture, &m_land.texture}) m_device->transition(*t, read);
    m_device->flushBarriers();
    m_pipelines->use(m_pipeline[int(pass)]);
}

void TerrainSystem::draw(GeometryPool& pool, const WorldCell& c, Vec3 offset) {
    const MeshRange& r = c.mesh[int(Layer::Ground)];
    if (!r || !c.picture || c.picture->colourSlice == kNone) return;
    const GroundPicture& g = *c.picture;
    double picture = g.nearby ? double(gr::T) : double(c.size);
    DrawPush p;
    p.offset = offset;
    p.flags = c.level <= 1 && g.landSlice != kNone ? 1 : 0;
    p.tile = {float(c.x - std::floor(c.x / picture) * picture), float(c.z - std::floor(c.z / picture) * picture), float(picture), g.nearby ? 192.0f : float(kFarSize)};
    p.border = g.nearby ? 2.0f : 0.0f;
    p.texColour = (g.nearby ? m_near : m_far).texture.srv;
    p.sliceColour = g.colourSlice;
    p.texClass = m_land.texture.srv;
    p.sliceClass = g.landSlice == kNone ? 0 : g.landSlice;
    m_device->push(&p, sizeof p);
    pool.draw(r);
}

} // namespace gcs

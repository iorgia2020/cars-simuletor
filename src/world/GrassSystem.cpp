#include "world/GrassSystem.h"
#include "world/WorldManager.h"
#include <algorithm>
#include <cmath>

namespace gcs {

namespace {
constexpr int kSide = 20; // tiles in each direction: enough for a reach of 72 m

struct GrassDraw { // must match struct Push in shaders/grass.hlsl
    Vec3 offset;
    uint32_t buffer, first, blades, pieces;
    float reach, wide;
};

uint32_t mixed(uint32_t x) {
    x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
    return x;
}
struct Dice {
    uint32_t s;
    float operator()() {
        s = s * 747796405u + 2891336453u;
        uint32_t w = ((s >> ((s >> 28) + 4)) ^ s) * 277803737u;
        return float((w >> 22) ^ w) * (1.0f / 4294967296.0f);
    }
};
float patches(double x, double z, float size, uint32_t seed) { // smooth noise, 0..1
    double u = x / size, v = z / size;
    int a = int(std::floor(u)), b = int(std::floor(v));
    float fu = float(u - a), fv = float(v - b);
    fu = fu * fu * (3 - 2 * fu), fv = fv * fv * (3 - 2 * fv);
    auto at = [&](int i, int j) { return float(mixed(uint32_t(i) * 73856093u ^ uint32_t(j) * 19349663u ^ seed) >> 8) / 16777216.0f; };
    return lerp(lerp(at(a, b), at(a + 1, b), fu), lerp(at(a, b + 1), at(a + 1, b + 1), fu), fv);
}

struct Meadow { // by kind of land, see kCoverA and kCoverB in shaders/ground.hlsli
    float cover, height, green;
};
const Meadow kMeadow[19] = {{0.45f, 0.20f, 0},    {0.14f, 0.14f, 0},    {0.45f, 0.20f, 0},    {0.55f, 0.24f, 0},    {0.55f, 0.22f, 0},    {0.16f, 0.14f, 0.1f}, {0.28f, 0.17f, 0.12f},
                            {0.85f, 0.30f, 0.05f}, {0.60f, 0.20f, 0.12f}, {0.30f, 0.14f, 0}, {0.65f, 0.16f, 0.4f}, {0.42f, 0.13f, 0.15f}, {0.22f, 0.16f, 0},    {0, 0, 0},
                            {0.95f, 0.45f, 0.7f}, {1.15f, 0.065f, 1},   {0.30f, 0.18f, 0.15f}, {0.45f, 0.20f, 0},   {0, 0, 0}};
} // namespace

void GrassSystem::init(Device& device, GraphicsPipeline& pipelines) {
    m_device = &device;
    m_pipelines = &pipelines;
    m_side = kSide;
    m_tiles.assign(size_t(kSide * kSide), Tile());
    m_buffer = device.createBuffer(uint64_t(kSide * kSide) * kTufts * sizeof(Tuft), false, "grass");
    PipelineDesc d;
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::None;
    d.vs = "grass_vs";
    d.ps = "grass_ps";
    d.twoSided = true;
    m_pipeline = pipelines.graphics("grass", d);
}

void GrassSystem::destroy() {
    m_buffer = Buffer();
    m_tiles.clear();
}

void GrassSystem::plant(Tile& t, const WorldCell& cell, std::vector<Tuft>& out) const {
    out.clear();
    t.low = 1e9f, t.high = -1e9f;
    const gr::Cell2& c = *cell.source;
    const double x0 = double(t.a) * double(kTile), z0 = double(t.b) * double(kTile);
    Dice dice{mixed(uint32_t(t.a) * 73856093u ^ uint32_t(t.b) * 19349663u)};
    const GroundPicture* picture = cell.picture.get();
    for (int i = 0; i < kTufts; i++) {
        // The places come from a sequence that fills the tile evenly: any first part of it covers the whole tile
        const float px = std::fmod(0.5f + float(i) * 0.7548776662f, 1.0f), pz = std::fmod(0.5f + float(i) * 0.5698402910f, 1.0f);
        const float x = (px + (dice() - 0.5f) * 0.05f) * kTile, z = (pz + (dice() - 0.5f) * 0.05f) * kTile, luck = dice(), size = dice(), other = dice();
        const double wx = x0 + double(x), wz = z0 + double(z);
        const float lx = float(wx - cell.x), lz = float(wz - cell.z);
        const int la = std::clamp(int(lx / 8 + (other - 0.5f) * 0.7f), 0, 31), lb = std::clamp(int(lz / 8 + (size - 0.5f) * 0.7f), 0, 31);
        Meadow m = kMeadow[cell.land.empty() ? 0 : std::min<int>(cell.land[size_t(lb) * 32 + size_t(la)], 18)];
        if (c.region == 2 || c.region == 3) m.cover *= 0.72f, m.height *= 0.72f, m.green *= 0.4f; // wind, goats and no rain
        // Roads, pavements and houses
        const float u = lx / c.st + float(c.latm), v = lz / c.st + float(c.latm);
        const int a = std::clamp(int(u), 0, c.latn - 2), b = std::clamp(int(v), 0, c.latn - 2);
        const float fu = saturate(u - float(a)), fv = saturate(v - float(b));
        const size_t at = size_t(b) * size_t(c.latn) + size_t(a), n = size_t(c.latn);
        const int laid = c.cover.empty() ? 0 : c.cover[at + (fu > 0.5f ? 1 : 0) + (fv > 0.5f ? n : 0)]; // a lawn, a park, a football pitch with its real outline
        const bool lawn = laid == 17 || laid == 19 || laid == 21;
        if (laid >= 14 && !lawn) continue;
        if (lawn) m = laid == 17 ? kMeadow[15] : (laid == 21 ? Meadow{1.15f, 0.045f, 1} : Meadow{0.55f, 0.13f, 0.40f});
        if (m.cover <= 0) continue;
        auto mix = [&](const std::vector<float>& f) { return lerp(lerp(f[at], f[at + 1], fu), lerp(f[at + n], f[at + n + 1], fu), fv); };
        if (!c.z.empty() && (c.z[at] != c.z[at] || c.z[at + 1] != c.z[at + 1] || c.z[at + n] != c.z[at + n] || c.z[at + n + 1] != c.z[at + n + 1])) continue; // a tunnel
        const float edge = c.sd.empty() ? 50.0f : mix(c.sd);
        if (edge < 0.30f) continue;
        const float raised = c.raise.empty() ? 0 : mix(c.raise);
        if (!lawn && !c.raise.empty() && std::max({c.raise[at], c.raise[at + 1], c.raise[at + n], c.raise[at + n + 1]}) > 0.02f) continue;
        if (c.built({lx, 0, lz})) continue;
        // The triangles that are drawn
        const float hu = lx / float(c.step), hv = lz / float(c.step);
        const int ha = std::clamp(int(hu), 0, c.n - 2), hb = std::clamp(int(hv), 0, c.n - 2);
        const float gu = hu - float(ha), gv = hv - float(hb), *q = &c.h[size_t(hb) * size_t(c.n) + size_t(ha)];
        const float dx = gu >= gv ? q[1] - q[0] : q[c.n + 1] - q[c.n], dz = gu >= gv ? q[c.n + 1] - q[1] : q[c.n] - q[0], y = q[0] + dx * gu + dz * gv + raised;
        if (y != y || y < 0.6f) continue; // the beach
        const Vec3 normal = normalize(Vec3{-dx / float(c.step), 1, -dz / float(c.step)});
        const float slope = 1 - normal.y;
        const float big = patches(wx, wz, 11, 1), small = patches(wx, wz, 2.3f, 2), wild = patches(wx, wz, 5.5f, 3);
        const float roadside = 0.55f * (1 - smoothstep(1.2f, 7.0f, edge)) * (m.cover > 0.1f ? 1.0f : 0.0f);
        float cover = saturate(m.cover + roadside) * smoothstep(0.25f, 0.95f, edge + (small - 0.5f) * 1.1f) * (1 - smoothstep(0.22f, 0.38f, slope));
        cover *= m.green > 0.9f ? 1.0f : smoothstep(0.62f, 0.38f, big * 0.55f + small * 0.45f - (cover - 0.28f) * 0.9f);
        if (luck > std::min(0.25f + cover * 1.2f, 1.2f) * (cover > 0.01f ? 1.0f : 0.0f) * m_dense) continue;
        Tuft g;
        g.x = x, g.y = y, g.z = z;
        g.nx = int8_t(clamp(normal.x, -1, 1) * 127), g.nz = int8_t(clamp(normal.z, -1, 1) * 127);
        float h = m.height * (0.55f + 0.75f * size) * (0.6f + 0.8f * small);
        if (m.green < 0.9f) h *= 1 + 1.3f * smoothstep(0.62f, 0.85f, wild) + 0.35f * roadside; // spots that nobody has mown
        h *= lerp(0.55f, 1.0f, smoothstep(0.4f, 1.5f, edge));
        if (m.green < 0.9f && edge > 0.8f && edge < 3.5f) h *= 1 + 0.6f * smoothstep(0.45f, 0.75f, wild); // high dry weeds that nobody cuts beside the road
        g.height = uint8_t(clamp(h / 1.2f, 0.02f, 1) * 255);
        g.green = uint8_t(saturate(m.green + 0.5f * smoothstep(0.80f, 0.95f, patches(wx, wz, 26, 4))) * 255);
        g.r = 104, g.g = 100, g.b = 74;
        if (picture && !picture->tint.empty()) {
            const int size_ = GroundPicture::kTint;
            const double T = double(gr::T);
            const int tx = std::clamp(int((wx - std::floor(wx / T) * T) / T * size_), 0, size_ - 1), tz = std::clamp(int((wz - std::floor(wz / T) * T) / T * size_), 0, size_ - 1);
            const uint8_t* s = &picture->tint[(size_t(tz) * size_ + size_t(tx)) * 3];
            g.r = s[0], g.g = s[1], g.b = s[2];
        }
        g.random = uint8_t(other * 255);
        t.low = std::min(t.low, y), t.high = std::max(t.high, y);
        out.push_back(g);
    }
    t.count = int(out.size());
}

void GrassSystem::draw(const ViewConstants& view, DVec3 origin, const std::function<const WorldCell*(int, int)>& cellAt, WorldStatistics& statistics) {
    if (m_reach <= 0) return;
    const double ex = double(view.eye.x) + origin.x, ez = double(view.eye.z) + origin.z;
    const int middleA = int(std::floor(ex / double(kTile))), middleB = int(std::floor(ez / double(kTile))), r = std::min(int(m_reach / kTile) + 1, kSide / 2 - 1);
    const Frustum frustum = Frustum::from(view.viewProj);
    struct Item {
        const Tile* tile;
        uint32_t slot;
        Vec3 offset;
        float distance;
    };
    static thread_local std::vector<Item> items;
    static thread_local std::vector<Tuft> tufts;
    items.clear();
    // New tiles, the nearest first; only some in every frame, all of them after a jump
    int planted = 0;
    const int most = m_tiles[size_t(((middleB % kSide + kSide) % kSide) * kSide + (middleA % kSide + kSide) % kSide)].a == middleA ? 14 : 1000;
    for (int ring = 0; ring <= r; ring++)
        for (int i = -ring; i <= ring; i++)
            for (int j = -ring; j <= ring; j++) {
                if (std::max(std::abs(i), std::abs(j)) != ring) continue;
                const int a = middleA + i, b = middleB + j;
                const double x = double(a) * double(kTile), z = double(b) * double(kTile);
                const float dx = float(std::max({x - ex, ex - x - double(kTile), 0.0})), dz = float(std::max({z - ez, ez - z - double(kTile), 0.0})), flat = std::sqrt(dx * dx + dz * dz);
                if (flat > m_reach) continue;
                const uint32_t slot = uint32_t(((b % kSide + kSide) % kSide) * kSide + (a % kSide + kSide) % kSide);
                Tile& t = m_tiles[slot];
                const WorldCell* cell = cellAt(int(std::floor(x / kCellSize[0])), int(std::floor(z / kCellSize[0])));
                if (!cell || !cell->source || cell->source->h.empty()) continue;
                if (t.a != a || t.b != b || t.from != cell) {
                    if (planted >= most) continue;
                    planted++;
                    t.a = a, t.b = b, t.from = cell;
                    plant(t, *cell, tufts);
                    if (t.count) m_device->copyToBuffer(m_buffer, uint64_t(slot) * kTufts * sizeof(Tuft), tufts.data(), tufts.size() * sizeof(Tuft));
                }
                if (!t.count) continue;
                const Vec3 offset = DVec3{x, 0, z} - origin, lo = offset + Vec3{-0.4f, t.low - 0.1f, -0.4f}, hi = offset + Vec3{kTile + 0.4f, t.high + 1.3f, kTile + 0.4f};
                if (!frustum.box(lo, hi)) continue;
                const float dy = std::max({lo.y - view.eye.y, view.eye.y - hi.y, 0.0f}), distance = std::sqrt(flat * flat + dy * dy);
                if (distance > m_reach) continue;
                items.push_back({&t, slot, offset, distance});
            }
    if (items.empty()) return;
    m_device->transition(m_buffer, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_device->flushBarriers();
    m_pipelines->use(m_pipeline);
    for (const Item& i : items) {
        // Near tufts have many round blades, far ones a few wide ones. The shader lets blades grow and vanish between the steps.
        const float d = i.distance;
        const uint32_t blades = d < 7 ? 14 : (d < 14 ? 9 : (d < 26 ? 5 : 3)), pieces = d < 10 ? 4 : (d < 24 ? 2 : 1);
        const uint32_t count = uint32_t(float(i.tile->count) * (d < 26 ? 1.0f : clamp(1 - (d - 26) / 60, 0.45f, 1)));
        if (!count) continue;
        GrassDraw p{i.offset, m_buffer.srv, i.slot * uint32_t(kTufts * sizeof(Tuft)), blades, pieces, m_reach, 1.0f};
        m_device->push(&p, sizeof p);
        const uint32_t corners = blades * (pieces * 2 - 1) * 3;
        m_device->cmd()->DrawInstanced(corners, count, 0, 0);
        statistics.drawCalls++;
        statistics.drawnObjects += int(count);
        statistics.triangles += uint64_t(corners / 3) * count;
    }
}

} // namespace gcs

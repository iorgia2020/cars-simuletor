#include "render/LightingSystem.h"
#include "core/Log.h"
#include <cstring>

namespace gcs {

namespace {
constexpr float kSunIlluminance = 128.0f; // thousand lux above the atmosphere
const D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

struct Air { // the same numbers as in shaders/atmosphere.hlsli
    float density, scaleHeight, forward, absorbed;
};
Air airFor(float haze) { return {0.9e-5f + 1.1e-5f * haze, 1300.0f, 0.78f, 0.1f}; }

// Share of the light that gets through the air towards a direction
Vec3 transmittance(float heightKm, float mu, const Air& air) {
    const float ground = 6360, top = 6460;
    float r = ground + heightKm;
    if (mu < 0 && r * r * (mu * mu - 1) + ground * ground > 0) return {0, 0, 0};
    float d = -r * mu + std::sqrt(std::max(r * r * (mu * mu - 1) + top * top, 0.0f));
    const int n = 64;
    Vec3 depth;
    for (int i = 0; i < n; i++) {
        float t = d * (float(i) + 0.5f) / n, h = std::sqrt(r * r + t * t + 2 * r * mu * t) - ground;
        float ray = std::exp(-h / 8.0f), mie = air.density * 1000 * std::exp(-h * 1000 / air.scaleHeight), ozone = std::max(0.0f, 1 - std::fabs(h - 25) / 15);
        depth += (Vec3{5.802e-3f, 13.558e-3f, 33.1e-3f} * ray + Vec3{mie, mie, mie} + Vec3{0.650e-3f, 1.881e-3f, 0.085e-3f} * ozone) * (d / n);
    }
    return {std::exp(-depth.x), std::exp(-depth.y), std::exp(-depth.z)};
}
} // namespace

void SkyState::update() {
    // Position of the sun (NOAA). Greece uses UTC+2, in summer UTC+3
    bool summer = dayOfYear > 87 && dayOfYear < 301;
    double utc = hour - (summer ? 3.0 : 2.0);
    double g = 2 * kPiD / 365 * (dayOfYear - 1 + (utc - 12) / 24);
    double equation = 229.18 * (0.000075 + 0.001868 * cos(g) - 0.032077 * sin(g) - 0.014615 * cos(2 * g) - 0.040849 * sin(2 * g));
    double declination = 0.006918 - 0.399912 * cos(g) + 0.070257 * sin(g) - 0.006758 * cos(2 * g) + 0.000907 * sin(2 * g) - 0.002697 * cos(3 * g) + 0.00148 * sin(3 * g);
    double solar = utc * 60 + equation + 4 * longitude, angle = (solar / 4 - 180) * kPiD / 180, lat = latitude * kPiD / 180;
    double up = sin(lat) * sin(declination) + cos(lat) * cos(declination) * cos(angle);
    double east = -cos(declination) * sin(angle), north = sin(declination) * cos(lat) - cos(declination) * sin(lat) * cos(angle);
    sunDir = normalize(Vec3{float(east), float(up), float(-north)});

    Air air = airFor(haze);
    night = 1 - smoothstep(-0.105f, -0.02f, sunDir.y);
    float moon = smoothstep(-0.13f, -0.17f, sunDir.y);
    if (sunDir.y > -0.13f) {
        lightDir = sunDir;
        lightColour = transmittance(0.002f, sunDir.y, air) * kSunIlluminance;
        // The upper edge of the sun still shines while its centre is already below the horizon
        lightColour *= smoothstep(-0.012f, 0.004f, sunDir.y);
    } else {
        lightDir = normalize(Vec3{0.45f, 0.62f, 0.55f}); // a moon in the south-east, enough to see the hills
        lightColour = transmittance(0.002f, lightDir.y, air) * Vec3{0.66f, 0.86f, 1.18f} * (0.0022f * moon);
    }
}

void LightingSystem::init(Device& device, GraphicsPipeline& p) {
    m_device = &device;
    m_pipelines = &p;
    m_transmittanceCs = p.compute("transmittance_cs");
    m_multiScatterCs = p.compute("multiscatter_cs");
    m_skyViewCs = p.compute("skyview_cs");
    m_envSkyCs = p.compute("envsky_cs");
    m_envFilterCs = p.compute("envfilter_cs");
    m_envDownCs = p.compute("envdown_cs");
    m_irradianceCs = p.compute("irradiance_cs");
    m_shapeCs = p.compute("cloudshape_cs");
    m_detailCs = p.compute("clouddetail_cs");
    m_mapCs = p.compute("cloudmap_cs");

    auto table = [&](uint32_t w, uint32_t h, DXGI_FORMAT f, const char* name) {
        TextureDesc d;
        d.width = w;
        d.height = h;
        d.format = f;
        d.use = kUnordered;
        d.name = name;
        return device.createTexture(d);
    };
    m_transmittance = table(256, 64, DXGI_FORMAT_R16G16B16A16_FLOAT, "sky transmittance");
    m_multiScatter = table(32, 32, DXGI_FORMAT_R16G16B16A16_FLOAT, "sky multiple scattering");
    m_skyView = table(192, 108, DXGI_FORMAT_R16G16B16A16_FLOAT, "sky view");
    m_cloudMap = table(512, 512, DXGI_FORMAT_R8G8_UNORM, "cloud map");
    TextureDesc v;
    v.volume = true;
    v.use = kUnordered;
    v.format = DXGI_FORMAT_R8_UNORM;
    v.width = v.height = v.layers = 128;
    v.name = "cloud shape";
    m_cloudShape = device.createTexture(v);
    v.width = v.height = v.layers = 32;
    v.name = "cloud detail";
    m_cloudDetail = device.createTexture(v);
    m_irradiance = device.createBuffer(9 * 16, true, "irradiance");
    m_lamps = device.createBuffer(kMostLamps * sizeof(Lamp) + kLampSquares * kLampSquares * 32 + 16, false, "lamps");
}

void LightingSystem::createTargets(uint32_t shadowSize, uint32_t cubeSize) {
    if (!m_shadow || m_shadow.desc.width != shadowSize) {
        m_device->release(m_shadow);
        TextureDesc d;
        d.width = d.height = shadowSize;
        d.layers = kCascades + 1;
        d.array = true;
        d.format = DXGI_FORMAT_D32_FLOAT;
        d.use = kDepth;
        d.name = "shadows of the sun";
        m_shadow = m_device->createTexture(d);
        for (float& r : m_cascadeRadius) r = 0; // nothing is drawn yet
    }
    if (!m_cube || m_cubeSize != cubeSize) {
        m_device->release(m_cube);
        m_device->release(m_cubeDepth);
        m_device->release(m_environment);
        m_cubeSize = cubeSize;
        m_cubeLevels = 0;
        while ((cubeSize >> m_cubeLevels) >= 2) m_cubeLevels++; // the smallest level has 2 x 2 pixels
        TextureDesc d;
        d.width = d.height = cubeSize;
        d.layers = 6;
        d.mips = m_cubeLevels;
        d.cube = true;
        d.format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.use = kUnordered | kRenderTarget;
        d.name = "surroundings";
        m_cube = m_device->createTexture(d);
        d.use = kUnordered;
        d.name = "surroundings filtered";
        m_environment = m_device->createTexture(d);
        TextureDesc z;
        z.width = z.height = cubeSize;
        z.format = DXGI_FORMAT_D32_FLOAT;
        z.use = kDepth;
        z.name = "depth of the surroundings";
        m_cubeDepth = m_device->createTexture(z);
    }
}

void LightingSystem::destroy() {
    for (Texture* t : {&m_transmittance, &m_multiScatter, &m_skyView, &m_shadow, &m_cube, &m_cubeDepth, &m_environment, &m_cloudShape, &m_cloudDetail, &m_cloudMap}) *t = Texture();
    m_irradiance = Buffer();
    m_lamps = Buffer();
}

void LightingSystem::fillConstants(FrameConstants& f, const SkyState& sky) const {
    Air air = airFor(sky.haze);
    f.haze = {air.density, air.scaleHeight, air.forward, air.absorbed};
    f.sunDir = sky.lightDir;
    f.trueSunDir = sky.sunDir;
    f.sunColour = sky.lightColour;
    f.night = sky.night;
    f.texTransmittance = m_transmittance.srv;
    f.texMultiScatter = m_multiScatter.srv;
    f.texSkyView = m_skyView.srv;
    f.texShadow = m_shadow.srv;
    f.texEnvironment = m_environment.srv;
    f.envLevels = float(m_cubeLevels - 1);
    f.bufIrradiance = m_irradiance.srv;
    f.texNoise = m_cloudMap.srv;
    f.texCloudShape = m_cloudShape.srv;
    f.texCloudDetail = m_cloudDetail.srv;
    f.bufLights = m_lamps.srv;
}

void LightingSystem::placeCascades(FrameConstants& f, const Camera& camera, Vec3 eye, DVec3 origin, float reach, uint64_t frame, bool all) {
    const float radius[kCascades] = {7.0f, 32.0f, 140.0f, reach};
    const float range[kCascades] = {300.0f, 500.0f, 1400.0f, 4000.0f};
    Vec3 l = f.sunDir, up = std::fabs(l.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    Vec3 x = normalize(cross(up, l)), y = cross(l, x);
    float size = float(m_shadow.desc.width);
    Vec3 flat = normalize(Vec3{camera.forward.x, camera.forward.y * 0.4f, camera.forward.z});
    for (int c = 0; c < kCascades; c++) {
        float r = radius[c], texel = 2 * r / size;
        bool still = c >= (seldom ? 1 : 2) && (frame + uint64_t(c)) % (!seldom ? 2 : c == 1 ? 4 : 8) != 0 && !all && m_cascadeRadius[c] == r && dot(m_cascadeSun[c], l) > 0.99998f;
        m_draw[c] = !still;
        m_cascadeSun[c] = still ? m_cascadeSun[c] : l;
        m_cascadeRadius[c] = r;
        Vec3 centre = eye + flat * (r * (c == 0 ? 0.80f : 0.72f));
        // Whole texels in a grid that is fixed in the world: shadows do not crawl when the camera moves
        double ox = origin.x * x.x + origin.y * x.y + origin.z * x.z, oy = origin.x * y.x + origin.y * y.y + origin.z * y.z;
        double cx = std::floor((dot(centre, x) + ox) / texel) * texel - ox, cy = std::floor((dot(centre, y) + oy) / texel) * texel - oy;
        double cz = dot(centre, l);
        float half = range[c] * 0.5f;
        Mat4 m; // light space: right, up, towards the sun; depth 1 near the sun
        float k = 1 / r, d = 1 / range[c];
        m.c[0] = {x.x * k, y.x * k, l.x * d, 0};
        m.c[1] = {x.y * k, y.y * k, l.y * d, 0};
        m.c[2] = {x.z * k, y.z * k, l.z * d, 0};
        m.c[3] = {float(-cx * k), float(-cy * k), float((half - cz) * d), 1};
        if (still) { // the old one, seen from the new origin
            m = m_cascade[c];
            Vec3 moved = origin - m_cascadeOrigin;
            m.c[3] = m.c[3] + m.c[0] * moved.x + m.c[1] * moved.y + m.c[2] * moved.z;
        }
        m_cascade[c] = m;
        Mat4 toUv; // clip space to picture coordinates
        toUv.c[0] = {0.5f, 0, 0, 0};
        toUv.c[1] = {0, -0.5f, 0, 0};
        toUv.c[3] = {0.5f, 0.5f, 0, 1};
        f.cascade[c] = toUv * m;
        (&f.cascadeSize.x)[c] = texel;
        (&f.cascadeRange.x)[c] = range[c];
    }
    m_cascadeOrigin = origin;
}

void LightingSystem::placeCarShadow(FrameConstants& f, Vec3 more) {
    f.carShadowSize = {};
    m_draw[kCarMap] = f.carPos.w >= 0.5f;
    if (!m_draw[kCarMap]) return;
    Vec3 l = f.sunDir, up = std::fabs(l.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    Vec3 x = normalize(cross(up, l)), y = cross(l, x), centre = f.carPos.xyz();
    auto reach = [&](Vec3 d) {
        return std::fabs(dot(d, f.carAxisX.xyz())) * (f.carAxisX.w + more.x) + std::fabs(dot(d, f.carAxisY.xyz())) * (f.carAxisY.w + more.y) + std::fabs(dot(d, f.carAxisZ.xyz())) * (f.carAxisZ.w + more.z);
    };
    float r = std::max(reach(x), reach(y)) + 0.25f, half = reach(l) + 0.3f, k = 1 / r, d = 0.5f / half;
    Mat4 m;
    m.c[0] = {x.x * k, y.x * k, l.x * d, 0};
    m.c[1] = {x.y * k, y.y * k, l.y * d, 0};
    m.c[2] = {x.z * k, y.z * k, l.z * d, 0};
    m.c[3] = {-dot(centre, x) * k, -dot(centre, y) * k, 0.5f - dot(centre, l) * d, 1};
    m_cascade[kCarMap] = m;
    Mat4 toUv;
    toUv.c[0] = {0.5f, 0, 0, 0};
    toUv.c[1] = {0, -0.5f, 0, 0};
    toUv.c[3] = {0.5f, 0.5f, 0, 1};
    f.carShadow = toUv * m;
    f.carShadowSize = {2 * r / float(m_shadow.desc.width), 2 * half, 1, 0};
}

void LightingSystem::makeNoise() {
    struct {
        uint32_t target, size;
    } p;
    auto run = [&](int cs, Texture& t, uint32_t gx, uint32_t gy, uint32_t gz) {
        m_device->transition(t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        m_pipelines->use(cs);
        p = {t.uav[0], t.desc.width};
        m_device->push(&p, sizeof p);
        m_device->dispatch(gx, gy, gz);
        m_device->transition(t, kRead);
    };
    run(m_shapeCs, m_cloudShape, 32, 32, 32);
    run(m_detailCs, m_cloudDetail, 8, 8, 8);
    run(m_mapCs, m_cloudMap, 64, 64, 1);
}

void LightingSystem::updateSky(const FrameConstants& f) {
    auto run = [&](int cs, Texture& t) {
        m_device->transition(t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        m_pipelines->use(cs);
        uint32_t target = t.uav[0];
        m_device->push(&target, 4);
        m_device->dispatch((t.desc.width + 7) / 8, (t.desc.height + 7) / 8, 1);
        m_device->transition(t, kRead);
        m_device->flushBarriers();
    };
    if (m_tableHaze != f.haze.x) { // these two only depend on the air
        run(m_transmittanceCs, m_transmittance);
        run(m_multiScatterCs, m_multiScatter);
        m_tableHaze = f.haze.x;
    }
    run(m_skyViewCs, m_skyView);
}

void LightingSystem::updateEnvironment(FrameConstants& f, DVec3 centre, DVec3 origin, D3D12_GPU_VIRTUAL_ADDRESS frameConstants,
                                       const std::function<void(const ViewConstants&)>& draw, bool all) {
    static const Vec3 forward[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const Vec3 right[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};
    static const Vec3 up[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    struct {
        uint32_t source, target, mip, size, buffer, sky;
        float pad[2];
    } p{};
    // Sky first (all faces, cheap), then the landscape over it on the face whose turn it is
    m_device->transition(m_cube, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_pipelines->use(m_envSkyCs);
    p.target = m_cube.uav[0];
    p.size = m_cubeSize;
    if (all) {
        m_device->push(&p, sizeof p);
        m_device->dispatch((m_cubeSize + 7) / 8, (m_cubeSize + 7) / 8, 6);
    }
    for (int k = 0; k < (all ? 6 : 1); k++) {
        int face = m_face;
        m_face = (m_face + 1) % 6;
        if (!all) {
            p.sky = uint32_t(face) + 1; // only this face
            m_device->push(&p, sizeof p);
            m_device->dispatch((m_cubeSize + 7) / 8, (m_cubeSize + 7) / 8, 1);
        }
        m_device->setTargets({&m_cube}, &m_cubeDepth, false, 0, 0);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_cube.rtv[size_t(face) * m_cube.desc.mips];
        m_device->cmd()->OMSetRenderTargets(1, &rtv, FALSE, &m_cubeDepth.dsv[0]);
        m_device->cmd()->ClearDepthStencilView(m_cubeDepth.dsv[0], D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, nullptr);
        ViewConstants v{};
        Vec3 e = centre - origin, r = right[face], u = up[face], d = forward[face];
        v.viewProj.c[0] = {r.x, u.x, 0, d.x};
        v.viewProj.c[1] = {r.y, u.y, 0, d.y};
        v.viewProj.c[2] = {r.z, u.z, 0, d.z};
        v.viewProj.c[3] = {-dot(r, e), -dot(u, e), 0.8f, -dot(d, e)};
        v.prevViewProj = v.viewProj;
        v.eye = e;
        v.lodScale = 2 / float(m_cubeSize);
        v.pass = 2;
        draw(v);
        m_device->setFrameConstants(frameConstants);
    }
    if (m_face == 0 || all) filterEnvironment();
}

void LightingSystem::filterEnvironment() {
    struct {
        uint32_t source, target, mip, size, buffer, sky;
        float pad[2];
    } p{};
    m_device->transition(m_cube, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    m_device->mipWritten(m_cube, 0);
    m_pipelines->use(m_envDownCs);
    for (uint32_t m = 1; m < m_cubeLevels; m++) {
        p.source = m_cube.mipSrv[m - 1];
        p.target = m_cube.uav[m];
        p.mip = m;
        p.size = m_cubeSize >> m;
        m_device->push(&p, sizeof p);
        m_device->dispatch((p.size + 7) / 8, (p.size + 7) / 8, 6);
        m_device->mipWritten(m_cube, m);
    }
    m_device->mipsFinished(m_cube);

    m_device->transition(m_environment, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_pipelines->use(m_envFilterCs);
    for (uint32_t m = 0; m < m_cubeLevels; m++) {
        p.source = m_cube.srv;
        p.target = m_environment.uav[m];
        p.mip = m;
        p.size = m_cubeSize >> m;
        p.pad[0] = float(m_cubeSize);
        m_device->push(&p, sizeof p);
        m_device->dispatch((p.size + 7) / 8, (p.size + 7) / 8, 6);
    }
    m_device->transition(m_environment, kRead);

    m_device->transition(m_irradiance, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_pipelines->use(m_irradianceCs);
    p.source = m_cube.srv;
    p.buffer = m_irradiance.uav;
    m_device->push(&p, sizeof p);
    m_device->dispatch(1, 1, 1);
    m_device->transition(m_irradiance, kRead);
    m_device->flushBarriers();
}

void LightingSystem::setLamps(const std::vector<Lamp>& lamps, FrameConstants& f) {
    f.lightCount = uint32_t(std::min<size_t>(lamps.size(), kMostLamps));
    // Which lamps reach which square of the ground around the camera, see lampsNear() in shaders/lighting.hlsli
    struct Square {
        uint16_t count, lamp[15];
    };
    struct {
        Square squares[kLampSquares * kLampSquares];
        float x, z, size, spare;
    } grid{};
    static_assert(sizeof grid == kLampSquares * kLampSquares * 32 + 16);
    grid.size = 11;
    grid.x = std::floor(f.camera.x / grid.size) * grid.size - grid.size * kLampSquares * 0.5f;
    grid.z = std::floor(f.camera.z / grid.size) * grid.size - grid.size * kLampSquares * 0.5f;
    for (uint32_t i = 0; i < f.lightCount; i++) { // the nearest ones come first
        const Lamp& l = lamps[i];
        float x = (l.position.x - grid.x) / grid.size, z = (l.position.z - grid.z) / grid.size, r = l.range / grid.size;
        int x0 = std::max(int(std::floor(x - r)), 0), x1 = std::min(int(std::floor(x + r)), kLampSquares - 1), z0 = std::max(int(std::floor(z - r)), 0), z1 = std::min(int(std::floor(z + r)), kLampSquares - 1);
        for (int b = z0; b <= z1; b++)
            for (int a = x0; a <= x1; a++) {
                float dx = x - clamp(x, float(a), float(a + 1)), dz = z - clamp(z, float(b), float(b + 1));
                Square& s = grid.squares[b * kLampSquares + a];
                if (dx * dx + dz * dz < r * r && s.count < 15) s.lamp[s.count++] = uint16_t(i);
            }
    }
    m_device->copyToBuffer(m_lamps, 0, lamps.data(), f.lightCount * sizeof(Lamp));
    m_device->copyToBuffer(m_lamps, kMostLamps * sizeof(Lamp), &grid, sizeof grid);
    m_device->transition(m_lamps, kRead);
    m_device->flushBarriers();
}

} // namespace gcs

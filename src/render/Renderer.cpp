#include "render/Renderer.h"
#include "core/Log.h"
#include <cstring>

namespace gcs {

namespace {
const D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
const D3D12_RESOURCE_STATES kDepthRead = D3D12_RESOURCE_STATE_DEPTH_READ | kRead;
constexpr float kPaperWhite = 200; // candela per square metre of white paper and of the menu on a screen with HDR
constexpr float kRearX = 1.15f; // the picture for the mirrors sees 98 degrees
constexpr uint32_t kFogWidth = 160, kFogHeight = 90, kFogDepth = 64;

float halton(uint32_t i, uint32_t base) {
    float f = 1, r = 0;
    for (; i > 0; i /= base) {
        f /= float(base);
        r += f * float(i % base);
    }
    return r;
}
uint32_t powerOfTwo(uint32_t n) {
    uint32_t p = 1;
    while (p < n) p <<= 1;
    return p;
}
uint32_t groups(uint32_t n) { return (n + 7) / 8; }
} // namespace

std::vector<DXGI_FORMAT> Renderer::surfaceFormats() {
    return {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT};
}

void Renderer::init(Device& device, GraphicsPipeline& p, AssetManager& assets, Jobs&) {
    m_device = &device;
    m_pipelines = &p;
    m_lighting.init(device, p);
    m_occlusion.init(device);
    m_blueNoise = assets.texture("bluenoise");
    m_pyramidCs = p.compute("pyramid_cs");
    m_ambientCs = p.compute("ambient_cs");
    m_ambientFilterCs = p.compute("ambientfilter_cs");
    m_reflectCs = p.compute("reflect_cs");
    m_reflectFilterCs = p.compute("reflectfilter_cs");
    m_bounceCs = p.compute("bounce_cs");
    m_bounceFilterCs = p.compute("bouncefilter_cs");
    m_cloudCs = p.compute("clouds_cs");
    m_cloudMergeCs = p.compute("cloudsmerge_cs");
    m_fogCs = p.compute("fog_cs");
    m_lightingCs = p.compute("lighting_cs");
    m_taaCs = p.compute("taa_cs");
    m_downCs = p.compute("bloomdown_cs");
    m_upCs = p.compute("bloomup_cs");
    m_measureCs = p.compute("measure_cs");
    PipelineDesc d;
    d.vs = "sky_vs";
    d.ps = "sky_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Equal; // only where nothing was drawn
    m_skyPipe = p.graphics("sky", d);
    PipelineDesc f;
    f.vs = "screen_vs";
    f.ps = "final_ps";
    f.targets = {DXGI_FORMAT_R8G8B8A8_UNORM};
    m_finalPipe = p.graphics("final picture", f);
    f.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_finalWidePipe = p.graphics("final picture for HDR", f);
    f.vs = "hdr_vs";
    f.ps = "hdr_ps";
    f.targets = {DXGI_FORMAT_R10G10B10A2_UNORM};
    m_hdrPipe = p.graphics("HDR10", f);
    device.convert = [this](Texture& picture) { // see Device::end
        struct {
            uint32_t source, target, buffer, bloom;
            float size[2], rest[10];
        } q{};
        q.source = picture.srv;
        q.bloom = m_blueNoise->srv;
        q.size[0] = kPaperWhite, q.size[1] = m_device->peakWhite();
        m_pipelines->use(m_hdrPipe);
        m_device->push(&q, sizeof q);
        m_device->drawFullscreen();
    };
    m_brightness = device.createBuffer(16, true, "brightness");
    m_brightnessRead = device.createReadBuffer(16, "brightness");
    TextureDesc v;
    v.width = kFogWidth;
    v.height = kFogHeight;
    v.layers = kFogDepth;
    v.volume = true;
    v.format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    v.use = kUnordered;
    v.name = "fog";
    m_fog = device.createTexture(v);
    setSettings(m_settings);
}

void Renderer::destroy() {
    m_lighting.destroy();
    m_occlusion.destroy();
    for (Texture* t : {&m_albedo, &m_normal, &m_material, &m_velocity, &m_emission, &m_hdr, &m_depth, &m_depthPyramid, &m_ambientRaw, &m_ambient, &m_mirrorRaw, &m_mirror[0], &m_mirror[1], &m_bounceRaw, &m_bounce[0], &m_bounce[1], &m_rear, &m_rearDepth,
                       &m_cloudRaw, &m_cloud[0], &m_cloud[1], &m_fog, &m_history[0], &m_history[1], &m_glowDown, &m_glowUp})
        *t = Texture();
    m_brightness = Buffer();
    m_brightnessRead = ReadBuffer();
}

void Renderer::setSettings(const GraphicsSettings& s) {
    m_settings = s;
    static const uint32_t shadow[4] = {1024, 2048, 3072, 4096}, cube[4] = {128, 128, 256, 512};
    m_lighting.createTargets(shadow[std::clamp(s.shadows, 0, 3)], cube[std::clamp(s.reflections, 0, 3)]);
    m_width = 0; // the pictures are made again in the next frame
}

Texture Renderer::make(uint32_t w, uint32_t h, DXGI_FORMAT f, uint32_t use, const char* name, uint32_t mips) {
    TextureDesc d;
    d.width = std::max(1u, w);
    d.height = std::max(1u, h);
    d.format = f;
    d.use = use;
    d.mips = mips;
    d.name = name;
    return m_device->createTexture(d);
}

void Renderer::createTargets() {
    uint32_t ow = m_device->width(), oh = m_device->height();
    const float scale = std::min(m_settings.renderScale, std::max(1.0f, 3840.0f / float(std::max(ow, 1u)))); // never more than 4K, or the points of the screen
    uint32_t w = std::max(64u, uint32_t(float(ow) * scale + 0.5f)), h = std::max(36u, uint32_t(float(oh) * scale + 0.5f));
    if (w == m_width && h == m_height && ow == m_outWidth && oh == m_outHeight) return;
    for (Texture* t : {&m_albedo, &m_normal, &m_material, &m_velocity, &m_emission, &m_hdr, &m_depth, &m_depthPyramid, &m_ambientRaw, &m_ambient, &m_mirrorRaw, &m_mirror[0], &m_mirror[1], &m_bounceRaw, &m_bounce[0], &m_bounce[1], &m_rear, &m_rearDepth,
                       &m_cloudRaw, &m_cloud[0], &m_cloud[1], &m_history[0], &m_history[1], &m_glowDown, &m_glowUp})
        if (*t) m_device->release(*t);
    m_width = w;
    m_height = h;
    m_outWidth = ow;
    m_outHeight = oh;
    auto formats = surfaceFormats();
    m_albedo = make(w, h, formats[0], kRenderTarget, "surface colour");
    m_normal = make(w, h, formats[1], kRenderTarget, "surface normal");
    m_material = make(w, h, formats[2], kRenderTarget, "surface material");
    m_velocity = make(w, h, formats[3], kRenderTarget, "movement");
    m_emission = make(w, h, formats[4], kRenderTarget, "own light");
    m_depth = make(w, h, DXGI_FORMAT_D32_FLOAT, kDepth, "depth");
    m_hdr = make(w, h, DXGI_FORMAT_R16G16B16A16_FLOAT, kRenderTarget | kUnordered, "light");
    uint32_t hw = (w + 1) / 2, hh = (h + 1) / 2, pw = powerOfTwo(hw), ph = powerOfTwo(hh), levels = 1;
    while ((std::min(pw, ph) >> levels) >= 2) levels++;
    m_depthPyramid = make(pw, ph, DXGI_FORMAT_R32G32_FLOAT, kUnordered, "depth pyramid", levels);
    m_ambientRaw = make(hw, hh, DXGI_FORMAT_R16G16_FLOAT, kUnordered, "ambient occlusion");
    m_ambient = make(w, h, DXGI_FORMAT_R8_UNORM, kUnordered, "ambient occlusion filtered");
    m_mirrorRaw = make(hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "reflections");
    m_bounceRaw = make(hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "bounced light");
    m_cloudRaw = make((hw + 1) / 2, (hh + 1) / 2, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "cloud rays");
    for (int i = 0; i < 2; i++) {
        m_bounce[i] = make(hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "bounced light filtered");
        m_mirror[i] = make(hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "reflections filtered");
        m_cloud[i] = make(hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "clouds");
        m_history[i] = make(ow, oh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered | kRenderTarget, "history");
    }
    m_rear = make(std::clamp(w * 3 / 4, 1280u, 2560u), std::clamp(w * 3 / 4, 1280u, 2560u) * 3 / 8, DXGI_FORMAT_R16G16B16A16_FLOAT, kRenderTarget, "mirrors");
    m_rearDepth = make(m_rear.desc.width, m_rear.desc.height, DXGI_FORMAT_D32_FLOAT, kDepth, "mirrors depth");
    uint32_t bw = (ow + 1) / 2, bh = (oh + 1) / 2, bl = 1;
    while (bl < 7 && (std::min(bw, bh) >> bl) >= 4) bl++;
    m_glowDown = make(bw, bh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "glow down", bl);
    m_glowUp = make(bw, bh, DXGI_FORMAT_R16G16B16A16_FLOAT, kUnordered, "glow up", bl);
    m_first = true;
    log::info("drawing %u x %u, shown as %u x %u", w, h, ow, oh);
}

DVec3 Renderer::originFor(DVec3 camera) {
    if (!m_haveOrigin || std::fabs(camera.x - m_origin.x) > 1300 || std::fabs(camera.z - m_origin.z) > 1300) {
        m_origin = {std::floor(camera.x / 2048 + 0.5) * 2048, 0, std::floor(camera.z / 2048 + 0.5) * 2048};
        m_haveOrigin = true;
    }
    return m_origin;
}

void Renderer::fillFrame(const FrameInput& in) {
    FrameConstants& f = m_frame;
    const Camera& c = in.camera;
    DVec3 origin = originFor(c.position);
    Vec3 eye = c.position - origin;
    float aspect = float(m_width) / float(m_height);
    Mat4 projection = perspectiveReversedInfinite(c.fovY, aspect, c.zNear), rotation = lookTo({0, 0, 0}, c.forward, c.up);
    // Sub-pixel shift; more different positions when the picture is enlarged
    float scale = float(m_outWidth) / float(m_width);
    uint32_t phases = uint32_t(std::ceil(8 * scale * scale));
    uint32_t i = m_count % std::max(phases, 8u) + 1;
    Vec2 jitter{(halton(i, 2) - 0.5f) * 2 / float(m_width), (halton(i, 3) - 0.5f) * 2 / float(m_height)};
    Mat4 plain = projection * rotation, shift = translation({0, 0, 0});
    shift.c[3] = {jitter.x, jitter.y, 0, 1};
    // clip.xy += jitter * w: the last column of the shift is multiplied by w because positions are homogeneous
    Mat4 move = translation(-eye);
    f.viewProjPlain = plain * move;
    f.viewProj = shift * plain * move;
    f.invViewProj = inverse(f.viewProj);
    f.view = rotation * move;
    if (m_first || in.cut) {
        m_prevRotation = plain;
        m_prevCamera = c.position;
        m_prevExposure = m_exposure;
    }
    Vec3 before = m_prevCamera - origin;
    f.prevViewProj = m_prevRotation * translation(-before);
    f.camera = eye;
    f.prevCamera = before;
    f.time = float(std::fmod(in.time, 4096.0));
    f.deltaTime = in.dt;
    f.renderSize = {float(m_width), float(m_height), 1.0f / float(m_width), 1.0f / float(m_height)};
    f.outputSize = {float(m_outWidth), float(m_outHeight), 1.0f / float(m_outWidth), 1.0f / float(m_outHeight)};
    f.jitter = jitter;
    f.prevJitter = m_prevJitter;
    float t = std::tan(c.fovY * 0.5f);
    f.projection = {t * aspect, t, c.zNear, float(m_count % 4096)};
    f.origin = {float(origin.x - std::floor(origin.x / 8192) * 8192), 0, float(origin.z - std::floor(origin.z / 8192) * 8192)};
    f.exposure = m_exposure;
    f.prevExposure = m_prevExposure;
    const WeatherView& w = in.weather;
    f.weather = {w.wetness, w.rain, w.puddles, w.wind};
    f.wind = {w.windX * w.wind * 0.15f, w.windZ * w.wind * 0.15f, w.gust, 0.032f * std::pow(w.fog, 1.7f)}; // thick fog: one sees 120 m
    f.cloud = {w.cloudCover, w.cloudDensity, w.cloudShadow, 1500};
    auto drift = [&](double at, float wind) { // the clouds repeat after 32 km
        double m = at + double(wind) * in.time * 0.9;
        return float(m - std::floor(m / 32768) * 32768);
    };
    f.skyMove = {drift(origin.x, w.windX * w.wind), drift(origin.z, w.windZ * w.wind), in.town * in.sky.night, in.white};
    f.season = w.season;
    const CarView& car = in.car;
    f.carPos = Vec4(car.centre, car.present ? 1.0f : 0.0f);
    f.carAxisX = Vec4(car.x, car.half.x);
    f.carAxisY = Vec4(car.y, car.half.y);
    f.carAxisZ = Vec4(car.z, car.half.z);
    f.damage = car.damage;
    std::copy(std::begin(car.dents), std::end(car.dents), f.dents);
    for (int k = 0; k < 2; k++) {
        f.head[k] = car.head[k];
        f.headDir[k] = car.headDir[k];
    }
    m_lighting.fillConstants(f, in.sky);
    f.texDepth = m_depth.srv;
    f.texDepthPyramid = m_depthPyramid.srv;
    f.texAmbient = m_ambient.srv;
    f.texReflection = m_mirror[m_which].srv;
    f.texFog = m_fog.srv;
    f.texPrevColour = m_glowDown.srv;
    f.texBlueNoise = m_blueNoise->srv;
    f.texCloud = m_cloud[m_which].srv;
    f.debugView = in.debugView;
    f.texMirror = in.cabin && in.car.present ? m_rear.srv : kNone;
    f.mirrorX = kRearX, f.mirrorY = kRearX * 3 / 8;
    f.room = in.room, f.roomAxis = in.roomAxis;
    for (int i = 0; i < 12; i++) f.stands[i] = in.stands[i];
    static const uint32_t samples[4] = {2, 6, 10, 15};
    f.quality = (m_settings.shadows > 0 ? 1u : 0u) | samples[std::clamp(m_settings.shadows, 0, 3)] << 4;
    f.pyramid = {float((m_width + 1) / 2) / float(m_depthPyramid.desc.width), float((m_height + 1) / 2) / float(m_depthPyramid.desc.height), float(m_depthPyramid.desc.width),
                 float(m_depthPyramid.desc.height)};
    static const float reach[4] = {450, 700, 900, 1200};
    m_lighting.placeCascades(f, c, eye, origin, reach[std::clamp(m_settings.shadows, 0, 3)], m_count, m_first || in.cut || m_count < 2);
    m_lighting.placeCarShadow(f, in.car.more);

    m_prevRotation = plain;
    m_prevCamera = c.position;
    m_prevJitter = jitter;
}

void Renderer::render(const FrameInput& in, const SceneCallbacks& scene) {
    createTargets();
    ID3D12GraphicsCommandList* cmd = m_device->cmd();
    bool first = m_first || in.cut;
    m_sinceCut = first ? 0 : m_sinceCut + 1;
    bool keep = in.still && m_sinceCut > 1;

    // Brightness of an earlier frame decides the exposure
    if (m_brightnessFrames > kFramesInFlight) {
        float measured[2] = {}, &average = measured[0];
        memcpy(measured, m_device->readable(m_brightnessRead), sizeof measured);
        float light = std::exp2(average); // kcd/m2
        float dark = lerp(0.62f, 1.0f, smoothstep(-9.0f, 1.0f, average)); // a night picture stays dark
        // The bright parts keep their drawing: a sunny road between dark trees must not turn white
        float wanted = std::min(0.37f * dark / std::max(light, 1e-6f), 0.86f / std::max(std::exp2(measured[1]), 1e-6f));
        wanted *= 1 + 0.26f * in.white * smoothstep(-1.0f, 2.0f, average); // white towns under the sun of the Aegean are dazzling
        if (in.cabin) wanted *= 0.5f + 0.5f * in.sky.night; // the road outside counts more than the dark dashboard
        wanted *= 1 - 0.38f * in.sky.night * smoothstep(-14.5f, -11.8f, average); // a street with lamps is still a street at night
        wanted = clamp(wanted, 0.004f, 380.0f) * m_settings.brightness;
        float seconds = wanted < m_exposure ? 0.25f : 0.55f;
        m_prevExposure = m_exposure;
        m_exposure = in.finished && !(in.film && m_sinceCut < 9) ? std::exp2(damp(std::log2(m_exposure), std::log2(wanted), seconds, in.dt)) : wanted;
    } else {
        m_prevExposure = m_exposure;
    }
    m_lighting.seldom = in.film;
    fillFrame(in);
    m_lighting.setLamps(in.lamps, m_frame);
    m_frameAddress = m_device->uploadData(&m_frame, sizeof m_frame).gpu;
    m_device->setFrameConstants(m_frameAddress);
    DVec3 origin = m_origin;
    bool environmentAll = m_count < 12 || in.cut;
    if (m_count == 0) m_lighting.makeNoise();

    m_device->beginTimer("sky");
    m_lighting.updateSky(m_frame);
    m_device->endTimer();

    auto setView = [&](const ViewConstants& v) { m_device->setViewConstants(m_device->uploadData(&v, sizeof v).gpu); };

    m_device->beginTimer("shadows");
    static const char* const names[] = {"  up to 12 m", "  up to 55 m", "  up to 240 m", "  far", "  car"};
    for (int c = 0; c <= LightingSystem::kCarMap; c++) {
        if (!m_lighting.mustDraw(c) || (keep && c != LightingSystem::kCarMap)) continue;
        m_device->beginTimer(names[c]);
        m_device->setTargets({}, &m_lighting.shadowMap(), false, uint32_t(c));
        cmd->ClearDepthStencilView(m_lighting.shadowMap().dsv[size_t(c)], D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, nullptr);
        ViewConstants v{};
        v.viewProj = v.prevViewProj = m_lighting.cascadeMatrix(c);
        v.eye = m_frame.camera;
        v.lodScale = c < LightingSystem::kCascades ? (&m_frame.cascadeSize.x)[c] : 0.01f;
        v.pass = 1;
        setView(v);
        if (in.film < 2 || c == LightingSystem::kCarMap) scene.shadows(c, v, origin);
        m_device->endTimer();
    }
    m_device->transition(m_lighting.shadowMap(), kRead);
    m_device->endTimer();

    m_device->beginTimer("surroundings");
    DVec3 centre = in.car.present ? origin + in.car.centre : in.camera.position;
    if ((m_settings.reflections > 0 || m_count < 12) && !keep && !(in.film && !in.cut && m_count > 12 && m_count % 4)) {
        m_lighting.updateEnvironment(
            m_frame, centre + Vec3{0, 0.5f, 0}, origin, m_frameAddress,
            [&](const ViewConstants& v) {
                setView(v);
                scene.environment(v, origin);
            },
            environmentAll);
    }
    m_device->endTimer();

    if (in.cabin && in.car.present && !(keep && !in.cut && m_count > 2)) {
        m_device->beginTimer("mirrors");
        mirrors(in, scene);
        m_device->endTimer();
    }

    m_device->beginTimer("surfaces");
    m_device->setTargets({&m_albedo, &m_normal, &m_material, &m_velocity, &m_emission}, &m_depth);
    cmd->ClearDepthStencilView(m_depth.dsv[0], D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, nullptr);
    float black[4] = {};
    cmd->ClearRenderTargetView(m_velocity.rtv[0], black, 0, nullptr);
    cmd->ClearRenderTargetView(m_emission.rtv[0], black, 0, nullptr);
    ViewConstants view{};
    view.viewProj = m_frame.viewProj;
    view.prevViewProj = m_frame.prevViewProj;
    view.eye = m_frame.camera;
    view.lodScale = 2 * m_frame.projection.y / float(m_height);
    m_occlusion.beginFrame(in.camera.position, origin);
    setView(view);
    scene.surfaces(view, origin, m_occlusion);
    for (Texture* t : {&m_albedo, &m_normal, &m_material, &m_velocity, &m_emission}) m_device->transition(*t, kRead);
    m_device->transition(m_depth, kDepthRead);
    m_device->flushBarriers();
    m_device->endTimer();

    m_device->beginTimer("occlusion");
    pyramid();
    m_occlusion.copy(m_depthPyramid, (m_width + 1) / 2, (m_height + 1) / 2, m_frame.viewProjPlain, in.camera.position, origin);
    m_device->transition(m_depthPyramid, kRead);
    ambientOcclusion();
    m_device->endTimer();
    m_device->beginTimer("reflections");
    m_first = first;
    bouncedLight();
    reflections();
    m_device->endTimer();
    m_device->beginTimer("clouds and fog");
    clouds();
    fog();
    m_device->endTimer();

    m_device->beginTimer("light");
    lightingPass();
    m_device->endTimer();

    m_device->beginTimer("sky and car");
    m_device->setTargets({&m_hdr}, &m_depth, true);
    m_pipelines->use(m_skyPipe);
    m_device->drawFullscreen();
    setView(view);
    if (scene.forward) scene.forward(view, origin);
    m_device->endTimer();

    m_device->beginTimer("anti-aliasing");
    temporal();
    m_device->endTimer();
    m_device->beginTimer("film");
    glow();
    measure(in);
    finalPicture(scene);
    m_device->endTimer();

    m_first = false;
    m_count++;
    m_which ^= 1;
}

void Renderer::pyramid() {
    struct {
        uint32_t source, target, size[2], first;
    } p;
    m_device->transition(m_depthPyramid, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_pipelines->use(m_pyramidCs);
    uint32_t w = m_width, h = m_height;
    for (uint32_t m = 0; m < m_depthPyramid.desc.mips; m++) {
        p = {m == 0 ? m_depth.srv : m_depthPyramid.mipSrv[m - 1], m_depthPyramid.uav[m], {w, h}, m == 0 ? 1u : 0u};
        m_device->push(&p, sizeof p);
        w = (w + 1) / 2;
        h = (h + 1) / 2;
        m_device->dispatch(groups(w), groups(h), 1);
        m_device->mipWritten(m_depthPyramid, m);
    }
    m_device->mipsFinished(m_depthPyramid);
}

void Renderer::ambientOcclusion() {
    m_device->transition(m_ambient, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->transition(m_ambientRaw, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    if (m_settings.ambientOcclusion > 0) {
        struct {
            uint32_t normal, target, source, steps;
            float size[2], radius, strength;
        } p;
        static const uint32_t steps[4] = {0, 3, 5, 8};
        const TextureDesc& d = m_ambientRaw.desc;
        p = {m_normal.srv, m_ambientRaw.uav[0], 0, steps[std::clamp(m_settings.ambientOcclusion, 0, 3)], {float(d.width), float(d.height)}, 1.6f, 1.25f};
        m_pipelines->use(m_ambientCs);
        m_device->push(&p, sizeof p);
        m_device->dispatch(groups(d.width), groups(d.height), 1);
        m_device->transition(m_ambientRaw, kRead);
        m_device->flushBarriers();
        p.source = m_ambientRaw.srv;
        p.target = m_ambient.uav[0];
        m_pipelines->use(m_ambientFilterCs);
        m_device->push(&p, sizeof p);
        m_device->dispatch(groups(m_width), groups(m_height), 1);
    } else {
        // nothing: the lighting is told not to read it
    }
    m_device->transition(m_ambient, kRead);
}

// The street behind the car, once for all three mirrors: their shader looks up what lies in the direction of the reflected ray
void Renderer::mirrors(const FrameInput& in, const SceneCallbacks& scene) {
    const Vec3 forward = in.car.z, up = in.car.y, right = -in.car.x, eye = in.car.centre + up * 0.55f + forward * 0.9f;
    ViewConstants v{};
    const float x = 1 / kRearX, y = 1 / (kRearX * 3 / 8);
    v.viewProj.c[0] = {right.x * x, up.x * y, 0, forward.x};
    v.viewProj.c[1] = {right.y * x, up.y * y, 0, forward.y};
    v.viewProj.c[2] = {right.z * x, up.z * y, 0, forward.z};
    v.viewProj.c[3] = {-dot(right, eye) * x, -dot(up, eye) * y, 0.5f, -dot(forward, eye)};
    v.prevViewProj = v.viewProj;
    v.eye = eye;
    v.lodScale = 2 * kRearX / float(m_rear.desc.width);
    v.pass = 2;
    m_device->setTargets({&m_rear}, &m_rearDepth);
    const float nothing[4] = {}; // there the shader shows the sky
    m_device->cmd()->ClearRenderTargetView(m_rear.rtv[0], nothing, 0, nullptr);
    m_device->cmd()->ClearDepthStencilView(m_rearDepth.dsv[0], D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, nullptr);
    m_device->setViewConstants(m_device->uploadData(&v, sizeof v).gpu);
    scene.environment(v, m_origin);
    m_device->transition(m_rear, kRead);
    m_device->flushBarriers();
}

void Renderer::bouncedLight() {
    if (m_settings.bounce < 1) return;
    struct {
        uint32_t normal, target, source, history, velocity, steps;
        float size[2];
        uint32_t reset, slices;
        float radius;
    } p{};
    const TextureDesc& d = m_bounceRaw.desc;
    if (m_first) m_device->transition(m_glowDown, kRead); // nothing to look at yet
    p.normal = m_normal.srv;
    p.velocity = m_velocity.srv;
    p.size[0] = float(d.width), p.size[1] = float(d.height);
    p.reset = m_first ? 1 : 0;
    p.steps = m_settings.bounce > 1 ? 10 : 7;
    p.slices = m_settings.bounce > 1 ? 2 : 1;
    p.radius = 14;
    p.target = m_bounceRaw.uav[0];
    m_device->transition(m_bounceRaw, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    m_pipelines->use(m_bounceCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(d.width), groups(d.height), 1);
    m_device->transition(m_bounceRaw, kRead);
    m_device->transition(m_bounce[m_which ^ 1], kRead);
    m_device->transition(m_bounce[m_which], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p.source = m_bounceRaw.srv;
    p.history = m_bounce[m_which ^ 1].srv;
    p.target = m_bounce[m_which].uav[0];
    m_pipelines->use(m_bounceFilterCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(d.width), groups(d.height), 1);
    m_device->transition(m_bounce[m_which], kRead);
}

void Renderer::reflections() {
    if (m_settings.reflections < 2) return;
    struct {
        uint32_t normal, material, target, source, history, velocity;
        float size[2];
        uint32_t reset, steps;
    } p{};
    const TextureDesc& d = m_mirrorRaw.desc;
    m_device->transition(m_mirrorRaw, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    if (m_first) { // nothing to look at yet
        m_device->transition(m_glowDown, kRead);
    }
    m_device->flushBarriers();
    p.normal = m_normal.srv;
    p.material = m_material.srv;
    p.target = m_mirrorRaw.uav[0];
    p.velocity = m_velocity.srv;
    p.size[0] = float(d.width);
    p.size[1] = float(d.height);
    p.reset = m_first ? 1 : 0;
    p.steps = m_first ? 0 : (m_settings.reflections > 2 ? 72 : 44);
    m_pipelines->use(m_reflectCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(d.width), groups(d.height), 1);
    m_device->transition(m_mirrorRaw, kRead);
    m_device->transition(m_mirror[m_which ^ 1], kRead);
    m_device->transition(m_mirror[m_which], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p.source = m_mirrorRaw.srv;
    p.history = m_mirror[m_which ^ 1].srv;
    p.target = m_mirror[m_which].uav[0];
    m_pipelines->use(m_reflectFilterCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(d.width), groups(d.height), 1);
    m_device->transition(m_mirror[m_which], kRead);
}

void Renderer::clouds() {
    struct {
        uint32_t target, history, raw, steps;
        float size[2];
        uint32_t which, reset;
    } p;
    static const uint32_t steps[4] = {16, 26, 40, 64};
    const TextureDesc &d = m_cloud[0].desc, &r = m_cloudRaw.desc;
    m_device->transition(m_cloudRaw, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p = {m_cloudRaw.uav[0], m_cloud[m_which ^ 1].srv, m_cloudRaw.srv, steps[std::clamp(m_settings.clouds, 0, 3)], {float(d.width), float(d.height)}, m_count & 3, m_first ? 1u : 0u};
    m_pipelines->use(m_cloudCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(r.width), groups(r.height), 1);
    m_device->transition(m_cloudRaw, kRead);
    m_device->transition(m_cloud[m_which ^ 1], kRead);
    m_device->transition(m_cloud[m_which], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p.target = m_cloud[m_which].uav[0];
    m_pipelines->use(m_cloudMergeCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(d.width), groups(d.height), 1);
    m_device->transition(m_cloud[m_which], kRead);
}

void Renderer::fog() {
    uint32_t p[4] = {m_fog.uav[0], kFogWidth, kFogHeight, kFogDepth};
    m_device->transition(m_fog, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    m_pipelines->use(m_fogCs);
    m_device->push(p, sizeof p);
    m_device->dispatch(groups(kFogWidth), groups(kFogHeight), 1);
    m_device->transition(m_fog, kRead);
    m_device->flushBarriers();
}

void Renderer::lightingPass() {
    struct {
        uint32_t albedo, normal, material, emission, depth, target, ambient, mirror, debug, bounce;
    } p;
    m_device->transition(m_hdr, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p = {m_albedo.srv, m_normal.srv, m_material.srv, m_emission.srv, m_depth.srv, m_hdr.uav[0], m_settings.ambientOcclusion > 0 ? m_ambient.srv : kNone,
         m_settings.reflections >= 2 ? m_mirror[m_which].srv : kNone, m_frame.debugView, m_settings.bounce > 0 ? m_bounce[m_which].srv : kNone};
    m_pipelines->use(m_lightingCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(m_width), groups(m_height), 1);
}

void Renderer::temporal() {
    struct {
        uint32_t colour, velocity, history, target, reset;
        float sharpness;
    } p;
    Texture &now = m_history[m_which], &before = m_history[m_which ^ 1];
    m_device->transition(m_hdr, kRead);
    m_device->transition(m_depth, kDepthRead);
    m_device->transition(before, kRead);
    m_device->transition(now, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    p = {m_hdr.srv, m_velocity.srv, before.srv, now.uav[0], m_first ? 1u : 0u, 0};
    m_pipelines->use(m_taaCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(groups(m_outWidth), groups(m_outHeight), 1);
    m_device->transition(now, kRead);
    m_device->flushBarriers();
}

void Renderer::glow() {
    struct {
        uint32_t source, target, buffer, bloom;
        float size[2];
        uint32_t first;
        float strength, rest[8];
    } p{};
    uint32_t levels = m_glowDown.desc.mips;
    auto size = [&](uint32_t m) {
        p.size[0] = float(std::max(1u, m_glowDown.desc.width >> m));
        p.size[1] = float(std::max(1u, m_glowDown.desc.height >> m));
        return std::pair<uint32_t, uint32_t>{uint32_t(p.size[0]), uint32_t(p.size[1])};
    };
    m_device->transition(m_glowDown, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->transition(m_glowUp, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    m_pipelines->use(m_downCs);
    for (uint32_t m = 0; m < levels; m++) {
        auto [w, h] = size(m);
        p.source = m == 0 ? m_history[m_which].srv : m_glowDown.mipSrv[m - 1];
        p.target = m_glowDown.uav[m];
        p.first = m == 0;
        m_device->push(&p, sizeof p);
        m_device->dispatch(groups(w), groups(h), 1);
        m_device->mipWritten(m_glowDown, m);
    }
    m_device->mipsFinished(m_glowDown);
    m_pipelines->use(m_upCs);
    for (uint32_t m = levels - 1; m-- > 0;) {
        auto [w, h] = size(m);
        p.source = m == levels - 2 ? m_glowDown.mipSrv[m + 1] : m_glowUp.mipSrv[m + 1];
        p.bloom = m_glowDown.mipSrv[m];
        p.target = m_glowUp.uav[m];
        p.strength = 0.62f;
        m_device->push(&p, sizeof p);
        m_device->dispatch(groups(w), groups(h), 1);
        m_device->mipWritten(m_glowUp, m);
    }
    m_device->mipWritten(m_glowUp, levels - 1);
    m_device->mipsFinished(m_glowUp);
}

void Renderer::measure(const FrameInput&) {
    struct {
        uint32_t source, target, buffer, bloom;
        float size[2], rest[10];
    } p{};
    uint32_t m = std::min(m_glowDown.desc.mips - 1, 5u);
    p.source = m_glowDown.mipSrv[m];
    p.buffer = m_brightness.uav;
    p.size[0] = float(std::max(1u, m_glowDown.desc.width >> m));
    p.size[1] = float(std::max(1u, m_glowDown.desc.height >> m));
    m_device->transition(m_brightness, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_device->flushBarriers();
    m_pipelines->use(m_measureCs);
    m_device->push(&p, sizeof p);
    m_device->dispatch(1, 1, 1);
    m_device->copyToRead(m_brightnessRead, m_brightness, 8);
    m_brightnessFrames++;
}

void Renderer::finalPicture(const SceneCallbacks& scene) {
    struct {
        uint32_t source, target, buffer, bloom;
        float size[2];
        uint32_t first;
        float strength, sharpness, vignette, grain, motion;
        uint32_t velocity, around;
        float contrast, saturation;
    } p{};
    static_assert(sizeof p == 64);
    m_device->setTargets({&m_device->backBuffer()}, nullptr);
    m_pipelines->use(m_device->hdr() ? m_finalWidePipe : m_finalPipe);
    p.source = m_history[m_which].srv;
    p.bloom = m_glowUp.mipSrv[0];
    p.strength = m_settings.bloom;
    p.sharpness = m_settings.sharpness;
    p.vignette = 0.22f;
    p.grain = 0.004f;
    p.motion = m_first ? 0 : m_settings.motionBlur;
    p.velocity = m_velocity.srv;
    p.around = m_glowDown.srv;
    p.contrast = 1.17f;
    p.saturation = 1.17f;
    p.size[0] = m_device->hdr() ? std::max(m_device->peakWhite() / kPaperWhite, 1.5f) : 1.0f; // times as bright as white paper
    p.size[1] = 0.75f; // from the measured light to the curve
    m_device->push(&p, sizeof p);
    m_device->drawFullscreen();
    if (scene.overlay) scene.overlay(m_device->backBuffer());
}

} // namespace gcs

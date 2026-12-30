// Draws one frame: surfaces, light, reflections, fog, anti-aliasing, film. The world and the car draw themselves into its passes.
#pragma once
#include "assets/AssetManager.h"
#include "render/Device.h"
#include "render/FrameData.h"
#include "render/GraphicsPipeline.h"
#include "render/LightingSystem.h"
#include "render/OcclusionMap.h"
#include <functional>

namespace gcs {

struct GraphicsSettings {
    float renderScale = 1.0f; // share of the width and height that is drawn; less: the rest is rebuilt from earlier frames, more: a sharper picture than the screen has points
    int shadows = 2;          // 0 low .. 3 very high
    int reflections = 2;      // 0 off, 1 surroundings only, 2 + screen, 3 high
    int ambientOcclusion = 2; // 0 off .. 3
    int clouds = 2;           // 0 flat .. 3
    int bounce = 1;           // light thrown from one surface to the next: 0 off .. 2
    float viewDistance = 1.0f;
    float vegetation = 1.0f;
    float motionBlur = 0.5f;
    float bloom = 0.045f;
    float sharpness = 0.5f;
    float brightness = 1.0f;
};

struct WeatherView { // what the shaders need to know, see WeatherSystem
    float wetness = 0, rain = 0, puddles = 0, wind = 2;
    float windX = 0.8f, windZ = 0.6f, gust = 0, fog = 0;
    float cloudCover = 0.35f, cloudDensity = 1, cloudShadow = 0.55f;
    Vec4 season{0, 1, 0, 0};
};

struct CarView { // the player's car as the lighting sees it
    bool present = false;
    Vec3 centre; // relative to the origin
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec3 half{0.9f, 0.45f, 2.3f};
    Vec3 more; // how much further open doors, hood and people beside it reach: only for its shadow
    Vec4 head[2], headDir[2];
    Vec4 damage, dents[24]; // see shaders/damage.hlsli
};

struct SceneCallbacks {
    std::function<void(const ViewConstants&, DVec3 origin, const OcclusionMap&)> surfaces; // G-buffer
    std::function<void(int cascade, const ViewConstants&, DVec3 origin)> shadows;
    std::function<void(const ViewConstants&, DVec3 origin)> environment;
    std::function<void(const ViewConstants&, DVec3 origin)> forward;     // the car, glass, rain: over the lit picture
    std::function<void(Texture& target)> overlay;                        // menu and instruments, after everything
};

struct FrameInput {
    Camera camera;
    SkyState sky;
    WeatherView weather;
    CarView car;
    std::vector<Lamp> lamps;
    float white = 0; // 1: on an island of whitewashed towns, the Cyclades
    float town = 0; // light that a town throws into the air and between its houses at night, 0 to 1
    double time = 0;
    float dt = 1.0f / 60;
    bool cut = false;     // the camera has jumped: forget earlier frames
    bool finished = true; // false for pictures: brightness adapts at once
    bool cabin = false;   // seen from the driver's seat: the mirrors need their own picture
    bool still = false;   // for test pictures: shadows and surroundings are only drawn once after the camera has jumped
    int film = 0;         // 1: far shadows and surroundings are drawn less often, 2: also no shadows of the sun, for pictures after sunset
    uint32_t debugView = 0;
    Vec4 room, roomAxis, stands[12]; // see FrameConstants
};

class Renderer {
public:
    void init(Device& device, GraphicsPipeline& pipelines, AssetManager& assets, Jobs& jobs);
    void destroy();
    void setSettings(const GraphicsSettings& s);
    const GraphicsSettings& settings() const { return m_settings; }

    DVec3 originFor(DVec3 camera); // moves the origin of the shader coordinates when the camera is far from it
    void render(const FrameInput& in, const SceneCallbacks& scene); // between Device::begin and Device::end
    LightingSystem& lighting() { return m_lighting; }
    const FrameConstants& constants() const { return m_frame; }
    Texture& light() { return m_history[m_which ^ 1]; } // the last frame before it becomes a picture: light times exposure
    uint32_t renderWidth() const { return m_width; }
    uint32_t renderHeight() const { return m_height; }
    static std::vector<DXGI_FORMAT> surfaceFormats();

private:
    void createTargets();
    void fillFrame(const FrameInput& in);
    void pyramid();
    void ambientOcclusion();
    void bouncedLight();
    void mirrors(const FrameInput& in, const SceneCallbacks& scene);
    void reflections();
    void clouds();
    void fog();
    void lightingPass();
    void temporal();
    void glow();
    void measure(const FrameInput& in);
    void finalPicture(const SceneCallbacks& scene);
    Texture make(uint32_t w, uint32_t h, DXGI_FORMAT f, uint32_t use, const char* name, uint32_t mips = 1);

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    LightingSystem m_lighting;
    OcclusionMap m_occlusion;
    GraphicsSettings m_settings;
    const Texture* m_blueNoise = nullptr;

    uint32_t m_width = 0, m_height = 0, m_outWidth = 0, m_outHeight = 0;
    Texture m_albedo, m_normal, m_material, m_velocity, m_emission, m_hdr, m_depth, m_depthPyramid;
    Texture m_ambientRaw, m_ambient, m_mirrorRaw, m_mirror[2], m_bounceRaw, m_bounce[2], m_rear, m_rearDepth, m_cloudRaw, m_cloud[2], m_fog, m_history[2], m_glowDown, m_glowUp;
    Buffer m_brightness;
    ReadBuffer m_brightnessRead;
    uint64_t m_brightnessFrames = 0;

    FrameConstants m_frame{};
    D3D12_GPU_VIRTUAL_ADDRESS m_frameAddress = 0;
    DVec3 m_origin, m_prevCamera;
    Mat4 m_prevRotation; // projection * rotation of the last frame, without the position
    Vec2 m_prevJitter;
    float m_exposure = 0.03f, m_prevExposure = 0.03f;
    uint32_t m_count = 0, m_sinceCut = 0;
    bool m_first = true, m_haveOrigin = false;
    int m_which = 0;

    int m_pyramidCs = 0, m_ambientCs = 0, m_ambientFilterCs = 0, m_reflectCs = 0, m_reflectFilterCs = 0, m_bounceCs = 0, m_bounceFilterCs = 0, m_cloudCs = 0, m_cloudMergeCs = 0, m_fogCs = 0, m_lightingCs = 0, m_taaCs = 0;
    int m_downCs = 0, m_upCs = 0, m_measureCs = 0, m_skyPipe = 0, m_finalPipe = 0, m_finalWidePipe = 0, m_hdrPipe = 0;
};

} // namespace gcs

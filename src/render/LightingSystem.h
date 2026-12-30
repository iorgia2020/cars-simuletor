// Sun, moon, sky, shadows, reflected surroundings and lamps
#pragma once
#include "render/Device.h"
#include "render/FrameData.h"
#include "render/GraphicsPipeline.h"
#include <functional>
#include <vector>

namespace gcs {

struct Lamp { // must match loadLamp() in shaders/lighting.hlsli
    Vec3 position; // relative to the origin
    float range = 20;
    Vec3 colour; // candela / 1000
    float cone = -1;
    Vec3 direction{0, -1, 0};
    float softness = 0.2f;
};

struct SkyState {
    double latitude = 37.65, longitude = 24.02; // of the place
    int dayOfYear = 172;                        // 172 = 21 June
    float hour = 10.5f;                         // clock time in Greece
    float haze = 1.0f;                          // 1: clear Mediterranean air, 5: hazy
    Vec3 sunDir{0, 1, 0};                       // results
    Vec3 lightDir{0, 1, 0};
    Vec3 lightColour;
    float night = 0;
    void update(); // position of the sun and light on the ground
    Vec3 trueSunDir() const { return sunDir; }
};

class LightingSystem {
public:
    static constexpr int kCascades = 4, kCarMap = 4; // one more map shows only the car, a thousand times finer
    void init(Device& device, GraphicsPipeline& pipelines);
    void createTargets(uint32_t shadowSize, uint32_t cubeSize);
    void destroy();

    void fillConstants(FrameConstants& f, const SkyState& sky) const;
    // Shadow maps around the camera. The two large ones change so little that each of them is only drawn in every second frame;
    // mustDraw tells which ones have moved and need to be drawn now
    void placeCascades(FrameConstants& f, const Camera& camera, Vec3 cameraRelative, DVec3 origin, float reach, uint64_t frame, bool all);
    bool mustDraw(int c) const { return m_draw[c]; }
    bool seldom = false; // for films made without a graphics card: far shadows only every few frames
    void placeCarShadow(FrameConstants& f, Vec3 more);
    const Mat4& cascadeMatrix(int c) const { return m_cascade[c]; }
    Texture& shadowMap() { return m_shadow; }

    void makeNoise(); // once
    void updateSky(const FrameConstants& f);
    // One face of the surroundings per frame. draw(face, matrix) draws the landscape into the bound targets.
    void updateEnvironment(FrameConstants& f, DVec3 centre, DVec3 origin, D3D12_GPU_VIRTUAL_ADDRESS frameConstants,
                           const std::function<void(const ViewConstants&)>& draw, bool all);
    static constexpr int kMostLamps = 512, kLampSquares = 32;
    void setLamps(const std::vector<Lamp>& lamps, FrameConstants& f);
    uint32_t cubeSize() const { return m_cubeSize; }

private:
    void filterEnvironment();
    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    Texture m_transmittance, m_multiScatter, m_skyView, m_shadow;
    Texture m_cube, m_cubeDepth, m_environment, m_cloudShape, m_cloudDetail, m_cloudMap;
    Buffer m_irradiance, m_lamps;
    Mat4 m_cascade[kCascades + 1]; // from the origin-relative world to clip space
    bool m_draw[kCascades + 1] = {};
    DVec3 m_cascadeOrigin;
    Vec3 m_cascadeSun[kCascades];
    float m_cascadeRadius[kCascades] = {};
    int m_face = 0;
    uint32_t m_cubeSize = 256, m_cubeLevels = 0;
    float m_tableHaze = -1;
    int m_transmittanceCs = 0, m_multiScatterCs = 0, m_skyViewCs = 0, m_envSkyCs = 0, m_envFilterCs = 0, m_envDownCs = 0, m_irradianceCs = 0;
    int m_shapeCs = 0, m_detailCs = 0, m_mapCs = 0;
};

} // namespace gcs

// The constants every shader sees. Must match the constant buffers in shaders/common.hlsli.
#pragma once
#include "core/Math.h"
#include <cstdint>

namespace gcs {

struct FrameConstants {
    Mat4 viewProj, invViewProj, viewProjPlain, prevViewProj, view;
    Mat4 cascade[4];
    Vec4 cascadeSize, cascadeRange;
    Vec3 camera;
    float time = 0;
    Vec3 prevCamera;
    float deltaTime = 0;
    Vec3 sunDir;
    float sunSize = 0.00465f;
    Vec3 sunColour;
    float night = 0;
    Vec3 trueSunDir;
    float exposure = 1;
    Vec4 renderSize, outputSize;
    Vec2 jitter, prevJitter;
    Vec4 projection;
    Vec3 origin;
    float prevExposure = 1;
    Vec4 weather, wind, cloud, season;
    Vec4 carPos, carAxisX, carAxisY, carAxisZ;
    uint32_t texTransmittance = 0, texMultiScatter = 0, texSkyView = 0, texShadow = 0;
    uint32_t texEnvironment = 0, bufIrradiance = 0, texDepth = 0, texDepthPyramid = 0;
    uint32_t texAmbient = 0, texReflection = 0, texFog = 0, texPrevColour = 0;
    uint32_t texNoise = 0, texBlueNoise = 0, texCloudShape = 0, texCloudDetail = 0;
    uint32_t texCloud = 0, texSmudge = 0, debugView = 0, quality = 0;
    Vec4 head[2], headDir[2];
    uint32_t bufLights = 0, lightCount = 0, texAerial = 0;
    float envLevels = 6;
    Vec4 pyramid, skyMove, haze;
    Mat4 carShadow;
    Vec4 carShadowSize; // width of a texel, depth range, 1 when it is there
    Vec4 damage, dents[24];
    Vec4 room, roomAxis; // building around the camera: middle, half width; sine and cosine of its direction, half depth, share of the sky behind its front
    Vec4 stands[12]; // what stands on its floor: place; w: heading of a car, 100: a person, -100: nothing
    uint32_t texMirror = 0xFFFFFFFF;
    float mirrorX = 1, mirrorY = 1, mirrorPad = 0;
};
static_assert(sizeof(FrameConstants) == 1824, "must match cbuffer Frame");

struct ViewConstants {
    Mat4 viewProj, prevViewProj;
    Vec3 eye;
    float lodScale = 1; // size of a pixel: metres at one metre distance, in shadow pictures metres of a pixel
    uint32_t pass = 0, pad[3] = {};
};
static_assert(sizeof(ViewConstants) == 160, "must match cbuffer View");

struct Vertex { // the same for every model and for the map
    float position[3];
    int16_t normal[2]; // octahedral
    uint8_t colour[4];
    float uv0[2], uv1[2];
};
static_assert(sizeof(Vertex) == 36, "must match the input layout");

inline void packNormal(float x, float y, float z, int16_t* out) {
    float l = std::fabs(x) + std::fabs(y) + std::fabs(z);
    if (l < 1e-9f) {
        x = z = 0;
        y = l = 1;
    }
    x /= l;
    y /= l;
    if (z < 0) {
        float a = (1 - std::fabs(y)) * (x >= 0 ? 1.0f : -1.0f), b = (1 - std::fabs(x)) * (y >= 0 ? 1.0f : -1.0f);
        x = a;
        y = b;
    }
    out[0] = int16_t(std::lround(clamp(x, -1, 1) * 32767.0f));
    out[1] = int16_t(std::lround(clamp(y, -1, 1) * 32767.0f));
}

struct Camera {
    DVec3 position;
    Vec3 forward{0, 0, -1}, up{0, 1, 0};
    float fovY = radians(55.0f);
    float zNear = 0.1f;
};

struct Frustum { // six planes, or five for views without a far plane; a point p is inside when dot(n, p) + d >= 0
    Vec4 plane[5];
    // Planes of a projection matrix with reversed depth
    static Frustum from(const Mat4& m) {
        auto row = [&](int i) { return Vec4((&m.c[0].x)[i], (&m.c[1].x)[i], (&m.c[2].x)[i], (&m.c[3].x)[i]); };
        Vec4 x = row(0), y = row(1), z = row(2), w = row(3);
        Frustum f;
        Vec4 p[5] = {w + x, w - x, w + y, w - y, w - z};
        for (int i = 0; i < 5; i++) {
            float l = length(p[i].xyz());
            f.plane[i] = l > 1e-12f ? p[i] * (1.0f / l) : Vec4(0, 0, 0, 1);
        }
        return f;
    }
    bool sphere(Vec3 c, float r) const {
        for (const Vec4& p : plane)
            if (p.x * c.x + p.y * c.y + p.z * c.z + p.w < -r) return false;
        return true;
    }
    bool box(Vec3 lo, Vec3 hi) const {
        for (const Vec4& p : plane) {
            float d = p.x * (p.x > 0 ? hi.x : lo.x) + p.y * (p.y > 0 ? hi.y : lo.y) + p.z * (p.z > 0 ? hi.z : lo.z) + p.w;
            if (d < 0) return false;
        }
        return true;
    }
};

} // namespace gcs

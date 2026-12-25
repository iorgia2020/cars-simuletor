#include "physics/Ground.h"

namespace gcs {

const GroundProperties& properties(Ground g) {
    static const GroundProperties list[int(Ground::Count)] = {
        {1.00f, 0.24f, 0.000f, 0.0008f}, // asphalt
        {0.94f, 0.30f, 0.001f, 0.0022f}, // old asphalt
        {0.80f, 0.36f, 0.004f, 0.0045f}, // stones
        {0.64f, 0.18f, 0.018f, 0.0090f}, // dirt road
        {0.88f, 0.30f, 0.001f, 0.0015f}, // pavement
        {0.52f, 0.34f, 0.045f, 0.0130f}, // grass
        {0.56f, 0.30f, 0.050f, 0.0150f}, // soil
        {0.48f, 0.00f, 0.140f, 0.0110f}, // sand
        {0.96f, 0.26f, 0.000f, 0.0012f}, // concrete
        {0.30f, 0.00f, 0.300f, 0.0100f}, // shallow water
    };
    return list[std::min(int(g), int(Ground::Count) - 1)];
}

namespace {
float smoothNoise(double x, double z, float size, uint32_t seed) {
    double a = x / size, b = z / size, ia = std::floor(a), ib = std::floor(b);
    float u = float(a - ia), v = float(b - ib);
    uint32_t i = uint32_t(int64_t(ia)), j = uint32_t(int64_t(ib));
    auto value = [&](uint32_t p, uint32_t q) { return float(hash32((i + p) * 0x9E3779B1u ^ hash32((j + q) * 0x85EBCA77u + seed)) >> 8) * (2.0f / 16777216.0f) - 1; };
    u = u * u * u * (u * (u * 6 - 15) + 10);
    v = v * v * v * (v * (v * 6 - 15) + 10);
    return lerp(lerp(value(0, 0), value(1, 0), u), lerp(value(0, 1), value(1, 1), u), v);
}
} // namespace

float bumps(double x, double z) { return smoothNoise(x, z, 2.7f, 1) * 0.62f + smoothNoise(x, z, 0.93f, 2) * 0.28f + smoothNoise(x, z, 0.37f, 3) * 0.13f; }

WheelContact touch(const GroundSurface& surface, int wheel, DVec3 c, Vec3 forward, float R, float width) {
    Vec3 f = normalize(Vec3{forward.x, 0, forward.z}), r{-f.z, 0, f.x};
    double top = c.y + R * 0.8;
    GroundPoint middle;
    auto at = [&](float along, float side) { // height relative to the centre of the wheel
        GroundPoint p = surface.at(wheel, c.x + double(f.x * along + r.x * side), c.z + double(f.z * along + r.z * side), top);
        if (along == 0 && side == 0) middle = p;
        return std::max(float(p.height - c.y), -5.0f);
    };
    const float a = 0.11f, b = width * 0.5f - 0.05f;
    float y0 = at(0, 0), front = at(a, 0), back = at(-a, 0), right = at(0, b), left = at(0, -b);

    WheelContact out;
    out.ground = middle.ground;
    out.water = middle.water;
    // Smooth ground: a plane
    bool edgeAlong = std::fabs(front + back - 2 * y0) > 0.03f, edgeAcross = std::fabs(left + right - 2 * y0) > 0.03f;
    float slope = edgeAlong ? (std::fabs(front - y0) < std::fabs(y0 - back) ? front - y0 : y0 - back) / a : (front - back) / (2 * a);
    float lean = edgeAcross ? 0 : clamp((right - left) / (2 * b), -1.2f, 1.2f);
    slope = clamp(slope, -1.5f, 1.5f);
    out.normal = normalize(Vec3{0, 1, 0} - f * slope - r * lean);
    out.depth = R + y0 * out.normal.y;

    // Edges in front of the wheel and behind it
    for (float way : {1.0f, -1.0f}) {
        float low = 0;
        for (float s : {0.20f, 0.30f}) {
            float y = at(s * way, 0);
            if (y - (y0 + slope * s * way) > 0.035f) {
                float high = s;
                for (int i = 0; i < 6; i++) {
                    float m = (low + high) * 0.5f, ym = at(m * way, 0);
                    (ym - (y0 + slope * m * way) > 0.035f ? high : low) = m;
                }
                float ye = at((high + 0.012f) * way, 0), d = std::sqrt(high * high + ye * ye);
                if (R - d > out.depth && ye < 0) {
                    out.depth = R - d;
                    out.normal = normalize(f * (-way * high) + Vec3{0, -ye, 0});
                }
                break;
            }
            low = s;
        }
    }
    // Edges along the wheel: the shoulder of the tyre climbs them or is pushed to the side
    for (float way : {1.0f, -1.0f}) {
        float w = width * 0.5f, y = at(0, w * way);
        if (y - y0 < 0.035f) continue;
        float low = 0, high = w;
        for (int i = 0; i < 6; i++) {
            float m = (low + high) * 0.5f;
            (at(0, m * way) - y0 > 0.035f ? high : low) = m;
        }
        const float shoulder = 0.06f, drop = 0.14f;
        float u = saturate((high - (w - shoulder)) / shoulder), steep = 2 * drop * u / shoulder;
        Vec3 n = normalize(Vec3{0, 1, 0} - r * (way * steep));
        float depth = (R + y - drop * u * u) * n.y;
        if (depth > out.depth) {
            out.depth = depth;
            out.normal = n;
        }
    }
    out.depth += bumps(c.x, c.z) * properties(out.ground).rough;
    out.touches = out.depth > 0;
    out.point = c - out.normal * (R - std::max(out.depth, 0.0f));
    return out;
}

} // namespace gcs

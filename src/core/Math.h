// Vectors, matrices and quaternions.
// Right-handed, y up, metres. Matrices are stored by columns and used as M * v, exactly as the shaders do.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gcs {

constexpr float kPi = 3.14159265358979323846f;
constexpr double kPiD = 3.14159265358979323846;

inline float radians(float deg) { return deg * (kPi / 180.0f); }
inline float degrees(float rad) { return rad * (180.0f / kPi); }
inline float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clamp(v, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float a, float b, float x) {
    float t = saturate((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float sign(float v) { return v < 0.0f ? -1.0f : 1.0f; }
inline float sqr(float v) { return v * v; }
// Moves a towards b, half of the way every "halfLife" seconds, the same for every frame rate
inline float damp(float a, float b, float halfLife, float dt) { return b + (a - b) * std::exp2(-dt / std::max(halfLife, 1e-6f)); }
inline float approach(float a, float b, float step) { return a < b ? std::min(a + step, b) : std::max(a - step, b); }
inline float wrapAngle(float a) {
    a = std::fmod(a + kPi, 2.0f * kPi);
    return a < 0.0f ? a + kPi : a - kPi;
}

struct Vec2 {
    float x = 0, y = 0;
};
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }
inline float length(Vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }

struct Vec3 {
    float x = 0, y = 0, z = 0;
    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, Vec3 a) { return a * s; }
inline Vec3 operator*(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline Vec3 operator/(Vec3 a, float s) { return a * (1.0f / s); }
inline Vec3& operator+=(Vec3& a, Vec3 b) { return a = a + b; }
inline Vec3& operator-=(Vec3& a, Vec3 b) { return a = a - b; }
inline Vec3& operator*=(Vec3& a, float s) { return a = a * s; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalize(Vec3 a) {
    float l = length(a);
    return l > 1e-12f ? a * (1.0f / l) : Vec3{0, 1, 0};
}
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline Vec3 minv(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 maxv(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(Vec3 v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    Vec3 xyz() const { return {x, y, z}; }
};
inline Vec4 operator+(Vec4 a, Vec4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
inline Vec4 operator-(Vec4 a, Vec4 b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
inline Vec4 operator*(Vec4 a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }

// World positions: a float is only good to a few millimetres 20 km from the origin
struct DVec3 {
    double x = 0, y = 0, z = 0;
};
inline DVec3 operator+(DVec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline DVec3 operator+(DVec3 a, DVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline DVec3 operator-(DVec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(DVec3 a, DVec3 b) { return {float(a.x - b.x), float(a.y - b.y), float(a.z - b.z)}; }

struct Mat4 {
    Vec4 c[4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
};
inline Vec4 operator*(const Mat4& m, Vec4 v) { return m.c[0] * v.x + m.c[1] * v.y + m.c[2] * v.z + m.c[3] * v.w; }
inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int i = 0; i < 4; i++) r.c[i] = a * b.c[i];
    return r;
}
inline Vec3 transformPoint(const Mat4& m, Vec3 p) { return (m * Vec4(p, 1.0f)).xyz(); }
inline Vec3 transformDir(const Mat4& m, Vec3 d) { return (m * Vec4(d, 0.0f)).xyz(); }
inline Mat4 translation(Vec3 t) {
    Mat4 m;
    m.c[3] = Vec4(t, 1.0f);
    return m;
}
inline Mat4 scaling(Vec3 s) {
    Mat4 m;
    m.c[0].x = s.x;
    m.c[1].y = s.y;
    m.c[2].z = s.z;
    return m;
}
inline Mat4 rotation(Vec3 axis, float angle) {
    Vec3 a = normalize(axis);
    float c = std::cos(angle), s = std::sin(angle), k = 1.0f - c;
    Mat4 m;
    m.c[0] = {c + a.x * a.x * k, a.y * a.x * k + a.z * s, a.z * a.x * k - a.y * s, 0};
    m.c[1] = {a.x * a.y * k - a.z * s, c + a.y * a.y * k, a.z * a.y * k + a.x * s, 0};
    m.c[2] = {a.x * a.z * k + a.y * s, a.y * a.z * k - a.x * s, c + a.z * a.z * k, 0};
    return m;
}
inline Mat4 transpose(const Mat4& m) {
    Mat4 r;
    r.c[0] = {m.c[0].x, m.c[1].x, m.c[2].x, m.c[3].x};
    r.c[1] = {m.c[0].y, m.c[1].y, m.c[2].y, m.c[3].y};
    r.c[2] = {m.c[0].z, m.c[1].z, m.c[2].z, m.c[3].z};
    r.c[3] = {m.c[0].w, m.c[1].w, m.c[2].w, m.c[3].w};
    return r;
}
// Inverse of a rotation + translation (+ any scale)
inline Mat4 inverseAffine(const Mat4& m) {
    Vec3 a = m.c[0].xyz(), b = m.c[1].xyz(), c = m.c[2].xyz(), t = m.c[3].xyz();
    Vec3 r0 = cross(b, c), r1 = cross(c, a), r2 = cross(a, b);
    float d = 1.0f / dot(a, r0);
    r0 *= d;
    r1 *= d;
    r2 *= d;
    Mat4 r;
    r.c[0] = {r0.x, r1.x, r2.x, 0};
    r.c[1] = {r0.y, r1.y, r2.y, 0};
    r.c[2] = {r0.z, r1.z, r2.z, 0};
    r.c[3] = {-dot(r0, t), -dot(r1, t), -dot(r2, t), 1};
    return r;
}
Mat4 inverse(const Mat4& m);

// Camera looking along "forward"; view space looks down -z
inline Mat4 lookTo(Vec3 eye, Vec3 forward, Vec3 up) {
    Vec3 z = normalize(-forward), x = normalize(cross(up, z)), y = cross(z, x);
    Mat4 m;
    m.c[0] = {x.x, y.x, z.x, 0};
    m.c[1] = {x.y, y.y, z.y, 0};
    m.c[2] = {x.z, y.z, z.z, 0};
    m.c[3] = {-dot(x, eye), -dot(y, eye), -dot(z, eye), 1};
    return m;
}
// Reversed depth without a far plane: 1 at the near plane, 0 at infinity
inline Mat4 perspectiveReversedInfinite(float fovY, float aspect, float zNear) {
    float f = 1.0f / std::tan(fovY * 0.5f);
    Mat4 m;
    m.c[0] = {f / aspect, 0, 0, 0};
    m.c[1] = {0, f, 0, 0};
    m.c[2] = {0, 0, 0, -1};
    m.c[3] = {0, 0, zNear, 0};
    return m;
}
inline Mat4 orthographic(float halfW, float halfH, float zNear, float zFar) { // reversed: 1 at zNear, 0 at zFar
    Mat4 m;
    m.c[0] = {1.0f / halfW, 0, 0, 0};
    m.c[1] = {0, 1.0f / halfH, 0, 0};
    m.c[2] = {0, 0, 1.0f / (zFar - zNear), 0};
    m.c[3] = {0, 0, zFar / (zFar - zNear), 1};
    return m;
}

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};
inline Quat operator*(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat normalize(Quat q) {
    float l = 1.0f / std::sqrt(std::max(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w, 1e-20f));
    return {q.x * l, q.y * l, q.z * l, q.w * l};
}
inline Vec3 rotate(Quat q, Vec3 v) {
    Vec3 u{q.x, q.y, q.z}, t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}
inline Quat axisAngle(Vec3 axis, float angle) {
    Vec3 a = normalize(axis) * std::sin(angle * 0.5f);
    return {a.x, a.y, a.z, std::cos(angle * 0.5f)};
}
inline Quat fromAxes(Vec3 x, Vec3 y, Vec3 z) { // rotation that turns the axes into these three
    float t = x.x + y.y + z.z;
    if (t > 0) {
        float s = std::sqrt(t + 1) * 2;
        return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s * 0.25f};
    }
    if (x.x > y.y && x.x > z.z) {
        float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        return {s * 0.25f, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    }
    if (y.y > z.z) {
        float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        return {(y.x + x.y) / s, s * 0.25f, (z.y + y.z) / s, (z.x - x.z) / s};
    }
    float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return {(z.x + x.z) / s, (z.y + y.z) / s, s * 0.25f, (x.y - y.x) / s};
}
inline Quat nlerp(Quat a, Quat b, float t) {
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, s = d < 0 ? -t : t, k = 1.0f - t;
    return normalize(Quat{a.x * k + b.x * s, a.y * k + b.y * s, a.z * k + b.z * s, a.w * k + b.w * s});
}
inline Mat4 toMatrix(Quat q, Vec3 t = {}) {
    Mat4 m;
    m.c[0] = Vec4(rotate(q, {1, 0, 0}), 0);
    m.c[1] = Vec4(rotate(q, {0, 1, 0}), 0);
    m.c[2] = Vec4(rotate(q, {0, 0, 1}), 0);
    m.c[3] = Vec4(t, 1);
    return m;
}

inline uint32_t hash32(uint32_t a) {
    a ^= a >> 16;
    a *= 0x7feb352dU;
    a ^= a >> 15;
    a *= 0x846ca68bU;
    return a ^ (a >> 16);
}
struct Random {
    uint32_t state = 1;
    uint32_t next() { return hash32(state += 0x9E3779B9U); }
    float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

} // namespace gcs

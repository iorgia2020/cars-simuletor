#include "physics/Tyre.h"

namespace gcs {

namespace {
float curve(float x, float shape, float bend) { return std::sin(shape * std::atan(x - bend * (x - std::atan(x)))); }
// Position of the peak of the curve above, by a few steps of Newton
float peakOf(float shape, float bend) {
    float wanted = std::tan(kPi * 0.5f / shape), x = wanted;
    for (int i = 0; i < 8; i++) {
        float f = x - bend * (x - std::atan(x)) - wanted, g = 1 - bend * (1 - 1 / (1 + x * x));
        x = std::max(x - f / g, 0.1f);
    }
    return x;
}
} // namespace

TyreForces Tyre::update(const TyreData& d, float along, float across, float tread, float load, float ground, float camber, float dt) {
    TyreForces out;
    if (load <= 1) {
        m_x = damp(m_x, 0, 0.01f, dt);
        m_y = damp(m_y, 0, 0.01f, dt);
        return out;
    }
    float share = load / d.load, sensitivity = clamp(1 - d.loadSensitivity * (share - 1), 0.55f, 1.10f);
    float gripX = d.gripX * sensitivity * ground, gripY = d.gripY * sensitivity * ground;
    // The cornering stiffness grows slower than the load
    float stiffY = d.stiffnessY * std::sin(2 * std::atan(share / 2.2f)) / (0.7534f * share), stiffX = d.stiffnessX * (1 - 0.06f * (share - 1));
    // Loose or wet ground is softer than asphalt, but not as much as it has less grip
    float soft = std::pow(std::max(ground, 0.05f), 0.35f);
    float bx = stiffX * soft / (d.shapeX * gripX), by = stiffY * soft / (d.shapeY * gripY);
    static thread_local float cacheX[3] = {0, 0, 0}, cacheY[3] = {0, 0, 0};
    if (cacheX[0] != d.shapeX || cacheX[1] != d.curveX) cacheX[0] = d.shapeX, cacheX[1] = d.curveX, cacheX[2] = peakOf(d.shapeX, d.curveX);
    if (cacheY[0] != d.shapeY || cacheY[1] != d.curveY) cacheY[0] = d.shapeY, cacheY[1] = d.curveY, cacheY[2] = peakOf(d.shapeY, d.curveY);
    float peakX = cacheX[2], peakY = cacheY[2];

    // The carcass is a spring between rim and road. Rolling renews the contact patch, which lets the spring relax.
    float slideX = along - tread, speed = std::fabs(along), rx = d.relaxationX, ry = d.relaxationY;
    float keepX = std::exp(-speed * dt / rx), keepY = std::exp(-speed * dt / ry);
    float gainX = speed * dt / rx > 1e-3f ? (1 - keepX) * rx / speed : dt, gainY = speed * dt / ry > 1e-3f ? (1 - keepY) * ry / speed : dt;
    m_x = m_x * keepX - slideX * gainX;
    m_y = m_y * keepY - across * gainY;
    // More than sliding is not possible: the patch slips over the road instead of winding up the tyre
    float steadyX = -slideX / std::max(speed, 0.3f), steadyY = -across / std::max(speed, 0.3f);
    float steady = std::sqrt(sqr(steadyX * bx / peakX) + sqr(steadyY * by / peakY)), limit = std::max(1.35f, steady);
    float wound = std::sqrt(sqr(m_x / rx * bx / peakX) + sqr(m_y / ry * by / peakY));
    if (wound > limit) {
        m_x *= limit / wound;
        m_y *= limit / wound;
    }
    // At walking pace the spring would swing for ever without damping
    float slow = 1 - smoothstep(0.5f, 4.0f, speed), calm = slow * 0.0125f;
    float kx = m_x / rx - calm * slideX, ky = m_y / ry - calm * across * 1.6f;
    out.slipX = kx;
    out.slipY = ky;

    float lean = -camber * d.camberGrip / stiffY; // a leaning wheel pulls to the side it leans to
    float sx = bx * kx, sy = by * (ky - lean), s = std::sqrt(sx * sx + sy * sy) + 1e-6f;
    float cx = sx * sx / (s * s), cy = 1 - cx;
    float shape = d.shapeX * cx + d.shapeY * cy, bend = d.curveX * cx + d.curveY * cy, grip = gripX * cx + gripY * cy;
    float force = load * grip * curve(s, shape, bend);
    out.x = force * sx / s;
    out.y = force * sy / s;
    out.use = std::sqrt(sqr(sx / peakX) + sqr(sy / peakY));
    out.grip = load * grip;
    // Behind the middle of the contact patch the force is larger: this turns the wheel back. It is gone when the tyre slides.
    float trail = d.trail * std::sqrt(share) * std::exp(-1.25f * out.use * out.use);
    out.aligning = out.y * trail;
    return out;
}

} // namespace gcs

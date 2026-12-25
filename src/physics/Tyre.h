// Forces of one tyre on the road: magic formula for the friction, springy carcass for the time behaviour
#pragma once
#include "core/Math.h"

namespace gcs {

struct TyreData {
    float radius = 0.34f, width = 0.28f, rim = 0.25f;
    float spring = 290000, damping = 420; // vertical
    float load = 4500;                    // the values below hold for this load
    float gripX = 1.15f, gripY = 1.1f, loadSensitivity = 0.1f;
    float stiffnessX = 27, stiffnessY = 21;
    float shapeX = 1.46f, shapeY = 1.36f, curveX = -0.1f, curveY = -0.55f;
    float relaxationX = 0.22f, relaxationY = 0.46f;
    float camberGrip = 0.9f, trail = 0.034f, rolling = 0.0105f;
};

struct TyreForces {
    float x = 0, y = 0;     // along the wheel (forwards), to the right
    float aligning = 0;     // Nm, positive turns the wheel to the left (seen from above: against a slide to the left)
    float slipX = 0, slipY = 0; // slip and tangent of the slip angle that the rubber feels now
    float use = 0;          // slip as a share of the slip with the largest grip: 1 at the peak, more when it slides
    float grip = 0;         // largest possible force for this load, N
};

class Tyre {
public:
    void reset() { m_x = m_y = 0; }
    // speed along and across the wheel over the ground, speed of the tread (angular speed x rolling radius), load in N,
    // friction of the ground compared with dry asphalt, camber (positive leans to the right), time step
    TyreForces update(const TyreData& d, float along, float across, float tread, float load, float ground, float camber, float dt);

private:
    float m_x = 0, m_y = 0; // how far the contact patch is pulled away from the rim, m
};

} // namespace gcs

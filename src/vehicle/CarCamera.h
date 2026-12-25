// The views of the player's car: two from behind, the eyes of the driver, the bonnet
#pragma once
#include "render/FrameData.h"
#include "vehicle/CarRenderer.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

enum class CameraView { Near, Far, Inside, Bonnet, Count };

struct CarSeat { // where the cameras of a car are; the numbers of the M4
    Vec3 eye{-0.36f, 1.13f, 0.36f}, bonnet{0, 1.13f, -0.55f};
    float longer = 0, higher = 0; // than the M4, m
};

class CarCamera {
public:
    CameraView view = CameraView::Near;
    float insideFov = 60;  // degrees, vertical
    float headMovement = 1; // 0: the head of the driver is fixed to the car
    void next() { view = CameraView((int(view) + 1) % int(CameraView::Count)), m_cut = true; }
    void cut() { m_cut = true; } // the car was moved: no smoothing from the old place
    // turn: -1..1 from the stick, drag: radians from the mouse. True when the picture jumps
    bool update(Camera& out, const VehicleSystem& car, const CarSeat& seat, const WorldManager& map, Vec2 turn, Vec2 drag, bool back, float dt);
    bool inside() const { return view == CameraView::Inside && !m_back; }

private:
    bool m_cut = true, m_back = false;
    float m_yaw = 0, m_slope = 0, m_pull = 0, m_distance = 5, m_lift = 0;
    Vec2 m_turn, m_drag;
    float m_dragTime = 0, m_lookIn = 0;
    Vec3 m_head, m_headSpeed;
    Quat m_steady;
};

} // namespace gcs

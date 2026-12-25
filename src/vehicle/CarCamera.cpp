#include "vehicle/CarCamera.h"

namespace gcs {

namespace {
Vec3 direction(float yaw, float pitch) { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
} // namespace

bool CarCamera::update(Camera& out, const VehicleSystem& car, const CarSeat& seat, const WorldManager& map, Vec2 turn, Vec2 drag, bool back, float dt) {
    const CarPose& pose = car.pose();
    const VehiclePhysics& p = car.physics();
    bool jump = m_cut || back != m_back;
    m_back = back;
    m_cut = false;

    // Looking around: the stick turns as long as it is held, the mouse until the car drives on
    m_turn.x = damp(m_turn.x, turn.x, 0.06f, dt);
    m_turn.y = damp(m_turn.y, turn.y, 0.06f, dt);
    if (std::fabs(drag.x) + std::fabs(drag.y) > 0) m_dragTime = 1.6f;
    m_drag.x = wrapAngle(m_drag.x + drag.x);
    m_drag.y = clamp(m_drag.y + drag.y, -0.6f, 0.9f);
    m_dragTime -= dt;
    if (m_dragTime < 0 && std::fabs(p.speed()) > 2) {
        m_drag.x = damp(m_drag.x, 0, 0.25f, dt);
        m_drag.y = damp(m_drag.y, 0, 0.25f, dt);
    }

    Vec3 f = rotate(pose.rotation, {0, 0, -1}), up = rotate(pose.rotation, {0, 1, 0});
    float heading = std::atan2(f.x, -f.z), slope = std::asin(clamp(f.y, -1, 1)), speed = p.speed(), fast = std::fabs(speed);
    Vec3 a = p.acceleration();

    if (view == CameraView::Inside && !back) {
        // The head is held by muscles: it follows the car with a little delay
        Vec3 wanted = Vec3{-a.x * 0.0022f, -a.y * 0.0016f, -a.z * 0.0026f} * headMovement;
        wanted = {clamp(wanted.x, -0.035f, 0.035f), clamp(wanted.y, -0.03f, 0.03f), clamp(wanted.z, -0.045f, 0.045f)};
        if (jump) {
            m_head = wanted;
            m_headSpeed = {};
            m_steady = pose.rotation;
        }
        const float w = 13.0f, h = std::min(dt, 0.05f) / 4;
        for (int i = 0; i < 4; i++) {
            m_headSpeed += ((wanted - m_head) * (w * w) - m_headSpeed * (2 * w * 0.85f)) * h;
            m_head += m_headSpeed * h;
        }
        // The eyes keep the horizon steadier than the car does, but turn with the car
        float t = 1 - std::exp2(-dt / 0.10f);
        m_steady = nlerp(m_steady, pose.rotation, t);
        Vec3 sf = rotate(m_steady, {0, 0, -1}), su = rotate(m_steady, {0, 1, 0});
        float steadySlope = std::asin(clamp(sf.y, -1, 1)), pitch = lerp(slope, steadySlope, 0.6f * headMovement);
        Vec3 roof = normalize(lerp(up, su, 0.5f * headMovement));
        m_lookIn = damp(m_lookIn, clamp(p.yawRate() * 0.22f, -0.22f, 0.22f) * headMovement * smoothstep(2, 8, fast), 0.18f, dt);
        float yaw = heading + m_lookIn + m_turn.x * 2.3f + m_drag.x, tilt = pitch - 0.055f + m_turn.y * 0.6f - m_drag.y;
        // Looking to the side the driver also leans a little
        float side = clamp(m_turn.x * 2.3f + m_drag.x, -2.4f, 2.4f);
        Vec3 eye = seat.eye + m_head + Vec3{side * 0.035f, 0, -std::fabs(side) * 0.03f};
        out.position = pose.position + rotate(pose.rotation, eye);
        out.forward = direction(yaw, clamp(tilt, -1.4f, 1.4f));
        out.up = roof;
        out.fovY = radians(insideFov);
        out.zNear = 0.04f;
        return jump;
    }
    if (view == CameraView::Bonnet && !back) {
        out.position = pose.position + rotate(pose.rotation, seat.bonnet);
        float yaw = heading + m_turn.x * 1.5f + m_drag.x;
        out.forward = direction(yaw, slope - 0.07f + m_turn.y * 0.4f);
        out.up = up;
        out.fovY = radians(56);
        out.zNear = 0.10f;
        return jump;
    }

    // From behind
    bool far = view == CameraView::Far;
    float drift = std::atan2(p.sideSpeed(), std::max(fast, 6.0f)) * smoothstep(5, 14, speed);
    float wantedYaw = heading + drift * 0.65f + (back ? kPi : 0);
    float length = (far ? 7.6f : 5.5f) + seat.longer, height = (far ? 1.95f : 1.36f) + seat.higher;
    if (jump) {
        m_yaw = wantedYaw;
        m_slope = slope;
        m_pull = 0;
        m_distance = length;
        m_lift = 0;
    }
    m_yaw = wrapAngle(m_yaw + wrapAngle(wantedYaw - m_yaw) * (1 - std::exp2(-dt / 0.085f)));
    m_slope = damp(m_slope, slope, 0.22f, dt);
    m_pull = damp(m_pull, clamp(-a.z, -11, 11), 0.16f, dt);
    float yaw = m_yaw + m_turn.x * 2.6f + m_drag.x, tilt = (back ? -m_slope : m_slope) * 0.85f - radians(far ? 9.0f : 7.0f) - m_turn.y * 0.45f - m_drag.y;
    tilt = clamp(tilt, -1.35f, 0.35f);
    Vec3 d = direction(yaw, tilt), right{std::cos(yaw), 0, std::sin(yaw)};
    DVec3 target = pose.position + Vec3{0, height, 0};
    float wantedDistance = length + m_pull * 0.045f + smoothstep(15, 70, fast) * 0.5f;
    // Nothing may stand between the car and the camera
    GroundHit wall = car.world().ray(target, -d * (wantedDistance + 0.35f), true);
    float room = wall.hit ? std::max(wall.distance - 0.35f, 1.2f) : wantedDistance;
    m_distance = room < m_distance ? room : damp(m_distance, room, 0.18f, dt);
    DVec3 place = target - d * m_distance;
    double ground = map.surface(place.x, place.z).height + 0.35;
    float lift = std::max(float(ground - place.y), 0.0f);
    m_lift = lift > m_lift ? lift : damp(m_lift, lift, 0.25f, dt);
    place.y += double(m_lift);
    out.position = place;
    out.forward = normalize((target + d * 6.0f) - place);
    out.up = {0, 1, 0};
    (void)right;
    out.fovY = radians((far ? 44.0f : 47.0f) + 8.0f * smoothstep(10, 72, fast));
    out.zNear = 0.15f;
    return jump;
}

} // namespace gcs

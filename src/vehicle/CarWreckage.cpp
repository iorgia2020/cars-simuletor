#include "vehicle/CarWreckage.h"

namespace gcs {

void CarWreckage::add(CarPiece piece, Vec3 middle, Vec3 half, DVec3 car, Quat rotation, Vec3 velocity, Vec3 spin) {
    std::erase_if(m_parts, [&](const LoosePart& p) { return p.piece == piece; });
    LoosePart p;
    p.piece = piece;
    p.middle = middle, p.half = half;
    p.position = p.before = car + rotate(rotation, middle);
    p.rotation = p.turnedBefore = rotation;
    p.velocity = velocity, p.spin = spin;
    m_parts.push_back(p);
}

void CarWreckage::update(const PhysicsWorld& world, float dt) {
    dt = std::min(dt, 0.1f);
    for (LoosePart& p : m_parts) {
        p.before = p.position, p.turnedBefore = p.rotation;
        if (p.still > 0.6f) continue;
        const int steps = std::max(int(std::ceil(dt / 0.006f)), 1);
        const float h = dt / float(steps);
        // The ground is a plane below the part for this picture
        const GroundHit g = world.ray(p.position + Vec3{0, 0.9f, 0}, {0, -6, 0});
        const float ground = g.hit ? float(p.position.y) + 0.9f - g.distance : -1e6f;
        const Vec3 n = g.normal;
        const DVec3 foot{p.position.x, double(ground), p.position.z};
        const float reach = length(p.half) * 0.62f; // radius of gyration, about
        for (int s = 0; s < steps; s++) {
            p.velocity.y -= 9.81f * h;
            p.velocity = p.velocity * (1 - 0.12f * h);
            for (int c = 0; c < 8 && g.hit; c++) {
                const Vec3 arm = rotate(p.rotation, {c & 1 ? p.half.x : -p.half.x, c & 2 ? p.half.y : -p.half.y, c & 4 ? p.half.z : -p.half.z});
                const float deep = -dot((p.position - foot) + arm, n);
                if (deep < 0) continue;
                const Vec3 v = p.velocity + cross(p.spin, arm);
                const float down = -dot(v, n), k = 1 / (1 + dot(cross(arm, n), cross(arm, n)) / (reach * reach));
                float push = 0;
                if (down > 0) push = down * (down > 1 ? 1.22f : 1.0f) * k; // plastic hardly bounces
                Vec3 slide = v + n * down;
                const float fast = length(slide);
                Vec3 rub = fast > 1e-3f ? slide * (-std::min(0.45f * push, fast * 0.4f) / fast) : Vec3{};
                const Vec3 change = n * push + rub;
                p.velocity = p.velocity + change;
                p.spin = p.spin + cross(arm, change) * (1 / (reach * reach));
                p.position = p.position + n * (deep * 0.25f);
            }
            const float turn = length(p.spin);
            if (turn > 25) p.spin = p.spin * (25 / turn);
            if (turn > 1e-4f) p.rotation = normalize(axisAngle(p.spin * (1 / turn), std::min(turn, 25.0f) * h) * p.rotation);
            p.spin = p.spin * (1 - 0.8f * h);
            p.position = p.position + p.velocity * h;
        }
        p.still = length(p.velocity) < 0.25f && length(p.spin) < 0.4f ? p.still + dt : 0;
    }
}

} // namespace gcs

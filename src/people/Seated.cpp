#include "people/Seated.h"

namespace gcs {

namespace {
void onSeat(const PeopleData& data, int person, Vec3 eye, const Driving& d, float time, float lean, Pose& p) { // eye: where the eyes are
    const int head = data.bone("Bip01 Head"), spine = data.bone("Bip01 Spine1");
    data.sample(data.move("sit"), time * 0.6f, p);
    p.root = {};
    Placed q;
    data.place(person, p, q);
    const Quat level = q.turn[head];
    p.turn[0] = axisAngle({1, 0, 0}, lean) * p.turn[0]; // leans on the back of the seat
    if (d.sway != 0 || d.nod != 0) {
        data.place(person, p, q);
        data.turnTo(person, p, spine, axisAngle({0, 0, 1}, d.sway) * axisAngle({1, 0, 0}, d.nod) * q.turn[spine], 1);
    }
    data.turnTo(person, p, head, axisAngle({0, 0, 1}, -d.sway * 0.6f) * level, 0.9f);
    data.place(person, p, q);
    p.root = eye - (q.at[head] + rotate(q.turn[head], {0.111f, 0.07f, 0})) + Vec3{0, -0.01f, 0.02f} + Vec3{-d.sway * 0.45f, 0, -d.nod * 0.4f};
}
} // namespace

void sitAtWheel(const PeopleData& data, int person, const CarPlaces& c, const Driving& d, float time, Pose& p) {
    onSeat(data, person, c.eye, d, time, 0.36f, p);
    // Feet: the right one between brake and accelerator, the left one rests
    const Vec3 right = c.eye + c.foot + Vec3{-0.085f * d.brake, -0.02f * d.gas, -0.045f * std::max(d.gas, d.brake)}, left = c.eye + Vec3{-0.175f, c.foot.y + 0.005f, c.foot.z + 0.005f};
    data.reach(person, p, Limb::RightLeg, right, {0.10f, 1, -0.45f}, 1);
    data.reach(person, p, Limb::LeftLeg, left, {-0.16f, 1, -0.45f}, 1);
    // Hands on the steering wheel at a quarter to three, taking it again where the arms end
    for (bool left_ : {true, false}) {
        float loose = 0;
        const float angle = handPlace(left_, d.steering, loose);
        data.hold(person, p, left_, c.rim, angle, loose);
    }
}

void sitBeside(const PeopleData& data, int person, Vec3 eye, const Driving& d, float time, Pose& p) {
    onSeat(data, person, eye, d, time, 0.30f, p);
    data.reach(person, p, Limb::RightLeg, eye + Vec3{0.12f, -0.72f, -0.60f}, {0.10f, 1, -0.45f}, 1);
    data.reach(person, p, Limb::LeftLeg, eye + Vec3{-0.12f, -0.72f, -0.60f}, {-0.10f, 1, -0.45f}, 1);
    const float rest = 0.012f * std::sin(time * 0.7f);
    data.reach(person, p, Limb::RightArm, eye + Vec3{0.10f, -0.585f + rest, -0.33f}, {0.9f, -0.5f, 0.6f}, 1);
    data.reach(person, p, Limb::LeftArm, eye + Vec3{-0.10f, -0.585f - rest, -0.31f}, {-0.9f, -0.5f, 0.6f}, 1);
    data.curl(p, true, 0.35f), data.curl(p, false, 0.35f);
}

} // namespace gcs

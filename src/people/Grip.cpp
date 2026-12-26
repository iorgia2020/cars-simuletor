// Hands that really hold a steering wheel. Every finger bends joint by joint until it touches the rim, so the same code fits
// thick and thin wheels and all people
#include "people/People.h"

namespace gcs {

namespace {
Quat shortest(Vec3 a, Vec3 b) {
    a = normalize(a), b = normalize(b);
    const Vec3 c = cross(a, b);
    return normalize(Quat{c.x, c.y, c.z, std::max(1 + dot(a, b), 1e-4f)});
}
struct Ring {
    Vec3 centre, axis;
    float radius;
    float distance(Vec3 p) const { // to the middle line of the rim
        const Vec3 d = p - centre;
        const float up = dot(d, axis), out = length(d - axis * up);
        return std::sqrt(up * up + (out - radius) * (out - radius));
    }
};
} // namespace

float handPlace(bool left, float steering, float& loose) {
    constexpr float up = 0.60f, down = 1.05f, back = 0.40f, on = 1.30f; // radians: first change of the hand that goes up, of the one that goes down; way of the wheel during a change, between two changes
    const float turn = std::fabs(steering);
    const bool rises = left == (steering > 0);
    const float first = rises ? up : down;
    float with = turn; // how far the hand has gone with the rim
    loose = 0;
    if (turn > first) {
        const float t = std::fmod(turn - first, back + on);
        if (t < back) {
            const float k = smoothstep(0, 1, t / back);
            with = first - on * k;
            loose = std::sin(kPi * t / back);
        } else {
            with = first - on + (t - back);
        }
    }
    const float angle = (rises ? with : -with);
    return left ? kPi - 0.10f - angle : 0.10f + angle;
}

void PeopleData::hold(int person, Pose& p, bool left, const Rim& rim, float angle, float loose) const {
    const Person& who = m_people[size_t(person)];
    const std::string side = left ? "Bip01 L " : "Bip01 R ";
    const Vec3 a = normalize(rim.axis), r = normalize(Vec3{1, 0, 0} - a * a.x), u = cross(a, r);
    const Vec3 out = r * std::cos(angle) + u * std::sin(angle);
    const Vec3 along = (u * std::cos(angle) - r * std::sin(angle)) * (left ? -1.0f : 1.0f); // up the rim at a quarter to three
    const Vec3 place = rim.centre + out * rim.radius;
    const Ring ring{rim.centre, a, rim.radius};

    // The hand comes from behind and outside; the rim lies across the palm, below the roots of the fingers
    const Vec3 x = normalize(a * -0.84f + out * 0.40f + along * 0.30f), inwards = out * -0.84f - a * 0.42f, palm = normalize(inwards - x * dot(inwards, x));
    const Quat turn = fromAxes(x, palm, cross(x, palm));
    const float across = 0.071f, thick = 0.0125f; // from the wrist to the rim; from the bones to the skin of the palm
    const Vec3 wrist = place - x * across - palm * (rim.tube + thick + 0.030f * loose) + a * (0.022f * loose);
    const float to = left ? -1.0f : 1.0f;
    reach(person, p, left ? Limb::LeftArm : Limb::RightArm, wrist, Vec3{to * 0.55f, -1, 0.35f}, 1);
    turnTo(person, p, bone((side + "Hand").c_str()), turn, 1);

    Placed q;
    PeopleData::place(person, p, q);
    const int hand = bone((side + "Hand").c_str());
    const Vec3 handAt = q.at[hand];
    const Quat handTurn = q.turn[hand];

    // Fingers: joint by joint
    static const float skin[4][3] = {{0.0098f, 0.0088f, 0.0078f}, {0.0100f, 0.0090f, 0.0080f}, {0.0096f, 0.0086f, 0.0076f}, {0.0088f, 0.0078f, 0.0070f}};
    static const float most[3] = {1.45f, 1.75f, 1.15f};
    for (int f = 1; f <= 4; f++) {
        Vec3 at = handAt;
        Quat before = handTurn;
        for (int k = 0; k < 3; k++) {
            const std::string name = side + "Finger" + std::to_string(f);
            const int joint = bone((name + (k ? std::to_string(k) : "")).c_str()), next = bone((name + std::to_string(std::min(k + 1, 2))).c_str());
            const float size = who.rest[next].x * (k < 2 ? 1.0f : 0.86f); // the last one has no bone behind it
            const Quat straight = k ? Quat{} : axisAngle({0, 1, 0}, (float(f) - 2.2f) * 0.045f * (left ? -1.0f : 1.0f)); // a little spread
            at = at + rotate(before, who.rest[joint]);
            float best = 0;
            for (float t = 0; t <= most[k]; t += 0.035f) {
                const Vec3 way = rotate(before * straight * axisAngle({0, 0, 1}, t), {1, 0, 0});
                float near = 1;
                for (float w : {0.45f, 0.75f, 1.0f}) near = std::min(near, ring.distance(at + way * (size * w)) - rim.tube - skin[f - 1][k]);
                if (near < 0 && t > 0.05f) break;
                best = t;
            }
            p.turn[joint] = straight * axisAngle({0, 0, 1}, lerp(best, best * 0.45f, loose));
            before = before * p.turn[joint];
        }
    }
    // The thumb lies over the rim on the side of the driver and points up and inwards
    const Vec3 ways[3] = {normalize(along * 0.62f + a * 0.10f + out * -0.70f), normalize(along * 0.86f + a * -0.05f + out * -0.42f), normalize(along * 0.90f + a * -0.30f + out * -0.20f)};
    Vec3 at = handAt;
    Quat before = handTurn;
    for (int k = 0; k < 3; k++) {
        const std::string name = side + "Finger0";
        const int joint = bone((name + (k ? std::to_string(k) : "")).c_str()), next = bone((name + std::to_string(std::min(k + 1, 2))).c_str());
        const float size = who.rest[next].x * (k < 2 ? 1.0f : 0.95f);
        at = at + rotate(before, who.rest[joint]);
        Vec3 way = ways[k];
        const float touch = rim.tube + (k == 0 ? 0.0135f : (k == 1 ? 0.0105f : 0.0088f));
        for (int i = 0; i < 24 && ring.distance(at + way * size) < touch; i++) way = normalize(way + a * 0.08f); // not through the rim,
        for (int i = 0; i < 22; i++) {                                                                          // but down onto it
            const Vec3 lower = normalize(way - a * 0.06f);
            if (float(i) > 22 * (1 - loose) || std::min(ring.distance(at + lower * size), ring.distance(at + lower * (size * 0.6f))) < touch) break;
            way = lower;
        }
        const Quat now = before * (k ? Quat{} : p.turn[joint]), world = shortest(rotate(now, {1, 0, 0}), way) * now;
        p.turn[joint] = conjugate(before) * world;
        before = world;
    }
}

} // namespace gcs

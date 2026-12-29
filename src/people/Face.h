// The face of a person: jaw, lips, eyelids, eyes and brows move by themselves. Speech gives the mouth, the rest lives on its own
#pragma once
#include "core/Math.h"

namespace gcs {

// must match PARTS in tools/build_people.py
enum class FacePart { Jaw, BottomLip, UpperLip, CornerLeft, CornerRight, LidLeft, LidRight, LidsBelow, EyeLeft, EyeRight, Brows, Count };
constexpr int kFaceParts = int(FacePart::Count);

struct Face { // 0: at rest
    float jaw = 0;              // 0 closed .. 1 wide open
    float wide = 0;             // the mouth: -1 round .. 1 broad
    float smile = 0;            // corners up, -1 .. 1
    float shut[2] = {};         // eyelids left, right, 0 .. 1
    float gazeX = 0, gazeY = 0; // radians to the right (of the person), up
    float brows = 0;            // -1 down .. 1 up
};
// How the corners of every part move, in the pose of the model (feet at 0, looks along -z). pivot: of the parts
void moveFace(const Face& f, const Vec3 (&pivot)[kFaceParts], Mat4 (&out)[kFaceParts]);

class LivingFace { // of one person
public:
    explicit LivingFace(uint32_t seed = 1) : m_random{seed * 2654435761u + 7} {}
    // open, wide: of the voice now, 0 .. 1 and -1 .. 1; look: where to, in the space of the head (radians right, up); mood -1 angry .. 1 glad
    void update(float dt, bool speaks, float open, float wide, Vec2 look, float mood);
    const Face& face() const { return m_face; }
    float nod() const { return m_nod; }   // radians, of the head while speaking
    float tilt() const { return m_tilt; }
    float turn() const { return m_turn; }

private:
    Random m_random;
    Face m_face;
    float m_blink = -1, m_wait = 1.5f, m_dart = 0, m_dartX = 0, m_dartY = 0, m_time = 0;
    float m_nod = 0, m_tilt = 0, m_turn = 0, m_nodTo = 0, m_tiltTo = 0, m_turnTo = 0, m_nodWait = 0;
};

} // namespace gcs

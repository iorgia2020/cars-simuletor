#include "people/Face.h"

namespace gcs {

void moveFace(const Face& f, const Vec3 (&pivot)[kFaceParts], Mat4 (&out)[kFaceParts]) {
    auto about = [](Vec3 p, const Mat4& turn, Vec3 shift = {}) { return translation(p + shift) * turn * translation(p * -1.0f); };
    auto at = [&](FacePart p) { return pivot[size_t(p)]; };
    auto set = [&](FacePart p, const Mat4& m) { out[size_t(p)] = m; };
    const float open = clamp(f.jaw, 0, 1.2f), round = std::max(-f.wide, 0.0f), wide = std::max(f.wide, 0.0f);
    // The jaw turns about the joint before the ears; the lower lip goes with it
    const Vec3 joint = at(FacePart::Jaw) + Vec3{0, 0.012f, 0.012f};
    const Mat4 jaw = about(joint, rotation({1, 0, 0}, -open * 0.21f)); // down and back
    set(FacePart::Jaw, jaw);
    set(FacePart::BottomLip, jaw * translation({0, -0.0010f * open + 0.0012f * round, -0.0022f * round}));
    set(FacePart::UpperLip, translation({0, 0.0016f * open + 0.0008f * wide, -0.0026f * round}));
    for (int k = 0; k < 2; k++) {
        const float side = k ? 1.0f : -1.0f; // the left one of the person is at -x
        const Vec3 shift{side * (0.0042f * wide + 0.0024f * f.smile - 0.0062f * round), 0.0036f * f.smile, 0.0022f * wide - 0.0030f * round};
        // a corner follows the jaw half of the way
        set(k ? FacePart::CornerRight : FacePart::CornerLeft, translation(shift) * about(joint, rotation({1, 0, 0}, -open * 0.095f)));
        // The upper lid slides over the ball, and goes with the look
        const FacePart lid = k ? FacePart::LidRight : FacePart::LidLeft, eye = k ? FacePart::EyeRight : FacePart::EyeLeft;
        const float down = clamp(f.shut[k] * 0.62f - f.gazeY * 0.55f * (1 - f.shut[k]) - 0.10f * std::max(f.brows, 0.0f), -0.22f, 0.66f);
        set(lid, about(at(eye), rotation({1, 0, 0}, -down)));
        set(eye, about(at(eye), rotation({0, 1, 0}, -f.gazeX) * rotation({1, 0, 0}, f.gazeY)));
    }
    const float shut = (f.shut[0] + f.shut[1]) * 0.5f;
    set(FacePart::LidsBelow, translation({0, 0.0011f * shut + 0.0011f * std::max(f.smile, 0.0f), 0}));
    set(FacePart::Brows, translation({0, 0.0042f * f.brows - 0.0008f * shut, 0}));
}

void LivingFace::update(float dt, bool speaks, float open, float wide, Vec2 look, float mood) {
    m_time += dt;
    // Blinking: every two to six seconds, a tenth of a second down, a little longer up
    m_wait -= dt;
    if (m_wait <= 0 && m_blink < 0) m_blink = 0, m_wait = m_random.range(1.6f, 5.2f) * (speaks ? 0.75f : 1.0f);
    float shut = 0;
    if (m_blink >= 0) {
        m_blink += dt;
        shut = m_blink < 0.085f ? m_blink / 0.085f : 1 - (m_blink - 0.085f) / 0.16f;
        if (shut <= 0 && m_blink > 0.1f) m_blink = -1, shut = 0;
    }
    m_face.shut[0] = m_face.shut[1] = std::max(smoothstep(0, 1, saturate(shut)), 0.16f - 0.10f * m_face.brows); // nobody opens them wide without a reason
    // The eyes jump between small places near what they look at
    m_dart -= dt;
    if (m_dart <= 0) {
        m_dart = m_random.range(0.35f, 1.9f);
        const float away = m_random.unit() < 0.16f ? 0.20f : 0.035f; // sometimes they look away for a moment
        m_dartX = m_random.range(-away, away), m_dartY = m_random.range(-away, away) * 0.6f;
    }
    const float quick = 1 - std::exp(-dt * 38);
    m_face.gazeX += (clamp(look.x + m_dartX, -0.52f, 0.52f) - m_face.gazeX) * quick;
    m_face.gazeY += (clamp(look.y + m_dartY, -0.35f, 0.30f) - m_face.gazeY) * quick;
    // The mouth
    m_face.jaw = damp(m_face.jaw, speaks ? open : 0, open > m_face.jaw ? 0.022f : 0.034f, dt);
    m_face.wide = damp(m_face.wide, speaks ? wide : 0, 0.045f, dt);
    const float breath = std::sin(m_time * 1.45f);
    m_face.smile = damp(m_face.smile, mood * 0.8f + (speaks ? 0.10f : 0), 0.35f, dt);
    m_face.brows = damp(m_face.brows, (speaks ? 0.35f * saturate(open * 1.6f - 0.4f) : 0.05f * breath) + (mood < 0 ? mood * 0.8f : 0), 0.09f, dt);
    // Nobody keeps the head still while speaking
    m_nodWait -= dt;
    if (m_nodWait <= 0) {
        m_nodWait = speaks ? m_random.range(0.25f, 0.8f) : m_random.range(1.2f, 3.2f);
        const float much = speaks ? 1.0f : 0.45f;
        m_nodTo = m_random.range(-0.055f, 0.075f) * much, m_tiltTo = m_random.range(-0.060f, 0.060f) * much, m_turnTo = m_random.range(-0.085f, 0.085f) * much;
    }
    m_nod = damp(m_nod, m_nodTo + (speaks ? 0.03f * open : 0), 0.13f, dt);
    m_tilt = damp(m_tilt, m_tiltTo, 0.22f, dt), m_turn = damp(m_turn, m_turnTo, 0.20f, dt);
}

} // namespace gcs

// On the picture while the player is on foot or uses the small menu of the car
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"

namespace gcs {
using namespace look;

void UIManager::foot(UiContext& c) {
    const FootView& v = c.foot;
    const float s = m_s;
    const bool pad = c.input.device() == InputDevice::Gamepad;
    const std::string use = pad ? "A" : InputManager::keyName(c.input.key(Action::Use, 0)), more = pad ? "Back" : InputManager::keyName(c.input.key(Action::Interact, 0));
    auto key = [&](float x, float y, const std::string& k) { // a key with its name; returns its width
        const float w = std::max(m_draw.width(Font::Strong, 22 * s, k) + 20 * s, 38 * s);
        m_draw.box(x, y, w, 38 * s, kWhite, 8 * s);
        m_draw.text(Font::Strong, 22 * s, x + w / 2, y + 10 * s, k, Colour::hex(0x0A0E14), Align::Centre);
        return w;
    };
    if (!v.warning.empty()) {
        const float w = m_draw.width(Font::Strong, 24 * s, v.warning) + 60 * s;
        m_draw.box(m_w / 2 - w / 2, 150 * s, w, 54 * s, Colour::hex(0x3A0E0A, 0.88f), 12 * s);
        m_draw.text(Font::Strong, 24 * s, m_w / 2, 169 * s, v.warning, Colour::hex(0xFFD9A8), Align::Centre);
    }
    if (v.haveSpot && c.camera) { // the mark where the work goes on
        const Camera& q = *c.camera;
        const Vec3 d = v.spot - q.position, f = normalize(q.forward), r = normalize(cross(f, q.up)), u = cross(r, f);
        const float z = dot(d, f);
        if (z > 0.3f) {
            const float k = m_h * 0.5f / std::tan(q.fovY * 0.5f) / z, x = clamp(m_w / 2 + dot(d, r) * k, 60 * s, m_w - 60 * s), y = clamp(m_h / 2 - dot(d, u) * k, 120 * s, m_h - 320 * s);
            m_draw.triangle({x, y}, {x - 15 * s, y - 24 * s}, {x + 15 * s, y - 24 * s}, kAmber);
        }
    }
    float bottom = m_h - 70 * s;
    if (!v.task.empty()) { // what the repair needs now
        const std::string count = v.steps ? format("%d / %d", v.step, v.steps) : "";
        const float w = std::max(m_draw.width(Font::Head, 34 * s, v.task) + 190 * s, 560 * s), x = m_w / 2 - w / 2, y = m_h - 260 * s;
        m_draw.box(x, y, w, 96 * s, kPanel, 14 * s);
        m_draw.text(Font::Strong, 24 * s, x + 28 * s, y + 24 * s, count, kAccent);
        m_draw.text(Font::Head, 34 * s, x + (v.steps ? 110 : 28) * s, y + 20 * s, v.task, kWhite);
        m_draw.box(x + 28 * s, y + 72 * s, w - 56 * s, 8 * s, Colour{1, 1, 1, 0.14f}, 4 * s);
        if (v.progress > 0) m_draw.box(x + 28 * s, y + 72 * s, (w - 56 * s) * saturate(v.progress), 8 * s, kGreen, 4 * s);
    }
    if ((v.outside || !v.prompt.empty()) && !v.menu) { // keys that do something here
        float w = 0;
        const bool say = !v.prompt.empty();
        const std::string rest = tr("Επιλογές", "Options");
        const float a = say ? m_draw.width(Font::Strong, 23 * s, v.prompt) + 74 * s : 0, b = v.rows.empty() ? 0 : m_draw.width(Font::Strong, 23 * s, rest) + 90 * s;
        w = a + b;
        if (w > 0) {
            float x = m_w / 2 - w / 2;
            const float y = bottom - (v.outside ? 50 : 170) * s; // in the car the name of the road stands below
            m_draw.box(x - 16 * s, y - 8 * s, w + 24 * s, 54 * s, kPanel, 12 * s);
            if (say) {
                x += key(x, y, use) + 12 * s;
                m_draw.text(Font::Strong, 23 * s, x, y + 10 * s, v.prompt, kWhite);
                x = m_w / 2 - w / 2 + a + 12 * s;
            }
            if (b > 0) {
                x += key(x, y, more) + 12 * s;
                m_draw.text(Font::Strong, 23 * s, x, y + 10 * s, rest, kSoft);
            }
        }
    }
    if (!v.menu) return;
    // The small menu
    const float row = 46 * s;
    float w = 420 * s;
    for (const auto& r : v.rows) w = std::max(w, m_draw.width(Font::Strong, 23 * s, r.first) + m_draw.width(Font::Text, 21 * s, r.second) + 110 * s);
    const float h = row * float(v.rows.size()) + 104 * s, x = m_w * 0.60f, y = std::max(m_h * 0.46f - h / 2, 60 * s);
    m_draw.shadow(x, y, w, h, Colour{0, 0, 0, 0.45f}, 16 * s, 26 * s);
    m_draw.box(x, y, w, h, Colour::hex(0x0A0E14, 0.90f), 16 * s);
    m_draw.box(x, y + 18 * s, 5 * s, 30 * s, kAccent, 2.5f * s);
    m_draw.text(Font::Head, 32 * s, x + 26 * s, y + 18 * s, v.title, kWhite);
    for (size_t i = 0; i < v.rows.size(); i++) {
        const float ry = y + 62 * s + row * float(i);
        const bool on = int(i) == v.chosen;
        if (on) m_draw.box(x + 12 * s, ry, w - 24 * s, row - 4 * s, kAccent.fade(0.92f), 9 * s);
        m_draw.text(Font::Strong, 23 * s, x + 28 * s, ry + 11 * s, v.rows[i].first, kWhite);
        m_draw.text(Font::Text, 21 * s, x + w - 28 * s, ry + 12 * s, v.rows[i].second, on ? kWhite : kSoft, Align::Right);
    }
    m_draw.text(Font::Text, 18 * s, x + 28 * s, y + h - 30 * s, use + tr("  διάλεξε    ", "  choose    ") + more + tr("  κλείσε", "  close"), kFaint);
}

} // namespace gcs

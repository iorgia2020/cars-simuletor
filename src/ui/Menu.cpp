#include "ui/Menu.h"

namespace gcs {
using namespace look;

void Menu::begin(UiDraw& draw, InputManager& input, int page, float scale, float dt, bool sideways) {
    m_draw = &draw;
    m_input = &input;
    m_scale = scale;
    m_dt = dt;
    moved = accepted = false;
    if (page != m_page) {
        m_page = page;
        m_total = 0;
        m_glow.clear();
        m_dragging = false;
    }
    m_count = 0;
    m_over = false;
    m_back = input.menu.back && !input.capturing();
    int& f = m_focus[page];
    if (int step = sideways ? input.menu.x : input.menu.y; step && m_total > 0) {
        f = (f + step + m_total) % m_total;
        moved = true;
    }
    if (!input.mouse.left) m_dragging = false;
}

bool Menu::tile(float x, float y, float w, float h, float& glow, bool& focus) {
    m_x = x, m_y = y, m_w = w, m_top = y, m_bottom = y + h;
    int n = m_count;
    Row r = row(h / m_scale);
    glow = m_glow[n];
    focus = r.focus;
    return r.clicked || r.accept;
}

void Menu::area(float x, float y, float width, float bottom) {
    m_x = x;
    m_w = width;
    m_top = y;
    m_bottom = bottom;
    float& scroll = m_scroll[m_page];
    float room = m_bottom - m_top, most = std::max(m_content - room, 0.0f);
    if (m_input->mouse.wheel != 0 && m_input->mouse.x > x && m_input->mouse.x < x + width) scroll -= m_input->mouse.wheel * 70 * m_scale;
    if (m_input->menu.y) { // the chosen row must be visible
        if (m_focusY < scroll + 20 * m_scale) scroll = m_focusY - 20 * m_scale;
        if (m_focusY + m_focusH > scroll + room - 60 * m_scale) scroll = m_focusY + m_focusH - room + 60 * m_scale;
    }
    scroll = clamp(scroll, 0, most);
    m_y = y - scroll;
    m_draw->clip(x - 40 * m_scale, y - 4 * m_scale, width + 80 * m_scale, room + 8 * m_scale);
    if (most > 0) { // scroll bar
        float h = room * room / std::max(m_content, 1.0f);
        m_draw->box(x + width + 14 * m_scale, y + (room - h) * scroll / most, 4 * m_scale, h, kFaint, 2 * m_scale);
    }
}

void Menu::end() {
    m_total = m_count;
    m_content = m_y + m_scroll[m_page] - m_top;
    int& f = m_focus[m_page];
    if (m_total > 0) f = std::clamp(f, 0, m_total - 1);
    m_draw->noClip();
}

void Menu::scroll(InputManager& input) {
    if (m_content > m_bottom - m_top) m_scroll[m_page] += float(input.menu.y) * 90 * m_scale;
}

bool Menu::inside(float x, float y, float w, float h) const {
    const auto& m = m_input->mouse;
    return m.x >= x && m.x < x + w && m.y >= y && m.y < y + h && m.y >= m_top && m.y < m_bottom;
}

Menu::Row Menu::row(float height) {
    Row r{m_x, m_y, m_w, height * m_scale, false, false, false, 0};
    int n = m_count++;
    bool hover = inside(r.x, r.y, r.w, r.h);
    int& f = m_focus[m_page];
    if (hover) m_over = true;
    if (hover && (m_input->mouse.moved || m_input->mouse.pressed) && !m_dragging && !m_input->capturing()) {
        if (f != n) moved = true;
        f = n;
    }
    r.focus = f == n;
    r.clicked = hover && m_input->mouse.pressed;
    r.accept = r.focus && m_input->menu.accept && !m_input->capturing();
    r.step = r.focus && !m_input->capturing() ? m_input->menu.x : 0;
    if (r.focus) {
        m_focusY = m_y + m_scroll[m_page] - m_top;
        m_focusH = r.h;
    }
    float& glow = m_glow[n];
    glow = damp(glow, r.focus ? 1.0f : 0.0f, 0.045f, m_dt);
    if (r.clicked || r.accept) accepted = true;
    m_y += r.h + 6 * m_scale;
    return r;
}

void Menu::heading(const std::string& text) {
    m_draw->text(Font::Strong, 17 * m_scale, m_x + 20 * m_scale, m_y + 14 * m_scale, text, kAccent, Align::Left, 1.4f * m_scale);
    m_y += 42 * m_scale;
}
void Menu::note(const std::string& text) { m_y += m_draw->paragraph(Font::Text, 19 * m_scale, m_x + 20 * m_scale, m_y + 6 * m_scale, m_w - 40 * m_scale, text, kSoft) + 14 * m_scale; }

bool Menu::large(const std::string& text) {
    int n = m_count;
    Row r = row(62);
    float g = m_glow[n], s = m_scale;
    m_draw->box(r.x, r.y + 8 * s, 6 * s, r.h - 16 * s, kAccent.fade(g), 3 * s);
    m_draw->text(Font::Head, 47 * s, r.x + (22 + 12 * g) * s, r.y + 15 * s, text, mix(kSoft, kWhite, g), Align::Left, 0.8f * s);
    return r.clicked || r.accept;
}

bool Menu::button(const std::string& text, const std::string& value) {
    int n = m_count;
    Row r = row(54);
    float g = m_glow[n], s = m_scale;
    m_draw->box(r.x, r.y, r.w, r.h, mix(Colour{1, 1, 1, 0.045f}, kAccent.fade(0.85f), g), 8 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    if (!value.empty()) m_draw->text(Font::Text, 21 * s, r.x + r.w - 20 * s, r.y + 19 * s, value, mix(kSoft, kWhite, g), Align::Right);
    else {
        float cx = r.x + r.w - 26 * s, cy = r.y + r.h * 0.5f;
        m_draw->line(cx - 4 * s, cy - 7 * s, cx + 3 * s, cy, 2.2f * s, mix(kFaint, kWhite, g));
        m_draw->line(cx - 4 * s, cy + 7 * s, cx + 3 * s, cy, 2.2f * s, mix(kFaint, kWhite, g));
    }
    return r.clicked || r.accept;
}

bool Menu::toggle(const std::string& text, bool& v, const std::string& off, const std::string& on) {
    int n = m_count;
    Row r = row(54);
    float g = m_glow[n], s = m_scale;
    bool change = r.clicked || r.accept || (r.step > 0 && !v) || (r.step < 0 && v);
    if (change) v = !v;
    if (r.step) accepted = accepted || change;
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, lerp(0.045f, 0.14f, g)}, 8 * s);
    m_draw->frame(r.x, r.y, r.w, r.h, kAccent.fade(g), 8 * s, 2 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    float w = 52 * s, h = 28 * s, x = r.x + r.w - w - 20 * s, y = r.y + (r.h - h) * 0.5f;
    m_draw->box(x, y, w, h, v ? kAccent : Colour{1, 1, 1, 0.20f}, h * 0.5f);
    m_draw->disc(v ? x + w - h * 0.5f : x + h * 0.5f, y + h * 0.5f, h * 0.5f - 3.5f * s, kWhite);
    m_draw->text(Font::Text, 21 * s, x - 16 * s, r.y + 19 * s, v ? on : off, v ? kWhite : kSoft, Align::Right);
    return change;
}

bool Menu::choice(const std::string& text, int& v, const std::vector<std::string>& options) {
    int n = m_count, count = int(options.size()), before = v;
    Row r = row(54);
    float g = m_glow[n], s = m_scale, half = r.w * 0.50f, x = r.x + r.w - half;
    if (r.step) v += r.step;
    if (r.accept) v = (v + 1) % count;
    if (r.clicked && m_input->mouse.x > x) v += m_input->mouse.x > x + half * 0.5f ? 1 : -1;
    if (r.clicked && m_input->mouse.x <= x) v = (v + 1) % count;
    v = std::clamp(v, 0, count - 1);
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, lerp(0.045f, 0.14f, g)}, 8 * s);
    m_draw->frame(r.x, r.y, r.w, r.h, kAccent.fade(g), 8 * s, 2 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    float cy = r.y + r.h * 0.5f, lx = x + 16 * s, rx = r.x + r.w - 22 * s;
    Colour left = v > 0 ? kWhite : kFaint.fade(0.3f), right = v + 1 < count ? kWhite : kFaint.fade(0.3f);
    m_draw->line(lx + 6 * s, cy - 7 * s, lx - 1 * s, cy, 2.2f * s, left);
    m_draw->line(lx + 6 * s, cy + 7 * s, lx - 1 * s, cy, 2.2f * s, left);
    m_draw->line(rx - 6 * s, cy - 7 * s, rx + 1 * s, cy, 2.2f * s, right);
    m_draw->line(rx - 6 * s, cy + 7 * s, rx + 1 * s, cy, 2.2f * s, right);
    m_draw->text(Font::Text, 21 * s, (lx + rx) * 0.5f, r.y + (count <= 8 ? 14 : 19) * s, options[size_t(v)], mix(kSoft, kWhite, 0.5f + g * 0.5f), Align::Centre);
    if (count <= 8) { // little marks: which one of how many
        float w = std::min(18.0f * s, (half - 60 * s) / float(count)), start = (lx + rx) * 0.5f - w * float(count) * 0.5f;
        for (int i = 0; i < count; i++) m_draw->box(start + w * float(i) + 2 * s, r.y + r.h - 13 * s, w - 4 * s, 3 * s, i == v ? kAccent : Colour{1, 1, 1, 0.18f}, 1.5f * s);
    }
    return v != before;
}

bool Menu::text(const std::string& text, std::string& v, size_t most, const std::string& hint) {
    int n = m_count;
    Row r = row(54);
    float g = m_glow[n], s = m_scale;
    const int id = m_page * 1000 + n;
    bool change = false;
    if (m_writing == id && !m_input->typing()) { // the end of it
        if (m_input->typedNow == InputManager::Typed::Done && m_input->typed() != v) v = m_input->typed(), change = true;
        m_writing = -1;
    } else if ((r.clicked || r.accept) && !m_input->typing()) {
        m_input->type(v, most);
        m_writing = id;
    }
    const bool now = m_writing == id;
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, now ? 0.16f : lerp(0.045f, 0.14f, g)}, 8 * s);
    m_draw->frame(r.x, r.y, r.w, r.h, kAccent.fade(now ? 1 : g), 8 * s, 2 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    const std::string& shown = now ? m_input->typed() : v;
    const float right = r.x + r.w - 26 * s;
    if (shown.empty()) m_draw->text(Font::Text, 20 * s, right - 6 * s, r.y + 19 * s, hint, kFaint, Align::Right);
    else m_draw->text(Font::Strong, 22 * s, right, r.y + 19 * s, shown, now ? kWhite : kAccent, Align::Right);
    if (now) m_draw->box(right + 3 * s, r.y + 14 * s, 2 * s, 26 * s, kAccent);
    return change;
}

bool Menu::slider(const std::string& text, float& v, float lo, float hi, float step, const std::function<std::string(float)>& name) {
    int n = m_count;
    Row r = row(54);
    float g = m_glow[n], s = m_scale, before = v, x = r.x + r.w * 0.50f, w = r.w * 0.50f - 172 * s, cy = r.y + r.h * 0.5f;
    if (r.step) v += float(r.step) * step;
    if (r.clicked && m_input->mouse.x > x - 14 * s) {
        m_dragging = true;
        m_dragRow = n;
    }
    if (m_dragging && m_dragRow == n) v = lo + std::round(saturate((m_input->mouse.x - x) / w) * (hi - lo) / step) * step;
    v = clamp(v, lo, hi);
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, lerp(0.045f, 0.14f, g)}, 8 * s);
    m_draw->frame(r.x, r.y, r.w, r.h, kAccent.fade(g), 8 * s, 2 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    float t = (v - lo) / (hi - lo);
    m_draw->box(x, cy - 3 * s, w, 6 * s, Colour{1, 1, 1, 0.18f}, 3 * s);
    m_draw->box(x, cy - 3 * s, w * t, 6 * s, kAccent, 3 * s);
    m_draw->disc(x + w * t, cy, (9 + 2 * g) * s, kWhite);
    m_draw->text(Font::Text, 21 * s, r.x + r.w - 20 * s, r.y + 19 * s, name(v), mix(kSoft, kWhite, g), Align::Right);
    return v != before;
}

bool Menu::colours(const std::string& text, int& v, const std::vector<Colour>& list, const std::vector<std::string>& names) {
    int n = m_count, count = int(list.size()), before = v;
    Row r = row(116);
    float g = m_glow[n], s = m_scale;
    if (r.step) v = (v + r.step + count) % count;
    if (r.accept) v = (v + 1) % count;
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, lerp(0.045f, 0.12f, g)}, 8 * s);
    m_draw->frame(r.x, r.y, r.w, r.h, kAccent.fade(g), 8 * s, 2 * s);
    m_draw->text(Font::Strong, 22 * s, r.x + 20 * s, r.y + 19 * s, text, kWhite);
    m_draw->text(Font::Text, 21 * s, r.x + r.w - 20 * s, r.y + 19 * s, names[size_t(v)], mix(kSoft, kWhite, 0.4f + 0.6f * g), Align::Right);
    float step = std::min((r.w - 40 * s) / float(count), 66 * s), cy = r.y + 78 * s;
    for (int i = 0; i < count; i++) {
        float cx = r.x + 20 * s + step * (float(i) + 0.5f), radius = 21 * s;
        if (r.clicked && std::fabs(m_input->mouse.x - cx) < step * 0.5f && m_input->mouse.y > r.y + 50 * s) v = i;
        if (i == v) m_draw->ring(cx, cy, radius + 5 * s, 2.5f * s, -kPi, kPi, kWhite);
        m_draw->disc(cx, cy, radius + 1 * s, Colour{1, 1, 1, 0.25f});
        m_draw->disc(cx, cy, radius, list[size_t(i)]);
        m_draw->box(cx - radius * 0.62f, cy - radius * 0.72f, radius * 1.24f, radius * 0.7f, Colour{1, 1, 1, 0.22f}, Colour{1, 1, 1, 0.22f}, Colour{1, 1, 1, 0}, Colour{1, 1, 1, 0}, radius * 0.35f); // light on it
    }
    return v != before;
}

bool Menu::keys(const std::string& text, Action a, const std::string& waiting) {
    int n = m_count;
    Row r = row(46);
    float g = m_glow[n], s = m_scale, w = 190 * s;
    m_draw->box(r.x, r.y, r.w, r.h, Colour{1, 1, 1, lerp(0.045f, 0.12f, g)}, 8 * s);
    m_draw->text(Font::Text, 21 * s, r.x + 20 * s, r.y + 15 * s, text, kWhite);
    static int slot = 0; // which of the two keys is chosen with the arrow keys
    if (r.focus && r.step) slot = std::clamp(slot + r.step, 0, 1);
    for (int k = 0; k < 2; k++) {
        float x = r.x + r.w - w * float(2 - k) - 12 * s + (k ? 6 * s : 0), bw = w - 6 * s, y = r.y + 6 * s, h = r.h - 12 * s;
        bool over = m_input->mouse.x >= x && m_input->mouse.x < x + bw, now = m_input->capturing(a, k), chosen = r.focus && (m_input->mouse.moved ? over : slot == k);
        if (r.focus && over && m_input->mouse.moved) slot = k;
        if (((r.clicked && over) || (r.accept && slot == k)) && a != Action::Menu) m_input->capture(a, k);
        m_draw->box(x, y, bw, h, now ? kAccent : Colour{1, 1, 1, chosen ? 0.24f : 0.10f}, 6 * s);
        std::string key = now ? waiting : InputManager::keyName(m_input->key(a, k));
        m_draw->text(Font::Strong, 18 * s, x + bw * 0.5f, r.y + 16 * s, key.empty() ? "–" : key, key.empty() ? kFaint : kWhite, Align::Centre);
    }
    return false;
}

void Menu::line(const std::string& text, const std::string& value, Colour colour) {
    float s = m_scale;
    m_draw->text(Font::Text, 20 * s, m_x + 20 * s, m_y + 8 * s, text, kSoft);
    m_draw->text(Font::Strong, 20 * s, m_x + m_w - 20 * s, m_y + 8 * s, value, colour, Align::Right);
    m_y += 34 * s;
}
void Menu::progress(const std::string& text, const std::string& value, float share, Colour colour) {
    const float s = m_scale, x = m_x + 20 * s, w = m_w - 40 * s, vw = m_draw->width(Font::Strong, 19 * s, value), v = std::isfinite(share) ? saturate(share) : 0;
    float size = 20 * s;
    while (m_draw->width(Font::Text, size, text) > w - vw - 20 * s && size > 13 * s) size -= 0.5f * s;
    m_draw->text(Font::Text, size, x, m_y + 6 * s, text, kSoft);
    m_draw->text(Font::Strong, 19 * s, x + w, m_y + 6 * s, value, kWhite, Align::Right);
    m_draw->box(x, m_y + 30 * s, w, 5 * s, Colour{1, 1, 1, 0.13f}, 2.5f * s);
    if (v > 0) m_draw->box(x, m_y + 30 * s, std::max(w * v, 5 * s), 5 * s, colour, 2.5f * s);
    m_y += 44 * s;
}
void Menu::bar(const std::string& text, float v, float lo, float hi) {
    float s = m_scale, h = 40 * s, x = m_x + m_w * 0.50f, w = m_w * 0.50f - 20 * s, cy = m_y + h * 0.5f, t = saturate((v - lo) / (hi - lo)), zero = saturate((0 - lo) / (hi - lo));
    m_draw->text(Font::Text, 21 * s, m_x + 20 * s, m_y + 12 * s, text, kSoft);
    m_draw->box(x, cy - 5 * s, w, 10 * s, Colour{1, 1, 1, 0.14f}, 5 * s);
    float a = std::min(t, zero), b = std::max(t, zero);
    m_draw->box(x + w * a, cy - 5 * s, std::max(w * (b - a), 4 * s), 10 * s, kGreen, 5 * s);
    m_y += h;
}

} // namespace gcs

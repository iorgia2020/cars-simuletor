// Rows of a menu page: buttons, switches, lists, sliders, keys. Works with the mouse, the arrow keys and a gamepad.
#pragma once
#include "input/InputManager.h"
#include "ui/UiDraw.h"
#include <functional>

namespace gcs {

namespace look { // colours of the whole menu
const Colour kAccent = Colour::hex(0x3AA0FF), kWhite{0.96f, 0.97f, 0.98f, 1}, kSoft{0.96f, 0.97f, 0.98f, 0.62f}, kFaint{0.96f, 0.97f, 0.98f, 0.36f}, kPanel = Colour::hex(0x0A0E14, 0.80f), kRed = Colour::hex(0xE8352E),
             kAmber = Colour::hex(0xFFB020), kGreen = Colour::hex(0x36D06A);
}

class Menu {
public:
    void begin(UiDraw& draw, InputManager& input, int page, float scale, float dt, bool sideways = false); // sideways: left and right choose, for tiles
    void end();
    bool tile(float x, float y, float w, float h, float& glow, bool& focus); // only the place and the choice, the page draws it

    void area(float x, float y, float width, float bottom); // rows start here; longer pages scroll above "bottom"
    void heading(const std::string& text);
    void gap(float h) { m_y += h * m_scale; }
    void note(const std::string& text);
    bool large(const std::string& text);                                        // entry of the main menu
    bool button(const std::string& text, const std::string& value = "");
    bool toggle(const std::string& text, bool& v, const std::string& off, const std::string& on);
    bool choice(const std::string& text, int& v, const std::vector<std::string>& options);
    bool slider(const std::string& text, float& v, float lo, float hi, float step, const std::function<std::string(float)>& name);
    bool colours(const std::string& text, int& v, const std::vector<Colour>& list, const std::vector<std::string>& names);
    bool keys(const std::string& text, Action a, const std::string& waiting);
    bool text(const std::string& text, std::string& v, size_t most, const std::string& hint); // written with the keys; true: it has changed
    void line(const std::string& text, const std::string& value, Colour colour); // two texts
    void progress(const std::string& text, const std::string& value, float share, Colour colour = {0.23f, 0.63f, 1, 1}); // two texts with a line below them
    void bar(const std::string& text, float v, float lo, float hi);              // only shows a value

    bool back() const { return m_back; }
    bool moved = false, accepted = false; // for the sounds
    bool overRows() const { return m_over; }
    int focus() { return m_focus[m_page]; }
    void choose(int number) { m_focus[m_page] = number; }
    void scroll(InputManager& input); // pages with text only: arrow keys move the text

private:
    struct Row {
        float x, y, w, h;
        bool focus, clicked, accept;
        int step; // left or right
    };
    Row row(float height);
    bool inside(float x, float y, float w, float h) const;

    UiDraw* m_draw = nullptr;
    InputManager* m_input = nullptr;
    float m_scale = 1, m_x = 0, m_y = 0, m_w = 0, m_top = 0, m_bottom = 0, m_dt = 0;
    int m_page = -1, m_count = 0, m_total = 0;
    std::map<int, int> m_focus;    // of every page
    std::map<int, float> m_scroll;
    float m_content = 0, m_focusY = 0, m_focusH = 0;
    int m_writing = -1; // the row whose text is written now
    bool m_back = false, m_over = false, m_dragging = false;
    int m_dragRow = -1;
    std::map<int, float> m_glow; // of the rows, for smooth changes
};

} // namespace gcs

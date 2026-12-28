// Flat drawing for the menu, the instruments and the screens in the car
#pragma once
#include "core/Files.h"
#include "core/Math.h"
#include "render/Device.h"
#include "render/GraphicsPipeline.h"
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct stbtt_fontinfo;

namespace gcs {

struct Colour {
    float r = 1, g = 1, b = 1, a = 1;
    Colour fade(float k) const { return {r, g, b, a * k}; }
    static Colour hex(uint32_t rgb, float a = 1) { return {float(rgb >> 16 & 255) / 255, float(rgb >> 8 & 255) / 255, float(rgb & 255) / 255, a}; }
    static Colour linear(Vec3 c, float a = 1); // from linear light
};
inline Colour mix(Colour a, Colour b, float t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t), lerp(a.a, b.a, t)}; }

enum class Font { Text, Strong, Head, Title, Count };
enum class Align { Left, Centre, Right };

class UiDraw {
public:
    UiDraw();
    ~UiDraw();
    void init(Device& device, GraphicsPipeline& pipelines);
    void destroy();

    // A new picture. width, height: units of all later calls; zoom: pixels per unit
    void begin(float width, float height, float zoom = 1);
    void end(Texture& target);             // draws everything since begin() on it

    void box(float x, float y, float w, float h, Colour c, float radius = 0) { box(x, y, w, h, c, c, c, c, radius); }
    void box(float x, float y, float w, float h, Colour topLeft, Colour topRight, Colour bottomLeft, Colour bottomRight, float radius = 0);
    void fill(float x, float y, float w, float h, Colour topLeft, Colour topRight, Colour bottomLeft, Colour bottomRight); // without smooth edges, for areas that touch each other
    void shadow(float x, float y, float w, float h, Colour c, float radius, float softness);
    void frame(float x, float y, float w, float h, Colour c, float radius, float thickness);
    void ring(float x, float y, float radius, float thickness, float from, float to, Colour c); // angles clockwise from the top, radians
    void disc(float x, float y, float radius, Colour c) { box(x - radius, y - radius, radius * 2, radius * 2, c, radius); }
    void line(float x0, float y0, float x1, float y1, float thickness, Colour c);
    void triangle(Vec2 a, Vec2 b, Vec2 c, Colour colour);
    void image(uint32_t srv, float x, float y, float w, float h, Colour c = {}, Vec2 uv0 = {0, 0}, Vec2 uv1 = {1, 1});
    void imageTurned(uint32_t srv, Vec2 centre, float half, float angle, Vec2 uvCentre, float uvHalf, Colour c = {}); // a square part of a picture, turned
    // y: baseline is placed so that capital letters stand between y and y + size * 0.72. Returns the width
    float text(Font f, float size, float x, float y, const std::string& s, Colour c, Align align = Align::Left, float spacing = 0);
    float digits(Font f, float size, float x, float y, const std::string& s, Colour c, Align align = Align::Left); // all digits equally wide
    float width(Font f, float size, const std::string& s, float spacing = 0);
    // Breaks lines at spaces; returns the height
    float paragraph(Font f, float size, float x, float y, float w, const std::string& s, Colour c, float lineHeight = 1.45f);
    void clip(float x, float y, float w, float h);
    void noClip() { clip(0, 0, m_width, m_height); }

private:
    struct Vertex {
        float x, y, u, v;
        uint8_t colour[4];
        float shape[4];
        uint32_t kind;
    };
    struct Glyph {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        float x = 0, y = 0, w = 0, h = 0, advance = 0;
        int index = 0;
    };
    struct Batch {
        uint32_t first = 0;
        D3D12_RECT clip{};
    };
    void quad(float x, float y, float w, float h, Vec2 uv0, Vec2 uv1, const Colour* corners, Vec4 shape, uint32_t kind);
    const Glyph& glyph(Font f, int pixels, uint32_t code);
    float write(Font f, float size, float x, float y, const std::string& s, Colour c, Align align, float spacing, bool equal);

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    int m_pipeline = 0, m_widePipeline = 0;
    float m_width = 1, m_height = 1, m_zoom = 1;
    std::vector<Vertex> m_vertices;
    std::vector<uint32_t> m_indices;
    std::vector<Batch> m_batches;
    struct Face {
        Bytes file;
        std::unique_ptr<stbtt_fontinfo> info;
        float capital = 0.72f; // height of capital letters / size
    } m_face[int(Font::Count)];
    std::unordered_map<uint64_t, Glyph> m_glyphs;
    std::vector<uint8_t> m_pixels; // of the atlas
    Texture m_atlas;
    int m_penX = 1, m_penY = 1, m_row = 0;
    bool m_dirty = true, m_full = false;
};

} // namespace gcs

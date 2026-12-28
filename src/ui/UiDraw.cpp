#include "ui/UiDraw.h"
#include "core/Log.h"
#include <cstring>
#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

namespace gcs {

namespace {
constexpr int kAtlas = 2048;
const char* const kFiles[] = {"text", "strong", "head", "title"};

uint32_t nextLetter(const std::string& s, size_t& i) { // UTF-8
    uint8_t c = uint8_t(s[i++]);
    int more = c >= 0xF0 ? 3 : (c >= 0xE0 ? 2 : (c >= 0xC0 ? 1 : 0));
    uint32_t code = more == 3 ? c & 7 : (more == 2 ? c & 15 : (more == 1 ? c & 31 : c));
    while (more-- > 0 && i < s.size()) code = code << 6 | (uint8_t(s[i++]) & 63);
    return code;
}
} // namespace

Colour Colour::linear(Vec3 c, float a) {
    auto f = [](float v) { return saturate(v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f); };
    return {f(c.x), f(c.y), f(c.z), a};
}

UiDraw::UiDraw() = default;
UiDraw::~UiDraw() = default;

void UiDraw::init(Device& device, GraphicsPipeline& pipelines) {
    m_device = &device;
    m_pipelines = &pipelines;
    PipelineDesc d;
    d.vs = "ui_vs";
    d.ps = "ui_ps";
    d.targets = {DXGI_FORMAT_R8G8B8A8_UNORM};
    d.blend = Blend::Alpha;
    d.vertices = VertexKind::Ui;
    d.twoSided = true;
    m_pipeline = pipelines.graphics("menu", d);
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_widePipeline = pipelines.graphics("menu for HDR", d);
    for (int i = 0; i < int(Font::Count); i++) {
        Face& f = m_face[i];
        std::string path = files::data(std::string("fonts/") + kFiles[i] + ".ttf");
        f.info = std::make_unique<stbtt_fontinfo>();
        if (!files::read(path, f.file) || !stbtt_InitFont(f.info.get(), f.file.data(), stbtt_GetFontOffsetForIndex(f.file.data(), 0)))
            fatal("Λείπει ένα αρχείο του παιχνιδιού. Αποσυμπίεσε ξανά όλο τον φάκελο.\nA file of the game is missing. Unpack the whole folder again.\n\n" + path);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBox(f.info.get(), 'H', &x0, &y0, &x1, &y1);
        f.capital = float(y1) * stbtt_ScaleForMappingEmToPixels(f.info.get(), 1);
    }
    m_pixels.assign(size_t(kAtlas) * kAtlas, 0);
    TextureDesc t;
    t.width = t.height = kAtlas;
    t.format = DXGI_FORMAT_R8_UNORM;
    t.name = "letters";
    m_atlas = device.createTexture(t);
}

void UiDraw::destroy() { m_atlas = Texture(); }

void UiDraw::begin(float w, float h, float zoom) {
    m_width = w;
    m_height = h;
    m_zoom = zoom;
    m_vertices.clear();
    m_indices.clear();
    m_batches.clear();
    if (m_full) { // start again with the letters that are used now
        m_glyphs.clear();
        std::fill(m_pixels.begin(), m_pixels.end(), uint8_t(0));
        m_penX = m_penY = 1;
        m_row = 0;
        m_full = false;
        m_dirty = true;
    }
    noClip();
}

void UiDraw::clip(float x, float y, float w, float h) {
    float z = m_zoom;
    D3D12_RECT r{LONG(std::floor(clamp(x, 0, m_width) * z)), LONG(std::floor(clamp(y, 0, m_height) * z)), LONG(std::ceil(clamp(x + w, 0, m_width) * z)), LONG(std::ceil(clamp(y + h, 0, m_height) * z))};
    if (!m_batches.empty() && m_batches.back().first == uint32_t(m_indices.size())) m_batches.back().clip = r;
    else m_batches.push_back({uint32_t(m_indices.size()), r});
}

void UiDraw::end(Texture& target) {
    if (m_dirty) {
        m_device->copyToTexture(m_atlas, 0, 0, m_pixels.data(), kAtlas, kAtlas);
        m_dirty = false;
    }
    m_device->transition(m_atlas, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    m_device->setTargets({&target}, nullptr);
    if (m_indices.empty()) return;
    m_pipelines->use(m_device->hdr() ? m_widePipeline : m_pipeline);
    struct {
        float scale[2];
        uint32_t atlas, spare;
    } p{{2 / (m_width * m_zoom), 2 / (m_height * m_zoom)}, m_atlas.srv, 0};
    m_device->push(&p, sizeof p);
    m_device->flushBarriers();
    uint64_t vb = m_vertices.size() * sizeof(Vertex), ib = m_indices.size() * 4;
    Upload v = m_device->uploadData(m_vertices.data(), vb), i = m_device->uploadData(m_indices.data(), ib);
    D3D12_VERTEX_BUFFER_VIEW vv{v.gpu, UINT(vb), sizeof(Vertex)};
    D3D12_INDEX_BUFFER_VIEW iv{i.gpu, UINT(ib), DXGI_FORMAT_R32_UINT};
    ID3D12GraphicsCommandList* c = m_device->cmd();
    c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->IASetVertexBuffers(0, 1, &vv);
    c->IASetIndexBuffer(&iv);
    for (size_t b = 0; b < m_batches.size(); b++) {
        uint32_t last = b + 1 < m_batches.size() ? m_batches[b + 1].first : uint32_t(m_indices.size());
        const D3D12_RECT& r = m_batches[b].clip;
        if (last == m_batches[b].first || r.right <= r.left || r.bottom <= r.top) continue;
        c->RSSetScissorRects(1, &r);
        c->DrawIndexedInstanced(last - m_batches[b].first, 1, m_batches[b].first, 0, 0);
    }
}

void UiDraw::quad(float x, float y, float w, float h, Vec2 uv0, Vec2 uv1, const Colour* q, Vec4 shape, uint32_t kind) {
    uint32_t n = uint32_t(m_vertices.size());
    for (int k = 0; k < 4; k++) {
        Vertex v;
        v.x = k & 1 ? x + w : x;
        v.y = k & 2 ? y + h : y;
        v.u = k & 1 ? uv1.x : uv0.x;
        v.v = k & 2 ? uv1.y : uv0.y;
        const Colour& c = q[k];
        v.colour[0] = uint8_t(saturate(c.r) * 255 + 0.5f);
        v.colour[1] = uint8_t(saturate(c.g) * 255 + 0.5f);
        v.colour[2] = uint8_t(saturate(c.b) * 255 + 0.5f);
        v.colour[3] = uint8_t(saturate(c.a) * 255 + 0.5f);
        v.shape[0] = shape.x;
        v.shape[1] = shape.y;
        v.shape[2] = shape.z;
        v.shape[3] = shape.w;
        v.kind = kind;
        m_vertices.push_back(v);
    }
    for (uint32_t k : {0u, 1u, 2u, 2u, 1u, 3u}) m_indices.push_back(n + k);
}

void UiDraw::box(float x, float y, float w, float h, Colour a, Colour b, Colour c, Colour d, float radius) {
    if (w <= 0 || h <= 0) return;
    x *= m_zoom, y *= m_zoom, w *= m_zoom, h *= m_zoom, radius *= m_zoom;
    const Colour q[4] = {a, b, c, d};
    float hw = w * 0.5f, hh = h * 0.5f, e = 1; // one pixel more on every side for the smooth edge
    quad(x - e, y - e, w + 2 * e, h + 2 * e, {-hw - e, -hh - e}, {hw + e, hh + e}, q, {hw, hh, std::min(radius, std::min(hw, hh)), 0}, 1);
}
void UiDraw::fill(float x, float y, float w, float h, Colour a, Colour b, Colour c, Colour d) {
    const Colour q[4] = {a, b, c, d};
    quad(x * m_zoom, y * m_zoom, w * m_zoom, h * m_zoom, {}, {}, q, {}, 6);
}
void UiDraw::shadow(float x, float y, float w, float h, Colour c, float radius, float softness) {
    x *= m_zoom, y *= m_zoom, w *= m_zoom, h *= m_zoom, radius *= m_zoom, softness *= m_zoom;
    const Colour q[4] = {c, c, c, c};
    float hw = w * 0.5f, hh = h * 0.5f, e = softness;
    quad(x - e, y - e, w + 2 * e, h + 2 * e, {-hw - e, -hh - e}, {hw + e, hh + e}, q, {hw, hh, std::min(radius, std::min(hw, hh)), softness}, 1);
}
void UiDraw::frame(float x, float y, float w, float h, Colour c, float radius, float thickness) {
    x *= m_zoom, y *= m_zoom, w *= m_zoom, h *= m_zoom, radius *= m_zoom, thickness *= m_zoom;
    const Colour q[4] = {c, c, c, c};
    float hw = w * 0.5f, hh = h * 0.5f, e = 1;
    quad(x - e, y - e, w + 2 * e, h + 2 * e, {-hw - e, -hh - e}, {hw + e, hh + e}, q, {hw, hh, std::min(radius, std::min(hw, hh)), thickness}, 2);
}
void UiDraw::ring(float x, float y, float radius, float thickness, float from, float to, Colour c) {
    if (to <= from) return;
    x *= m_zoom, y *= m_zoom, radius *= m_zoom, thickness *= m_zoom;
    const Colour q[4] = {c, c, c, c};
    float e = radius + thickness * 0.5f + 1.5f;
    quad(x - e, y - e, 2 * e, 2 * e, {-e, -e}, {e, e}, q, {radius, thickness * 0.5f, (from + to) * 0.5f, std::min((to - from) * 0.5f, kPi)}, 3);
}
void UiDraw::line(float x0, float y0, float x1, float y1, float thickness, Colour c) {
    x0 *= m_zoom, y0 *= m_zoom, x1 *= m_zoom, y1 *= m_zoom, thickness *= m_zoom;
    float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-4f) return;
    dx /= l;
    dy /= l;
    float half = l * 0.5f, t = thickness * 0.5f, e = t + 1.5f, mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
    uint32_t n = uint32_t(m_vertices.size());
    const Colour q[4] = {c, c, c, c};
    quad(0, 0, 0, 0, {-half - e, -e}, {half + e, e}, q, {half, t, 0, 0}, 5);
    for (uint32_t k = 0; k < 4; k++) {
        Vertex& v = m_vertices[n + k];
        v.x = mx + dx * v.u - dy * v.v;
        v.y = my + dy * v.u + dx * v.v;
    }
}
void UiDraw::triangle(Vec2 a, Vec2 b, Vec2 c, Colour colour) {
    uint32_t n = uint32_t(m_vertices.size());
    const Colour q[4] = {colour, colour, colour, colour};
    quad(0, 0, 0, 0, {}, {}, q, {}, 6);
    m_indices.resize(m_indices.size() - 3);
    m_vertices.pop_back();
    const Vec2 p[3] = {a, b, c};
    for (uint32_t k = 0; k < 3; k++) {
        m_vertices[n + k].x = p[k].x * m_zoom;
        m_vertices[n + k].y = p[k].y * m_zoom;
    }
}
void UiDraw::image(uint32_t srv, float x, float y, float w, float h, Colour c, Vec2 uv0, Vec2 uv1) {
    const Colour q[4] = {c, c, c, c};
    quad(x * m_zoom, y * m_zoom, w * m_zoom, h * m_zoom, uv0, uv1, q, {}, 4 | srv << 4);
}
void UiDraw::imageTurned(uint32_t srv, Vec2 centre, float half, float angle, Vec2 uvCentre, float uvHalf, Colour c) {
    uint32_t n = uint32_t(m_vertices.size());
    const Colour q[4] = {c, c, c, c};
    centre = centre * m_zoom;
    half *= m_zoom;
    quad(centre.x - half, centre.y - half, 2 * half, 2 * half, {-uvHalf, -uvHalf}, {uvHalf, uvHalf}, q, {}, 4 | srv << 4);
    float cs = std::cos(angle), sn = std::sin(angle);
    for (uint32_t k = 0; k < 4; k++) {
        Vertex& v = m_vertices[n + k];
        float u = v.u, w = v.v;
        v.u = uvCentre.x + u * cs - w * sn;
        v.v = uvCentre.y + u * sn + w * cs;
    }
}

const UiDraw::Glyph& UiDraw::glyph(Font font, int pixels, uint32_t code) {
    uint64_t key = uint64_t(font) << 48 | uint64_t(pixels) << 32 | code;
    auto it = m_glyphs.find(key);
    if (it != m_glyphs.end()) return it->second;
    Glyph g;
    const Face& f = m_face[int(font)];
    float scale = stbtt_ScaleForMappingEmToPixels(f.info.get(), float(pixels));
    g.index = stbtt_FindGlyphIndex(f.info.get(), int(code));
    int advance, bearing, x0, y0, x1, y1;
    stbtt_GetGlyphHMetrics(f.info.get(), g.index, &advance, &bearing);
    stbtt_GetGlyphBitmapBox(f.info.get(), g.index, scale, scale, &x0, &y0, &x1, &y1);
    g.advance = float(advance) * scale;
    int w = x1 - x0, h = y1 - y0;
    if (w > 0 && h > 0) {
        if (m_penX + w + 1 >= kAtlas) {
            m_penX = 1;
            m_penY += m_row + 1;
            m_row = 0;
        }
        if (m_penY + h + 1 >= kAtlas) {
            m_full = true; // this letter is missing for one frame
        } else {
            stbtt_MakeGlyphBitmap(f.info.get(), &m_pixels[size_t(m_penY) * kAtlas + size_t(m_penX)], w, h, kAtlas, scale, scale, g.index);
            g.u0 = float(m_penX) / kAtlas;
            g.v0 = float(m_penY) / kAtlas;
            g.u1 = float(m_penX + w) / kAtlas;
            g.v1 = float(m_penY + h) / kAtlas;
            g.x = float(x0);
            g.y = float(y0);
            g.w = float(w);
            g.h = float(h);
            m_penX += w + 1;
            m_row = std::max(m_row, h);
            m_dirty = true;
        }
    }
    return m_glyphs[key] = g;
}

float UiDraw::width(Font f, float size, const std::string& s, float spacing) {
    int pixels = std::max(int(size * m_zoom + 0.5f), 4);
    spacing *= m_zoom;
    const stbtt_fontinfo* info = m_face[int(f)].info.get();
    float scale = stbtt_ScaleForMappingEmToPixels(info, float(pixels)), w = 0;
    int last = 0;
    for (size_t i = 0; i < s.size();) {
        const Glyph& g = glyph(f, pixels, nextLetter(s, i));
        if (last) w += float(stbtt_GetGlyphKernAdvance(info, last, g.index)) * scale;
        w += g.advance + spacing;
        last = g.index;
    }
    return s.empty() ? 0 : (w - spacing) / m_zoom;
}

float UiDraw::write(Font f, float size, float x, float y, const std::string& s, Colour c, Align align, float spacing, bool equal) {
    int pixels = std::max(int(size * m_zoom + 0.5f), 4);
    const Face& face = m_face[int(f)];
    float scale = stbtt_ScaleForMappingEmToPixels(face.info.get(), float(pixels)), wide = 0;
    if (equal)
        for (char d = '0'; d <= '9'; d++) wide = std::max(wide, glyph(f, pixels, uint32_t(d)).advance);
    float total = 0;
    if (equal) {
        for (size_t i = 0; i < s.size();) {
            uint32_t code = nextLetter(s, i);
            total += code >= '0' && code <= '9' ? wide : glyph(f, pixels, code).advance;
        }
    } else {
        total = width(f, size, s, spacing) * m_zoom;
    }
    x *= m_zoom, y *= m_zoom, spacing *= m_zoom;
    if (align == Align::Centre) x -= total * 0.5f;
    if (align == Align::Right) x -= total;
    float pen = x, base = std::round(y + face.capital * float(pixels));
    int last = 0;
    const Colour q[4] = {c, c, c, c};
    for (size_t i = 0; i < s.size();) {
        uint32_t code = nextLetter(s, i);
        Glyph g = glyph(f, pixels, code);
        float step = g.advance, shift = 0;
        if (equal && code >= '0' && code <= '9') {
            shift = (wide - step) * 0.5f;
            step = wide;
        } else if (last && !equal) {
            pen += float(stbtt_GetGlyphKernAdvance(face.info.get(), last, g.index)) * scale;
        }
        if (g.w > 0) quad(std::round(pen + shift) + g.x, base + g.y, g.w, g.h, {g.u0, g.v0}, {g.u1, g.v1}, q, {}, 0);
        pen += step + spacing;
        last = g.index;
    }
    return total / m_zoom;
}
float UiDraw::text(Font f, float size, float x, float y, const std::string& s, Colour c, Align align, float spacing) { return write(f, size, x, y, s, c, align, spacing, false); }
float UiDraw::digits(Font f, float size, float x, float y, const std::string& s, Colour c, Align align) { return write(f, size, x, y, s, c, align, 0, true); }

float UiDraw::paragraph(Font f, float size, float x, float y, float w, const std::string& s, Colour c, float lineHeight) {
    std::string line, word;
    float top = y;
    auto flush = [&] {
        if (!line.empty()) text(f, size, x, y, line, c);
        y += size * lineHeight;
        line.clear();
    };
    auto put = [&] {
        if (word.empty()) return;
        std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && width(f, size, longer) > w) {
            flush();
            line = word;
        } else {
            line = longer;
        }
        word.clear();
    };
    for (char ch : s) {
        if (ch == ' ' || ch == '\n') {
            put();
            if (ch == '\n') flush();
        } else {
            word += ch;
        }
    }
    put();
    if (!line.empty()) flush();
    return y - top;
}

} // namespace gcs

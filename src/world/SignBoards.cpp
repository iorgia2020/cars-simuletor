#include "world/SignBoards.h"
#include "core/Files.h"
#include "core/Log.h"
#include <cstring>

namespace gcs {

namespace {
// The numbers of tools/build_props.py and shaders/prop.hlsl
enum Material { kSteel = 0, kPaint = 1, kSign = 7, kBoard = 13, kLitBoard = 14, kLed = 15 };
// The kinds of src/world/map/Planting.cpp
enum Kind { kFuel = 10, kParking, kHotel, kFood, kMarket, kPharmacy, kDealer, kWorkshop, kTown, kDirection, kPort = 21, kBeach, kSight, kStreet = 31, kFuelSign = 90 };

constexpr Vec3 kWhite{0.80f, 0.80f, 0.79f}, kBlack{0.012f, 0.012f, 0.013f}, kYellow{0.90f, 0.60f, 0.03f}, kBlue{0.006f, 0.048f, 0.21f}, kGreen{0.0f, 0.105f, 0.045f}, kBrown{0.115f, 0.042f, 0.014f},
    kGrey{0.27f, 0.28f, 0.29f}, kZinc{0.50f, 0.52f, 0.53f};

std::vector<uint32_t> decode(const std::string& s) { // UTF-8
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = uint8_t(s[i]);
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        uint32_t v = n == 1 ? c : uint32_t(c & (0x7F >> n));
        for (int k = 1; k < n && i + size_t(k) < s.size(); k++) v = v << 6 | (uint8_t(s[i + size_t(k)]) & 0x3Fu);
        out.push_back(v);
        i += size_t(n);
    }
    return out;
}

std::string capitals(const std::string& s) { // of Greek and Latin letters, without accents
    static const std::pair<const char*, const char*> greek[] = {{"ά", "Α"}, {"έ", "Ε"}, {"ή", "Η"}, {"ί", "Ι"}, {"ό", "Ο"}, {"ύ", "Υ"}, {"ώ", "Ω"}, {"ϊ", "Ϊ"}, {"ϋ", "Ϋ"}, {"ΐ", "Ϊ"}, {"ΰ", "Ϋ"}, {"ς", "Σ"}, {"Ά", "Α"}, {"Έ", "Ε"}, {"Ή", "Η"}, {"Ί", "Ι"}, {"Ό", "Ο"}, {"Ύ", "Υ"}, {"Ώ", "Ω"},
        {"α", "Α"}, {"β", "Β"}, {"γ", "Γ"}, {"δ", "Δ"}, {"ε", "Ε"}, {"ζ", "Ζ"}, {"η", "Η"}, {"θ", "Θ"}, {"ι", "Ι"}, {"κ", "Κ"}, {"λ", "Λ"}, {"μ", "Μ"}, {"ν", "Ν"}, {"ξ", "Ξ"}, {"ο", "Ο"}, {"π", "Π"}, {"ρ", "Ρ"}, {"σ", "Σ"}, {"τ", "Τ"}, {"υ", "Υ"}, {"φ", "Φ"}, {"χ", "Χ"}, {"ψ", "Ψ"}, {"ω", "Ω"}};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (uint8_t(s[i]) < 0x80) {
            out += char(std::toupper(uint8_t(s[i++])));
            continue;
        }
        const size_t n = uint8_t(s[i]) < 0xE0 ? 2 : (uint8_t(s[i]) < 0xF0 ? 3 : 4);
        std::string c = s.substr(i, n);
        for (const auto& g : greek)
            if (c == g.first) c = g.second;
        out += c, i += n;
    }
    return out;
}

uint32_t hashOf(float x, float z) {
    uint32_t h = uint32_t(int(x * 8)) * 374761393u + uint32_t(int(z * 8)) * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}

gr::V3 mapPoint(Vec3 v) { return {v.x, v.y, v.z}; }

struct Outline { // corners counter-clockwise, seen from the front
    std::vector<Vec2> p;
};
Outline rounded(float w, float h, float r, int steps = 4) {
    Outline o;
    r = std::min({r, w * 0.5f, h * 0.5f});
    const float cx[4] = {1, -1, -1, 1}, cy[4] = {1, 1, -1, -1};
    for (int c = 0; c < 4; c++)
        for (int k = 0; k <= steps; k++) {
            float a = radians(90.0f * (float(c) + float(k) / float(steps)));
            o.p.push_back({cx[c] * (w * 0.5f - r) + std::cos(a) * r, cy[c] * (h * 0.5f - r) + std::sin(a) * r});
        }
    return o;
}

class Painter { // draws on a plane in the square: x to the right, y up, z towards the reader
public:
    Painter(MeshData& boards, MeshData& letters, const SignFont& font) : m_boards(boards), m_letters(letters), m_font(font) {}
    void stand(Vec3 origin, float yaw) { // yaw: direction of z as in the map builder
        m_origin = origin;
        m_x = {std::cos(yaw), 0, -std::sin(yaw)};
        m_z = {std::sin(yaw), 0, std::cos(yaw)};
    }
    Vec3 at(float x, float y, float z) const { return m_origin + m_x * x + Vec3{0, y, 0} + m_z * z; }

    uint32_t corner(MeshData& m, Vec3 p, Vec3 n, Vec3 colour, Vec2 uv, float material, float number) const {
        Vertex v{};
        v.position[0] = p.x, v.position[1] = p.y, v.position[2] = p.z;
        packNormal(n.x, n.y, n.z, v.normal);
        const float c[3] = {colour.x, colour.y, colour.z};
        for (int i = 0; i < 3; i++) v.colour[i] = uint8_t(std::sqrt(saturate(c[i])) * 255.0f + 0.5f);
        v.colour[3] = 255;
        v.uv0[0] = uv.x, v.uv0[1] = uv.y;
        v.uv1[0] = material, v.uv1[1] = number;
        m.vertices.push_back(v);
        return uint32_t(m.vertices.size() - 1);
    }
    void triangle(MeshData& m, uint32_t a, uint32_t b, uint32_t c) const { m.indices.insert(m.indices.end(), {a, b, c}); }

    // Flat shape around (x, y) at the depth z, seen from the front (or with back = true from behind)
    void face(const Outline& o, float x, float y, float z, Vec3 colour, float material, float number, bool back = false) const {
        Vec3 n = back ? -m_z : m_z;
        uint32_t first = corner(m_boards, at(x, y, z), n, colour, {0, 0}, material, number);
        for (Vec2 q : o.p) corner(m_boards, at(x + q.x, y + q.y, z), n, colour, q, material, number);
        uint32_t count = uint32_t(o.p.size());
        for (uint32_t i = 0; i < count; i++) {
            uint32_t a = first + 1 + i, b = first + 1 + (i + 1) % count;
            back ? triangle(m_boards, first, b, a) : triangle(m_boards, first, a, b);
        }
    }
    // The same with one of the pictures of road signs
    void picture(const Outline& o, float x, float y, float size, float number) const {
        uint32_t first = corner(m_boards, at(x, y, 0), m_z, kWhite, {0.5f, 0.5f}, kSign, number), count = uint32_t(o.p.size());
        for (Vec2 v : o.p) corner(m_boards, at(x + v.x, y + v.y, 0), m_z, kWhite, {v.x / size + 0.5f, 0.5f - v.y / size}, kSign, number);
        for (uint32_t i = 0; i < count; i++) triangle(m_boards, first, first + 1 + i, first + 1 + (i + 1) % count);
    }
    void ring(const Outline& outer, const Outline& inner, float x, float y, float z, Vec3 colour, float material, float number) const {
        uint32_t first = uint32_t(m_boards.vertices.size()), count = uint32_t(outer.p.size());
        for (uint32_t i = 0; i < count; i++) {
            corner(m_boards, at(x + outer.p[i].x, y + outer.p[i].y, z), m_z, colour, outer.p[i], material, number);
            corner(m_boards, at(x + inner.p[i].x, y + inner.p[i].y, z), m_z, colour, inner.p[i], material, number);
        }
        for (uint32_t i = 0; i < count; i++) {
            uint32_t a = first + i * 2, b = first + (i + 1) % count * 2;
            triangle(m_boards, a, b, b + 1);
            triangle(m_boards, a, b + 1, a + 1);
        }
    }
    void edge(const Outline& o, float x, float y, float z0, float z1, Vec3 colour, float material, float number) const {
        for (size_t i = 0; i < o.p.size(); i++) {
            Vec2 a = o.p[i], b = o.p[(i + 1) % o.p.size()], d = b - a;
            if (d.x * d.x + d.y * d.y < 1e-8f) continue;
            Vec3 n = normalize(m_x * d.y + Vec3{0, -d.x, 0});
            uint32_t p = corner(m_boards, at(x + a.x, y + a.y, z0), n, colour, a, material, number), q = corner(m_boards, at(x + b.x, y + b.y, z0), n, colour, b, material, number);
            uint32_t r = corner(m_boards, at(x + b.x, y + b.y, z1), n, colour, b, material, number), s = corner(m_boards, at(x + a.x, y + a.y, z1), n, colour, a, material, number);
            triangle(m_boards, p, q, r);
            triangle(m_boards, p, r, s);
        }
    }
    // A board of sheet metal: coloured field, thin edge line, grey back
    void board(float x, float y, float w, float h, Vec3 field, Vec3 line, float material, float thick = 0.03f, float radius = 0.06f) const {
        const float outside = 0.022f, width = 0.022f;
        Outline a = rounded(w, h, radius), b = rounded(w - outside * 2, h - outside * 2, radius - outside * 0.6f), c = rounded(w - (outside + width) * 2, h - (outside + width) * 2, radius - outside);
        ring(a, b, x, y, 0, field, material, 0);
        ring(b, c, x, y, 0, line, material, 0);
        face(c, x, y, 0, field, material, 0);
        face(a, x, y, -thick, kGrey, kPaint, 0.5f, true);
        edge(a, x, y, -thick, 0, kGrey, kPaint, 0.45f);
    }
    void pole(float x, float z, float height, float r = 0.038f) const {
        const int sides = 10;
        for (int i = 0; i < sides; i++) {
            float a = 2 * kPi * float(i) / sides, b = 2 * kPi * float(i + 1) / sides;
            auto put = [&](float t, float y) { return corner(m_boards, at(x + std::cos(t) * r, y, z + std::sin(t) * r), m_x * std::cos(t) + m_z * std::sin(t), kZinc, {t * r, y}, kSteel, 0); };
            uint32_t p = put(a, -0.3f), q = put(b, -0.3f), s = put(b, height), t = put(a, height);
            triangle(m_boards, p, t, s);
            triangle(m_boards, p, s, q);
        }
    }

    float width(const std::string& s, float size) const { return m_font.width(s) * size; }
    // align: 0 left, 0.5 middle, 1 right; y: the line the letters stand on
    void write(const std::string& s, float x, float y, float z, float size, float align, Vec3 ink, float narrow = 1, float glow = 0) const {
        x -= width(s, size) * narrow * align;
        for (uint32_t code : decode(s)) {
            const SignFont::Letter* l = m_font.letter(code);
            if (!l) continue;
            if (l->right > l->left) {
                uint32_t a = corner(m_letters, at(x + l->left * size * narrow, y + l->bottom * size, z), m_z, ink, {l->u0, l->v1}, glow, 0);
                uint32_t b = corner(m_letters, at(x + l->right * size * narrow, y + l->bottom * size, z), m_z, ink, {l->u1, l->v1}, glow, 0);
                uint32_t c = corner(m_letters, at(x + l->right * size * narrow, y + l->top * size, z), m_z, ink, {l->u1, l->v0}, glow, 0);
                uint32_t d = corner(m_letters, at(x + l->left * size * narrow, y + l->top * size, z), m_z, ink, {l->u0, l->v0}, glow, 0);
                triangle(m_letters, a, b, c);
                triangle(m_letters, a, c, d);
            }
            x += l->advance * size * narrow;
        }
    }

private:
    MeshData &m_boards, &m_letters;
    const SignFont& m_font;
    Vec3 m_origin, m_x, m_z;
};

struct Line {
    std::string arrow, greek, latin;
};
// "↑ Greek  Latin"; the first letter of the whole text tells the kind of road
std::vector<Line> destinations(const std::string& text) {
    std::vector<Line> out;
    size_t start = 1;
    while (start < text.size()) {
        size_t end = std::min(text.find('\n', start), text.size());
        std::string s = text.substr(start, end - start);
        start = end + 1;
        Line l;
        size_t space = s.find(' ');
        if (space == std::string::npos) continue;
        l.arrow = s.substr(0, space);
        s = s.substr(space + 1);
        size_t two = s.find("  ");
        l.greek = s.substr(0, two);
        if (two != std::string::npos) l.latin = s.substr(two + 2);
        out.push_back(l);
    }
    return out;
}

Vec3 brandColour(const std::string& name, uint32_t h) {
    auto has = [&](const char* s) { return name.find(s) != std::string::npos; };
    if (has("hell")) return {0.74f, 0.46f, 0.01f};
    if (has("BP") || has("bp")) return {0.0f, 0.20f, 0.05f};
    if (has("EKO") || has("ΕΚΟ")) return {0.0f, 0.075f, 0.30f};
    if (has("AVIN") || has("Avin") || has("ΑΒΙΝ")) return {0.52f, 0.03f, 0.02f};
    if (has("REVOIL") || has("Revoil") || has("evoil")) return {0.02f, 0.16f, 0.36f};
    if (has("egean") || has("AEGEAN")) return {0.0f, 0.10f, 0.28f};
    if (has("ELIN") || has("Elin") || has("ΕΛΙΝ")) return {0.55f, 0.10f, 0.01f};
    if (has("etoil") || has("JETOIL")) return {0.50f, 0.02f, 0.02f};
    static const Vec3 other[] = {{0.0f, 0.08f, 0.26f}, {0.42f, 0.02f, 0.02f}, {0.0f, 0.15f, 0.08f}, {0.50f, 0.20f, 0.01f}};
    return other[h & 3];
}
} // namespace

void SignFont::load() {
    Bytes b;
    if (!files::read(files::data("props/signfont.bin"), b) || b.size() < 8) fatal("data/props/signfont.bin is missing. Unpack the whole folder of the game again.");
    uint32_t n;
    memcpy(&n, b.data(), 4);
    for (uint32_t i = 0; i < n && 8 + size_t(i + 1) * 40 <= b.size(); i++) {
        uint32_t code;
        float v[9];
        memcpy(&code, &b[8 + size_t(i) * 40], 4);
        memcpy(v, &b[12 + size_t(i) * 40], 36);
        m_letters[code] = {v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]};
    }
}

const SignFont::Letter* SignFont::letter(uint32_t code) const {
    auto it = m_letters.find(code);
    if (it == m_letters.end() && code == 0x2019) it = m_letters.find('\'');
    return it == m_letters.end() ? nullptr : &it->second;
}

float SignFont::width(const std::string& text) const {
    float w = 0;
    for (uint32_t c : decode(text))
        if (const Letter* l = letter(c)) w += l->advance;
    return w;
}

float fuelPrice(int product, uint32_t station) {
    static const float base[] = {1.739f, 1.949f, 1.549f, 0.949f};
    int cents = int(station >> (product * 3) & 7) - 3;
    return base[std::clamp(product, 0, 3)] + 0.01f * float(cents);
}

void buildSigns(gr::Cell2& cell, const SignFont& font, const std::function<std::string(uint32_t)>& text, MeshData& boards, MeshData& letters) {
    Painter p(boards, letters, font);
    const float on = 0.004f; // letters lie a little in front of the board
    for (const gr::Cell::Lab& l : cell.labs) {
        std::string name = text(l.name);
        Vec3 q{l.p.x, l.p.y, l.p.z};
        uint32_t h = hashOf(q.x, q.z);
        if (l.kind == kDirection) {
            std::vector<Line> lines = destinations(name);
            if (lines.empty()) continue;
            const float greek = 0.29f, latin = 0.235f, gap = 0.17f, arrow = 0.40f;
            float widest = 0, high = gap;
            for (const Line& n : lines) {
                widest = std::max({widest, p.width(n.greek, greek), p.width(n.latin, latin)});
                high += (n.latin.empty() ? 0.40f : 0.66f) + 0.06f;
            }
            float narrow = std::min(1.0f, 3.9f / widest), w = std::max(widest * narrow + arrow + 0.42f, 1.5f), big = name[0] == 'G' ? 1.3f : 1.0f;
            Vec3 out{-std::cos(l.yaw), 0, std::sin(l.yaw)}; // away from the road
            float shift = std::max(w * big * 0.5f - 1.5f, 0.0f);
            while (shift > -1 && cell.built(mapPoint(q + out * (shift + w * big * 0.5f + 0.3f)))) shift -= 0.5f; // not into a house
            if (shift <= -1) continue;
            q = q + out * shift;
            p.stand(q, l.yaw + kPi);
            float bottom = 1.75f, top = bottom + high * big;
            for (float s : {-1.0f, 1.0f}) p.pole(s * w * big * 0.32f, -0.075f, top - 0.06f, 0.045f);
            Vec3 field = name[0] == 'G' ? kGreen : kBlue;
            p.board(0, (bottom + top) * 0.5f, w * big, high * big, field, kWhite, kBoard, 0.03f, 0.09f);
            float y = top - gap * 0.75f * big, x = -w * big * 0.5f + 0.13f * big;
            for (const Line& n : lines) {
                float row = n.latin.empty() ? 0.40f : 0.66f, middle = y - row * 0.5f * big;
                bool right = n.arrow == "→" || n.arrow == "↗";
                float ax = right ? -x - arrow * big * 0.98f : x, tx = right ? x + 0.03f : x + (arrow + 0.09f) * big;
                p.write(n.arrow, ax, middle - 0.13f * big, on, 0.38f * big, 0, kWhite);
                if (n.latin.empty()) {
                    p.write(n.greek, tx, middle - 0.10f * big, on, greek * big, 0, kYellow, narrow);
                } else {
                    p.write(n.greek, tx, middle + 0.075f * big, on, greek * big, 0, kYellow, narrow);
                    p.write(n.latin, tx, middle - 0.225f * big, on, latin * big, 0, kWhite, narrow);
                }
                y -= (row + 0.06f) * big;
            }
        } else if (l.kind == kTown || l.kind == kPort || l.kind == kBeach || l.kind == kSight) {
            size_t cut = name.find('\n');
            std::string greek = name.substr(0, cut), latin = cut == std::string::npos ? "" : name.substr(cut + 1);
            if (latin == "~") latin.clear();
            if (greek.empty()) continue;
            bool town = l.kind == kTown;
            float size = town ? 0.33f : 0.24f, small = size * 0.78f, w = std::max({p.width(greek, size), p.width(latin, small), 0.9f});
            float narrow = std::min(1.0f, 3.6f / w), high = latin.empty() ? size * 1.9f : size * 3.05f;
            w = w * narrow + size * 1.3f;
            if (town) {
                Vec3 out{-std::cos(l.yaw), 0, std::sin(l.yaw)};
                float shift = std::max(w * 0.5f - 0.9f, 0.0f);
                while (shift > 0 && cell.built(mapPoint(q + out * (shift + w * 0.5f + 0.3f)))) shift = std::max(shift - 0.4f, 0.0f);
                q = q + out * shift;
            }
            p.stand(q, town ? l.yaw + kPi : l.yaw);
            float bottom = town ? 1.55f : 1.9f;
            for (float s : {-1.0f, 1.0f}) p.pole(s * w * 0.30f, -0.07f, bottom + high - 0.05f);
            p.board(0, bottom + high * 0.5f, w, high, town ? kWhite : l.kind == kSight ? kBrown : kBlue, town ? kBlack : kWhite, kBoard);
            Vec3 ink = town ? kBlack : l.kind == kSight ? kWhite : kYellow, ink2 = town ? kBlack : kWhite;
            if (latin.empty()) {
                p.write(greek, 0, bottom + high * 0.5f - size * 0.34f, on, size, 0.5f, ink, narrow);
            } else {
                p.write(greek, 0, bottom + high * 0.60f, on, size, 0.5f, ink, narrow);
                p.write(latin, 0, bottom + high * 0.18f, on, small, 0.5f, ink2, narrow);
            }
        } else if (l.kind == kStreet) { // the blue plates with the name of the street, on a thin black post
            if (size_t cut = name.find('\n'); cut != std::string::npos) name.resize(cut);
            if (name.empty()) continue;
            const bool avenue = name.rfind("Λεωφόρος ", 0) == 0;
            if (avenue) name = name.substr(std::string("Λεωφόρος ").size());
            const std::string big = capitals(name), small = avenue ? "ΛΕΩΦΟΡΟΣ" : "ΟΔΟΣ";
            const float size = 0.115f, w0 = p.width(big, size), narrow = std::clamp(1.05f / std::max(w0, 0.1f), 0.55f, 1.0f), w = std::max(w0 * narrow + 0.12f, 0.55f), high = 0.25f;
            p.stand(q, l.yaw);
            p.pole(-w * 0.5f - 0.03f, 0, 2.95f, 0.030f);
            for (int side = 0; side < 2; side++) {
                p.stand(q, l.yaw + (side ? kPi : 0.0f));
                const float x = 0;
                Outline o = rounded(w, high, 0.01f, 1);
                p.face(o, x, 2.78f, 0.010f, {0.008f, 0.105f, 0.36f}, kPaint, 0.35f);
                p.edge(o, x, 2.78f, 0, 0.010f, kGrey, kPaint, 0.4f);
                p.write(small, x - w * 0.5f + 0.06f, 2.835f, 0.012f, 0.050f, 0, kWhite);
                p.write(big, x - w * 0.5f + 0.06f, 2.69f, 0.012f, size, 0, kWhite, narrow);
            }
        } else if (l.kind == kParking) {
            p.stand(q, l.yaw);
            p.pole(0, -0.05f, 2.75f, 0.032f);
            Outline o = rounded(0.60f, 0.60f, 0.04f);
            p.picture(o, 0, 2.40f, 0.60f, 6);
            p.face(o, 0, 2.40f, -0.012f, kGrey, kPaint, 0.5f, true);
            p.edge(o, 0, 2.40f, -0.012f, 0, kGrey, kPaint, 0.45f);
        } else if (l.kind >= kHotel && l.kind <= kWorkshop) {
            size_t cut = name.find('\n');
            if (cut != std::string::npos) name.resize(cut);
            if (name.empty()) continue;
            struct Look {
                Vec3 field, ink;
            };
            static const Look hotel[] = {{{0.010f, 0.022f, 0.060f}, {0.75f, 0.55f, 0.25f}}, {{0.70f, 0.68f, 0.62f}, {0.06f, 0.045f, 0.03f}}};
            static const Look food[] = {{{0.010f, 0.060f, 0.200f}, kWhite}, {{0.090f, 0.045f, 0.020f}, {0.80f, 0.66f, 0.42f}}, {{0.70f, 0.69f, 0.65f}, {0.010f, 0.070f, 0.22f}}, {{0.020f, 0.022f, 0.024f}, kWhite}};
            static const Look market[] = {{{0.420f, 0.012f, 0.014f}, kWhite}, {{0.008f, 0.110f, 0.035f}, kWhite}, {{0.60f, 0.42f, 0.02f}, {0.02f, 0.02f, 0.02f}}};
            static const Look dealer[] = {{{0.62f, 0.63f, 0.64f}, {0.02f, 0.02f, 0.022f}}, {{0.015f, 0.016f, 0.018f}, kWhite}};
            static const Look workshop[] = {{{0.55f, 0.36f, 0.02f}, kBlack}, {{0.020f, 0.050f, 0.150f}, kWhite}};
            Look look = l.kind == kHotel ? hotel[h & 1] : l.kind == kFood ? food[h & 3] : l.kind == kMarket ? market[h % 3] : l.kind == kPharmacy ? Look{{0.0f, 0.145f, 0.045f}, kWhite} : l.kind == kDealer ? dealer[h & 1] : workshop[h & 1];
            bool band = l.wide > 0; // it covers the place above a shop window
            float size = band ? 0.32f : 0.34f, high = band ? 0.53f : 0.56f, w = p.width(name, size), narrow = std::min(1.0f, (band ? l.wide - 0.25f : 4.2f) / std::max(w, 0.1f));
            if (narrow < 0.62f) { // a long name: smaller letters
                size *= narrow / 0.62f;
                narrow = 0.62f;
            }
            w = band ? l.wide : std::max(w * narrow + 0.42f, 1.7f);
            p.stand(q, l.yaw);
            bool lit = (h >> 5 & 3) != 0; // from inside, at night
            p.board(0, 0, w, high, look.field, look.field, lit ? kLitBoard : kPaint, 0.10f, 0.03f);
            p.write(name, 0, -size * 0.34f, on, size, 0.5f, look.ink, narrow, lit ? 1.0f : 0.0f);
            if (l.kind == kPharmacy) { // green cross that sticks out of the wall
                Vec3 o = p.at(-w * 0.5f - 0.10f, 0.75f, 0.42f);
                p.stand(o, l.yaw + kPi * 0.5f);
                for (int side = 0; side < 2; side++) {
                    for (Vec2 b : {Vec2{0.66f, 0.22f}, Vec2{0.22f, 0.66f}}) {
                        Outline c = rounded(b.x, b.y, 0.01f, 1);
                        p.face(c, 0, 0, 0.06f + (b.x < b.y ? 0.001f : 0), {0.02f, 0.62f, 0.16f}, kLed, 0);
                        p.edge(c, 0, 0, 0, 0.06f, kBlack, kPaint, 0.4f);
                    }
                    p.stand(o, l.yaw - kPi * 0.5f);
                }
            }
        } else if (l.kind == kFuel || l.kind == kFuelSign) {
            size_t cut = name.find('\n');
            if (cut != std::string::npos) name.resize(cut);
            Vec3 colour = brandColour(name, h);
            if (name.empty()) name = "ΚΑΥΣΙΜΑ";
            auto place = [&](int kind, Vec3 v, float yaw) {
                float c = std::cos(yaw), s = std::sin(yaw);
                auto& t = cell.inst[kind].t;
                t.insert(t.end(), {c, 0, s, v.x, 0, 1, 0, v.y, -s, 0, c, v.z, colour.x, colour.y, colour.z, 0});
            };
            bool pale = colour.x > 0.5f && colour.y > 0.3f;
            Vec3 ink = pale ? Vec3{0.45f, 0.01f, 0.01f} : kWhite;
            p.stand(q, l.yaw);
            float narrow = std::min(1.0f, 10.0f / std::max(p.width(name, 0.52f), 0.1f));
            if (l.kind == kFuel) {
                place(gr::I_FUEL, q, l.yaw);
                p.write(name, 0, 5.05f, 4.04f + on, 0.52f, 0.5f, ink, narrow, 1);
            }
            Vec3 t = l.kind == kFuel ? p.at(-7.4f, 0, 3.2f) : q;
            place(gr::I_TOTEM, t, l.yaw + kPi * 0.5f);
            for (float side : {0.5f, -0.5f}) { // both faces look along the road
                p.stand(t, l.yaw + kPi * side);
                float n = std::min(1.0f, 1.55f / std::max(p.width(name, 0.34f), 0.1f));
                p.write(name, 0, 4.55f, 0.15f + on, 0.34f, 0.5f, ink, n, 1);
                static const char* const products[] = {"95", "100", "DIESEL", "LPG"};
                for (int k = 0; k < 4; k++) {
                    float y = 3.16f - 0.74f * float(k);
                    p.write(products[k], -0.74f, y, 0.158f + on, 0.24f, 0, kWhite, k == 2 ? 0.72f : 1.0f, 1);
                    p.write(format("%.3f", double(fuelPrice(k, h))), 0.76f, y - 0.03f, 0.158f + on, 0.40f, 1, {0.95f, 0.14f, 0.02f}, 0.82f, 2);
                }
            }
        }
    }
    for (MeshData* m : {&boards, &letters}) {
        m->lo = {1e9f, 1e9f, 1e9f};
        m->hi = {-1e9f, -1e9f, -1e9f};
        for (const Vertex& v : m->vertices) {
            Vec3 c{v.position[0], v.position[1], v.position[2]};
            m->lo = minv(m->lo, c);
            m->hi = maxv(m->hi, c);
        }
    }
}

} // namespace gcs

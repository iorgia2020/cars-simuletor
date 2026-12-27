#include "world/map/CellBuilder.h"

namespace gr {
typedef std::vector<V2> Poly;

static float parea(const Poly& p) {
    float a = 0;
    for (size_t i = 0; i < p.size(); i++) {
        const V2 &u = p[i], &v = p[(i + 1) % p.size()];
        a += u.x * v.y - v.x * u.y;
    }
    return a * .5f;
}

static bool inside(const Poly& p, float x, float y) {
    bool r = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) r = !r;
    return r;
}

static void ears(const Poly& p, std::vector<int>& out) { // ring with positive area
    int n = (int)p.size();
    std::vector<int> v(n);
    for (int i = 0; i < n; i++) v[i] = i;
    int guard = n * n + 8, i = 0;
    auto cr = [&](int a, int b, int c) { return (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x); };
    while (v.size() > 3 && guard-- > 0) {
        int m = (int)v.size();
        int a = v[(i + m - 1) % m], b = v[i % m], c = v[(i + 1) % m];
        bool ok = cr(a, b, c) > 1e-6f;
        if (ok)
            for (int k : v) {
                if (k == a || k == b || k == c) continue;
                if (cr(a, b, k) >= 0 && cr(b, c, k) >= 0 && cr(c, a, k) >= 0) {
                    ok = false;
                    break;
                }
            }
        if (ok || guard < n) {
            out.insert(out.end(), {a, b, c});
            v.erase(v.begin() + i % m);
            if (i >= (int)v.size()) i = 0;
        } else
            i = (i + 1) % m;
    }
    if (v.size() == 3) out.insert(out.end(), {v[0], v[1], v[2]});
}

struct Obb {
    V2 c, u, v;
    float hu, hv;
}; // half sizes, hu >= hv

static Obb obb(const Poly& p) {
    Obb b{};
    float best = 1e18f;
    size_t n = p.size();
    for (size_t i = 0; i < n; i++) {
        V2 d{p[(i + 1) % n].x - p[i].x, p[(i + 1) % n].y - p[i].y};
        float l = std::hypot(d.x, d.y);
        if (l < .3f) continue;
        d.x /= l;
        d.y /= l;
        float a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
        for (auto& q : p) {
            float a = q.x * d.x + q.y * d.y, c = -q.x * d.y + q.y * d.x;
            a0 = std::min(a0, a);
            a1 = std::max(a1, a);
            b0 = std::min(b0, c);
            b1 = std::max(b1, c);
        }
        float ar = (a1 - a0) * (b1 - b0);
        if (ar < best) {
            best = ar;
            float ca = (a0 + a1) * .5f, cb = (b0 + b1) * .5f;
            b.c = {ca * d.x - cb * d.y, ca * d.y + cb * d.x};
            b.u = d;
            b.v = {-d.y, d.x};
            b.hu = (a1 - a0) * .5f;
            b.hv = (b1 - b0) * .5f;
        }
    }
    if (b.hv > b.hu) {
        std::swap(b.hu, b.hv);
        V2 t = b.u;
        b.u = b.v;
        b.v = {-t.x, -t.y};
    }
    return b;
}

static bool convex(const Poly& p) {
    size_t n = p.size();
    for (size_t i = 0; i < n; i++) {
        V2 a = p[i], b = p[(i + 1) % n], c = p[(i + 2) % n];
        if ((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) < -.15f) return false;
    }
    return true;
}

static Poly inset(const Poly& p, float d) {
    size_t n = p.size();
    Poly r(n);
    for (size_t i = 0; i < n; i++) {
        V2 a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n];
        V2 u{b.x - a.x, b.y - a.y}, v{c.x - b.x, c.y - b.y};
        float lu = std::max(std::hypot(u.x, u.y), 1e-4f), lv = std::max(std::hypot(v.x, v.y), 1e-4f);
        V2 nu{-u.y / lu, u.x / lu}, nv{-v.y / lv, v.x / lv};
        float k = 1 + nu.x * nv.x + nu.y * nv.y;
        k = std::max(k, .35f);
        r[i] = {b.x + (nu.x + nv.x) / k * d, b.y + (nu.y + nv.y) / k * d};
    }
    return r;
} // inwards for positive area

struct Pal {
    uint8_t c[4];
};

static const uint8_t PAL[10][8][3] = {
    {{226, 214, 190},
     {232, 224, 206},
     {214, 196, 164},
     {238, 234, 224},
     {222, 190, 150},
     {206, 200, 188},
     {230, 206, 176},
     {240, 230, 206}}, // mainland
    {{224, 218, 204},
     {214, 206, 190},
     {232, 228, 218},
     {206, 196, 176},
     {222, 208, 180},
     {198, 194, 186},
     {236, 230, 212},
     {216, 200, 172}}, // Attica
    {{250, 250, 248},
     {252, 251, 249},
     {248, 248, 246},
     {251, 251, 250},
     {249, 248, 244},
     {252, 252, 251},
     {250, 249, 246},
     {251, 250, 248}}, // Cyclades
    {{244, 240, 228},
     {238, 222, 186},
     {230, 206, 160},
     {248, 246, 240},
     {226, 196, 170},
     {214, 222, 226},
     {244, 232, 206},
     {236, 214, 190}}, // Dodecanese
    {{232, 196, 140},
     {222, 168, 124},
     {238, 214, 166},
     {214, 154, 122},
     {240, 226, 196},
     {228, 182, 150},
     {216, 190, 150},
     {236, 206, 154}}, // Ionian
    {{232, 222, 200}, {222, 202, 166}, {240, 236, 226}, {214, 182, 146}, {226, 206, 180}, {238, 226, 200}, {204, 178, 150}, {244, 240, 232}}, // Crete
    {{176, 170, 158}, {164, 158, 146}, {188, 180, 166}, {214, 204, 184}, {172, 164, 150}, {198, 190, 176}, {158, 152, 142}, {224, 214, 194}}, // Epirus
                                                                                                                                              // stone
    {{222, 206, 176},
     {206, 176, 144},
     {232, 222, 200},
     {212, 186, 150},
     {196, 168, 140},
     {238, 230, 212},
     {226, 200, 164},
     {216, 208, 192}}, // north Aegean
    {{230, 214, 182},
     {224, 198, 156},
     {236, 228, 210},
     {214, 188, 152},
     {238, 218, 178},
     {208, 200, 186},
     {226, 184, 148},
     {240, 234, 220}}, // Macedonia
    {{222, 206, 176},
     {200, 186, 160},
     {232, 222, 200},
     {188, 174, 150},
     {226, 200, 160},
     {214, 206, 190},
     {236, 228, 208},
     {206, 180, 146}}}; // Peloponnese
static const uint8_t AWN[8][3] = {{206, 176, 112}, {58, 106, 72},  {178, 64, 44},  {220, 212, 190},
                                  {196, 140, 70},  {74, 104, 146}, {150, 128, 92}, {212, 190, 150}};

static void flat(Mesh& m, const Poly& p, float y, const uint8_t* col, float mat, float seed = 0) {
    std::vector<int> t;
    ears(p, t);
    int k = (int)m.nv();
    for (auto& q : p) {
        m.v.insert(m.v.end(), {q.x, y, q.y});
        m.n.insert(m.n.end(), {0, 1, 0});
        m.uv.insert(m.uv.end(), {q.x, q.y});
        m.uv2.insert(m.uv2.end(), {mat, seed});
        m.c.insert(m.c.end(), col, col + 4);
    }
    for (size_t i = 0; i + 2 < t.size(); i += 3) m.i.insert(m.i.end(), {k + t[i], k + t[i + 1], k + t[i + 2]});
}

static void wall(Mesh& m, V2 a, V2 b, float y0, float y1, float vb, const uint8_t* col, float sty, float seed, bool real = false) {
    float l = std::hypot(b.x - a.x, b.y - a.y);
    float height = std::max(0.f, std::round((y1 - vb) * 10)); // read by houseFrom in shaders/facade.hlsli
    qd(m, {a.x, y0, a.y}, {b.x, y0, b.y}, {b.x, y1, b.y}, {a.x, y1, a.y}, col, 0, y0 - vb, l, y1 - vb, sty + 64 * height,
       std::floor(seed) + (real ? 1024.f : 0.f) + 2048.f * std::min(8191, (int)std::lround(l * 10)));
} // outside is to the left of a->b for positive area (+Z down)

static void colq(Cell& c, V3 a, V3 b, V3 d, V3 e) {
    for (V3 p : {a, b, d, a, d, e}) c.col.insert(c.col.end(), {p.x, p.y, p.z});
}

static void tris(Mesh& m, V3 a, V3 b, V3 c, const uint8_t* col, float mat, float seed) {
    V3 n = norm(cross(c - a, b - a));
    if (n.y < 0) {
        std::swap(b, c);
        n = n * -1.f;
    }
    int k = (int)m.nv();
    for (V3 p : {a, b, c}) {
        m.v.insert(m.v.end(), {p.x, p.y, p.z});
        m.n.insert(m.n.end(), {n.x, n.y, n.z});
        float along = p.x * -n.z + p.z * n.x;
        float ln = std::max(std::hypot(n.x, n.z), .01f);
        m.uv.insert(m.uv.end(), {along / ln, p.y / ln});
        m.uv2.insert(m.uv2.end(), {mat, seed});
        m.c.insert(m.c.end(), col, col + 4);
    }
    m.i.insert(m.i.end(), {k, k + 1, k + 2});
}

static void hip(Mesh& r, const Obb& o, float ov, float y, float pitch, bool gable, Mesh& w, const uint8_t* tile, const uint8_t* wc, float sty,
                float base, float seed) {
    float hu = o.hu + ov, hv = o.hv + ov, h = hv * pitch, kind = sty == 10 ? 2.f : (sty == 31 ? 5.f : 1.f); // sheet metal, greenhouse, tiles
    auto P = [&](float a, float b, float yy) { return V3{o.c.x + o.u.x * a + o.v.x * b, yy, o.c.y + o.u.y * a + o.v.y * b}; };
    float y0 = y - ov * pitch * .5f;
    V3 A = P(-hu, -hv, y0), B = P(hu, -hv, y0), C = P(hu, hv, y0), D = P(-hu, hv, y0);
    float e = gable ? hu : std::max(hu - hv, 0.f);
    V3 R0 = P(-e, 0, y0 + h), R1 = P(e, 0, y0 + h);
    tris(r, A, B, R1, tile, kind, seed);
    if (e > 0) tris(r, A, R1, R0, tile, kind, seed);
    tris(r, C, D, R0, tile, kind, seed);
    if (e > 0) tris(r, C, R0, R1, tile, kind, seed);
    if (!gable) {
        tris(r, B, C, R1, tile, kind, seed);
        tris(r, D, A, R0, tile, kind, seed);
    } else
        for (int s = -1; s <= 1; s += 2) {
            V3 a = P(s * o.hu, -o.hv, y - .02f), b = P(s * o.hu, o.hv, y - .02f), t = P(s * o.hu, 0, y + o.hv * pitch - .05f);
            V3 n{o.u.x * s, 0, o.u.y * s};
            int k = (int)w.nv();
            if (s < 0) std::swap(a, b);
            {
                V3 cr = cross(t - b, a - b);
                if (dot(cr, n) < 0) std::swap(a, b);
            }
            for (V3 p : {b, a, t}) {
                w.v.insert(w.v.end(), {p.x, p.y, p.z});
                w.n.insert(w.n.end(), {n.x, n.y, n.z});
                w.uv.insert(w.uv.end(), {.1f, 200.f});
                w.uv2.insert(w.uv2.end(), {sty, seed});
                w.c.insert(w.c.end(), wc, wc + 4);
            }
            w.i.insert(w.i.end(), {k, k + 1, k + 2});
        }
    static const uint8_t SF[4] = {214, 204, 186, 255};
    V3 a = A, b = B, c = C, d = D;
    qd(r, b, a, d, c, SF, 0, 0, 1, 1, 2);
    (void)base;
}

static void dome(Mesh& m, V3 c, float r, float drum, const uint8_t* dc, const uint8_t* wc, float mat, int seg = 16) {
    for (int k = 0; k < seg; k++) {
        float a = 6.2831853f * k / seg, b = 6.2831853f * (k + 1) / seg;
        V3 A{std::cos(a), 0, std::sin(a)}, B{std::cos(b), 0, std::sin(b)};
        V3 p = c + A * r, q = c + B * r;
        qd(m, p, q, q + V3{0, drum, 0}, p + V3{0, drum, 0}, wc, 0, 0, 1, 1, 3);
        int R = 6;
        for (int j = 0; j < R; j++) {
            float t0 = 1.5707963f * j / R, t1 = 1.5707963f * (j + 1) / R;
            auto S = [&](V3 d, float t) { return c + d * (r * 1.03f * std::cos(t)) + V3{0, drum + r * .95f * std::sin(t), 0}; };
            V3 v[4] = {S(A, t0), S(B, t0), S(B, t1), S(A, t1)};
            int i0 = (int)m.nv();
            for (int w = 0; w < 4; w++) {
                V3 n = norm(v[w] - (c + V3{0, drum, 0}));
                m.v.insert(m.v.end(), {v[w].x, v[w].y, v[w].z});
                m.n.insert(m.n.end(), {n.x, n.y, n.z});
                bool right = w == 1 || w == 2;
                m.uv.insert(m.uv.end(), {(right ? b : a) * r, (w > 1 ? t1 : t0) * r});
                m.uv2.insert(m.uv2.end(), {mat, 0});
                m.c.insert(m.c.end(), dc, dc + 4);
            }
            m.i.insert(m.i.end(), {i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3});
        }
    }
}

static void crossm(Mesh& m, V3 p, float s) {
    static const uint8_t G[4] = {226, 214, 170, 255};
    boxm(m, p + V3{0, .5f * s, 0}, {.05f * s, 0, 0}, {0, .5f * s, 0}, {0, 0, .05f * s}, G, 3, 0);
    boxm(m, p + V3{0, .66f * s, 0}, {.28f * s, 0, 0}, {0, .05f * s, 0}, {0, 0, .05f * s}, G, 3, 0);
}

static void church(Cell2& c, const Poly& p, const Obb& o0, float y, float y1, int fl, int sty, uint32_t s,
                   int lod) { // Orthodox church: long axis east-west, dome, apse and belfry
    Obb o = o0;
    bool isl = sty == 2 || sty == 3;
    uint8_t W[4] = {250, 250, 248, 255};
    if (!isl) {
        const uint8_t* q = PAL[sty][hash(s) & 7];
        for (int k = 0; k < 3; k++) W[k] = (uint8_t)std::min(255, q[k] + 8);
    }
    if (sty == 6) {
        W[0] = 186;
        W[1] = 178;
        W[2] = 162;
    }
    const double wx = c.ox + (double)o.c.x, wz = c.oz + (double)o.c.y;
    const bool mykonos = sty == 2 && wx > 113000 && wx < 131000 && wz > 98000 && wz < 111000; // there most of the domes are red
    const uint32_t luck = hash(s * 13u + 7u) % 100;
    uint8_t DB[4] = {44, 96, 168, 255}, RD[4] = {168, 58, 44, 255}, TL[4] = {176, 92, 58, 255}, LD[4] = {150, 158, 160, 255};
    const uint8_t* D = isl ? (mykonos ? (luck < 58 ? RD : luck < 80 ? DB : W) : (luck < 70 ? DB : W)) : (sty == 8 || sty == 0 ? LD : TL);
    float cover = isl ? 4.f : (D == LD ? 7.f : 1.f); // painted, lead or tiles
    if (o.u.x < 0) {
        o.u = {-o.u.x, -o.u.y};
        o.v = {-o.v.x, -o.v.y};
    }
    float H = clampf(o.hv * 1.15f + 1.6f, 2.8f, 11.f);
    (void)fl;
    float yt = y1 + H;
    float sd = (float)(hash(s) & 255);
    for (size_t i = 0; i < p.size(); i++) {
        V2 a = p[i], b = p[(i + 1) % p.size()];
        wall(c.wall, a, b, y - 1, yt, y1, W, 20 + (isl ? 1 : 0), sd);
        if (!lod) colq(c, {b.x, y - 1, b.y}, {a.x, y - 1, a.y}, {a.x, yt, a.y}, {b.x, yt, b.y});
    }
    auto P = [&](float a, float b, float h) { return V3{o.c.x + o.u.x * a + o.v.x * b, h, o.c.y + o.u.y * a + o.v.y * b}; };
    V3 U{o.u.x, 0, o.u.y}, V{o.v.x, 0, o.v.y};
    float ar = o.hu * o.hv * 4;
    if (isl) {
        flat(c.roof, p, yt - .12f, W, 3);
    } else
        hip(c.roof, o, .35f, yt, .42f, true, c.wall, TL, W, 20, y1, sd);
    if (isl && ar <= 80 && o.hu > o.hv * 1.15f) { // the small chapels have a barrel vault
        const float r = o.hv * .93f;
        const int arc = lod ? 5 : 10;
        const float x = o.hu - .12f;
        for (int k = 0; k < arc; k++) {
            const float a0 = 3.14159265f * k / arc, a1 = 3.14159265f * (k + 1) / arc, rise = r * .82f;
            auto on = [&](float along, float a) { return P(along, std::cos(a) * r, yt - .1f + std::sin(a) * rise); };
            tris(c.roof, on(-x, a0), on(x, a0), on(x, a1), D, cover, 0), tris(c.roof, on(-x, a0), on(x, a1), on(-x, a1), D, cover, 0);
            for (float e : {-x, x}) { // the white gables
                const V3 m = P(e, 0, yt - .1f), u = on(e, a0), v = on(e, a1);
                qd(c.roof, m, u, v, v, W, 0, 0, 1, 1, 3), qd(c.roof, m, v, u, u, W, 0, 0, 1, 1, 3);
            }
        }
    } else if (ar > 34) {
        float r = clampf(o.hv * (ar > 150 ? .42f : .5f), 1.1f, 5.5f), dr = r * (ar > 150 ? .85f : .5f);
        V3 cc = P(ar > 150 ? o.hu * .12f : 0, 0, yt + (isl ? -.15f : o.hv * .30f));
        if (ar > 150) {
            boxm(c.roof, cc + V3{0, .4f, 0}, U * (r * 1.25f), {0, .9f, 0}, V * (r * 1.25f), W, 3, 8);
            cc.y += 1.2f;
        }
        dome(c.roof, cc, r, dr, D, W, cover, lod ? 10 : 20);
        crossm(c.roof, cc + V3{0, dr + r * .93f, 0}, clampf(r * .5f, .7f, 2.f));
        if (ar > 330)
            for (int q = 0; q < 4; q++) {
                V3 d = P((q & 1 ? 1 : -1) * o.hu * .55f + o.hu * .1f, (q & 2 ? 1 : -1) * o.hv * .55f, yt);
                dome(c.roof, d, r * .42f, r * .7f, D, W, cover, 12);
            }
    }
    if (o.hu > 3)
        for (int k = 0; k < 6; k++) {
            float a = -1.5707963f + 3.14159265f * k / 6, b = -1.5707963f + 3.14159265f * (k + 1) / 6;
            float r = o.hv * .5f;
            V3 x = P(o.hu + std::cos(a) * r, std::sin(a) * r, 0), z = P(o.hu + std::cos(b) * r, std::sin(b) * r, 0);
            wall(c.wall, {x.x, x.z}, {z.x, z.z}, y - 1, yt - H * .28f, y1, W, 21, sd);
            V3 t = P(o.hu, 0, yt - H * .1f);
            x.y = z.y = yt - H * .28f;
            tris(c.roof, x, z, t, isl ? W : TL, isl ? 3.f : 1.f, {});
        }
    float bw = clampf(o.hv * .28f, .5f, 1.9f);
    if (ar > 130) {
        for (int g = 0; g < (ar > 420 ? 2 : 1); g++) {
            V3 q = P(-o.hu + bw * .8f, (g ? -1 : 1) * (o.hv - bw * .8f), 0);
            float h = H + bw * 4.2f;
            boxm(c.roof, {q.x, y1 + (h - 1) * .5f, q.z}, U * bw, {0, (h + 1) * .5f, 0}, V * bw, W, 3, 8);
            for (int k = 0; k < 4; k++)
                boxm(c.roof, V3{q.x, y1 + h + bw * .8f, q.z} + U * (bw * .82f * (k & 1 ? 1 : -1)) + V * (bw * .82f * (k & 2 ? 1 : -1)),
                     U * (bw * .18f), {0, bw * .8f, 0}, V * (bw * .18f), W, 3, 0);
            V3 top{q.x, y1 + h + bw * 1.6f, q.z};
            boxm(c.roof, top + V3{0, .1f, 0}, U * bw, {0, .12f, 0}, V * bw, W, 3, 0);
            dome(c.roof, top + V3{0, .2f, 0}, bw * .8f, .05f, D, W, cover, 10);
            crossm(c.roof, top + V3{0, .2f + bw * .75f, 0}, .9f);
        }
    } else {
        V3 q = P(-o.hu + .22f, 0, yt + (isl ? 0 : o.hv * .42f));
        for (int k = -1; k <= 1; k += 2) boxm(c.roof, q + V * (.55f * k) + V3{0, .7f, 0}, U * .18f, {0, .75f, 0}, V * .16f, W, 3, 0);
        boxm(c.roof, q + V3{0, 1.55f, 0}, U * .2f, {0, .14f, 0}, V * .75f, W, 3, 0);
        crossm(c.roof, q + V3{0, 1.65f, 0}, .7f);
        static const uint8_t BL[4] = {120, 92, 50, 255};
        boxm(c.roof, q + V3{0, 1.0f, 0}, U * .14f, {0, .18f, 0}, V * .14f, BL, 3, 0);
    }
}

static void balcony(Cell2& c, V2 a, V2 b, float y, float dep, uint32_t s, const uint8_t* wc, bool awn,
                    bool last) { // a->b is the wall, outside on its right
    float l = std::hypot(b.x - a.x, b.y - a.y);
    V3 u{(b.x - a.x) / l, 0, (b.y - a.y) / l}, n{u.z, 0, -u.x};
    V3 A{a.x, y, a.y}, B{b.x, y, b.y};
    uint8_t sl[4] = {(uint8_t)std::min(255, wc[0] + 10), (uint8_t)std::min(255, wc[1] + 10), (uint8_t)std::min(255, wc[2] + 10), 255};
    boxm(c.detail, (A + B) * .5f + n * (dep * .5f) + V3{0, -.09f, 0}, u * (l * .5f), {0, .09f, 0}, n * (dep * .5f), sl, 4, 0);
    int ty = hash(s) % 5;
    V3 o0 = A + n * (dep - .05f), o1 = B + n * (dep - .05f);
    V3 h{0, 1.0f, 0};
    float mat = ty == 0 ? 7.f : (ty == 1 ? 4.f : 6.f);
    uint8_t rc[4];
    if (ty == 0) {
        rc[0] = 150;
        rc[1] = 170;
        rc[2] = 176;
    } else if (ty == 1)
        memcpy(rc, sl, 3);
    else {
        static const uint8_t R[3][3] = {{58, 58, 60}, {196, 196, 192}, {92, 74, 54}};
        memcpy(rc, R[ty - 2], 3);
    }
    rc[3] = 255;
    auto rail = [&](V3 p, V3 q) {
        qd(c.rail, q, p, p + h, q + h, rc, len(q - p), 0, 0, 1, mat);
        qd(c.rail, p, q, q + h, p + h, rc, 0, 0, len(q - p), 1, mat);
    };
    rail(o0, o1);
    rail(A, o0);
    rail(o1, B);
    if (mat != 4.f) boxm(c.rail, (o0 + o1) * .5f + h, u * (l * .5f), {0, .025f, 0}, n * .03f, rc, 4, 0);
    if (awn && !last) {
        uint32_t q = hash(s * 31);
        float w = std::min(l, 3.2f + (q & 3));
        float x = (l - w) * ((q >> 4 & 15) / 15.f);
        const uint8_t* k = AWN[(s >> 5) & 7];
        uint8_t ac[4] = {k[0], k[1], k[2], 255};
        V3 p = A + u * x + V3{0, 2.75f, 0}, r = p + u * w;
        V3 dr = n * (dep + .25f) + V3{0, -.75f, 0};
        qd(c.rail, r, p, p + dr, r + dr, ac, w, 0, 0, 1.6f, 8);
        qd(c.rail, p, r, r + dr, p + dr, ac, 0, 0, w, 1.6f, 8);
        V3 f{0, -.28f, 0};
        qd(c.rail, r + dr, p + dr, p + dr + f, r + dr + f, ac, w, 0, 0, .3f, 8);
    }
}

// The layout of windows is the same as in shaders/facade.hlsli: change both together
static float hi(int x, int y, int z) {
    uint32_t q = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2246822519u;
    q ^= q >> 16;
    q *= 0x7feb352du;
    q ^= q >> 15;
    q *= 0x846ca68bu;
    q ^= q >> 16;
    return (float)(q & 0xffffffu) / 16777216.f;
}

// Air conditioners on the balconies and the light of the shops on the pavement
static void fronts(Cell2& c, V2 q, V2 r, float l, float g, float top, int k, bool shop, int fl, int sd) {
    V3 u{(r.x - q.x) / l, 0, (r.y - q.y) / l};
    float yaw = std::atan2(u.z, -u.x), lift = shop ? .9f : 0;
    int s0 = sd & 1023;
    if (shop) {
        int n = l < 1.95f ? 0 : std::max(1, (int)std::floor(l / 3.9f + .5f));
        for (int ix = 0; ix < n; ix += 2) {
            if (hi(ix, 0, s0) < .20f || hi(ix, 0, s0 + 3072) < .18f) continue; // closed or dark
            float x = (ix + .5f) * l / n;
            c.glow.insert(c.glow.end(), {q.x + u.x * x + u.z * .15f, g + lift + 1.3f, q.y + u.z * x - u.x * .15f, yaw});
        }
    }
    if (k != 1 && k != 5) return;
    const float height = 3.05f;
    int n = l < 1.55f ? 0 : std::max(1, (int)std::floor(l / 3.1f + .5f));
    for (int iy = 1; iy < fl; iy++)
        for (int ix = 0; ix < n && ix < 128; ix++) {
            float y = lift + iy * height;
            if (y + height * .76f > top - g - .05f || hi(ix, iy, s0) >= .35f || hi(ix, iy, s0 + 9216) >= .5f) continue;
            add_inst(c, I_AC, {q.x + u.x * (ix + .80f) * l / n, g + y + .28f + 1.5f * (hi(ix, iy, s0 + 10240) > .5f), q.y + u.z * (ix + .80f) * l / n}, yaw, 1, 1, 1, hi(ix, iy, s0 + 11264));
        }
}

// ---------------------------------------------------------------- houses of the Cyclades
static const uint8_t WOODS[5][4] = {{48, 92, 149, 255}, {57, 114, 105, 255}, {140, 54, 48, 255}, {114, 144, 161, 255}, {120, 92, 67, 255}}; // the paints of woodPaint in shaders/facade.hlsli
static const uint8_t* woods(int seed) {
    const float a = hi(0, 0, seed + 8192);
    return WOODS[a < .46f ? 0 : a < .60f ? 1 : a < .74f ? 2 : a < .88f ? 3 : 4];
}

static Poly softened(const Poly& p, float r) { // no corner of these houses is sharp
    Poly out;
    const size_t n = p.size();
    for (size_t i = 0; i < n; i++) {
        const V2 a = p[(i + n - 1) % n], b = p[i], d = p[(i + 1) % n];
        const float l0 = std::hypot(b.x - a.x, b.y - a.y), l1 = std::hypot(d.x - b.x, d.y - b.y);
        const float turn = ((b.x - a.x) * (d.y - b.y) - (b.y - a.y) * (d.x - b.x)) / std::max(l0 * l1, 1e-4f);
        if (turn < .5f || l0 < r * 3 || l1 < r * 3) {
            out.push_back(b);
            continue;
        }
        const V2 u{b.x + (a.x - b.x) * r / l0, b.y + (a.y - b.y) * r / l0}, w{b.x + (d.x - b.x) * r / l1, b.y + (d.y - b.y) * r / l1};
        out.push_back(u);
        out.push_back({u.x * .25f + b.x * .5f + w.x * .25f, u.y * .25f + b.y * .5f + w.y * .25f});
        out.push_back(w);
    }
    return out;
}

static Poly half(const Poly& p, V2 at, V2 n) { // the part of a footprint where (q - at) * n >= 0
    Poly out;
    auto side = [&](V2 q) { return (q.x - at.x) * n.x + (q.y - at.y) * n.y; };
    for (size_t i = 0; i < p.size(); i++) {
        const V2 a = p[i], b = p[(i + 1) % p.size()];
        const float s = side(a), t = side(b);
        if (s >= 0) out.push_back(a);
        if ((s >= 0) != (t >= 0)) out.push_back({a.x + (b.x - a.x) * s / (s - t), a.y + (b.y - a.y) * s / (s - t)});
    }
    return out;
}

// White cubes beside and above each other: a higher and a lower part with a terrace, stairs outside, galleries of painted wood, chimneys, bougainvilleas
static void cycladic(Cell2& c, const Lat& L, const Poly& p, const Obb& ob, float y0, float g, int fl, float height, bool shop, float ar, uint32_t s, int lod) {
    static const uint8_t RW[4] = {250, 250, 248, 255}, REED[4] = {168, 140, 98, 255}, DARK[4] = {60, 58, 56, 255};
    const int seed = (int)(s & 1023);
    const uint8_t* pc = PAL[2][(s >> 3) & 7];
    const uint8_t col[4] = {pc[0], pc[1], pc[2], (uint8_t)std::min(255, fl)};
    const uint8_t* wood = woods(seed);
    const float code = 3.f + (shop ? 40 : 0), fh = 3.05f;
    struct Part {
        Poly p;
        float top; // of its roof
        bool high;
    };
    std::vector<Part> parts;
    V2 at{}, n{};
    float lower = g + height;
    uint32_t luck = hash(s * 77u + 5u);
    const bool split = ob.hu > 3.4f && (fl >= 2 ? ar > 48 : ar > 75 && (luck & 3)) && lod < 2;
    if (split) {
        const float side = luck >> 4 & 1 ? 1.f : -1.f, share = .42f + .26f * ((luck >> 5 & 15) / 15.f); // of the higher part
        n = {ob.u.x * side, ob.u.y * side};
        const float o = ob.hu * (1 - 2 * share);
        at = {ob.c.x + n.x * o, ob.c.y + n.y * o};
        Poly a = half(p, at, n), b = half(p, at, {-n.x, -n.y});
        if (a.size() > 2 && b.size() > 2 && parea(a) > 12 && parea(b) > 12) {
            lower = fl >= 2 ? g + height - fh : g + height;
            parts.push_back({b, lower, false});
            parts.push_back({a, fl >= 2 ? g + height : g + height + .55f + .5f * ((luck >> 9 & 7) / 7.f), true});
        }
    }
    if (parts.empty()) parts.push_back({p, g + height, true});
    const bool two = parts.size() > 1, terrace = two && fl >= 2;
    auto free_ = [&](V2 q) {
        const int i = (int)std::floor(q.x / L.st + L.m + .5f), j = (int)std::floor(q.y / L.st + L.m + .5f);
        return i >= 0 && j >= 0 && i < L.N && j < L.N && (c.solid.empty() || !c.solid[(size_t)(j * L.N + i)]) && L.houses.distance(q.x, q.y, .3f) > .28f;
    };
    bool stairs = false, flowers = false;
    int galleries = 0;
    for (const Part& part : parts) {
        const Poly q = lod ? part.p : softened(part.p, .24f);
        const float pw = terrace && !part.high ? .72f : .24f, rim = part.top + pw;
        const size_t m = q.size();
        for (size_t i = 0; i < m; i++) {
            const V2 a = q[i], b = q[(i + 1) % m];
            const float l = std::hypot(b.x - a.x, b.y - a.y);
            if (l < .02f) continue;
            const bool inner = two && std::fabs((a.x - at.x) * n.x + (a.y - at.y) * n.y) < .03f && std::fabs((b.x - at.x) * n.x + (b.y - at.y) * n.y) < .03f;
            if (inner && !part.high) continue;
            const V3 u{(b.x - a.x) / l, 0, (b.y - a.y) / l}, nn{u.z, 0, -u.x};
            bool real = false;
            if (!lod && !inner && l > 1.4f) {
                for (float f : {.2f, .5f, .8f}) real |= free_({a.x + u.x * l * f + nn.x * 1.6f, a.y + u.z * l * f + nn.z * 1.6f});
                if (real) {
                    fronts(c, a, b, l, g, part.top, 3, shop, fl, seed);
                    c.fronts.push_back({a, b, g, 3, seed, shop});
                }
            }
            wall(c.wall, a, b, inner ? lower - .1f : y0 - .6f, rim, g, col, code, (float)seed, real);
            if (lod) continue;
            colq(c, {b.x, inner ? lower : y0 - .6f, b.y}, {a.x, inner ? lower : y0 - .6f, a.y}, {a.x, rim, a.y}, {b.x, rim, b.y});
            if (!real || inner) continue;
            const V2 mid{(a.x + b.x) * .5f, (a.y + b.y) * .5f};
            const float road = L.bil(L.raw, clampf(mid.x + nn.x * 1.5f, -14, c.size + 14.f), clampf(mid.y + nn.z * 1.5f, -14, c.size + 14.f));
            const uint32_t h = hash(s + (uint32_t)i * 191u);
            // stairs up to the terrace
            const int steps = std::max(8, (int)std::ceil((lower - g) / .185f));
            const float run = .27f;
            if (terrace && !stairs && !part.high && l > steps * run + .5f && road > 1.5f && free_({a.x + u.x * .6f + nn.x * .9f, a.y + u.z * .6f + nn.z * .9f}) && free_({b.x - u.x * .6f + nn.x * .9f, b.y - u.z * .6f + nn.z * .9f}) &&
                free_({mid.x + nn.x * 1.1f, mid.y + nn.z * 1.1f})) {
                stairs = true;
                const bool back = h & 1;
                const V3 d = back ? u * -1.f : u, from{(back ? b.x : a.x) + d.x * .25f + nn.x * .46f, 0, (back ? b.y : a.y) + d.z * .25f + nn.z * .46f};
                for (int k = 0; k < steps; k++) {
                    const float y = g + (lower - g) * (k + 1) / steps, low = std::min(y0 - .3f, y - .3f);
                    const V3 q0 = from + d * ((k + .5f) * run);
                    boxm(c.detail, {q0.x, (y + low) * .5f, q0.z}, d * (run * .5f + .004f), {0, (y - low) * .5f, 0}, nn * .46f, RW, 4, 8);
                }
                const V3 e = from + d * (steps * run), w = nn * .46f;
                colq(c, {from.x - w.x, g, from.z - w.z}, {from.x + w.x, g, from.z + w.z}, {e.x + w.x, lower, e.z + w.z}, {e.x - w.x, lower, e.z - w.z});
                colq(c, {from.x + w.x, y0 - .3f, from.z + w.z}, {e.x + w.x, y0 - .3f, e.z + w.z}, {e.x + w.x, lower, e.z + w.z}, {from.x + w.x, g, from.z + w.z});
                for (int k = 0; k <= steps; k += 4) { // a rail of painted wood
                    const V3 q0 = from + d * (std::min(k + .5f, steps - .5f) * run) + nn * .40f;
                    boxm(c.detail, {q0.x, g + (lower - g) * std::min(k + 1.f, (float)steps) / steps + .45f, q0.z}, u * .03f, {0, .45f, 0}, nn * .03f, wood, 4, 8);
                }
                const V3 r0 = from + nn * .40f + V3{0, g + .95f, 0}, r1 = e + nn * .40f + V3{0, lower + .90f, 0}, rd = norm(r1 - r0);
                boxm(c.detail, (r0 + r1) * .5f, rd * (len(r1 - r0) * .5f), norm(cross(nn, rd)) * .03f, nn * .035f, wood, 4, 0);
                continue;
            }
            // a gallery of wood on the upper floor
            if (part.high && fl >= 2 && galleries < 2 && l > 3.2f && (h >> 4 & 7) < (road < 6 ? 5u : 3u) && free_({mid.x + nn.x * 1.5f, mid.y + nn.z * 1.5f})) {
                galleries++;
                const float w = std::min(l * .72f, 4.6f), dep = road > 0 && road < 1.2f ? .75f : 1.05f, y = g + (shop ? .9f : 0) + (fl - 1) * fh;
                const V3 m0{mid.x + nn.x * dep * .5f, y, mid.y + nn.z * dep * .5f}, e = nn * (dep * .5f - .05f);
                boxm(c.detail, m0 + V3{0, -.06f, 0}, u * (w * .5f), {0, .06f, 0}, nn * (dep * .5f), WOODS[4], 4, 0);
                for (float x = -w * .5f + .15f; x < w * .5f; x += .8f) boxm(c.detail, m0 + u * x + V3{0, -.17f, 0}, u * .04f, {0, .06f, 0}, nn * (dep * .5f), WOODS[4], 4, 0);
                const int posts = std::max(2, (int)std::lround(w / 1.4f) + 1);
                const bool roofed = h >> 8 & 1;
                for (int k = 0; k < posts; k++) boxm(c.detail, m0 + e + u * (w * (k / (posts - 1.f) - .5f) * .97f) + V3{0, roofed ? 1.1f : .5f, 0}, u * .04f, {0, roofed ? 1.1f : .5f, 0}, nn * .04f, wood, 4, 0);
                for (float r : {.12f, .96f}) {
                    boxm(c.detail, m0 + e + V3{0, r, 0}, u * (w * .5f), {0, .035f, 0}, nn * .035f, wood, 4, 0);
                    for (float x : {-w * .485f, w * .485f}) boxm(c.detail, m0 + u * x + V3{0, r, 0}, u * .035f, {0, .035f, 0}, nn * (dep * .5f), wood, 4, 0);
                }
                for (float x = -w * .5f + .12f; x < w * .5f - .05f; x += .13f) boxm(c.detail, m0 + e + u * x + V3{0, .54f, 0}, u * .014f, {0, .40f, 0}, nn * .014f, wood, 4, 12);
                if (roofed) boxm(c.detail, m0 + V3{0, 2.24f, 0} + nn * .06f, u * (w * .5f + .12f), {0, .04f, 0}, nn * (dep * .5f + .12f), WOODS[4], 4, 0);
            }
            // flowers at the wall
            if (!flowers && l > 3 && road > .5f && (h >> 12) % 100 < 38) {
                const float o = l * (h >> 20 & 1 ? .18f : .82f);
                const V2 q0{a.x + u.x * o + nn.x * .16f, a.y + u.z * o + nn.z * .16f};
                if (q0.x > 0 && q0.y > 0 && q0.x < c.size && q0.y < c.size && free_({q0.x + nn.x * .6f, q0.y + nn.z * .6f})) {
                    flowers = true;
                    const bool large = h >> 21 & 1;
                    const float size = .85f + .3f * ((h >> 22 & 15) / 15.f);
                    add_inst(c, large ? I_BOUGAINVILLEA : I_POTS, {q0.x + (large ? 0.f : nn.x * .15f), L.bil(L.z, q0.x, q0.y) + (c.raise.empty() ? 0.f : L.bil(c.raise, q0.x, q0.y)), q0.y + (large ? 0.f : nn.z * .15f)}, std::atan2(nn.x, nn.z), size, size, size, 0, 0, 0, 0);
                }
            }
        }
        flat(c.roof, q, part.top + .05f, RW, 0, (float)seed);
        if (lod) continue;
        const Poly in = inset(q, .22f), edge = inset(q, .07f);
        const float up = rim + .055f;
        for (size_t i = 0; i < m; i++) { // the rim of the roof is round
            const size_t j = (i + 1) % m;
            if (std::hypot(q[j].x - q[i].x, q[j].y - q[i].y) < .02f) continue;
            if (two && !part.high && std::fabs((q[i].x - at.x) * n.x + (q[i].y - at.y) * n.y) < .03f && std::fabs((q[j].x - at.x) * n.x + (q[j].y - at.y) * n.y) < .03f) continue;
            const V3 A{q[i].x, rim, q[i].y}, B{q[j].x, rim, q[j].y}, C{edge[j].x, up, edge[j].y}, D{edge[i].x, up, edge[i].y}, F{in[j].x, rim, in[j].y}, G{in[i].x, rim, in[i].y};
            for (const auto& t : {std::array<V3, 4>{A, B, C, D}, std::array<V3, 4>{D, C, F, G}}) tris(c.roof, t[0], t[1], t[2], RW, 3, (float)seed), tris(c.roof, t[0], t[2], t[3], RW, 3, (float)seed);
            wall(c.wall, in[j], in[i], part.top, rim, part.top, col, 21, (float)seed);
        }
        // ---- on the roof
        const Obb r = obb(part.p);
        auto on = [&](float x, float z) { return V3{r.c.x + r.u.x * x + r.v.x * z, part.top + .05f, r.c.y + r.u.y * x + r.v.y * z}; };
        const V3 U{r.u.x, 0, r.u.y}, V{r.v.x, 0, r.v.y};
        const uint32_t k = hash(s + (part.high ? 31u : 7u));
        if (part.high && (k & 7) < 6) { // the chimney: a white box with slits below its lid
            const V3 b = on((k >> 3 & 1 ? 1 : -1) * r.hu * .62f, (k >> 4 & 1 ? 1 : -1) * r.hv * .55f);
            if (inside(inset(part.p, .5f), b.x, b.z)) {
                boxm(c.roof, b + V3{0, .45f, 0}, U * .27f, {0, .45f, 0}, V * .23f, RW, 3, 8);
                boxm(c.roof, b + V3{0, 1.0f, 0}, U * .17f, {0, .12f, 0}, V * .14f, DARK, 3, 12);
                for (int o = 0; o < 4; o++) boxm(c.roof, b + V3{0, 1.0f, 0} + U * (o & 1 ? .2f : -.2f) + V * (o & 2 ? .16f : -.16f), U * .05f, {0, .12f, 0}, V * .05f, RW, 3, 12);
                boxm(c.roof, b + V3{0, 1.16f, 0}, U * .32f, {0, .05f, 0}, V * .28f, RW, 3, 0);
            }
        }
        if (terrace && !part.high && r.hu > 1.7f && r.hv > 1.5f && (k >> 5 & 3)) { // shade of reeds on posts
            const float x = r.hu * .72f, z = r.hv * .70f;
            bool fits = true;
            const Poly room_ = inset(part.p, .28f);
            for (int o = 0; o < 4; o++)
                if (const V3 q0 = on(o & 1 ? x : -x, o & 2 ? z : -z); !inside(room_, q0.x, q0.z)) fits = false;
            if (fits) {
                for (int o = 0; o < 4; o++) boxm(c.detail, on(o & 1 ? x : -x, o & 2 ? z : -z) + V3{0, 1.12f, 0}, U * .055f, {0, 1.12f, 0}, V * .055f, WOODS[4], 4, 8);
                boxm(c.detail, on(0, 0) + V3{0, 2.34f, 0}, U * (x + .25f), {0, .05f, 0}, V * (z + .25f), REED, 4, 0);
                for (float o = -x; o <= x + .01f; o += std::max(x / 2, .6f)) boxm(c.detail, on(o, 0) + V3{0, 2.24f, 0}, U * .045f, {0, .055f, 0}, V * (z + .3f), WOODS[4], 4, 0);
            }
        } else if (part.high && r.hv > 1.8f && (k >> 7) % 100 < 34) {
            const V3 b = on(-(k >> 3 & 1 ? 1 : -1) * r.hu * .45f, 0);
            if (inside(inset(part.p, 1.1f), b.x, b.z)) add_inst(c, I_SOLAR, b, 0, 1, 1, 1);
        }
    }
}

void buildings(Cell2& c, const Core* core, const Lat& L, const std::vector<Edge>& E, int lod) {
    int a = (int)std::floor((double)c.ox / T) - I0, b = (int)std::floor((double)c.oz / T) - J0;
    TileP t = core->tile(a, b, 4);
    if (!t || !t->blds) return;
    const BldTile& B = *t->blds;
    float tx = (float)((a + I0) * T - c.ox), tz = (float)((b + J0) * T - c.oz);
    int base_sty = t->style;
    if (!lod) {
        c.solid.assign(L.N * L.N,
                       0); // footprints first, also of houses that belong to the next cell: planting, balconies and windows ask what stands where
        for (uint32_t k = 0; k < B.n; k++) {
            uint32_t o0 = B.off[k], o1 = B.off[k + 1];
            if (o1 - o0 < 3) continue;
            Poly p;
            float mx = 1e9, Mx = -1e9, mz = 1e9, Mz = -1e9;
            for (uint32_t v = o0; v < o1; v++) {
                V2 q{tx + B.xz[v * 2] * .2f, tz + B.xz[v * 2 + 1] * .2f};
                p.push_back(q);
                mx = std::min(mx, q.x);
                Mx = std::max(Mx, q.x);
                mz = std::min(mz, q.y);
                Mz = std::max(Mz, q.y);
            }
            if (Mx < -L.m * L.st || Mz < -L.m * L.st || mx > c.size + L.m * L.st || mz > c.size + L.m * L.st ||
                core->cleared(c.ox + (double)(mx + Mx) * .5, c.oz + (double)(mz + Mz) * .5))
                continue;
            for (int j = std::max(0, (int)(mz / L.st) + L.m); j <= std::min(L.N - 1, (int)(Mz / L.st) + L.m + 1); j++)
                for (int i = std::max(0, (int)(mx / L.st) + L.m); i <= std::min(L.N - 1, (int)(Mx / L.st) + L.m + 1); i++)
                    if (inside(p, (i - L.m) * L.st, (j - L.m) * L.st)) c.solid[j * L.N + i] = 1;
        }
    }
    std::unordered_map<uint32_t, const BldTile::Paint*> known; // houses whose colours are on the map
    for (const BldTile::Paint& q : B.paint) known[q.house] = &q;
    for (uint32_t k = 0; k < B.n; k++) {
        uint32_t o0 = B.off[k], o1 = B.off[k + 1];
        if (o1 - o0 < 3) continue;
        float cx = 0, cz = 0;
        Poly p;
        for (uint32_t v = o0; v < o1; v++) {
            V2 q{tx + B.xz[v * 2] * .2f, tz + B.xz[v * 2 + 1] * .2f};
            if (!p.empty() && std::hypot(q.x - p.back().x, q.y - p.back().y) < .25f) continue;
            p.push_back(q);
        }
        if (p.size() < 3) continue;
        for (auto& q : p) {
            cx += q.x;
            cz += q.y;
        }
        cx /= p.size();
        cz /= p.size();
        if (cx < 0 || cz < 0 || cx >= c.size || cz >= c.size) continue;
        if (core->cleared(c.ox + (double)cx, c.oz + (double)cz)) continue;
        float ar = parea(p);
        if (ar < 0) {
            std::reverse(p.begin(), p.end());
            ar = -ar;
        }
        if (ar < 4) continue;
        if (lod && ar < 26) continue;
        int fl = core->storeys(c.ox + (double)cx, c.oz + (double)cz, B.fl[k]), use = B.use[k], rf = B.roof[k];
        int sty = std::min(base_sty, (int)9);
        uint32_t s = hash2(c.ox + (int)(cx * 5), c.oz + (int)(cz * 5));
        float y0 = 1e9, y1 = -1e9, ys = 0;
        for (auto& q : p) {
            float h = L.bil(L.z, q.x, q.y);
            y0 = std::min(y0, h);
            y1 = std::max(y1, h);
            ys += h;
        }
        ys /= p.size();
        if (y1 < -.3f && use != 9) continue;
        y0 = std::max(y0, -1.f);
        float g = mixf(ys, y1, .6f) + .15f;
        const uint8_t* pc = PAL[sty][(s >> 3) & 7];
        uint8_t col[4] = {pc[0], pc[1], pc[2], 255};
        if (sty != 2)
            for (int q = 0; q < 3; q++) col[q] = (uint8_t)clampf(col[q] * (.93f + .12f * ((s >> (8 + q)) & 15) / 15.f), 0, 255);
        const auto real = known.find(k);
        const BldTile::Paint* own = real == known.end() ? nullptr : real->second;
        if (own && own->wall[0] + own->wall[1] + own->wall[2] > 90) memcpy(col, own->wall, 3);
        Obb ob = obb(p);
        if (use == 11) {
            static const uint8_t PW[4] = {60, 170, 200, 255}, RM[4] = {226, 220, 206, 255};
            float y = y1 + .1f;
            flat(c.roof, inset(p, .3f), y - .05f, PW, 6);
            for (size_t i = 0; i < p.size(); i++) {
                V2 q = p[i], r = p[(i + 1) % p.size()];
                Poly in = inset(p, .35f);
                V2 v = in[i], w = in[(i + 1) % p.size()];
                qd(c.roof, {q.x, y, q.y}, {r.x, y, r.y}, {w.x, y, w.y}, {v.x, y, v.y}, RM, 0, 0, 1, 1, 3);
                wall(c.wall, q, r, y0 - .3f, y, y, RM, 30, 0);
            }
            continue;
        }
        if (sty == 2 && use != 3 && use != 4 && use != 7 && use != 8 && use != 9 && use != 10 && use != 11) {
            const bool shops = use == 2;
            cycladic(c, L, p, ob, y0, g, fl, B.hm[k] > 2 ? B.hm[k] : fl * 3.05f + (shops ? .9f : 0), shops, ar, s, lod);
            continue;
        }
        if (use == 4) {
            church(c, p, ob, y0, g, fl, sty, s, lod);
            continue;
        }
        float fh = use == 3 ? 4.2f : (use == 7 ? 3.4f : (use == 8 ? 2.6f : 3.05f));
        float H = fl * fh;
        bool shop = false;
        if (use <= 2 || use == 5) {
            if (use == 2 || (use == 1 && fl >= 4 && (s >> 13 & 7) < 5 && (sty == 1 || sty == 8 || fl >= 5))) shop = true;
            if (shop) H += .9f;
        }
        if (B.hm[k] > 2) H = B.hm[k];
        float top = g + H;
        static const uint8_t TIL[4][3] = {{190, 104, 66}, {176, 90, 58}, {202, 124, 84}, {166, 98, 72}};
        uint8_t tl[4] = {TIL[s & 3][0], TIL[s & 3][1], TIL[s & 3][2], 255};
        if (sty == 6 && rf > 1 && (s >> 5 & 3)) {
            tl[0] = 118;
            tl[1] = 116;
            tl[2] = 112;
        }
        if (own && own->roof[0] + own->roof[1] + own->roof[2] > 90 && rf >= 2) memcpy(tl, own->roof, 3);
        if (use == 9 && std::any_of(L.stations.begin(), L.stations.end(), [&](const Station& o) { return std::hypot(o.q.x - cx, o.q.z - cz) < 16; })) continue; // the station has a roof of its own
        if (use == 9) {
            uint8_t RC[4] = {196, 196, 194, 255};
            float y = g + 3.6f;
            flat(c.roof, p, y, RC, 3);
            for (size_t i = 0; i < p.size(); i++) {
                V2 q = p[i], r = p[(i + 1) % p.size()];
                wall(c.wall, q, r, y - .35f, y, y, RC, 30, 0);
                V2 m = inset(p, .4f)[i];
                if (!lod) boxm(c.detail, {m.x, (y + y0 - .3f) * .5f, m.y}, {.12f, 0, 0}, {0, (y - y0 + .3f) * .5f, 0}, {0, 0, .12f}, RC, 4, 12);
            }
            continue;
        }
        if (use == 7) {
            static const uint8_t GH[4] = {222, 230, 228, 255};
            for (size_t i = 0; i < p.size(); i++) wall(c.wall, p[i], p[(i + 1) % p.size()], y0 - .2f, g + 2.6f, g, GH, 31, 0);
            float cover = ar / std::max(4 * ob.hu * ob.hv, 1.f);
            if (cover > .8f) {
                int n = std::max(1, (int)(ob.hv * 2 / 8));
                for (int q = 0; q < n; q++) {
                    Obb u = ob;
                    u.hv = ob.hv / n;
                    float of = -ob.hv + u.hv * (2 * q + 1);
                    u.c = {ob.c.x + ob.v.x * of, ob.c.y + ob.v.y * of};
                    if (u.hu >= u.hv) hip(c.roof, u, 0, g + 2.6f, .32f, true, c.wall, GH, GH, 31, g, 0);
                }
            } else
                flat(c.roof, p, g + 2.8f, GH, 5);
            if (!lod)
                for (size_t i = 0; i < p.size(); i++)
                    colq(c, {p[(i + 1) % p.size()].x, y0, p[(i + 1) % p.size()].y}, {p[i].x, y0, p[i].y}, {p[i].x, g + 2.6f, p[i].y},
                         {p[(i + 1) % p.size()].x, g + 2.6f, p[(i + 1) % p.size()].y});
            continue;
        }
        int code = use == 3 ? 10 : (use == 8 ? 11 : (use == 10 ? 12 : (use == 5 ? 5 : (use == 6 ? 6 : (use == 2 ? 2 : (fl >= 3 ? 1 : 0))))));
        if (sty == 2 || (sty == 3 && s & 1)) code = use == 3 ? 10 : 3;
        if (sty == 6 && fl <= 3 && use != 3) code = 4;
        if (use == 3) {
            static const uint8_t IN[4][3] = {{206, 208, 206}, {190, 198, 204}, {214, 206, 188}, {176, 184, 180}};
            memcpy(col, IN[s >> 4 & 3], 3);
        }
        col[3] = (uint8_t)std::min(255, fl);
        float cd = (float)code + (shop ? 40 : 0), seed = (float)(s & 1023);
        bool cx_ = convex(p);
        bool setb = (sty == 1 || sty == 8) && fl >= 5 && cx_ && ob.hv > 5 && use == 1 && (s >> 7 & 3);
        int nset = setb ? 1 + (fl >= 6 && s & 1) : 0;
        float wt = top - nset * fh;
        bool tile = rf >= 2 && rf != 4 && use != 3;
        bool parapet = !tile && use != 3 && use != 8;
        float pw = parapet ? (sty == 2 ? .35f : .9f) : 0;
        size_t n = p.size();
        for (size_t i = 0; i < n; i++) {
            V2 q = p[i], r = p[(i + 1) % n];
            float l = std::hypot(r.x - q.x, r.y - q.y);
            bool real_ = false;
            if (!lod && code != 12 && l > 1.4f) {
                float ux = (r.x - q.x) / l, uz = (r.y - q.y) / l;
                int free = 0;
                for (int e = 0; e < 3; e++) {
                    float f = l * (.2f + .3f * e), px = q.x + ux * f + uz * 1.6f, pz = q.y + uz * f - ux * 1.6f;
                    int ii = (int)std::floor(px / L.st + L.m + .5f), jj = (int)std::floor(pz / L.st + L.m + .5f);
                    if (ii < 0 || jj < 0 || ii >= L.N || jj >= L.N || !c.solid[jj * L.N + ii]) free++;
                }
                real_ = free > 0;
                if (real_) {
                    fronts(c, q, r, l, g, wt, code, shop, fl, (int)seed);
                    c.fronts.push_back({q, r, g, code, (int)seed, shop});
                }
            }
            wall(c.wall, q, r, y0 - .6f, wt + pw, g, col, cd, seed, real_);
            if (lod) continue;
            colq(c, {r.x, y0 - .6f, r.y}, {q.x, y0 - .6f, q.y}, {q.x, wt, q.y}, {r.x, wt, r.y});
            if (code == 1 || code == 5 || (code == 0 && fl == 2) || (code == 3 && fl >= 2)) {
                V3 u{(r.x - q.x) / l, 0, (r.y - q.y) / l}, nn{u.z, 0, -u.x};
                float mx = (q.x + r.x) * .5f, mz = (q.y + r.y) * .5f;
                float sd = L.bil(L.raw, clampf(mx + nn.x * 1.5f, -14, c.size + 14.f), clampf(mz + nn.z * 1.5f, -14, c.size + 14.f));
                bool street = sd < 7.5f;
                bool blocked = false;
                {
                    int ii = (int)((mx + nn.x * 2.2f) / L.st + L.m + .5f), jj = (int)((mz + nn.z * 2.2f) / L.st + L.m + .5f);
                    if (ii >= 0 && jj >= 0 && ii < L.N && jj < L.N && c.solid[jj * L.N + ii]) blocked = true;
                }
                if (l > 3.6f && !blocked && (street || (s >> (i & 7) & 1) || code == 5)) {
                    float dep = std::min(1.35f, std::max(.8f, sd > 0 ? sd + .6f : .9f));
                    if (sd < -.3f) dep = .8f;
                    int f0 = 1;
                    float full = code == 0 || code == 3 ? .5f : ((s >> 9 & 3) == 0 ? .5f : .94f);
                    float w = l * full, x = (l - w) * (full < .9f ? (s >> 11 & 1 ? .15f : .85f) : .5f);
                    V2 A{q.x + u.x * x, q.y + u.z * x}, D{A.x + u.x * w, A.y + u.z * w};
                    int nf = fl - nset;
                    if (l < 60)
                        for (int f = f0; f < nf; f++)
                            balcony(c, A, D, g + (shop ? .9f : 0) + f * fh, dep, s + (uint32_t)i * 77, col,
                                    code == 1 && (street ? hash(s + f * 13 + i) % 8 < (sty == 1 ? 5u : 3u) : hash(s + f * 13 + i) % 8 < 2), f == nf - 1 && !setb);
                }
            }
            if (shop && code != 2 && lod == 0 && l > 5) {
                float sd = L.bil(L.raw, clampf((q.x + r.x) * .5f, -14, c.size + 14.f), clampf((q.y + r.y) * .5f, -14, c.size + 14.f));
                if (sd < 7) {
                    V3 u{(r.x - q.x) / l, 0, (r.y - q.y) / l}, nn{u.z, 0, -u.x};
                    const uint8_t* k2 = AWN[(s >> 17) & 7];
                    uint8_t ac[4] = {k2[0], k2[1], k2[2], 255};
                    float dep = clampf(sd * .5f, .7f, 1.5f);
                    V3 P0{q.x + u.x * .3f, g + 3.3f, q.y + u.z * .3f}, P1{r.x - u.x * .3f, g + 3.3f, r.y - u.z * .3f}, d = nn * dep + V3{0, -.5f, 0};
                    if (s >> 19 & 1) {
                        qd(c.rail, P1, P0, P0 + d, P1 + d, ac, l, 0, 0, 1.5f, 8);
                        qd(c.rail, P0, P1, P1 + d, P0 + d, ac, 0, 0, l, 1.5f, 8);
                    }
                }
            }
        }
        static const uint8_t RF[4] = {186, 182, 172, 255}, RW[4] = {244, 243, 240, 255}, MT[4] = {168, 176, 182, 255};
        const uint8_t* fc = sty == 2 ? RW : RF;
        float cover = ar / std::max(4 * ob.hu * ob.hv, 1.f);
        if (setb) {
            flat(c.roof, p, wt + .05f, fc, 0, seed);
            Poly q = p;
            for (int f = 0; f < nset; f++) {
                q = inset(q, 2.1f);
                if (parea(q) < 20) break;
                float yb = wt + f * fh, yt = yb + fh + (f == nset - 1 ? .7f : 0);
                for (size_t i = 0; i < q.size(); i++) wall(c.wall, q[i], q[(i + 1) % q.size()], yb, yt, yb - (shop ? .9f : 0), col, 1, seed);
                flat(c.roof, q, yb + fh + .05f, fc, 0, seed);
            }
        } else if (tile && cover > .82f)
            hip(c.roof, ob, lod ? .3f : .45f, wt, sty == 6 ? .55f : .42f, rf == 2, c.wall, tl, col, (float)code, g, seed);
        else if (tile && cx_) {
            Poly e = inset(p, -.4f);
            float r = ob.hv * .8f;
            Poly q = inset(p, r);
            if (parea(q) > 0) {
                size_t m2 = p.size();
                for (size_t i = 0; i < m2; i++) {
                    size_t j = (i + 1) % m2;
                    V3 A{e[i].x, wt - .1f, e[i].y}, D{e[j].x, wt - .1f, e[j].y}, F{q[j].x, wt + r * .42f, q[j].y}, G{q[i].x, wt + r * .42f, q[i].y};
                    tris(c.roof, A, D, F, tl, 1, seed);
                    tris(c.roof, A, F, G, tl, 1, seed);
                }
                flat(c.roof, q, wt + r * .42f, tl, 1, seed);
            } else
                flat(c.roof, p, wt + .05f, tl, 1, seed);
        } else if (use == 3 && cover > .82f) {
            int nb = std::max(1, (int)std::lround(ob.hv * 2 / 28));
            for (int q = 0; q < nb; q++) {
                Obb u = ob;
                u.hv = ob.hv / nb;
                float of = -ob.hv + u.hv * (2 * q + 1);
                u.c = {ob.c.x + ob.v.x * of, ob.c.y + ob.v.y * of};
                if (u.hv > u.hu) {
                    std::swap(u.hu, u.hv);
                    V2 tt = u.u;
                    u.u = u.v;
                    u.v = {-tt.x, -tt.y};
                }
                hip(c.roof, u, .2f, wt, .13f, true, c.wall, MT, col, 10, g, seed);
            }
        } else {
            flat(c.roof, p, wt + .05f, use == 3 ? MT : (tile ? tl : fc), use == 3 ? 2.f : (tile ? 1.f : 0.f), seed);
            if (!lod && use != 3) {
                Poly q = inset(p, .18f);
                if (sty != 2 && parapet)
                    for (size_t i = 0; i < n; i++) {
                        size_t j = (i + 1) % n;
                        qd(c.roof, {p[i].x, wt + pw, p[i].y}, {p[j].x, wt + pw, p[j].y}, {q[j].x, wt + pw, q[j].y}, {q[i].x, wt + pw, q[i].y}, col, 0,
                           0, 1, 1, 3);
                        wall(c.wall, q[j], q[i], wt, wt + pw, 200, col, 30, seed);
                    }
            }
        }
        if (!lod && !tile && use != 3 && use != 8 && ar > 45) {
            float yr = top + .05f;
            uint32_t r = s;
            int cnt = std::min(6, 1 + (int)(ar / 90) + (fl > 3 ? fl / 3 : 0));
            float yaw = std::atan2(ob.u.y, ob.u.x);
            for (int q = 0; q < cnt; q++) {
                float x = (rnd(r) - .5f) * 1.5f * ob.hu, z = (rnd(r) - .5f) * 1.5f * ob.hv;
                V2 w{ob.c.x + ob.u.x * x + ob.v.x * z, ob.c.y + ob.u.y * x + ob.v.y * z};
                if (!inside(setb ? inset(p, 2.1f * nset + 1.2f) : inset(p, 1.2f), w.x, w.y)) continue;
                int kd = q == 0 || rnd(r) < .6f ? I_SOLAR : (rnd(r) < .5f ? I_ANT : I_TANK);
                add_inst(c, kd, {w.x, yr, w.y}, kd == I_SOLAR ? 0.f : -yaw, 1, 1, 1);
            }
            if (fl >= 3 && ob.hv > 4) {
                V3 q{ob.c.x + ob.u.x * ob.hu * .35f, 0, ob.c.y + ob.u.y * ob.hu * .35f};
                if (inside(p, q.x, q.z)) {
                    boxm(c.roof, {q.x, yr + 1.25f, q.z}, V3{ob.u.x, 0, ob.u.y} * 1.9f, {0, 1.3f, 0}, V3{ob.v.x, 0, ob.v.y} * 1.5f, col, 3, 8);
                }
            }
        }
        if (!lod && tile && fl <= 3) {
            float x = ob.hu * .45f, z = ob.hv * .35f;
            V3 q{ob.c.x + ob.u.x * x + ob.v.x * z, wt + ob.hv * .3f + .6f, ob.c.y + ob.u.y * x + ob.v.y * z};
            if (s & 3) boxm(c.roof, q, V3{ob.u.x, 0, ob.u.y} * .3f, {0, .9f, 0}, V3{ob.v.x, 0, ob.v.y} * .3f, col, 3, 8);
            if ((s >> 4 & 3) == 0) add_inst(c, I_SOLAR, {ob.c.x - ob.u.x * x, wt + ob.hv * .28f, ob.c.y - ob.u.y * x}, 0, 1, 1, 1);
        }
    }
    (void)E;
}
} // namespace gr

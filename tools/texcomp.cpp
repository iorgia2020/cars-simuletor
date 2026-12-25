// Turns a picture into a compressed DDS texture with mip levels.
//   texcomp <in> <out.dds> <kind> [largest size]
// kinds: colour (BC7 sRGB), cutout (BC7 sRGB, the alpha keeps its coverage in small mips, for a fixed limit in the shader),
//        leaves (BC7 sRGB, alpha is the covered share of a pixel, for a limit that changes from pixel to pixel),
//        normal (BC5), mask (BC4), data (BC7 linear)
// <in> may be "colour.jpg+roughness.jpg": the second picture becomes the alpha channel
// Build:  g++ -O3 -march=native -I../third_party/bc7enc_rdo -I../third_party/stb texcomp.cpp
//         ../third_party/bc7enc_rdo/bc7enc.cpp ../third_party/bc7enc_rdo/rgbcx.cpp -o texcomp
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "bc7enc.h"
#include "rgbcx.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct Image {
    int w = 0, h = 0;
    std::vector<float> p; // rgba, linear
};

static float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
static float toSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

static Image half(const Image& a, bool weighted) { // weighted: colours count as much as they cover
    Image r;
    r.w = std::max(1, a.w / 2);
    r.h = std::max(1, a.h / 2);
    r.p.resize(size_t(r.w) * r.h * 4);
    for (int y = 0; y < r.h; y++)
        for (int x = 0; x < r.w; x++) {
            float s[4] = {}, weight = 0;
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    const float* q = &a.p[(size_t(std::min(y * 2 + j, a.h - 1)) * a.w + std::min(x * 2 + i, a.w - 1)) * 4];
                    float k = weighted ? q[3] + 1e-3f : 1.0f;
                    for (int c = 0; c < 3; c++) s[c] += q[c] * k;
                    s[3] += q[3];
                    weight += k;
                }
            float* o = &r.p[(size_t(y) * r.w + x) * 4];
            for (int c = 0; c < 3; c++) o[c] = s[c] / weight;
            o[3] = s[3] / 4;
        }
    return r;
}

static float coverage(const Image& m, float scale) {
    size_t n = 0, k = 0;
    for (size_t i = 3; i < m.p.size(); i += 4, n++) k += m.p[i] * scale > 0.5f;
    return float(k) / float(n);
}

int main(int argc, char** argv) {
    if (argc < 4) return puts("texcomp <in> <out.dds> <colour|cutout|leaves|normal|mask|data> [largest size]"), 1;
    std::string kind = argv[3];
    int largest = argc > 4 ? atoi(argv[4]) : 1 << 20;
    int w, h, n;
    std::string first = argv[1], second;
    if (size_t plus = first.find('+'); plus != std::string::npos) {
        second = first.substr(0, first.find_last_of("/\\") + 1) + first.substr(plus + 1);
        first.resize(plus);
    }
    uint8_t* d = stbi_load(first.c_str(), &w, &h, &n, 4);
    if (!d) return printf("cannot read %s\n", first.c_str()), 1;
    if (!second.empty()) {
        int w2, h2;
        uint8_t* a = stbi_load(second.c_str(), &w2, &h2, &n, 1);
        if (!a || w2 != w || h2 != h) return printf("cannot use %s\n", second.c_str()), 1;
        for (size_t i = 0; i < size_t(w) * h; i++) d[i * 4 + 3] = a[i];
        stbi_image_free(a);
    }
    bool cutout = kind == "cutout", weighted = cutout || kind == "leaves", srgb = kind == "colour" || weighted, normal = kind == "normal";
    Image m;
    m.w = w;
    m.h = h;
    m.p.resize(size_t(w) * h * 4);
    float table[256];
    for (int i = 0; i < 256; i++) table[i] = srgb ? toLinear(i / 255.0f) : i / 255.0f;
    for (size_t i = 0; i < size_t(w) * h * 4; i++) m.p[i] = i % 4 == 3 ? d[i] / 255.0f : table[d[i]];
    stbi_image_free(d);
    if (normal)
        for (size_t i = 0; i < m.p.size(); i += 4)
            for (int c = 0; c < 3; c++) m.p[i + c] = m.p[i + c] * 2 - 1;
    while (std::max(m.w, m.h) > largest) m = half(m, weighted);

    int mips = 1;
    while (std::max(m.w, m.h) >> mips) mips++;
    uint32_t format = kind == "normal" ? 83 : kind == "mask" ? 80 : srgb ? 99 : 98; // DXGI: BC5, BC4, BC7 sRGB, BC7
    uint32_t blockBytes = kind == "mask" ? 8 : 16;

    uint32_t header[37] = {};
    header[0] = 0x20534444;                                  // "DDS "
    header[1] = 124;
    header[2] = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000; // caps height width pixel format, mip count, linear size
    header[3] = uint32_t(m.h);
    header[4] = uint32_t(m.w);
    header[5] = uint32_t((m.w + 3) / 4 * ((m.h + 3) / 4)) * blockBytes;
    header[7] = uint32_t(mips);
    header[19] = 32;
    header[20] = 4;
    header[21] = 0x30315844; // "DX10"
    header[27] = 0x1000 | 0x400000 | 0x8;
    header[32] = format;
    header[33] = 3; // 2D
    header[35] = 1;

    FILE* f = fopen(argv[2], "wb");
    if (!f) return printf("cannot write %s\n", argv[2]), 1;
    fwrite(header, 4, 37, f);
    bc7enc_compress_block_init();
    rgbcx::init();
    bc7enc_compress_block_params params;
    bc7enc_compress_block_params_init(&params);
    params.m_max_partitions = 32;
    params.m_uber_level = 0;
    if (srgb) bc7enc_compress_block_params_init_perceptual_weights(&params);
    float wanted = cutout ? coverage(m, 1) : 0;
    for (int level = 0; level < mips; level++) {
        if (level) m = half(m, weighted);
        float scale = 1;
        if (cutout && level) { // small leaves would vanish in the distance
            float lo = 0.2f, hi = 6;
            for (int i = 0; i < 14; i++) {
                scale = (lo + hi) / 2;
                (coverage(m, scale) < wanted ? lo : hi) = scale;
            }
        }
        std::vector<uint8_t> q(size_t(m.w) * m.h * 4), out;
        for (size_t i = 0; i < q.size(); i += 4) {
            float c[4] = {m.p[i], m.p[i + 1], m.p[i + 2], m.p[i + 3]};
            if (normal) {
                float l = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) + 1e-9f;
                for (int k = 0; k < 3; k++) c[k] = c[k] / l * 0.5f + 0.5f;
            } else if (srgb) {
                for (int k = 0; k < 3; k++) c[k] = toSrgb(c[k]);
            }
            c[3] = cutout ? c[3] * scale : c[3];
            for (int k = 0; k < 4; k++) q[i + k] = uint8_t(std::clamp(c[k], 0.0f, 1.0f) * 255 + 0.5f);
        }
        int bw = (m.w + 3) / 4, bh = (m.h + 3) / 4;
        out.resize(size_t(bw) * bh * blockBytes);
        for (int y = 0; y < bh; y++)
            for (int x = 0; x < bw; x++) {
                uint8_t block[64];
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++)
                        memcpy(block + (j * 4 + i) * 4, &q[(size_t(std::min(y * 4 + j, m.h - 1)) * m.w + std::min(x * 4 + i, m.w - 1)) * 4], 4);
                uint8_t* o = &out[(size_t(y) * bw + x) * blockBytes];
                if (kind == "normal")
                    rgbcx::encode_bc5(o, block);
                else if (kind == "mask")
                    rgbcx::encode_bc4(o, block);
                else
                    bc7enc_compress_block(o, block, &params);
            }
        fwrite(out.data(), 1, out.size(), f);
    }
    fclose(f);
    return 0;
}

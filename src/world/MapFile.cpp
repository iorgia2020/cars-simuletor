#include "world/MapFile.h"
#include "core/Log.h"
#include <windows.h>
#include <zstd.h>
#include <cstring>

namespace gcs {

namespace {
std::vector<std::string> split(const Bytes& b, char separator) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= b.size(); i++)
        if (i == b.size() || char(b[i]) == separator) {
            out.emplace_back(reinterpret_cast<const char*>(b.data()) + start, i - start);
            start = i + 1;
        }
    return out;
}
std::vector<std::string> split(const std::string& s, char separator) { return split(Bytes(s.begin(), s.end()), separator); }
} // namespace

bool MapFile::open(const std::string& path, std::string& error) {
    close();
    std::string base = path.substr(0, path.rfind('.'));
    uint64_t total = 0;
    for (int i = 0; i < 16; i++) {
        std::string p = i ? base + "-" + std::to_string(i) + ".map" : path;
        HANDLE h = CreateFileW(widen(p).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
        if (h == INVALID_HANDLE_VALUE) break;
        LARGE_INTEGER size{};
        GetFileSizeEx(h, &size);
        m_parts.push_back({h, total, uint64_t(size.QuadPart)});
        total += uint64_t(size.QuadPart);
    }
    if (m_parts.empty()) {
        error = "not found: " + path;
        return false;
    }
    uint8_t head[24];
    uint32_t magic, version;
    uint64_t at, size;
    if (!readRaw(0, head, sizeof head)) {
        error = "cannot be read: " + path;
        return false;
    }
    memcpy(&magic, head, 4);
    memcpy(&version, head + 4, 4);
    memcpy(&at, head + 8, 8);
    memcpy(&size, head + 16, 8);
    if (magic != 0x504d5247 || version != 1 || size > (1 << 20) || at + size > total) {
        error = "damaged or incomplete: " + path;
        return false;
    }
    Bytes toc(size);
    if (!readRaw(at, toc.data(), size)) {
        error = "damaged: " + path;
        return false;
    }
    uint32_t count;
    memcpy(&count, toc.data(), 4);
    for (uint32_t i = 0; i < count && 4 + size_t(i + 1) * 32 <= toc.size(); i++) {
        const uint8_t* q = toc.data() + 4 + size_t(i) * 32;
        char name[9] = {};
        Section s;
        memcpy(name, q, 8);
        memcpy(&s, q + 8, 24);
        m_sections[name] = s;
    }

    m_core.read = [this](uint64_t offset, uint32_t compressed, uint32_t raw, gr::Bytes& out) { return readBlock(offset, compressed, raw, out); };
    if (!m_core.open_index(section("INDEX"))) {
        error = "damaged index: " + path;
        return false;
    }
    m_core.graph(section("GRAPH"));
    m_core.airports(section("AIR"));
    Bytes heights = section("FARDEM"); // heights every 128 m for the far mountains
    if (heights.size() > 8) {
        uint32_t w, h;
        memcpy(&w, heights.data(), 4);
        memcpy(&h, heights.data() + 4, 4);
        size_t n = size_t(w) * h;
        if (heights.size() >= 8 + n * 2) {
            m_core.FW = int(w);
            m_core.FH = int(h);
            m_core.farHeights.resize(n);
            const uint8_t *low = heights.data() + 8, *high = low + n;
            for (uint32_t row = 0; row < h; row++) {
                int16_t v = 0;
                for (uint32_t col = 0; col < w; col++) {
                    size_t k = size_t(row) * w + col;
                    v = int16_t(v + int16_t(low[k] | high[k] << 8));
                    m_core.farHeights[k] = v;
                }
            }
        }
    }
    m_names = split(section("NAMES"), '\0');
    for (const std::string& record : split(section("SEARCH"), '\x01')) {
        auto f = split(record, '\x02');
        if (f.size() < 6) continue;
        Place p;
        p.name = f[0];
        p.english = f[1];
        p.kind = f[2];
        p.x = strtod(f[3].c_str(), nullptr);
        p.z = strtod(f[4].c_str(), nullptr);
        p.weight = strtof(f[5].c_str(), nullptr);
        m_places.push_back(std::move(p));
    }
    if (m_core.NE == 0) {
        error = "no roads in " + path;
        return false;
    }
    log::info("map: %u junctions, %u roads, %zu places, %.1f MB", m_core.NN, m_core.NE, m_places.size(), double(total) / 1e6);
    return true;
}

void MapFile::close() {
    for (Part& p : m_parts) CloseHandle(HANDLE(p.handle));
    m_parts.clear();
    m_sections.clear();
}

bool MapFile::readRaw(uint64_t offset, uint8_t* out, uint64_t size) { // any thread
    for (const Part& p : m_parts) {
        if (size == 0) break;
        if (offset >= p.start + p.size || offset < p.start) continue;
        uint64_t local = offset - p.start, n = std::min(size, p.size - local);
        OVERLAPPED o{};
        o.Offset = DWORD(local);
        o.OffsetHigh = DWORD(local >> 32);
        DWORD done = 0;
        if (!ReadFile(HANDLE(p.handle), out, DWORD(n), &done, &o) || done != n) return false;
        offset += n;
        out += n;
        size -= n;
    }
    return size == 0;
}

bool MapFile::readBlock(uint64_t offset, uint32_t compressed, uint32_t size, Bytes& out) {
    Bytes b(compressed);
    if (!readRaw(offset, b.data(), compressed)) {
        log::error("map: cannot read %u bytes at %llu", compressed, static_cast<unsigned long long>(offset));
        return false;
    }
    bool packed = compressed >= 4 && b[0] == 0x28 && b[1] == 0xB5 && b[2] == 0x2F && b[3] == 0xFD;
    if (!packed) {
        out = std::move(b);
        return true;
    }
    out.resize(size);
    size_t n = ZSTD_decompress(out.data(), size, b.data(), compressed);
    if (ZSTD_isError(n) || n != size) {
        log::error("map: damaged block at %llu", static_cast<unsigned long long>(offset));
        return false;
    }
    return true;
}

Bytes MapFile::section(const std::string& name) {
    Bytes b;
    auto it = m_sections.find(name);
    if (it != m_sections.end()) readBlock(it->second.offset, uint32_t(it->second.compressed), uint32_t(it->second.size), b);
    return b;
}

Bytes MapFile::satellitePicture(int column, int row) {
    Bytes b;
    if (column < 0 || row < 0 || column >= gr::NI || row >= gr::NJ) return b;
    const gr::TileRef& r = m_core.idx[size_t(row) * gr::NI + size_t(column)];
    if (r.have && r.ul[3]) readBlock(r.off[3], r.cl[3], r.ul[3], b);
    return b;
}

std::vector<uint8_t> MapFile::landUse(int column, int row) {
    gr::TileP t = m_core.tile(column, row, 1);
    return t ? t->cls : std::vector<uint8_t>(128 * 128, 0);
}

bool MapFile::covers(double x, double z) const {
    int i = int(std::floor(x / gr::T)) - gr::I0, j = int(std::floor(z / gr::T)) - gr::J0;
    return i >= 0 && j >= 0 && i < gr::NI && j < gr::NJ && m_core.idx[size_t(j) * size_t(gr::NI) + size_t(i)].have;
}

std::string MapFile::roadName(uint32_t edge) const {
    if (edge >= m_core.NE) return {};
    uint32_t n = m_core.ename[edge];
    return n < m_names.size() ? m_names[n] : std::string();
}

} // namespace gcs

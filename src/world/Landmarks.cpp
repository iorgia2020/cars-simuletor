#include "world/Landmarks.h"
#include "core/Files.h"
#include "core/Log.h"
#include "render/OcclusionMap.h"
#include "render/Renderer.h"
#include <windows.h>
#include <zstd.h>
#include <cstring>

namespace gcs {

namespace {
constexpr float kReach[3] = {420, 1700, 14000}; // metres to the border of the place: here a grade is loaded
constexpr float kShown[2] = {190, 1050};        // and up to here the finer grade is drawn

struct Reader {
    const uint8_t *p, *e;
    template <class T> T get() {
        T v{};
        if (size_t(e - p) >= sizeof(T)) memcpy(&v, p, sizeof(T)), p += sizeof(T);
        else p = e;
        return v;
    }
};

bool expand(const Bytes& b, float scale, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) { // see block() in tools/build_landmarks.py
    Reader r{b.data(), b.data() + b.size()};
    const uint32_t nv = r.get<uint32_t>(), ni = r.get<uint32_t>();
    constexpr size_t kBytes = 3 * 2 + 6 + 2 * 2 + 2;
    if (size_t(r.e - r.p) < size_t(nv) * kBytes + size_t(ni) * 3) return false;
    vertices.resize(nv);
    indices.resize(ni);
    int32_t column[13] = {};
    const uint8_t* at[13][2];
    for (int i = 0; i < 13; i++) {
        const bool wide = i < 3 || i == 9 || i == 10;
        at[i][0] = r.p, r.p += nv;
        at[i][1] = wide ? r.p : nullptr, r.p += wide ? nv : 0;
    }
    for (uint32_t k = 0; k < nv; k++) {
        for (int i = 0; i < 13; i++) column[i] += at[i][0][k] + (at[i][1] ? at[i][1][k] << 8 : 0);
        Vertex& v = vertices[k];
        for (int i = 0; i < 3; i++) v.position[i] = float(int16_t(column[i])) * scale;
        float x = float(int8_t(column[3])) / 127.0f, y = float(int8_t(column[4])) / 127.0f, z = 1 - std::fabs(x) - std::fabs(y);
        if (z < 0) {
            const float a = x;
            x = (1 - std::fabs(y)) * (a < 0 ? -1.0f : 1.0f);
            y = (1 - std::fabs(a)) * (y < 0 ? -1.0f : 1.0f);
        }
        const float l = std::max(std::sqrt(x * x + y * y + z * z), 1e-6f);
        packNormal(x / l, y / l, z / l, v.normal);
        for (int i = 0; i < 4; i++) v.colour[i] = uint8_t(column[5 + i]);
        v.uv0[0] = float(int16_t(column[9])) * 0.02f, v.uv0[1] = float(int16_t(column[10])) * 0.02f;
        v.uv1[0] = float(uint8_t(column[11])) / 8, v.uv1[1] = float(uint8_t(column[12])) / 8;
    }
    uint32_t value = 0;
    const uint8_t* q = r.p;
    for (uint32_t k = 0; k < ni; k++) {
        uint32_t d = uint32_t(q[k]) | uint32_t(q[ni + k]) << 8 | uint32_t(q[2 * size_t(ni) + k]) << 16;
        if (d & 0x800000) d |= 0xFF000000u;
        value += d;
        if (value >= nv) return false;
        indices[k] = value;
    }
    return true;
}
} // namespace

void Landmarks::init(Device& device, GraphicsPipeline& pipelines, Jobs& jobs, MapFile& map) {
    m_device = &device, m_pipelines = &pipelines, m_jobs = &jobs;
    const std::string path = files::data("map/landmarks.bin");
    HANDLE h = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        log::warn("no models of real buildings: %s is missing", path.c_str());
        return;
    }
    m_file = h;
    Block head{0, 20, 20};
    uint32_t w[5] = {};
    DWORD done = 0;
    ReadFile(h, w, 20, &done, nullptr);
    if (done != 20 || w[0] != 0x4d4c4347 || w[1] != 1) {
        log::warn("damaged: %s", path.c_str());
        close();
        return;
    }
    head = {0, w[3], w[4]};
    m_start = 20;
    Bytes b;
    if (!read(head, b)) return;
    m_start = 20 + uint64_t(w[3]);
    Reader r{b.data(), b.data() + b.size()};
    for (uint32_t i = 0; i < w[2] && r.p < r.e; i++) {
        Mark m;
        const uint8_t n = r.get<uint8_t>();
        if (r.e - r.p < n) break;
        m.name.assign(reinterpret_cast<const char*>(r.p), n);
        r.p += n;
        m.x = r.get<double>(), m.z = r.get<double>(), m.y = r.get<float>();
        for (float* v : {&m.lo.x, &m.lo.y, &m.lo.z, &m.hi.x, &m.hi.y, &m.hi.z, &m.scale}) *v = r.get<float>();
        const bool here = map.covers(m.x, m.z);
        for (int k = r.get<uint8_t>(); k > 0; k--) {
            gr::Site s;
            const uint8_t kind = r.get<uint8_t>();
            s.x = m.x, s.z = m.z;
            s.alone = kind & 1, s.level = kind & 2;
            s.y = r.get<float>(), s.blend = r.get<float>();
            s.p.resize(r.get<uint16_t>());
            for (gr::V2& v : s.p) v.x = r.get<float>(), v.y = r.get<float>();
            if (here) map.core().add_site(std::move(s));
        }
        for (Block& q : m.block) q.at = r.get<uint32_t>(), q.size = r.get<uint32_t>(), q.raw = r.get<uint32_t>();
        if (here) m_places.push_back(std::move(m));
    }
    log::info("real buildings: %zu", m_places.size());

    PipelineDesc d;
    d.vs = "world_vs", d.ps = "landmark_ps";
    d.targets = Renderer::surfaceFormats();
    d.depthFormat = DXGI_FORMAT_D32_FLOAT;
    d.depth = DepthMode::Write;
    d.vertices = VertexKind::Mesh;
    d.twoSided = true;
    m_pipeline[int(Pass::Main)] = pipelines.graphics("real buildings", d);
    d.ps = "envlandmark_ps";
    d.targets = {DXGI_FORMAT_R16G16B16A16_FLOAT};
    m_pipeline[int(Pass::Environment)] = pipelines.graphics("real buildings in reflections", d);
    d.vs = "shadow_vs", d.ps = nullptr;
    d.targets.clear();
    d.clampDepth = true;
    d.slopeBias = -1.5f;
    m_pipeline[int(Pass::Shadow)] = pipelines.graphics("real buildings, shadow", d);
}

void Landmarks::close() {
    if (m_file) CloseHandle(m_file);
    m_file = nullptr;
    m_places.clear();
    m_near.clear();
}

bool Landmarks::read(const Block& b, Bytes& out) const {
    Bytes packed(b.size);
    {
        std::lock_guard lock(m_mutex);
        if (!m_file) return false;
        LARGE_INTEGER at;
        at.QuadPart = LONGLONG(m_start + b.at);
        DWORD done = 0;
        if (!SetFilePointerEx(m_file, at, nullptr, FILE_BEGIN) || !ReadFile(m_file, packed.data(), b.size, &done, nullptr) || done != b.size) return false;
    }
    out.resize(b.raw);
    const size_t n = ZSTD_decompress(out.data(), out.size(), packed.data(), packed.size());
    return !ZSTD_isError(n) && n == out.size();
}

void Landmarks::update(DVec3 centre, GeometryPool& geometry) {
    {
        std::lock_guard lock(m_doneMutex);
        for (auto& [i, g, data] : m_done) {
            Grade& q = m_places[size_t(i)].grade[g];
            q.data = data;
            m_running--;
        }
        m_done.clear();
    }
    if (m_turn++ % 8 == 0) { // which ones are near does not change from picture to picture
        m_near.clear();
        for (size_t i = 0; i < m_places.size(); i++) {
            Mark& m = m_places[i];
            const double a = std::max({m.x + double(m.lo.x) - centre.x, centre.x - m.x - double(m.hi.x), 0.0}), b = std::max({m.z + double(m.lo.z) - centre.z, centre.z - m.z - double(m.hi.z), 0.0});
            m.away = float(std::sqrt(a * a + b * b));
            const float size = length(m.hi - m.lo), reach = std::min(kReach[2], 1200 + size * 90); // small things are not seen from far away
            for (int g = 0; g < kGrades; g++) {
                Grade& q = m.grade[g];
                const float r = g == 2 ? reach : kReach[g];
                if (q.state == 2 && !q.data && m.away > r * 1.25f + 60) geometry.remove(q.mesh), q.state = 0;
            }
            if (m.away < reach * 1.25f + 60) m_near.push_back(int(i));
        }
        std::sort(m_near.begin(), m_near.end(), [&](int a, int b) { return m_places[size_t(a)].away < m_places[size_t(b)].away; });
        for (int g : {2, 1, 0})
            for (int i : m_near) {
                Mark& m = m_places[size_t(i)];
                Grade& q = m.grade[g];
                if (q.state || m_running >= 6 || (g < 2 && m.away > kReach[g])) continue;
                q.state = 1;
                m_running++;
                m_jobs->add([this, i, g] {
                    auto data = std::make_shared<Ready>();
                    const Mark& w = m_places[size_t(i)];
                    Bytes b;
                    if (!read(w.block[g], b) || !expand(b, w.scale, data->vertices, data->indices)) data->vertices.clear(), data->indices.clear();
                    std::lock_guard lock(m_doneMutex);
                    m_done.push_back({i, g, data});
                });
            }
    }
    int more = 3; // of them every frame
    for (int i : m_near)
        for (Grade& q : m_places[size_t(i)].grade)
            if (q.data && more-- > 0) {
                q.mesh = geometry.add(q.data->vertices.data(), uint32_t(q.data->vertices.size()), q.data->indices.data(), uint32_t(q.data->indices.size()));
                q.data.reset();
                q.state = 2;
            }
}

void Landmarks::draw(Pass pass, const ViewConstants& view, DVec3 origin, GeometryPool& geometry, const OcclusionMap* hidden, int& calls, uint64_t& triangles) const {
    if (m_near.empty()) return;
    const Frustum frustum = Frustum::from(view.viewProj);
    bool begun = false;
    for (int i : m_near) {
        const Mark& m = m_places[size_t(i)];
        const Vec3 at = DVec3{m.x, double(m.y), m.z} - origin, lo = m.lo + at, hi = m.hi + at;
        const Vec3 near{clamp(view.eye.x, lo.x, hi.x), clamp(view.eye.y, lo.y, hi.y), clamp(view.eye.z, lo.z, hi.z)};
        const float away = length(near - view.eye);
        if (pass == Pass::Shadow && m.away > 1500) continue;
        if (pass == Pass::Environment && m.away > 2500) continue;
        if (!frustum.box(lo, hi) || (hidden && hidden->hides(lo, hi))) continue;
        int g = pass == Pass::Main ? (away < kShown[0] ? 0 : (away < kShown[1] ? 1 : 2)) : (away < 400 ? 1 : 2);
        while (g < kGrades - 1 && !m.grade[g].mesh) g++;
        while (g > 0 && !m.grade[g].mesh) g--;
        const MeshRange& r = m.grade[g].mesh;
        if (!r) continue;
        if (!begun) {
            geometry.bind();
            m_pipelines->use(m_pipeline[int(pass)]);
            begun = true;
        }
        DrawPush p;
        p.offset = at;
        p.flags = g == 0 ? 1 : 0;
        m_device->push(&p, sizeof p);
        geometry.draw(r);
        calls++;
        triangles += r.indices / 3;
    }
}

void Landmarks::addSolids(const WorldCell& cell, std::vector<Vec3>& out) const {
    if (cell.level != 0) return;
    for (const Mark& m : m_places) {
        if (m.x + double(m.hi.x) < cell.x || m.x + double(m.lo.x) > cell.x + double(cell.size) || m.z + double(m.hi.z) < cell.z || m.z + double(m.lo.z) > cell.z + double(cell.size)) continue;
        Bytes b;
        if (!read(m.block[kGrades], b)) continue;
        Reader r{b.data(), b.data() + b.size()};
        const Vec3 at{float(m.x - cell.x), m.y, float(m.z - cell.z)};
        for (uint32_t n = r.get<uint32_t>(); n > 0 && r.p < r.e; n--) {
            Vec3 c[3];
            for (Vec3& v : c) v.x = r.get<float>(), v.y = r.get<float>(), v.z = r.get<float>(), v = v + at;
            const float x = (c[0].x + c[1].x + c[2].x) / 3, z = (c[0].z + c[1].z + c[2].z) / 3;
            if (x < 0 || z < 0 || x >= cell.size || z >= cell.size) continue; // every triangle belongs to one square
            for (Vec3 v : c) out.push_back(v);
        }
    }
}

} // namespace gcs

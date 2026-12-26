// Lots of car dealers and workshops: where they are, and nothing else that stands on them
#include "world/map/CellBuilder.h"

namespace gr {
static float sqr(float v) { return v * v; }

void Core::set_venues(const Bytes& b) {
    venues.clear();
    venueSquares.clear();
    uint32_t n = 0;
    if (b.size() < 8 || memcmp(b.data(), "GCVN", 4)) return;
    memcpy(&n, b.data() + 4, 4);
    constexpr size_t kRecord = 68;
    for (uint32_t i = 0; i < n && 8 + (i + 1) * kRecord <= b.size(); i++) {
        const uint8_t* q = b.data() + 8 + i * kRecord;
        Venue v;
        uint32_t kind;
        char name[41] = {};
        memcpy(&kind, q, 4);
        memcpy(&v.x, q + 4, 8);
        memcpy(&v.z, q + 12, 8);
        memcpy(&v.yaw, q + 20, 4);
        memcpy(&v.y, q + 24, 4);
        memcpy(name, q + 28, 40);
        v.kind = (int)kind;
        v.name = name;
        venueSquares.emplace(venueKey(v.x, v.z), (int)venues.size());
        venues.push_back(std::move(v));
    }
}

void Core::venues_near(double x, double z, float reach, std::vector<const Venue*>& out) const {
    if (reach > 3000) return;
    const int n = (int)std::ceil(reach / 256);
    for (int i = -n; i <= n; i++)
        for (int j = -n; j <= n; j++) {
            auto r = venueSquares.equal_range(venueKey(x + i * 256, z + j * 256));
            for (auto q = r.first; q != r.second; ++q) {
                const Venue& v = venues[q->second];
                if (std::fabs(v.x - x) < reach && std::fabs(v.z - z) < reach) out.push_back(&v);
            }
        }
}

float Site::distance(double px, double pz) const {
    const float a = (float)(px - x), b = (float)(pz - z);
    const float dx = std::max(std::max(x0 - a, a - x1), 0.f), dz = std::max(std::max(z0 - b, b - z1), 0.f);
    if (dx > 40 || dz > 40) return std::hypot(dx, dz);
    float best = 1e9f;
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        const V2 &u = p[j], &v = p[i];
        const float ex = v.x - u.x, ez = v.y - u.y, l = ex * ex + ez * ez, t = l > 0 ? clampf(((a - u.x) * ex + (b - u.y) * ez) / l, 0, 1) : 0;
        best = std::min(best, sqr(a - u.x - ex * t) + sqr(b - u.y - ez * t));
        if ((u.y > b) != (v.y > b) && a < (v.x - u.x) * (b - u.y) / (v.y - u.y) + u.x) in = !in;
    }
    return in ? -std::sqrt(best) : std::sqrt(best);
}

void Core::add_site(Site s) {
    if (s.p.size() < 3) return;
    s.x0 = s.z0 = 1e9f, s.x1 = s.z1 = -1e9f;
    for (V2 v : s.p) s.x0 = std::min(s.x0, v.x), s.x1 = std::max(s.x1, v.x), s.z0 = std::min(s.z0, v.y), s.z1 = std::max(s.z1, v.y);
    const double m = 8;
    for (double a = std::floor((s.x + s.x0 - m) / 256); a <= std::floor((s.x + s.x1 + m) / 256); a++)
        for (double b = std::floor((s.z + s.z0 - m) / 256); b <= std::floor((s.z + s.z1 + m) / 256); b++) siteSquares.emplace(venueKey(a * 256 + 1, b * 256 + 1), (int)sites.size());
    sites.push_back(std::move(s));
}

void Core::sites_near(double x0, double z0, double x1, double z1, std::vector<const Site*>& out) const {
    if (sites.empty() || (x1 - x0) * (z1 - z0) > 4e7) return;
    std::vector<int> list;
    for (double a = std::floor(x0 / 256); a <= std::floor(x1 / 256); a++)
        for (double b = std::floor(z0 / 256); b <= std::floor(z1 / 256); b++) {
            auto r = siteSquares.equal_range(venueKey(a * 256 + 1, b * 256 + 1));
            for (auto q = r.first; q != r.second; ++q) list.push_back(q->second);
        }
    std::sort(list.begin(), list.end());
    list.erase(std::unique(list.begin(), list.end()), list.end());
    for (int k : list) out.push_back(&sites[(size_t)k]);
}

void clear_sites(Cell2& c, const Core* core) { // no trees, lamps and cars inside of real buildings
    std::vector<const Site*> list;
    core->sites_near(c.ox, c.oz, c.ox + (double)c.size, c.oz + (double)c.size, list);
    if (list.empty()) return;
    for (auto& [kind, group] : c.inst) {
        if (kind == I_BOX) continue;
        std::vector<float>& t = group.t;
        const float margin = kind >= I_OLIVE && kind < I_BOX ? 1.2f : .2f;
        size_t to = 0;
        for (size_t i = 0; i + 15 < t.size(); i += 16) {
            const double x = c.ox + (double)t[i + 3], z = c.oz + (double)t[i + 11];
            bool in = false;
            for (const Site* s : list) in = in || (s->alone && s->distance(x, z) < margin);
            if (in) continue;
            if (to != i) std::copy(t.begin() + (std::ptrdiff_t)i, t.begin() + (std::ptrdiff_t)i + 16, t.begin() + (std::ptrdiff_t)to);
            to += 16;
        }
        t.resize(to);
    }
}

void clear_venues(Cell2& c, const Lat& L) {
    for (const Venue* v : L.venues) {
        auto inside = [&](float x, float z, float margin) { return v->distance(c.ox + (double)x, c.oz + (double)z, .4f) < margin; };
        for (auto& [kind, group] : c.inst) {
            std::vector<float>& t = group.t;
            const float margin = kind >= I_OLIVE && kind < I_BOX ? 2.2f : (kind == I_PARKED || kind == 30 || kind == 31 ? 1.6f : .3f); // crowns of trees, cars
            size_t to = 0;
            for (size_t i = 0; i + 15 < t.size(); i += 16) {
                if (inside(t[i + 3], t[i + 11], margin)) continue;
                if (to != i) std::copy(t.begin() + (std::ptrdiff_t)i, t.begin() + (std::ptrdiff_t)i + 16, t.begin() + (std::ptrdiff_t)to);
                to += 16;
            }
            t.resize(to);
        }
        std::erase_if(c.labs, [&](const Cell::Lab& l) { return inside(l.p.x, l.p.z, .3f); });
    }
}

} // namespace gr

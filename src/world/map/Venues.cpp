// Lots of car dealers and workshops: where they are, and nothing else that stands on them
#include "world/map/CellBuilder.h"

namespace gr {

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

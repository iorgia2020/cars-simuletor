#include "world/map/CellBuilder.h"

namespace gr {
static const float CELL = 8; // of the grid, metres

void Houses::load(const Core* core, int ox, int oz, float from, float to) {
    lo = from;
    n = std::max(1, (int)std::ceil((to - from) / CELL));
    cells.assign((size_t)n * n, {});
    homes.assign((size_t)n * n, {});
    auto index = [&](float v) { return (int)std::floor((v - lo) / CELL); };
    int a0 = (int)std::floor((ox + (double)from) / T) - I0, a1 = (int)std::floor((ox + (double)to) / T) - I0, b0 = (int)std::floor((oz + (double)from) / T) - J0,
        b1 = (int)std::floor((oz + (double)to) / T) - J0;
    for (int b = b0; b <= b1; b++)
        for (int a = a0; a <= a1; a++) {
            TileP t = core->tile(a, b, 4);
            if (!t || !t->blds) continue;
            const BldTile& B = *t->blds;
            float tx = (float)((a + I0) * T - ox), tz = (float)((b + J0) * T - oz);
            for (uint32_t k = 0; k < B.n; k++) {
                uint32_t o0 = B.off[k], o1 = B.off[k + 1];
                if (o1 - o0 < 3 || B.use[k] == 9) continue; // 9: a roof on posts
                House h{1e9f, 1e9f, -1e9f, -1e9f, (int)walls.size(), 0};
                for (uint32_t v = o0, u = o1 - 1; v < o1; u = v++) {
                    V2 p{tx + B.xz[u * 2] * .2f, tz + B.xz[u * 2 + 1] * .2f}, q{tx + B.xz[v * 2] * .2f, tz + B.xz[v * 2 + 1] * .2f};
                    walls.push_back({p, q});
                    h.x0 = std::min(h.x0, q.x);
                    h.x1 = std::max(h.x1, q.x);
                    h.z0 = std::min(h.z0, q.y);
                    h.z1 = std::max(h.z1, q.y);
                }
                h.count = (int)walls.size() - h.first;
                int i0 = index(h.x0), i1 = index(h.x1), j0 = index(h.z0), j1 = index(h.z1);
                if (i1 < 0 || j1 < 0 || i0 >= n || j0 >= n || core->cleared(ox + (double)(h.x0 + h.x1) * .5, oz + (double)(h.z0 + h.z1) * .5)) {
                    walls.resize((size_t)h.first);
                    continue;
                }
                for (int j = std::max(j0, 0); j <= std::min(j1, n - 1); j++)
                    for (int i = std::max(i0, 0); i <= std::min(i1, n - 1); i++) homes[(size_t)j * n + i].push_back((int)houses.size());
                for (int w = h.first; w < h.first + h.count; w++) {
                    const Wall& s = walls[(size_t)w];
                    int u0 = std::max(index(std::min(s.a.x, s.b.x)), 0), u1 = std::min(index(std::max(s.a.x, s.b.x)), n - 1), v0 = std::max(index(std::min(s.a.y, s.b.y)), 0),
                        v1 = std::min(index(std::max(s.a.y, s.b.y)), n - 1);
                    for (int j = v0; j <= v1; j++)
                        for (int i = u0; i <= u1; i++) cells[(size_t)j * n + i].push_back(w);
                }
                houses.push_back(h);
            }
        }
}

bool Houses::inside(float x, float z) const {
    int i = (int)std::floor((x - lo) / CELL), j = (int)std::floor((z - lo) / CELL);
    if (i < 0 || j < 0 || i >= n || j >= n) return false;
    for (int k : homes[(size_t)j * n + i]) {
        const House& h = houses[(size_t)k];
        if (x < h.x0 || x > h.x1 || z < h.z0 || z > h.z1) continue;
        bool in = false;
        for (int w = h.first; w < h.first + h.count; w++) {
            const Wall& s = walls[(size_t)w];
            if ((s.a.y > z) != (s.b.y > z) && x < (s.b.x - s.a.x) * (z - s.a.y) / (s.b.y - s.a.y) + s.a.x) in = !in;
        }
        if (in) return true;
    }
    return false;
}

float Houses::distance(float x, float z, float reach) const {
    float best = reach;
    around(x, z, reach, [&](const Wall& s) {
        float dx = s.b.x - s.a.x, dz = s.b.y - s.a.y, l = dx * dx + dz * dz, t = l > 0 ? clampf(((x - s.a.x) * dx + (z - s.a.y) * dz) / l, 0, 1) : 0;
        best = std::min(best, std::hypot(x - s.a.x - dx * t, z - s.a.y - dz * t));
    });
    return inside(x, z) ? -best : best;
}

void Houses::around(float x, float z, float reach, const std::function<void(const Wall&)>& each) const {
    int i0 = std::max((int)std::floor((x - reach - lo) / CELL), 0), i1 = std::min((int)std::floor((x + reach - lo) / CELL), n - 1),
        j0 = std::max((int)std::floor((z - reach - lo) / CELL), 0), j1 = std::min((int)std::floor((z + reach - lo) / CELL), n - 1);
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++)
            for (int w : cells[(size_t)j * n + i]) each(walls[(size_t)w]); // a long wall is met in several cells
}
} // namespace gr

// Nothing stands on a carriageway: takes away the pieces of rails, parapets and walls, the trees and posts that another road runs through
#include "world/map/CellBuilder.h"

namespace gr {

namespace {
struct Ways { // where cars drive, every half metre: the ground, and all bridges and tunnels
    static constexpr float kStep = .5f;
    int side;
    std::vector<float> ground;             // height of the road, NAN: none
    std::vector<int> head;
    struct Over {
        float y;
        int edge, next;
    };
    std::vector<Over> over;

    Ways(const Cell2& c, const Lat& L, const std::vector<Edge>& E) : side((int)(c.size / kStep)), ground((size_t)side * side, NAN), head((size_t)side * side, -1) {
        for (int j = 0; j < side; j++)
            for (int i = 0; i < side; i++) {
                const float x = (i + .5f) * kStep, z = (j + .5f) * kStep;
                const int k = ((int)(z / L.st + .5f) + L.m) * L.N + (int)(x / L.st + .5f) + L.m, e = L.ne[(size_t)k];
                if (e < 0 || E[(size_t)e].cls > SERVICE || L.bil(L.sd, x, z) > -.35f) continue;
                ground[(size_t)j * side + i] = L.bil(L.z, x, z);
            }
        for (int e = 0; e < (int)E.size(); e++) {
            const Edge& g = E[(size_t)e];
            if (!(g.fl & (F_BRIDGE | F_TUNNEL)) || g.cls > SERVICE) continue;
            for (size_t s = 0; s + 1 < g.p.size(); s++) {
                const V3 a = g.p[s], b = g.p[s + 1];
                const float l = std::hypot(b.x - a.x, b.z - a.z);
                if (l < 1e-3f) continue;
                const V3 n{-(b.z - a.z) / l, 0, (b.x - a.x) / l};
                for (float t = 0; t < l; t += .4f)
                    for (float o = -g.hw + .35f; o <= g.hw - .35f; o += .4f) {
                        const V3 p = a + (b - a) * (t / l) + n * o;
                        const int i = (int)std::floor(p.x / kStep), j = (int)std::floor(p.z / kStep);
                        if (i < 0 || j < 0 || i >= side || j >= side) continue;
                        int& h = head[(size_t)j * side + i];
                        if (h >= 0 && over[(size_t)h].edge == e) continue;
                        over.push_back({p.y, e, h});
                        h = (int)over.size() - 1;
                    }
            }
        }
    }
    bool hit(float x, float z, float low, float high) const { // would a car touch something between these heights?
        const int i = (int)std::floor(x / kStep), j = (int)std::floor(z / kStep);
        if (i < 0 || j < 0 || i >= side || j >= side) return false;
        const size_t q = (size_t)j * side + i;
        if (high > ground[q] + .3f && low < ground[q] + 2.6f) return true;
        for (int o = head[q]; o >= 0; o = over[(size_t)o].next)
            if (high > over[(size_t)o].y + .3f && low < over[(size_t)o].y + 2.6f) return true;
        return false;
    }
    bool triangle(const V3 (&p)[3]) const {
        const V3 n = norm(cross(p[1] - p[0], p[2] - p[0]));
        if (!(std::fabs(n.y) < .75f)) return false; // floors and roofs
        const V3 m = (p[0] + p[1] + p[2]) * (1.f / 3);
        int on = 0;
        float low = std::min({p[0].y, p[1].y, p[2].y}), high = std::max({p[0].y, p[1].y, p[2].y});
        if (hit(m.x, m.z, low, high)) on += 2;
        for (const V3& q : p) on += hit(q.x + (m.x - q.x) * .25f, q.z + (m.z - q.z) * .25f, low, high);
        return on >= 3;
    }
};

void clear_mesh(Mesh& m, const Ways& w) {
    size_t to = 0;
    for (size_t i = 0; i + 2 < m.i.size(); i += 3) {
        V3 p[3];
        for (int k = 0; k < 3; k++) {
            const size_t v = (size_t)m.i[i + k] * 3;
            p[k] = {m.v[v], m.v[v + 1], m.v[v + 2]};
        }
        if (w.triangle(p)) continue;
        for (int k = 0; k < 3; k++) m.i[to++] = m.i[i + k];
    }
    m.i.resize(to);
}
} // namespace

void tidy_walls(Cell2& c, const Lat& L, const std::vector<Edge>& E) { // after the furniture of the roads, before the houses
    const Ways w(c, L, E);
    clear_mesh(c.rail, w);
    clear_mesh(c.detail, w);
    size_t to = 0;
    for (size_t t = 0; t + 8 < c.col.size(); t += 9) {
        V3 p[3];
        for (int k = 0; k < 3; k++) p[k] = {c.col[t + k * 3], c.col[t + k * 3 + 1], c.col[t + k * 3 + 2]};
        if (w.triangle(p)) continue;
        for (int k = 0; k < 9; k++) c.col[to + k] = c.col[t + k];
        to += 9;
    }
    c.col.resize(to);
}

void tidy_things(Cell2& c, const Lat& L, const std::vector<Edge>& E) { // at the end
    const Ways w(c, L, E);
    for (auto& [kind, list] : c.inst) {
        const bool tree = kind >= I_OLIVE && kind < I_BOX && kind != I_MAQUIS && kind != I_SHRUB && kind != I_WHEAT && kind != I_REED && kind != I_VINE && kind != I_FORESTB && kind != I_FORESTC;
        const bool post = kind < I_AC && kind != I_SOLAR && kind != I_TANK && kind != I_ANT && kind != I_HEATER;
        if (!tree && !post) continue;
        const size_t n = list.t.size() / 16;
        size_t to = 0;
        for (size_t i = 0; i < n; i++) {
            const float* t = &list.t[i * 16];
            if (w.hit(t[3], t[11], t[7], t[7] + 2.4f)) continue;
            if (to != i) std::copy_n(t, 16, &list.t[to * 16]);
            to++;
        }
        list.t.resize(to * 16);
    }
}

} // namespace gr

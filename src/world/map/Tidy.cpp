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
    // What to do with a piece of a wall: 0 keep it, 1 take it away, 2 cut it: only a part of it stands on a carriageway. a, b: its longest side seen from above
    int judge(const V3 (&p)[3], int& a, int& b) const {
        const V3 n = norm(cross(p[1] - p[0], p[2] - p[0]));
        if (!(std::fabs(n.y) < .75f)) return 0; // floors and roofs
        float l = -1;
        for (int k = 0; k < 3; k++) {
            const float d = std::hypot(p[(k + 1) % 3].x - p[k].x, p[(k + 1) % 3].z - p[k].z);
            if (d > l) l = d, a = k, b = (k + 1) % 3;
        }
        const V3 A = p[a], B = p[b], m = (p[0] + p[1] + p[2]) * (1.f / 3);
        if (std::max(A.x, B.x) < 0 || std::max(A.z, B.z) < 0 || std::min(A.x, B.x) > side * kStep || std::min(A.z, B.z) > side * kStep) return 0;
        const float low = std::min({p[0].y, p[1].y, p[2].y}), high = std::max({p[0].y, p[1].y, p[2].y});
        const int steps = std::clamp((int)std::ceil(l / .3f), 1, 200);
        int on = 0;
        for (int s = 0; s <= steps; s++) {
            const float t = (float)s / (float)steps;
            on += hit(A.x + (B.x - A.x) * t, A.z + (B.z - A.z) * t, low, high);
        }
        if (!on) return hit(m.x, m.z, low, high) ? 1 : 0;
        return on == steps + 1 || l < .7f ? 1 : 2;
    }
};

int halfway(Mesh& m, int a, int b) { // a new vertex in the middle
    auto add = [&](auto& v, int parts) {
        if (v.size() < (size_t)(std::max(a, b) + 1) * parts) return;
        for (int k = 0; k < parts; k++) {
            const auto x = v[(size_t)a * parts + k], y = v[(size_t)b * parts + k];
            v.push_back((std::decay_t<decltype(v[0])>)((x + y) / 2));
        }
    };
    const int id = (int)m.nv();
    add(m.v, 3), add(m.n, 3), add(m.uv, 2), add(m.uv2, 2), add(m.c, 4), add(m.cu, 4);
    return id;
}

void clear_mesh(Mesh& m, const Ways& w) {
    std::vector<int32_t> out;
    out.reserve(m.i.size());
    std::vector<std::array<int32_t, 4>> todo;
    for (size_t i = 0; i + 2 < m.i.size(); i += 3) {
        todo.push_back({m.i[i], m.i[i + 1], m.i[i + 2], 0});
        while (!todo.empty()) {
            const std::array<int32_t, 4> t = todo.back();
            todo.pop_back();
            V3 p[3];
            for (int k = 0; k < 3; k++) p[k] = {m.v[(size_t)t[k] * 3], m.v[(size_t)t[k] * 3 + 1], m.v[(size_t)t[k] * 3 + 2]};
            int a = 0, b = 1;
            const int what = w.judge(p, a, b);
            if (what == 1) continue;
            if (what == 0 || t[3] > 8) {
                out.insert(out.end(), {t[0], t[1], t[2]});
                continue;
            }
            const int mid = halfway(m, t[a], t[b]);
            std::array<int32_t, 4> x = t, y = t;
            x[b] = mid, y[a] = mid, x[3]++, y[3]++;
            todo.push_back(x), todo.push_back(y);
        }
    }
    m.i = std::move(out);
}
} // namespace

void tidy_walls(Cell2& c, const Lat& L, const std::vector<Edge>& E) { // after the furniture of the roads, before the houses
    const Ways w(c, L, E);
    clear_mesh(c.rail, w);
    clear_mesh(c.detail, w);
    std::vector<float> col;
    col.reserve(c.col.size());
    struct Piece {
        V3 p[3];
        int depth;
    };
    std::vector<Piece> todo;
    for (size_t t = 0; t + 8 < c.col.size(); t += 9) {
        Piece q{{}, 0};
        for (int k = 0; k < 3; k++) q.p[k] = {c.col[t + k * 3], c.col[t + k * 3 + 1], c.col[t + k * 3 + 2]};
        todo.push_back(q);
        while (!todo.empty()) {
            q = todo.back();
            todo.pop_back();
            int a = 0, b = 1;
            const int what = w.judge(q.p, a, b);
            if (what == 1) continue;
            if (what == 0 || q.depth > 8) {
                for (const V3& v : q.p) col.insert(col.end(), {v.x, v.y, v.z});
                continue;
            }
            q.depth++;
            Piece x = q, y = q;
            x.p[b] = y.p[a] = (q.p[a] + q.p[b]) * .5f;
            todo.push_back(x), todo.push_back(y);
        }
    }
    c.col = std::move(col);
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

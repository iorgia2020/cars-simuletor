#include "world/WorldGround.h"

namespace gcs {

namespace {
constexpr int kSize = kCellSize[0];

float limited(float a, float b) { // slope at a point between two pieces; never swings over at an edge
    if (a * b <= 0) return 0;
    float s = std::min({std::fabs(a + b) * 0.5f, 2 * std::fabs(a), 2 * std::fabs(b)});
    return a > 0 ? s : -s;
}
float smooth(float p0, float p1, float p2, float p3, float t) { // a round line through the points, not a broken one
    if (p0 != p0) p0 = 2 * p1 - p2;
    if (p3 != p3) p3 = 2 * p2 - p1;
    float d = p2 - p1, a = limited(p1 - p0, d), b = limited(d, p3 - p2), t2 = t * t, t3 = t2 * t;
    return p1 + a * (t3 - 2 * t2 + t) + (3 * t2 - 2 * t3) * d + b * (t3 - t2);
}

Ground fromLand(int kind) { // see the list of kinds in shaders/ground.hlsli
    switch (kind) {
        case 1: return Ground::Soil;
        case 7:
        case 9: return Ground::Soil;
        case 11:
        case 12:
        case 18: return Ground::Hard;
        case 13: return Ground::Sand;
        default: return Ground::Grass;
    }
}
} // namespace

const WorldCell* WorldGround::find(double x, double z) const {
    int a = int(std::floor(x / kSize)), b = int(std::floor(z / kSize));
    for (const Square& s : m_squares)
        if (s.cell->column == a && s.cell->row == b) return s.cell.get();
    return nullptr;
}

bool WorldGround::update(DVec3 centre, const DVec3* walker) {
    const DVec3 around[2] = {centre, walker ? *walker : centre};
    auto distance = [&](int a, int b) {
        double least = 1e9;
        for (const DVec3& c : around) {
            double u = std::max({a * double(kSize) - c.x, c.x - (a + 1) * double(kSize), 0.0}), v = std::max({b * double(kSize) - c.z, c.z - (b + 1) * double(kSize), 0.0});
            least = std::min(least, std::sqrt(u * u + v * v));
        }
        return least;
    };
    for (size_t i = 0; i < m_squares.size();) {
        Square& s = m_squares[i];
        if (distance(s.cell->column, s.cell->row) > 160) {
            m_physics->remove(s.land);
            m_physics->remove(s.structure);
            m_squares.erase(m_squares.begin() + std::ptrdiff_t(i));
        } else {
            i++;
        }
    }
    for (int k = 0; k < (walker ? 2 : 1); k++) {
        const DVec3 c = around[k];
        int a0 = int(std::floor((c.x - 90) / kSize)), a1 = int(std::floor((c.x + 90) / kSize)), b0 = int(std::floor((c.z - 90) / kSize)), b1 = int(std::floor((c.z + 90) / kSize));
        for (int a = a0; a <= a1; a++)
            for (int b = b0; b <= b1; b++) {
                if (distance(a, b) > 90 || find((a + 0.5) * kSize, (b + 0.5) * kSize)) continue;
                auto cell = m_map->nearCell(a, b);
                if (!cell || !cell->source) continue;
                Square s;
                s.cell = cell;
                s.land = m_physics->add(cell->landShape, cell->x, cell->z, false);
                s.structure = m_physics->add(cell->structureShape, cell->x, cell->z, true);
                m_squares.push_back(std::move(s));
            }
    }
    for (double x : {-3.2, 3.2}) // under every wheel, and where they will be in the next steps
        for (double z : {-3.2, 3.2})
            if (!find(centre.x + x, centre.z + z)) return false;
    return true;
}

void WorldGround::clear() {
    for (Square& s : m_squares) {
        m_physics->remove(s.land);
        m_physics->remove(s.structure);
    }
    m_squares.clear();
}

void WorldGround::prepare(int wheel, DVec3 c, float radius) {
    Deck& d = m_deck[wheel];
    d.there = false;
    GroundHit h = m_physics->ray(c + Vec3{0, radius * 0.8f, 0}, {0, -2.5f, 0}, true);
    if (!h.hit || h.normal.y < 0.6f) return;
    d.there = true;
    d.point = c + Vec3{0, radius * 0.8f - h.distance, 0};
    d.normal = h.normal;
}

GroundPoint WorldGround::at(int wheel, double x, double z, double below) const {
    GroundPoint p;
    if (m_deck[wheel].there) {
        const Deck& d = m_deck[wheel];
        double y = d.point.y - (double(d.normal.x) * (x - d.point.x) + double(d.normal.z) * (z - d.point.z)) / double(d.normal.y);
        if (y <= below) p.height = y;
    }
    const WorldCell* cell = find(x, z);
    if (!cell) {
        if (p.height < -1e8) { // the square is not there yet
            SurfacePoint s = m_map->surface(x, z);
            p.height = s.height;
            p.ground = s.toRoad < 0 ? Ground::Asphalt : Ground::Grass;
        }
        return p;
    }
    const gr::Cell2& c = *cell->source;
    const int n = c.latn;
    float u = float(x - cell->x) / c.st + float(c.latm), v = float(z - cell->z) / c.st + float(c.latm);
    int a = std::clamp(int(u), 1, n - 3), b = std::clamp(int(v), 1, n - 3);
    float fu = u - float(a), fv = v - float(b);
    const float* q = &c.z[size_t(b) * size_t(n) + size_t(a)];
    if (q[0] != q[0] || q[1] != q[1] || q[n] != q[n] || q[n + 1] != q[n + 1]) return p; // the ground is open here: tunnel or bridge
    float row[4];
    for (int i = -1; i < 3; i++) {
        const float* r = q + i * n;
        row[i + 1] = r[0] != r[0] || r[1] != r[1] ? NAN : smooth(r[-1], r[0], r[1], r[2], fu);
    }
    float height = smooth(row[0], row[1], row[2], row[3], fv);
    auto mix = [&](const std::vector<float>& f) {
        const float* r = &f[size_t(b) * size_t(n) + size_t(a)];
        return lerp(lerp(r[0], r[1], fu), lerp(r[n], r[n + 1], fu), fv);
    };
    float edge = mix(c.sd), raise = edge > 0 ? mix(c.raise) : 0;
    height += raise;
    if (edge < 0) // speed bumps
        for (size_t i = 0; i + 4 < c.bumps.size(); i += 5) {
            float dx = float(x - cell->x) - c.bumps[i], dz = float(z - cell->z) - c.bumps[i + 1], along = std::fabs(dx * c.bumps[i + 2] + dz * c.bumps[i + 3]);
            if (along > 0.75f || std::fabs(dx * c.bumps[i + 3] - dz * c.bumps[i + 2]) > c.bumps[i + 4]) continue;
            height += 0.08f * (0.5f + 0.5f * std::cos(along / 0.75f * kPi));
        }
    if (double(height) > below || double(height) < p.height) return p;
    p.height = double(height);
    if (edge < 0) {
        int m = c.mat[size_t(b + (fv > 0.5f)) * size_t(n) + size_t(a + (fu > 0.5f))];
        p.ground = m == 2 ? Ground::Dirt : (m == 1 ? Ground::Stones : Ground::Asphalt);
    } else if (const int laid = c.cover.empty() ? 0 : c.cover[size_t(b + (fv > 0.5f)) * size_t(n) + size_t(a + (fu > 0.5f))]; laid == 17 || laid == 19 || laid == 21) {
        p.ground = Ground::Grass;
    } else if (laid == 18) {
        p.ground = Ground::Soil;
    } else if (raise > 0.05f) {
        p.ground = Ground::Pavement;
    } else {
        int i = std::clamp(int((x - cell->x) / 8), 0, 31), j = std::clamp(int((z - cell->z) / 8), 0, 31);
        p.ground = cell->land.empty() ? Ground::Grass : fromLand(cell->land[size_t(j) * 32 + size_t(i)]);
        if (edge < 1.2f && p.ground == Ground::Grass) p.ground = Ground::Soil; // the trodden edge of the road
    }
    return p;
}

float WorldGround::toRoad(double x, double z) const {
    const WorldCell* cell = find(x, z);
    if (!cell) return 1e4f;
    const gr::Cell2& c = *cell->source;
    float u = float(x - cell->x) / c.st + float(c.latm), v = float(z - cell->z) / c.st + float(c.latm);
    int a = std::clamp(int(u), 0, c.latn - 2), b = std::clamp(int(v), 0, c.latn - 2);
    float fu = u - float(a), fv = v - float(b);
    const float* r = &c.sd[size_t(b) * size_t(c.latn) + size_t(a)];
    return lerp(lerp(r[0], r[1], fu), lerp(r[c.latn], r[c.latn + 1], fu), fv);
}

} // namespace gcs

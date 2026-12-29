#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "core/Log.h"
#include "garage/GarageSystem.h"
#include "navigation/NavigationSystem.h"
#include "ui/Language.h"
#include "world/WorldManager.h"
#include <sstream>

namespace gcs {

namespace {
#include "activities/Sights.inc"
constexpr double kCell = 1024;
int64_t cellOf(double x, double z) { return int64_t(std::floor(x / kCell)) * 1000003 + int64_t(std::floor(z / kCell)); }
constexpr uint32_t kForCars = (1u << gr::TRACK) | (1u << gr::PEDES) | (1u << gr::RUNWAY);
uint32_t hashOf(double x, double z) { return hash32(uint32_t(int(std::floor(x))) * 73856093u ^ uint32_t(int(std::floor(z))) * 19349663u); }
template <class T, size_t N> std::vector<T> listOf(const T (&a)[N]) { return {a, a + N}; }
std::string townName(const Place& p) { return p.title(Language::now); }
} // namespace

const std::vector<Sight>& sights() { static const auto list = listOf(kSights); return list; }
const std::vector<Island>& islands() { static const auto list = listOf(kIslands); return list; }
const std::vector<BarnFind>& barnFinds() { static const auto list = listOf(kBarns); return list; }
const std::vector<Legend>& legends() { static const auto list = listOf(kLegends); return list; }

const char* legendVoice(int legend) { // of activities/Sights.inc
    static const char* const names[] = {"dina", "tasos", "manolios", "vasiliki", "stratis", "rea", "leonidas", "aris"};
    return names[size_t(legend) % std::size(names)];
}

struct LineSearch {
    std::mutex mutex;
    bool ready = false;
    std::vector<DVec3> line;
};

void Discoveries::init(Jobs& jobs, const MapFile& map) {
    m_jobs = &jobs, m_map = &map;
    m_barnPlaces.resize(barnFinds().size());
    auto s = std::make_shared<Search>();
    m_search = s;
    jobs.add([s, &map] {
        const gr::Core& c = map.core();
        const std::vector<uint32_t>& group = roadGroups(map);
        std::vector<uint32_t> size(c.NN);
        for (uint32_t e = 0; e < c.NE; e++)
            if (!(kForCars >> c.ecl[e] & 1)) size[group[c.ea[e]]]++;
        auto X = [&](uint32_t n) { return double(c.nx[n]) * 0.1; };
        auto Z = [&](uint32_t n) { return double(c.nz[n]) * 0.1; };
        struct Best {
            uint32_t hash = UINT32_MAX, edge = 0;
        };
        std::unordered_map<int64_t, Best> traps, coins, drifts;
        std::unordered_map<int64_t, std::array<Best, 5>> fast;
        auto cell = [](double x, double z, double size) { return int64_t(std::floor(x / size)) * 1000003 + int64_t(std::floor(z / size)); };
        const auto& barns = barnFinds();
        std::vector<Best> barn(barns.size());
        for (uint32_t e = 0; e < c.NE; e++) {
            const int k = c.ecl[e];
            const uint16_t f = c.efl[e];
            if (k > gr::TRACK || (f & (gr::F_TUNNEL | gr::F_PRIVATE)) || (!c.garage.empty() && c.garage[e])) continue;
            const uint32_t a = c.ea[e], b = c.eb[e];
            if (size[group[a]] < 40) continue; // a road that leads nowhere
            const double x = (X(a) + X(b)) * 0.5, z = (Z(a) + Z(b)) * 0.5, straight = std::hypot(X(a) - X(b), Z(a) - Z(b));
            const float l = c.elen[e];
            const uint32_t h = hashOf(x, z);
            auto best = [&](std::unordered_map<int64_t, Best>& list, double s) {
                Best& q = list[cell(x, z, s)];
                if (h < q.hash) q = {h, e};
            };
            const bool plain = !(f & (gr::F_LINK | gr::F_ROUND | gr::F_BRIDGE));
            if (plain && k <= gr::SECONDARY && l > 90 && straight > l * 0.97) best(traps, 3600);
            if (plain && k >= gr::SECONDARY && k <= gr::LIVING && l > 45 && straight > l * 0.96) best(coins, 750);
            if (plain && k >= gr::SECONDARY && k <= gr::UNCLASS && l > 420 && l < 2600 && straight < l * 0.78) best(drifts, 5200);
            if (!(f & (gr::F_LINK | gr::F_ROUND)) && k <= gr::TERTIARY && l > 70) {
                auto& q = fast[cell(x, z, 6200)];
                size_t worst = 0;
                for (size_t i = 1; i < q.size(); i++)
                    if (q[i].hash > q[worst].hash) worst = i;
                if (h < q[worst].hash) q[worst] = {h, e};
            }
            if (plain && k >= gr::TERTIARY && k <= gr::RESID && l > 70 && straight > l * 0.96)
                for (size_t i = 0; i < barns.size(); i++) {
                    const double away = std::hypot(x - barns[i].x, z - barns[i].z);
                    if (away > 2600) continue;
                    const uint32_t q = (h >> 2) + (k == gr::RESID ? 0x60000000u : 0) + (k == gr::TERTIARY ? 0x30000000u : 0); // a small road outside, if there is one
                    if (q < barn[i].hash) barn[i] = {q, e};
                }
        }
        std::vector<Spot> spots;
        auto put = [&](SpotKind kind, uint32_t e, float length = 0, std::vector<int32_t> edges = {}) {
            const double x = (X(c.ea[e]) + X(c.eb[e])) * 0.5, z = (Z(c.ea[e]) + Z(c.eb[e])) * 0.5;
            Spot q{kind, hashOf(x, z) ^ uint32_t(kind) * 0x9E3779B9u, x, z, length, std::max(int(c.espd[e]), 20), std::move(edges)};
            spots.push_back(std::move(q));
        };
        for (const auto& [k, q] : traps) put(SpotKind::Trap, q.edge);
        for (const auto& [k, q] : coins) put(SpotKind::Coin, q.edge);
        for (const auto& [k, q] : drifts) put(SpotKind::Drift, q.edge, c.elen[q.edge], {int32_t(q.edge) + 1});
        for (const auto& [k, list] : fast) { // the best of them goes on as a stretch of the same road
            std::array<Best, 5> order = list;
            std::sort(order.begin(), order.end(), [](const Best& a, const Best& b) { return a.hash < b.hash; });
            for (const Best& q : order) {
                if (q.hash == UINT32_MAX) break;
                std::vector<int32_t> edges = {int32_t(q.edge) + 1};
                float length = c.elen[q.edge];
                uint32_t e = q.edge, node = c.eb[e];
                double dx = X(node) - X(c.ea[e]), dz = Z(node) - Z(c.ea[e]);
                while (length < 1100) {
                    uint32_t next = UINT32_MAX;
                    double least = 0.80; // cosine
                    for (uint32_t i = c.adj0[node]; i < c.adj0[node + 1]; i++) {
                        const uint32_t n = c.adj[i];
                        if (n == e || std::abs(int(c.ecl[n]) - int(c.ecl[q.edge])) > 1 || (c.efl[n] & (gr::F_LINK | gr::F_ROUND | gr::F_TUNNEL | gr::F_PRIVATE)) || c.elen[n] < 4) continue;
                        const uint32_t to = c.ea[n] == node ? c.eb[n] : c.ea[n];
                        const double ux = X(to) - X(node), uz = Z(to) - Z(node), cosine = (ux * dx + uz * dz) / std::max(std::hypot(ux, uz) * std::hypot(dx, dz), 1e-6);
                        if (cosine > least) least = cosine, next = n;
                    }
                    if (next == UINT32_MAX || edges.size() > 40) break;
                    const bool forward = c.ea[next] == node;
                    edges.push_back(forward ? int32_t(next) + 1 : -int32_t(next) - 1);
                    const uint32_t to = forward ? c.eb[next] : c.ea[next];
                    dx = X(to) - X(node), dz = Z(to) - Z(node);
                    length += c.elen[next];
                    node = to, e = next;
                }
                if (length < 650 || length > 3500) continue;
                put(SpotKind::Speed, q.edge, length, std::move(edges));
                break;
            }
        }
        std::vector<Spot> found(barns.size());
        for (size_t i = 0; i < barns.size(); i++)
            if (barn[i].hash != UINT32_MAX) {
                const uint32_t e = barn[i].edge;
                found[i] = {SpotKind::Barn, barnId(i), (X(c.ea[e]) + X(c.eb[e])) * 0.5, (Z(c.ea[e]) + Z(c.eb[e])) * 0.5, 0, 50, {}};
            } else {
                found[i].id = 0;
            }
        std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.id < b.id; });
        std::lock_guard lock(s->mutex);
        s->spots = std::move(spots), s->barns = std::move(found);
        s->ready = true;
    });
}

void Discoveries::begin() {
    m_found.clear(), m_records.clear(), events.clear();
    m_run = Run();
    m_haveBefore = false;
}

void Discoveries::goals(const Spot& s, float (&out)[3]) {
    const float v = float(s.limit);
    if (s.kind == SpotKind::Trap) out[0] = std::min(v * 1.15f + 8, 140.0f), out[1] = std::min(v * 1.5f + 15, 185.0f), out[2] = std::min(v * 1.9f + 25, 245.0f);
    else if (s.kind == SpotKind::Speed) out[0] = std::min(v * 1.0f, 115.0f), out[1] = std::min(v * 1.3f + 5, 150.0f), out[2] = std::min(v * 1.65f + 10, 200.0f);
    else out[0] = s.length * 1.6f, out[1] = s.length * 4, out[2] = s.length * 8;
    for (float& q : out) q = std::round(q / (s.kind == SpotKind::Drift ? 100.0f : 5.0f)) * (s.kind == SpotKind::Drift ? 100.0f : 5.0f);
}

const Spot* Discoveries::nearest(SpotKind kind, DVec3 from) const {
    const auto list = around(kind, from, 1);
    return list.empty() ? nullptr : list[0];
}
std::vector<const Spot*> Discoveries::around(SpotKind kind, DVec3 from, size_t most) const {
    std::vector<std::pair<double, const Spot*>> list;
    for (const Spot& s : m_spots) {
        if (s.kind != kind || (kind == SpotKind::Coin ? found(s.id) : record(s.id).stars >= 3 && most == 1)) continue;
        list.push_back({(s.x - from.x) * (s.x - from.x) + (s.z - from.z) * (s.z - from.z), &s});
    }
    const size_t n = std::min(most, list.size());
    std::partial_sort(list.begin(), list.begin() + ptrdiff_t(n), list.end());
    std::vector<const Spot*> out;
    for (size_t i = 0; i < n; i++) out.push_back(list[i].second);
    return out;
}
size_t Discoveries::count(SpotKind kind) const {
    return size_t(std::count_if(m_spots.begin(), m_spots.end(), [&](const Spot& s) { return s.kind == kind; }));
}

void Discoveries::look(const Now& now, DriverLog& log, GarageSystem& garage) {
    const double x = now.place.x, z = now.place.z;
    const auto& list = sights();
    for (size_t i = 0; i < list.size(); i++) {
        const Sight& s = list[i];
        if (sightSeen(i) || std::hypot(s.x - x, s.z - z) > double(s.reach)) continue;
        m_found.insert(sightId(i));
        log.add(Stat::Sights);
        garage.earn(200, tr(s.greek, s.english));
        events.push_back({Event::Kind::Sight, tr(s.greek, s.english), tr(s.text, s.textEnglish), 0, 200, 250, now.place});
        log.experience(250);
    }
    const auto& sea = islands();
    for (size_t i = 0; i < sea.size(); i++) {
        uint32_t id = 0x15000000u; // some islands have several circles
        for (const char* c = sea[i].english; *c; c++) id = (id & 0xFF000000u) | ((id * 31 + uint8_t(*c)) & 0xFFFFFFu);
        if (found(id) || std::hypot(sea[i].x - x, sea[i].z - z) > double(sea[i].reach)) continue;
        // On the island itself, not on the coast on the other side: its nearest larger place is on it
        const Place* best = nullptr;
        double least = 1e18;
        for (const Place& p : m_map->places()) {
            if (p.kind != "island") continue;
            const double d = std::hypot(p.x - sea[i].x, p.z - sea[i].z);
            if (d < 150000 && (p.name == sea[i].greek || p.english == sea[i].english) && d < least) least = d, best = &p;
        }
        if (!best) continue;
        float distance = 0, along = 0;
        const gr::Core& c = m_map->core();
        const int here = c.nearest(x, z, 300, distance, along, kForCars), there = c.nearest(best->x, best->z, 6000, distance, along, kForCars);
        if (here < 0 || there < 0 || roadGroups(*m_map)[c.ea[size_t(here)]] != roadGroups(*m_map)[c.ea[size_t(there)]]) continue;
        m_found.insert(id);
        log.add(Stat::Islands);
        garage.earn(500, tr(sea[i].greek, sea[i].english));
        events.push_back({Event::Kind::Island, tr(sea[i].greek, sea[i].english), tr("Νέο νησί στον χάρτη σου", "A new island on your map"), 0, 500, 400, now.place});
        log.experience(400);
    }
    for (const Place& p : m_map->places()) {
        const float reach = p.kind == "city" ? 1300.0f : (p.kind == "town" ? 750.0f : (p.kind == "area" ? 550.0f : (p.kind == "village" ? 420.0f : 0.0f)));
        if (reach <= 0 || std::fabs(p.x - x) > double(reach) || std::fabs(p.z - z) > double(reach) || std::hypot(p.x - x, p.z - z) > double(reach)) continue;
        if (p.name.empty() || uint8_t(p.name[0]) < 0x80) continue; // the same place once more, in Latin letters
        const uint32_t id = (hashOf(p.x, p.z) & 0x0FFFFFFFu) | 0x70000000u;
        if (!m_found.insert(id).second) continue;
        const double xp = p.kind == "city" ? 200 : (p.kind == "town" ? 120 : 60), money = p.kind == "city" ? 150 : (p.kind == "town" ? 60 : 25);
        log.add(Stat::Towns);
        garage.earn(money, townName(p));
        events.push_back({Event::Kind::Town, townName(p), tr("Νέο μέρος στον χάρτη σου", "A new place on your map"), 0, money, xp, now.place});
        log.experience(xp);
    }
    // Which spots are near
    constexpr double kReach = 1500;
    std::vector<Near> next;
    auto keep = [&](const Spot& s) {
        const double reach = s.kind == SpotKind::Coin ? 420 : (s.kind == SpotKind::Barn ? 320 : (s.kind == SpotKind::Trap ? 700 : kReach));
        if (std::hypot(s.x - x, s.z - z) > reach || (s.kind == SpotKind::Coin && found(s.id))) return;
        for (Near& n : m_near)
            if (n.spot == &s) return next.push_back(std::move(n));
        Near n;
        n.spot = &s;
        next.push_back(std::move(n));
    };
    for (int i = -2; i <= 2; i++)
        for (int j = -2; j <= 2; j++) {
            const auto r = m_grid.equal_range(cellOf(x + i * kCell, z + j * kCell));
            for (auto q = r.first; q != r.second; ++q) keep(m_spots[q->second]);
        }
    for (size_t i = 0; i < m_barns.size(); i++)
        if (m_barns[i].id && !barnFound(i)) keep(m_barns[i]);
    m_near = std::move(next);
}

void Discoveries::settle(Near& n, WorldManager& world) {
    const Spot& s = *n.spot;
    if (s.kind == SpotKind::Coin || s.kind == SpotKind::Trap) {
        const RoadPoint q = world.roads().nearest(s.x, s.z, 60);
        const SurfacePoint g = q.found ? world.surface(q.x, q.z) : SurfacePoint();
        if (!q.found || !g.loaded || !std::isfinite(g.height)) return;
        n.along = q.direction, n.half = q.halfWidth, n.street = q.name;
        const Vec3 right{-q.direction.z, 0, q.direction.x};
        const float side = s.kind == SpotKind::Coin ? (s.id & 1 ? q.lane : -std::fabs(q.laneBack) * (q.oneWay ? -1.0f : 1.0f)) : 0;
        n.place = DVec3{q.x, 0, q.z} + right * side;
        const SurfacePoint h = world.surface(n.place.x, n.place.z);
        n.place.y = std::isfinite(h.height) ? double(h.height) : double(g.height);
        n.placed = true;
    } else if (s.kind == SpotKind::Barn) {
        const size_t i = s.id - 0xBA000000u;
        const RoadPoint q = world.roads().nearest(s.x, s.z, 60);
        if (!q.found || !world.surface(q.x, q.z).loaded) return;
        const Vec3 right{-q.direction.z, 0, q.direction.x};
        // Beside the road, on the side that is flatter
        double best = 1e9;
        for (int k = 0; k < 14; k++) {
            const float side = (k & 1 ? -1.0f : 1.0f) * (q.halfWidth + 2.6f + float(k / 6) * 0.8f), on = (float(k / 2 % 3) - 1) * 9;
            const DVec3 p = DVec3{q.x, 0, q.z} + right * side + q.direction * on;
            const float a = float(world.surface(p.x, p.z).height), r = float(world.surface(q.x, q.z).height);
            const DVec3 u = p + q.direction * 1.9f, v = p - q.direction * 1.9f, l = p + right * 0.9f, m = p - right * 0.9f;
            const double rough = std::fabs(double(a - r)) + 2 * std::fabs(double(world.surface(u.x, u.z).height) - double(world.surface(v.x, v.z).height)) + 3 * std::fabs(double(world.surface(l.x, l.z).height) - double(world.surface(m.x, m.z).height));
            if (std::isfinite(rough) && rough + 0.02 * k < best) best = rough + 0.02 * k, m_barnPlaces[i].at = {p.x, double(a), p.z}, m_barnPlaces[i].heading = std::atan2(q.direction.x, -q.direction.z) + (k & 1 ? 0.15f : -0.12f);
        }
        if (best > 1e8) return;
        m_barnPlaces[i].placed = n.placed = true;
        n.place = m_barnPlaces[i].at, n.along = q.direction;
    } else {
        if (!n.search) {
            n.search = std::make_shared<LineSearch>();
            m_jobs->add([out = n.search, map = m_map, edges = s.edges] {
                const gr::Core& c = map->core();
                std::vector<DVec3> line;
                for (const int32_t q : edges) {
                    const uint32_t e = uint32_t(std::abs(q)) - 1;
                    gr::Edge g;
                    const int ox = int(c.nx[c.ea[e]] * 0.1), oz = int(c.nz[c.ea[e]] * 0.1);
                    if (!c.edge(e, ox, oz, g) || g.p.size() < 2) continue;
                    std::vector<DVec3> part;
                    for (const auto& p : g.p) part.push_back({ox + double(p.x), double(p.y), oz + double(p.z)});
                    if (q < 0) std::reverse(part.begin(), part.end());
                    for (const DVec3& p : part)
                        if (line.empty() || std::hypot(p.x - line.back().x, p.z - line.back().z) > 0.5) line.push_back(p);
                }
                std::lock_guard lock(out->mutex);
                out->line = std::move(line), out->ready = true;
            });
        }
        std::lock_guard lock(n.search->mutex);
        if (!n.search->ready) return;
        if (n.search->line.size() < 2) return;
        n.line = n.search->line;
        n.way.assign(1, 0);
        for (size_t i = 1; i < n.line.size(); i++) n.way.push_back(n.way.back() + float(std::hypot(n.line[i].x - n.line[i - 1].x, n.line[i].z - n.line[i - 1].z)));
        const RoadPoint q = world.roads().nearest(n.line[0].x, n.line[0].z, 30);
        n.half = q.found ? q.halfWidth : 4, n.street = q.name;
        n.along = normalize(Vec3(n.line[1] - n.line[0]));
        n.place = n.line[0];
        n.placed = true;
    }
}

void Discoveries::stars(const Spot& s, float value, DriverLog& log, GarageSystem& garage, DVec3 place, const std::string& street) {
    float goal[3];
    goals(s, goal);
    int n = 0;
    while (n < 3 && value >= goal[n]) n++;
    Record& r = m_records[s.id];
    const bool first = r.best <= 0, better = value > r.best;
    const int before = r.stars;
    r.best = std::max(r.best, value), r.stars = std::max(r.stars, n);
    static const int money[3] = {80, 150, 280}, xp[3] = {80, 140, 240};
    double m = 0, x = first ? 30 : 10;
    for (int i = before; i < n; i++) m += money[i], x += xp[i];
    if (s.kind == SpotKind::Trap) over = value - float(s.limit);
    if (s.kind == SpotKind::Trap && first) log.add(Stat::Traps);
    if (n > before) {
        log.add(s.kind == SpotKind::Trap ? Stat::TrapStars : (s.kind == SpotKind::Speed ? Stat::ZoneStars : Stat::DriftStars), n - before);
        if (n == 3) log.add(Stat::FullStars);
    }
    garage.earn(m, s.kind == SpotKind::Trap ? tr("Κάμερα ταχύτητας", "Speed camera") : (s.kind == SpotKind::Speed ? tr("Ζώνη ταχύτητας", "Speed zone") : tr("Ζώνη ντριφτ", "Drift zone")));
    log.experience(x);
    const std::string unit = s.kind == SpotKind::Drift ? tr(" πόντοι", " points") : " km/h";
    std::string text = n < 3 ? tr("Επόμενο αστέρι: ", "Next star: ") + format("%.0f", double(goal[n])) + unit : tr("Όλα τα αστέρια!", "All stars!");
    if (better && !first) text = tr("Νέο ρεκόρ!  ", "New record!  ") + text;
    else if (!better) text = tr("Ρεκόρ ", "Record ") + format("%.0f", double(r.best)) + unit + "  ·  " + text;
    events.push_back({s.kind == SpotKind::Trap ? Event::Kind::Trap : Event::Kind::Zone, format("%.0f", double(value)) + unit, (street.empty() ? "" : street + "  ·  ") + text, n, m, x, place});
}

void Discoveries::stretch(const Now& now, DriverLog& log, GarageSystem& garage, float dt) {
    m_calm = std::max(m_calm - dt, 0.0f);
    const float speed = std::hypot(now.velocity.x, now.velocity.z);
    auto where = [&](const Near& n, float& way, float& beside, Vec3& along) {
        beside = 1e9f;
        for (size_t i = 1; i < n.line.size(); i++) {
            const Vec3 d = n.line[i] - n.line[i - 1], q = now.place - n.line[i - 1];
            const float l = d.x * d.x + d.z * d.z;
            if (l < 1e-4f) continue;
            const float t = saturate((q.x * d.x + q.z * d.z) / l), away = std::hypot(q.x - d.x * t, q.z - d.z * t);
            if (away < beside) beside = away, way = lerp(n.way[i - 1], n.way[i], t), along = normalize(Vec3{d.x, 0, d.z});
        }
    };
    if (m_run.id) {
        const Near* n = nullptr;
        for (const Near& q : m_near)
            if (q.spot->id == m_run.id && q.placed) n = &q;
        float way = 0, beside = 0;
        Vec3 along;
        if (n) where(*n, way, beside, along);
        if (!n || beside > 28 || !now.fair || !now.drives || m_run.time > 30 + m_run.length / 3) {
            events.push_back({Event::Kind::Lost, m_run.kind == SpotKind::Drift ? tr("Ζώνη ντριφτ", "Drift zone") : tr("Ζώνη ταχύτητας", "Speed zone"), !n || beside > 28 ? tr("Βγήκες από τον δρόμο της", "You left its road") : tr("Δεν μετράει", "It does not count"), 0, 0, 0, now.place});
            m_run = Run(), m_calm = 4;
            return;
        }
        m_run.time += dt;
        const float on = m_run.backwards ? n->way.back() - way : way;
        m_run.way = std::max(m_run.way, on);
        m_run.score = m_run.kind == SpotKind::Drift ? float(log.value(Stat::DriftPoints) - m_run.driftBefore) : (m_run.time > 0.5f ? m_run.way / m_run.time * 3.6f : speed * 3.6f);
        if (on > n->way.back() - 6) {
            const float result = m_run.score;
            const Spot& s = *n->spot;
            const std::string street = n->street;
            m_run = Run(), m_calm = 3;
            stars(s, result, log, garage, now.place, street);
        }
        return;
    }
    if (m_calm > 0 || !now.fair || !now.drives || speed < 5) return;
    for (const Near& n : m_near) {
        if (!n.placed || n.line.empty()) continue;
        const float a = float(std::hypot(n.line[0].x - now.place.x, n.line[0].z - now.place.z)), b = float(std::hypot(n.line.back().x - now.place.x, n.line.back().z - now.place.z));
        if (std::min(a, b) > 40) continue;
        float way = 0, beside = 0;
        Vec3 along;
        where(n, way, beside, along);
        if (beside > n.half + 2) continue;
        const float forward = dot(now.velocity, along);
        const bool from = way > 0.5f && way < 24 && forward > 4, back = way < n.way.back() - 0.5f && way > n.way.back() - 24 && forward < -4;
        if (!from && !back) continue;
        m_run = {n.spot->id, back, 0, 0, n.way.back(), 0, log.value(Stat::DriftPoints), n.spot->kind, n.spot};
        return;
    }
}

void Discoveries::update(const Now& now, WorldManager& world, DriverLog& log, GarageSystem& garage, float dt) {
    if (m_search) {
        std::lock_guard lock(m_search->mutex);
        if (m_search->ready) {
            m_spots = std::move(m_search->spots), m_barns = std::move(m_search->barns);
            m_ready = true;
        }
    }
    if (m_search && m_ready) {
        m_search.reset();
        for (size_t i = 0; i < m_spots.size(); i++) m_grid.emplace(cellOf(m_spots[i].x, m_spots[i].z), uint32_t(i));
        size_t n[4] = {};
        for (const Spot& s : m_spots) n[size_t(s.kind)]++;
        size_t cars = 0;
        for (const Spot& s : m_barns) cars += s.id != 0;
        log::info("things to find: %zu drachmas, %zu speed cameras, %zu speed zones, %zu drift zones, %zu forgotten cars", n[0], n[1], n[2], n[3], cars);
    }
    over = 0;
    if (!m_ready) return;
    if ((m_lookWait -= dt) <= 0) m_lookWait = 0.35f, look(now, log, garage);
    for (size_t i = 0, tried = 0; i < m_near.size() && tried < 3; i++) { // a few in every frame
        Near& n = m_near[(m_turn + i) % m_near.size()];
        if (!n.placed) settle(n, world), tried++;
        if (tried == 3) m_turn = (m_turn + i + 1) % m_near.size();
    }
    // Between the last frame and this one
    const DVec3 from = m_haveBefore ? m_before : now.place;
    const Vec3 step = now.place - from;
    m_before = now.place, m_haveBefore = true;
    if (length(step) > 40) return jumped();
    const float speed = std::hypot(now.velocity.x, now.velocity.z);
    for (size_t i = 0; i < m_near.size();) {
        Near& n = m_near[i];
        bool taken = false;
        if (n.placed && n.spot->kind == SpotKind::Coin) {
            const float l = dot(step, step), t = l > 1e-6f ? saturate(dot(n.place - from, step) / l) : 1;
            const Vec3 d = n.place - (from + step * t);
            taken = std::hypot(d.x, d.z) < (now.drives ? 2.5f : 1.3f) && std::fabs(d.y) < 3;
        } else if (n.placed && n.spot->kind == SpotKind::Trap && now.drives && now.fair && speed > 8) {
            const float a = dot(from - n.place, n.along), b = dot(now.place - n.place, n.along);
            const Vec3 right{-n.along.z, 0, n.along.x};
            if (a * b <= 0 && a != b && std::fabs(dot(now.place - n.place, right)) < n.half + 1.5f && std::fabs(now.place.y - n.place.y) < 5) stars(*n.spot, speed * 3.6f, log, garage, n.place, n.street);
        }
        if (!taken) {
            i++;
            continue;
        }
        m_found.insert(n.spot->id);
        log.add(Stat::Coins);
        garage.earn(15, tr("Χρυσή δραχμή", "Golden drachma"));
        log.experience(25);
        events.push_back({Event::Kind::Coin, tr("Χρυσή δραχμή", "Golden drachma"), "", 0, 15, 25, n.place});
        m_near.erase(m_near.begin() + ptrdiff_t(i));
    }
    stretch(now, log, garage, dt);
}

int Discoveries::photo(DVec3 camera, Vec3 forward, DriverLog& log, GarageSystem& garage) {
    const auto& list = sights();
    for (size_t i = 0; i < list.size(); i++) {
        const Vec3 d{float(list[i].x - camera.x), 0, float(list[i].z - camera.z)};
        const float away = length(d);
        if (away > list[i].reach * 1.5f + 150 || sightPhoto(i)) continue;
        if (away > 60 && dot(normalize(d), normalize(Vec3{forward.x, 0, forward.z})) < 0.72f) continue;
        m_found.insert(sightId(i) ^ 0x5A5A);
        log.add(Stat::Photos);
        garage.earn(150, tr("Φωτογραφία: ", "Photo: ") + tr(list[i].greek, list[i].english));
        log.experience(150);
        return int(i);
    }
    return -1;
}

bool Discoveries::barnPlace(size_t i, DVec3& at, float& heading) const {
    if (i >= m_barnPlaces.size() || !m_barnPlaces[i].placed || barnFound(i)) return false;
    at = m_barnPlaces[i].at, heading = m_barnPlaces[i].heading;
    return true;
}
void Discoveries::takeBarn(size_t i, DriverLog& log, GarageSystem& garage) {
    if (i >= barnFinds().size() || barnFound(i)) return;
    const BarnFind& b = barnFinds()[i];
    m_found.insert(barnId(i));
    log.add(Stat::Barns);
    log.experience(800);
    double money = 0;
    if (garage.career()) {
        if (garage.owns(b.car)) garage.earn(money = std::floor(garage.catalogue().get(b.car).price * 0.12 / 10) * 10, tr("Ξεχασμένο αυτοκίνητο", "Forgotten car")); // the second one is sold
        else garage.gift(b.car, b.paint, b.condition);
    }
    events.push_back({Event::Kind::Barn, garage.catalogue().get(b.car).title, money > 0 ? tr("Έχεις ήδη ένα, το πούλησες", "You have one already, so you sold it") : tr("Είναι δικό σου! Θέλει επισκευή στο συνεργείο", "It is yours! It needs a workshop"), 0, money, 800, {}, int(i)});
}

void Discoveries::load(const Ini& f) {
    begin();
    std::istringstream list(f.text("found", "list"));
    for (std::string t; list >> t;) {
        const unsigned long v = std::strtoul(t.c_str(), nullptr, 16);
        if (v) m_found.insert(uint32_t(v));
    }
    std::istringstream best(f.text("found", "records"));
    for (std::string t; best >> t;) {
        unsigned id = 0;
        int stars = 0;
        float value = 0;
        if (sscanf(t.c_str(), "%x:%d:%f", &id, &stars, &value) == 3 && id && std::isfinite(value)) m_records[id] = {std::clamp(stars, 0, 3), clamp(value, 0, 1e6f)};
    }
}
void Discoveries::save(Ini& f) const {
    std::string list, best;
    for (const uint32_t id : m_found) list += format("%x ", id);
    for (const auto& [id, r] : m_records) best += format("%x:%d:%.0f ", id, r.stars, double(r.best));
    f.set("found", "list", list), f.set("found", "records", best);
}

} // namespace gcs

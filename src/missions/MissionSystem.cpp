#include "missions/MissionSystem.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

namespace {
std::string placeName(const MapFile& map, uint32_t edge, double x, double z) {
    std::string street = map.roadName(edge), town;
    double best = 1e18;
    for (const Place& p : map.places()) {
        if (!p.lived()) continue;
        double d = (p.x - x) * (p.x - x) + (p.z - z) * (p.z - z);
        if (d < best) best = d, town = p.title(Language::now);
    }
    if (street.empty()) return town;
    return town.empty() ? street : street + ", " + town;
}
const char* const kCargo[][2] = {{"Φαγητό σε πακέτο", "Takeaway food"}, {"Φάρμακα", "Medicine"},          {"Λουλούδια", "Flowers"},          {"Γράμματα και έγγραφα", "Letters and documents"},
                                 {"Τούρτα γενεθλίων", "Birthday cake"}, {"Ανταλλακτικά", "Spare parts"},   {"Υπολογιστής", "Computer"},       {"Φρέσκα ψάρια", "Fresh fish"},
                                 {"Βιβλία", "Books"},                   {"Κιβώτιο με κρασιά", "Case of wine"}};
const char* const kPeople[][2] = {{"Τουρίστες με βαλίτσες", "Tourists with suitcases"}, {"Φοιτήτρια που βιάζεται", "A student in a hurry"}, {"Παππούς με ψώνια", "A grandfather with shopping"},
                                  {"Γιατρός σε εφημερία", "A doctor on call"},          {"Μουσικός με κιθάρα", "A musician with a guitar"}, {"Οικογένεια με παιδί", "A family with a child"}};
} // namespace

std::string clockText(float seconds) {
    int t = int(std::max(seconds, 0.0f) * 10);
    return format("%d:%02d.%d", t / 600, t / 10 % 60, t % 10);
}
std::string wayText(float metres) {
    if (metres < 995) return format("%.0f m", double(std::round(std::max(metres, 0.0f) / 10) * 10));
    std::string s = format("%.1f km", double(metres / 1000));
    if (!Language::now) std::replace(s.begin(), s.end(), '.', ',');
    return s;
}

void MissionSystem::look(DVec3 car, float worth) {
    if (m_search) return;
    auto s = std::make_shared<Search>();
    m_search = s;
    m_offers.clear();
    const MapFile* map = m_map;
    uint32_t seed = m_seed = hash32(m_seed + uint32_t(int(car.x)) * 31u + uint32_t(int(car.z)));
    m_jobs->add([s, map, car, worth, seed] {
        const gr::Core& c = map->core();
        Random r{seed};
        const std::vector<uint32_t>& group = roadGroups(*map);
        float beside = 0, along = 0;
        const int here = c.nearest(car.x, car.z, 250, beside, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY));
        struct Spot {
            uint32_t edge;
            double x, z;
            float distance;
        };
        std::vector<Spot> spots; // streets where a car can stop
        for (uint32_t e = 0; e < c.NE; e++) {
            if (here >= 0 && group[c.ea[e]] != group[c.ea[size_t(here)]]) continue; // on another island
            if (c.ecl[e] < gr::PRIMARY || c.ecl[e] > gr::RESID || c.elen[e] < 25) continue;
            if (c.efl[e] & (gr::F_BRIDGE | gr::F_TUNNEL | gr::F_LINK | gr::F_ROUND | gr::F_PRIVATE | gr::F_UNPAVED)) continue;
            double x = (c.nx[c.ea[e]] + double(c.nx[c.eb[e]])) * 0.05, z = (c.nz[c.ea[e]] + double(c.nz[c.eb[e]])) * 0.05;
            float d = float(std::hypot(x - car.x, z - car.z));
            if (d < 22000) spots.push_back({e, x, z, d});
        }
        auto pick = [&](double x, double z, float lo, float hi, int largest, Spot& out) {
            for (int i = 0; i < 6000 && !spots.empty(); i++) {
                const Spot& q = spots[size_t(r.next() % uint32_t(spots.size()))];
                float d = float(std::hypot(q.x - x, q.z - z));
                if (d < lo || d > hi || c.ecl[q.edge] > largest) continue;
                out = q;
                return true;
            }
            return false;
        };
        static const float ways[8][2] = {{900, 2200}, {2200, 5000}, {6000, 14000}, {1200, 3000}, {3500, 8000}, {1500, 2800}, {1800, 3500}, {2800, 5500}};
        std::vector<Job> made;
        for (int i = 0; i < 8; i++) {
            Job j;
            j.kind = i < 3 ? JobKind::Parcel : (i < 5 ? JobKind::Passenger : JobKind::Race);
            for (int attempt = 0; attempt < 6 && !j.route; attempt++) {
                Spot a, b;
                int largest = j.kind == JobKind::Race ? int(gr::TERTIARY) : int(gr::RESID);
                float near = j.kind == JobKind::Race ? 2500.0f : 1300.0f;
                if (!pick(car.x, car.z, 120, near, largest, a) && !pick(car.x, car.z, 60, near * 4, gr::RESID, a)) break;
                if (!pick(a.x, a.z, ways[i][0], ways[i][1], largest, b) && !pick(a.x, a.z, ways[i][0] * 0.5f, ways[i][1] * 1.5f, gr::RESID, b)) break;
                Route first = findRoute(*map, car.x, car.z, a.x, a.z);
                if (!first.found || first.length > near * 5) continue;
                Route w = findRoute(*map, a.x, a.z, b.x, b.z);
                if (!w.found || w.length < 500 || w.length > ways[i][1] * 3) continue;
                j.x = w.points[0].x, j.z = w.points[0].z;
                j.from = placeName(*map, a.edge, a.x, a.z);
                j.to = placeName(*map, b.edge, b.x, b.z);
                j.approach = first.length;
                j.route = std::make_shared<const Route>(std::move(w));
            }
            if (!j.route) continue;
            float km = j.route->length / 1000;
            if (j.kind == JobKind::Parcel) {
                const auto& q = kCargo[r.next() % std::size(kCargo)];
                j.cargo = tr(q[0], q[1]);
                j.pay = int((40 + 38 * km) * worth / 5) * 5;
                j.express = j.route->time * 1.25f + 20;
            } else if (j.kind == JobKind::Passenger) {
                const auto& q = kPeople[r.next() % std::size(kPeople)];
                j.cargo = tr(q[0], q[1]);
                j.pay = int((35 + 42 * km) * worth / 5) * 5;
            } else {
                j.rivals = i == 5 ? 0 : (i == 6 ? 1 : 2);
                j.cargo = j.rivals ? tr("Αγώνας δρόμου", "Street race") : tr("Αγώνας με το ρολόι", "Time trial");
                j.pay = int(((j.rivals ? 420 + 60 * float(j.rivals) : 300) + (j.rivals ? 200 : 160) * km) * worth / 10) * 10;
                j.gold = j.route->time * 0.58f;
                j.silver = j.route->time * 0.72f;
                j.bronze = j.route->time * 0.95f;
            }
            made.push_back(std::move(j));
        }
        std::lock_guard lock(s->mutex);
        s->jobs = std::move(made);
        s->ready = true;
    });
}

void MissionSystem::collect() {
    if (!m_search) return;
    {
        std::lock_guard lock(m_search->mutex);
        if (!m_search->ready) return;
        m_offers = std::move(m_search->jobs);
    }
    m_search.reset();
}

void MissionSystem::accept(size_t offer, NavigationSystem& navigation) {
    if (offer >= m_offers.size()) return;
    m_job = m_offers[offer];
    m_offers.erase(m_offers.begin() + ptrdiff_t(offer));
    m_phase = Phase::Approach;
    m_time = m_wait = m_away = 0;
    m_comfort = m_state = 1;
    result = Result();
    navigation.go(m_job.x, m_job.z, m_job.from);
}
void MissionSystem::cancel(NavigationSystem& navigation) {
    if (!active()) return;
    m_phase = Phase::None;
    navigation.stop();
}
void MissionSystem::hit(float damage) {
    if (m_phase != Phase::Under) return;
    m_state = std::max(m_state - 0.10f - damage * 2, 0.0f);
    m_comfort = std::max(m_comfort - 0.20f - damage * 2, 0.0f);
}

std::string MissionSystem::headline() const {
    return m_job.cargo;
}
std::string MissionSystem::task() const {
    switch (m_phase) {
        case Phase::Approach:
            if (m_job.kind == JobKind::Parcel) return tr("Πήγαινε να παραλάβεις: ", "Collect it at: ") + m_job.from;
            if (m_job.kind == JobKind::Passenger) return tr("Σε περιμένουν: ", "They wait at: ") + m_job.from;
            return tr("Πήγαινε στην αφετηρία: ", "Go to the start: ") + m_job.from;
        case Phase::Loading: return m_job.kind == JobKind::Parcel ? tr("Φορτώνουν…", "Loading…") : tr("Μπαίνουν στο αμάξι…", "They get in…");
        case Phase::Under: return tr("Προορισμός: ", "Destination: ") + m_job.to;
        case Phase::Countdown: return tr("Ετοιμάσου", "Get ready");
        case Phase::Race: return tr("Τερματισμός: ", "Finish: ") + m_job.to;
        case Phase::None: break;
    }
    return "";
}

void MissionSystem::finish(NavigationSystem& navigation, GarageSystem& garage) {
    result = Result();
    result.fresh = true;
    if (m_job.kind == JobKind::Race) {
        result.medal = m_time <= m_job.gold ? 1 : (m_time <= m_job.silver ? 2 : (m_time <= m_job.bronze ? 3 : 0));
        static const char* const names[4][2] = {{"Χωρίς μετάλλιο", "No medal"}, {"Χρυσό μετάλλιο", "Gold medal"}, {"Ασημένιο μετάλλιο", "Silver medal"}, {"Χάλκινο μετάλλιο", "Bronze medal"}};
        static const double share[4] = {0, 1, 0.6, 0.35};
        result.title = tr(names[result.medal][0], names[result.medal][1]);
        result.text = tr("Χρόνος ", "Time ") + clockText(m_time) + tr("   ·   χρυσό ", "   ·   gold ") + clockText(m_job.gold);
        if (m_job.rivals) {
            result.medal = position <= 3 ? position : 0;
            result.title = position == 1 ? tr("Νίκη!", "You win!") : (Language::now ? "Place " + std::to_string(position) : std::to_string(position) + "η θέση");
            result.text = std::to_string(position) + tr(" από ", " of ") + std::to_string(starters) + tr("   ·   χρόνος ", "   ·   time ") + clockText(m_time);
        }
        result.money = std::floor(m_job.pay * (m_job.rivals && position >= starters ? 0.2 : share[result.medal])); // the last one gets little
        if (result.medal) garage.finishedJob(true);
    } else {
        bool parcel = m_job.kind == JobKind::Parcel;
        double part = parcel ? 0.25 + 0.75 * double(m_state) : 0.35 + 0.85 * double(m_comfort);
        bool express = parcel && m_time <= m_job.express;
        if (express) part += 0.3;
        result.title = parcel ? tr("Παραδόθηκε", "Delivered") : tr("Έφτασαν", "They have arrived");
        result.text = parcel ? tr("Κατάσταση ", "Condition ") + format("%.0f %%", double(m_state * 100)) + (express ? tr("   ·   γρήγορη παράδοση +30 %", "   ·   fast delivery +30 %") : "")
                             : tr("Άνεση ", "Comfort ") + format("%.0f %%", double(m_comfort * 100)) + (m_comfort > 0.85f ? tr("   ·   καλό φιλοδώρημα", "   ·   good tip") : "");
        result.money = std::floor(m_job.pay * part);
        garage.finishedJob(false);
    }
    garage.earn(result.money, m_job.cargo);
    m_phase = Phase::None;
    navigation.stop();
}

void MissionSystem::update(DVec3 car, float speed, Vec3 felt, float dt, NavigationSystem& navigation, GarageSystem& garage) {
    if (!active()) return;
    auto away = [&](double x, double z) { return float(std::hypot(x - car.x, z - car.z)); };
    const Route& way = *m_job.route;
    const float reach = 22;
    float fast = std::fabs(speed);
    switch (m_phase) {
        case Phase::Approach:
            if (away(m_job.x, m_job.z) < reach && fast < 0.7f) {
                if (m_job.kind == JobKind::Race) {
                    m_phase = Phase::Countdown;
                    m_wait = 4;
                    place = true;
                    navigation.take(m_job.route, m_job.to);
                    navigation.stay(true);
                    m_line = {1e18, 0, 0};
                } else {
                    m_phase = Phase::Loading;
                    m_wait = 3;
                }
            }
            break;
        case Phase::Loading:
            if (fast > 1.5f) {
                m_phase = Phase::Approach; // drove off too early
                break;
            }
            m_wait -= dt;
            if (m_wait <= 0) {
                m_phase = Phase::Under;
                m_time = 0;
                navigation.go(way.end.x, way.end.z, m_job.to);
            }
            break;
        case Phase::Under: {
            m_time += dt;
            if (m_job.kind == JobKind::Passenger) { // hard braking, fast corners
                float g = std::hypot(felt.x, felt.z) / 9.81f;
                if (g > 0.45f) m_comfort = std::max(m_comfort - (g - 0.45f) * 0.22f * dt, 0.0f);
            }
            if (away(way.end.x, way.end.z) < reach && fast < 0.7f) finish(navigation, garage);
            break;
        }
        case Phase::Countdown:
            if (place) break; // not yet at the line
            if (m_line.x > 1e17) m_line = car;
            m_wait -= dt;
            if (away(m_line.x, m_line.z) > 4 && m_wait > 0) { // false start: once more
                m_wait = 4;
                place = true;
                m_line = {1e18, 0, 0};
            }
            if (m_wait <= 0) {
                m_phase = Phase::Race;
                m_time = m_away = 0;
            }
            break;
        case Phase::Race:
            m_time += dt;
            m_away = navigation.beside() > 45 ? m_away + dt : 0;
            if (navigation.route() && navigation.left() < 14 && navigation.beside() < 30) {
                finish(navigation, garage);
            } else if (m_away > 12 || m_time > m_job.bronze * 3 + 60) {
                result = Result();
                result.fresh = true;
                result.title = tr("Ο αγώνας τελείωσε", "The race is over");
                result.text = m_away > 12 ? tr("Βγήκες από τη διαδρομή", "You left the route") : tr("Πέρασε πολλή ώρα", "It took too long");
                m_phase = Phase::None;
                navigation.stop();
            }
            break;
        case Phase::None: break;
    }
}

} // namespace gcs

#include "missions/MissionSystem.h"
#include "activities/Discoveries.h"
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
const char* const kUrgent[][2] = {{"Αίμα για το νοσοκομείο", "Blood for the hospital"}, {"Γιατρός για χειρουργείο", "A surgeon for an operation"}, {"Ετοιμόγεννη με τον άντρα της", "A woman in labour and her husband"},
                                  {"Αντίδοτο για δάγκωμα φιδιού", "Antidote for a snake bite"}};
const char* const kFragile[][2] = {{"Τζάμια για μαγαζί", "Panes for a shop"}, {"Αρχαίος αμφορέας", "An ancient amphora"}, {"Γαμήλια τούρτα με τρεις ορόφους", "A wedding cake with three tiers"},
                                   {"Αυγά, εκατό καρτέλες", "Eggs, a hundred trays"}, {"Πιάνο με ουρά", "A grand piano"}};
const char* const kFood[][2] = {{"Σουβλάκια για τρία σπίτια", "Souvlaki for three homes"}, {"Πίτσες για τρία σπίτια", "Pizzas for three homes"}, {"Καφέδες για τρία γραφεία", "Coffee for three offices"}};
const char* const kCups[][2] = {{"Κύπελλο της γειτονιάς", "Cup of the neighbourhood"}, {"Κύπελλο του δήμου", "Cup of the town"}, {"Βραδινό κύπελλο", "Cup of the night"}, {"Κύπελλο του Σαββάτου", "Saturday cup"}};
const char* const kVip[][2] = {{"Εφοπλιστής με σκυλάκι", "A shipowner with a small dog"}, {"Τραγουδίστρια για τη συναυλία της", "A singer on the way to her concert"}, {"Υπουργός, χωρίς φωτογράφους", "A minister, no photographers"},
                               {"Ποδοσφαιριστής για τα γήπεδα", "A footballer on the way to the stadium"}, {"Ζευγάρι για τον γάμο του", "A couple on the way to their wedding"}};
const char* const kCash[][2] = {{"Εισπράξεις καζίνο", "Takings of a casino"}, {"Μισθοί εργοστασίου", "Wages of a factory"}, {"Κοσμήματα για έκθεση", "Jewels for an exhibition"}, {"Σάκοι για την τράπεζα", "Bags for the bank"}};
const char* const kFilm[][2] = {{"Καταδίωξη για ταινία", "Car chase for a film"}, {"Βίντεο κλιπ με καπνούς", "Music video with smoke"}, {"Διαφήμιση με ντριφτ", "Advertisement with drifts"}};
const char* const kHaul[][2] = {{"Ανταλλακτικά για συνεργείο", "Parts for a workshop"}, {"Φρέσκα ψάρια για ξενοδοχείο", "Fresh fish for a hotel"}, {"Ηχεία για πανηγύρι", "Loudspeakers for a village feast"}, {"Κρασιά για γάμο", "Wine for a wedding"}, {"Μηχανή αγώνων", "A racing engine"}};
constexpr int kPoints[6] = {10, 7, 5, 3, 2, 1};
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
        auto town = [&](double x, double z, float lo, float hi, Spot& out) {
            const std::vector<Place>& all = map->places();
            for (int i = 0; i < 4000 && !all.empty(); i++) {
                const Place& p = all[size_t(r.next() % uint32_t(all.size()))];
                const float d = float(std::hypot(p.x - x, p.z - z));
                if (!p.lived() || d < lo || d > hi) continue;
                const int e = c.nearest(p.x, p.z, 200, beside, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY) | (1 << gr::SERVICE) | (1 << gr::MOTORWAY));
                if (e < 0 || (here >= 0 && group[c.ea[size_t(e)]] != group[c.ea[size_t(here)]])) continue;
                if (c.efl[size_t(e)] & (gr::F_BRIDGE | gr::F_TUNNEL | gr::F_LINK | gr::F_ROUND | gr::F_PRIVATE | gr::F_UNPAVED)) continue;
                out = {uint32_t(e), (c.nx[c.ea[size_t(e)]] + double(c.nx[c.eb[size_t(e)]])) * 0.05, (c.nz[c.ea[size_t(e)]] + double(c.nz[c.eb[size_t(e)]])) * 0.05, d};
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
        // Rounds with several stops, work against the clock, cups
        static const struct {
            JobKind kind;
            int legs;
            float lo, hi;
        } extra[] = {{JobKind::Food, 3, 700, 1700}, {JobKind::Urgent, 1, 2600, 6500}, {JobKind::Fragile, 1, 1500, 4000}, {JobKind::Taxi, 5, 800, 2600}, {JobKind::Cup, 3, 1700, 3200},
                     {JobKind::Vip, 1, 2500, 8000}, {JobKind::Cash, 1, 3000, 7500}, {JobKind::Film, 1, 2500, 6000}, {JobKind::Race, 1, 2200, 4200}, {JobKind::Haul, 1, 14000, 60000}};
        for (const auto& q : extra) {
            Job j;
            j.kind = q.kind;
            const bool race = q.kind == JobKind::Cup || q.kind == JobKind::Race;
            for (int attempt = 0; attempt < 5 && !j.route; attempt++) {
                const int largest = race ? int(gr::TERTIARY) : int(gr::RESID);
                Spot at;
                if (!pick(car.x, car.z, 100, race ? 2500.0f : 1500.0f, largest, at) && !pick(car.x, car.z, 60, 5000, gr::RESID, at)) break;
                const Route first = findRoute(*map, car.x, car.z, at.x, at.z);
                if (!first.found || first.length > 9000) continue;
                std::vector<JobStage> stages;
                const Spot begin = at;
                for (int leg = 0; leg < q.legs; leg++) {
                    const bool between = q.kind == JobKind::Taxi && leg % 2 == 1; // to the next passenger
                    for (int tries = 0; tries < 6; tries++) {
                        Spot b;
                        if (q.kind == JobKind::Haul) { // a town far away
                            if (!town(at.x, at.z, q.lo, q.hi, b)) break;
                        } else if (!pick(at.x, at.z, between ? 250.0f : q.lo, between ? 900.0f : q.hi, largest, b) && !pick(at.x, at.z, q.lo * 0.4f, q.hi * 1.6f, gr::RESID, b)) break;
                        Route w = findRoute(*map, at.x, at.z, b.x, b.z);
                        if (!w.found || w.length < 150 || w.length > (q.kind == JobKind::Haul ? 95000.0f : q.hi * 3)) continue;
                        stages.push_back({std::make_shared<const Route>(std::move(w)), placeName(*map, b.edge, b.x, b.z), between});
                        at = b;
                        break;
                    }
                    if (int(stages.size()) != leg + 1) break;
                }
                if (int(stages.size()) != q.legs) continue;
                j.route = stages[0].route, j.to = stages[0].to;
                j.more.assign(stages.begin() + 1, stages.end());
                j.x = j.route->points[0].x, j.z = j.route->points[0].z;
                j.from = placeName(*map, begin.edge, begin.x, begin.z);
                j.approach = first.length;
            }
            if (!j.route) continue;
            float calm = j.route->time;
            for (const JobStage& g : j.more) calm += g.route->time;
            const float km = j.length() / 1000;
            auto name = [&](const char* const (&list)[2]) { return tr(list[0], list[1]); };
            if (j.kind == JobKind::Food) j.cargo = name(kFood[r.next() % std::size(kFood)]), j.pay = int((70 + 52 * km) * worth / 5) * 5, j.express = calm * 0.85f + 25;
            else if (j.kind == JobKind::Urgent) j.cargo = name(kUrgent[r.next() % std::size(kUrgent)]), j.pay = int((110 + 85 * km) * worth / 5) * 5, j.express = calm * 0.66f + 12;
            else if (j.kind == JobKind::Fragile) j.cargo = name(kFragile[r.next() % std::size(kFragile)]), j.pay = int((90 + 75 * km) * worth / 5) * 5;
            else if (j.kind == JobKind::Vip) j.cargo = name(kVip[r.next() % std::size(kVip)]), j.pay = int((320 + 180 * km) * worth / 10) * 10, j.express = calm * 1.15f + 40;
            else if (j.kind == JobKind::Cash) j.cargo = name(kCash[r.next() % std::size(kCash)]), j.pay = int((480 + 230 * km) * worth / 10) * 10, j.express = calm * 0.85f + 25;
            else if (j.kind == JobKind::Film) j.cargo = name(kFilm[r.next() % std::size(kFilm)]), j.pay = int((600 + 210 * km) * worth / 10) * 10, j.points = std::round((2500 + 900 * km) / 100) * 100;
            else if (j.kind == JobKind::Haul) j.cargo = name(kHaul[r.next() % std::size(kHaul)]), j.pay = int((300 + 88 * km) * worth / 10) * 10, j.express = calm * 0.8f + 60;
            else if (j.kind == JobKind::Race) {
                j.cargo = tr("Κόντρα με στοίχημα", "Race with a bet"), j.rivals = 3;
                j.stake = int(300 * std::pow(worth, 4) / 50) * 50, j.pay = j.stake * 3;
                j.gold = calm * 0.58f, j.silver = calm * 0.72f, j.bronze = calm * 0.95f;
            } else if (j.kind == JobKind::Taxi) j.cargo = tr("Βάρδια ταξί, 3 κούρσες", "Taxi shift, 3 rides"), j.pay = int((110 + 55 * km) * worth / 5) * 5;
            else j.cargo = name(kCups[r.next() % std::size(kCups)]), j.rivals = 3 + int(r.next() % 3), j.seed = r.next() | 1, j.pay = int((1100 + 220 * km + 90 * float(j.rivals)) * worth / 10) * 10, j.gold = j.route->time * 0.58f, j.silver = j.route->time * 0.72f, j.bronze = j.route->time * 0.95f;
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
        if (m_calls >= 0) m_offers.insert(m_offers.begin(), std::make_move_iterator(m_search->jobs.begin()), std::make_move_iterator(m_search->jobs.end()));
        else m_offers = std::move(m_search->jobs);
    }
    m_search.reset();
}

void MissionSystem::challenge(int number, DVec3 car, float share) {
    if (m_search || active() || number < 0 || number >= int(legends().size())) return;
    auto s = std::make_shared<Search>();
    m_search = s;
    m_calls = number;
    const MapFile* map = m_map;
    m_jobs->add([s, map, number, car, share] {
        const Legend& l = legends()[size_t(number)];
        const gr::Core& c = map->core();
        std::vector<Job> made;
        Random r{uint32_t(number) * 7919u + 5}; // always the same road
        auto road = [&](double x, double z, float reach) { // the nearest one that is wide enough
            float beside = 0, along = 0;
            return c.nearest(x, z, reach, beside, along, (1 << gr::TRACK) | (1 << gr::PEDES) | (1 << gr::RUNWAY) | (1 << gr::SERVICE) | (1 << gr::LIVING) | (1 << gr::MOTORWAY));
        };
        for (int attempt = 0; attempt < 60 && made.empty(); attempt++) {
            const float angle = r.unit() * 6.2831853f, far = r.range(1900, 3300);
            const double tx = l.x + double(std::sin(angle) * far), tz = l.z + double(std::cos(angle) * far);
            const int e = road(tx, tz, 400);
            if (e < 0) continue;
            const double bx = (c.nx[c.ea[size_t(e)]] + double(c.nx[c.eb[size_t(e)]])) * 0.05, bz = (c.nz[c.ea[size_t(e)]] + double(c.nz[c.eb[size_t(e)]])) * 0.05;
            Route w = findRoute(*map, l.x, l.z, bx, bz);
            if (!w.found || w.length < 2600 || w.length > 6500) continue;
            Job j;
            j.kind = JobKind::Legend, j.legend = number, j.rivals = 1;
            j.cargo = tr(l.greek, l.english);
            j.x = w.points[0].x, j.z = w.points[0].z;
            j.from = tr(l.town, l.townEnglish);
            j.to = placeName(*map, uint32_t(e), bx, bz);
            j.pay = int(float(l.money) * share);
            j.gold = w.time * 0.58f, j.silver = w.time * 0.72f, j.bronze = w.time * 0.95f;
            j.approach = float(std::hypot(j.x - car.x, j.z - car.z));
            j.route = std::make_shared<const Route>(std::move(w));
            made.push_back(std::move(j));
        }
        std::lock_guard lock(s->mutex);
        s->jobs = std::move(made);
        s->ready = true;
    });
}

void MissionSystem::accept(size_t offer, NavigationSystem& navigation) {
    if (offer >= m_offers.size()) return;
    m_job = m_offers[offer];
    m_offers.erase(m_offers.begin() + ptrdiff_t(offer));
    m_phase = Phase::Approach;
    m_time = m_wait = m_away = 0;
    m_comfort = m_state = 1;
    m_stage = 0;
    m_scores.clear();
    m_stopX = m_job.x, m_stopZ = m_job.z;
    result = Result();
    navigation.go(m_job.x, m_job.z, m_job.from);
}
void MissionSystem::start(Job job, NavigationSystem& navigation) {
    m_job = std::move(job);
    m_phase = Phase::Countdown;
    m_time = m_away = 0;
    m_wait = 4;
    m_comfort = m_state = 1;
    m_stage = 0;
    m_scores.clear();
    result = Result();
    place = true;
    m_line = {1e18, 0, 0};
    navigation.take(m_job.route, m_job.to);
    navigation.stay(true);
}
void MissionSystem::cancel(NavigationSystem& navigation) {
    if (!active()) return;
    m_phase = Phase::None;
    if (!isRace(m_job.kind)) m_run = 0;
    navigation.stop();
}
void MissionSystem::hit(float damage) {
    if (m_phase != Phase::Under) return;
    m_state = std::max(m_state - (m_job.kind == JobKind::Fragile ? 0.28f : (m_job.kind == JobKind::Cash ? 0.20f : 0.10f)) - damage * 2, 0.0f);
    m_comfort = std::max(m_comfort - 0.20f - damage * 2, 0.0f);
}

std::string MissionSystem::headline() const {
    return m_job.cargo;
}
std::string MissionSystem::task() const {
    const JobKind k = m_job.kind;
    const std::string part = stages() > 1 ? std::to_string(m_stage + 1) + " / " + std::to_string(stages()) + "   " : "";
    switch (m_phase) {
        case Phase::Approach:
            if (m_stage) return tr("Γύρνα πίσω: ", "Go back: ") + m_job.more[size_t(m_stage) - 1].to;
            if (people()) return tr("Σε περιμένουν: ", "They wait at: ") + m_job.from;
            if (isRace(k)) return tr("Πήγαινε στην αφετηρία: ", "Go to the start: ") + m_job.from;
            return tr("Πήγαινε να παραλάβεις: ", "Collect it at: ") + m_job.from;
        case Phase::Loading:
            if (k == JobKind::Taxi) return m_stage % 2 ? tr("Κατεβαίνουν…", "They get out…") : tr("Μπαίνουν στο ταξί…", "They get in…");
            if (k == JobKind::Food && m_stage) return tr("Παραδίδεις…", "Handing it over…");
            if (k == JobKind::Film) return tr("Στήνουν την κάμερα…", "The camera is mounted…");
            return people() ? tr("Μπαίνουν στο αμάξι…", "They get in…") : tr("Φορτώνουν…", "Loading…");
        case Phase::Under: return part + (k == JobKind::Taxi && m_stage % 2 ? tr("Επόμενος πελάτης: ", "Next customer: ") : tr("Προορισμός: ", "Destination: ")) + to();
        case Phase::Countdown: return part + tr("Ετοιμάσου", "Get ready");
        case Phase::Race: return part + tr("Τερματισμός: ", "Finish: ") + to();
        case Phase::Break: return tr("Ο επόμενος αγώνας ξεκινάει σε ", "The next race starts in ") + std::to_string(int(std::ceil(m_wait)));
        case Phase::None: break;
    }
    return "";
}

void MissionSystem::aim(NavigationSystem& navigation) const {
    const Route& way = *this->way();
    navigation.go(way.end.x, way.end.z, to());
}

// The end of a race of a cup, or against a legend
void MissionSystem::raceOver(NavigationSystem& navigation, GarageSystem& garage) {
    result = Result();
    result.fresh = true;
    result.kind = m_job.kind, result.legend = m_job.legend;
    result.metres = way()->length;
    if (m_job.kind == JobKind::Legend) {
        const Legend& l = legends()[size_t(m_job.legend)];
        result.win = result.good = position == 1;
        result.medal = result.win ? 1 : 0;
        result.title = result.win ? tr("Νίκησες έναν θρύλο!", "You beat a legend!") : tr("Έχασες αυτή τη φορά", "You lost this time");
        result.text = std::string(tr(l.greek, l.english)) + (result.win ? tr("  ·  «Μπράβο. Σου αξίζει.»", "  ·  “Well done. You deserve it.”") : tr("  ·  «Έλα πάλι, με καλύτερο αμάξι.»", "  ·  “Come again, with a better car.”"));
        result.money = result.win ? m_job.pay : 0;
        garage.earn(result.money, tr(l.greek, l.english));
        if (result.win) garage.finishedJob(true);
        m_phase = Phase::None;
        navigation.stop();
        return;
    }
    if (m_scores.empty())
        for (const std::string& n : order) m_scores.push_back({n, 0});
    for (size_t p = 0; p < order.size() && p < std::size(kPoints); p++)
        for (Score& q : m_scores)
            if (q.name == order[p]) q.points += kPoints[p];
    std::stable_sort(m_scores.begin(), m_scores.end(), [](const Score& a, const Score& b) { return a.points != b.points ? a.points > b.points : a.name.empty() > b.name.empty(); });
    int place_ = 1, own = 0;
    for (size_t i = 0; i < m_scores.size(); i++)
        if (m_scores[i].name.empty()) place_ = int(i) + 1, own = m_scores[i].points;
    const std::string points = std::to_string(own) + tr(" βαθμοί", " points");
    if (m_stage + 1 < stages()) {
        result.last = false, result.win = position == 1, result.good = position <= 3;
        result.title = Language::now ? "Race " + std::to_string(m_stage + 1) + ": place " + std::to_string(position) : std::to_string(m_stage + 1) + "ος αγώνας: " + std::to_string(position) + "η θέση";
        result.text = points + tr("   ·   στο κύπελλο ", "   ·   in the cup ") + (Language::now ? "place " + std::to_string(place_) : std::to_string(place_) + "η θέση");
        m_stage++;
        m_phase = Phase::Break;
        m_wait = 8;
        navigation.stop();
        return;
    }
    result.win = place_ == 1, result.good = place_ <= 3;
    result.medal = place_ <= 3 ? place_ : 0;
    result.title = place_ == 1 ? tr("Πήρες το κύπελλο!", "You won the cup!") : (Language::now ? "Cup: place " + std::to_string(place_) : "Κύπελλο: " + std::to_string(place_) + "η θέση");
    result.text = points;
    for (size_t i = 0; i < m_scores.size() && i < 3; i++) result.text += "   ·   " + std::to_string(i + 1) + ". " + (m_scores[i].name.empty() ? tr("Εσύ", "You") : m_scores[i].name) + " " + std::to_string(m_scores[i].points);
    static const double share[4] = {0.1, 1, 0.5, 0.25};
    result.money = std::floor(m_job.pay * share[result.medal]);
    garage.earn(result.money, m_job.cargo);
    if (result.medal) garage.finishedJob(true);
    m_phase = Phase::None;
    navigation.stop();
}

void MissionSystem::finish(NavigationSystem& navigation, GarageSystem& garage) {
    if (m_job.kind == JobKind::Cup || m_job.kind == JobKind::Legend) return raceOver(navigation, garage);
    result = Result();
    result.fresh = true;
    result.kind = m_job.kind;
    result.metres = m_job.length();
    if (m_job.kind == JobKind::Story) {
        result.win = result.good = position == 1;
        result.medal = position <= 3 ? position : 0;
        m_phase = Phase::None;
        navigation.stop();
        return;
    }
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
        result.money = std::floor(m_job.pay * (m_job.stake ? (position == 1 ? 1 : 0) : (m_job.rivals && position >= starters ? 0.2 : share[result.medal]))); // the last one gets little
        if (m_job.stake) result.text += position == 1 ? tr("   ·   το στοίχημα ×3", "   ·   the bet ×3") : tr("   ·   έχασες το στοίχημα", "   ·   you lost the bet");
        result.good = result.medal > 0, result.win = m_job.rivals ? position == 1 : result.medal == 1;
        if (result.medal) garage.finishedJob(true);
    } else if (m_job.kind == JobKind::Food) {
        const bool hot = m_time <= m_job.express;
        result.good = true;
        result.title = hot ? tr("Όλα ζεστά!", "All of it hot!") : tr("Κρύωσαν λίγο", "It got a little cold");
        result.text = tr("Κατάσταση ", "Condition ") + format("%.0f %%", double(m_state * 100)) + "   ·   " + (hot ? tr("στην ώρα σου +35 %", "in time +35 %") : tr("άργησες ", "late by ") + clockText(m_time - m_job.express));
        result.money = std::floor(m_job.pay * ((0.35 + 0.65 * double(m_state)) * (hot ? 1.35 : std::max(0.45, 1 - double((m_time - m_job.express) / m_job.express) * 1.5))));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Urgent) {
        result.good = true;
        result.title = tr("Πρόλαβες!", "You made it!");
        result.text = tr("Σου έμειναν ", "Time left ") + clockText(timeLeft());
        result.money = std::floor(m_job.pay * (1 + 0.4 * double(saturate(timeLeft() / (m_job.express * 0.3f)))));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Fragile) {
        result.good = m_state > 0.3f;
        result.title = m_state > 0.97f ? tr("Ούτε γρατζουνιά!", "Not a scratch!") : (result.good ? tr("Παραδόθηκε", "Delivered") : tr("Έγινε κομμάτια", "It is in pieces"));
        result.text = tr("Κατάσταση ", "Condition ") + format("%.0f %%", double(m_state * 100));
        result.money = std::floor(m_job.pay * (result.good ? 0.2 + 0.8 * double(m_state) + (m_state > 0.97f ? 0.4 : 0) : 0.05));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Taxi) {
        result.good = true;
        result.title = tr("Τέλος βάρδιας", "End of the shift");
        result.text = tr("3 κούρσες   ·   άνεση ", "3 rides   ·   comfort ") + format("%.0f %%", double(m_comfort * 100)) + (m_comfort > 0.8f ? tr("   ·   καλά φιλοδωρήματα", "   ·   good tips") : "");
        result.money = std::floor(m_job.pay * (0.45 + 0.75 * double(m_comfort)));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Vip) {
        const bool late = m_time > m_job.express;
        result.good = m_comfort > 0.25f;
        result.title = !result.good ? tr("Ο πελάτης έφυγε θυμωμένος", "The customer left angry") : (m_comfort > 0.85f && !late ? tr("«Κράτα τα ρέστα!»", "“Keep the change!”") : tr("Έφτασε", "Arrived"));
        result.text = tr("Άνεση ", "Comfort ") + format("%.0f %%", double(m_comfort * 100)) + (late ? tr("   ·   άργησες −40 %", "   ·   late −40 %") : (m_comfort > 0.85f ? tr("   ·   φιλοδώρημα +60 %", "   ·   tip +60 %") : ""));
        result.money = std::floor(m_job.pay * (result.good ? (0.3 + 0.7 * double(m_comfort)) * (late ? 0.6 : (m_comfort > 0.85f ? 1.6 : 1.0)) : 0.1));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Cash) {
        const bool late = m_time > m_job.express;
        const int bags = std::max(0, int(std::ceil(m_state * 5 - 0.01f)));
        result.good = bags > 0;
        result.title = bags == 5 ? tr("Έφτασαν όλα τα λεφτά!", "All the money arrived!") : (bags ? tr("Παραδόθηκαν", "Delivered") : tr("Σκορπίστηκαν στον δρόμο", "Scattered on the road"));
        result.text = std::to_string(bags) + tr(" από 5 σάκους", " of 5 bags") + (late ? tr("   ·   άργησες −35 %", "   ·   late −35 %") : tr("   ·   στην ώρα σου", "   ·   in time"));
        result.money = std::floor(m_job.pay * bags / 5.0 * (late ? 0.65 : (bags == 5 ? 1.25 : 1.0)));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Film) {
        const double part = double(shown()) / std::max(double(m_job.points), 1.0);
        result.good = part >= 0.5;
        result.title = part >= 1 ? tr("«Και… στοπ! Τέλειο!»", "“And… cut! Perfect!”") : (result.good ? tr("Κάτι θα κόψουμε στο μοντάζ", "We will cut something out") : tr("«Πολύ ήσυχα. Δεν το κρατάμε.»", "“Too quiet. We cannot use it.”"));
        result.text = format("%.0f / %.0f", double(shown()), double(m_job.points)) + tr(" πόντοι θεάματος", " points of show");
        result.money = std::floor(m_job.pay * (result.good ? std::min(part, 2.0) : 0.1));
        garage.finishedJob(false);
    } else if (m_job.kind == JobKind::Haul) {
        const bool fast = m_time <= m_job.express;
        result.good = m_state > 0.2f;
        result.title = result.good ? tr("Έφτασε στην άλλη πόλη", "It reached the other town") : tr("Το φορτίο διαλύθηκε", "The load fell apart");
        result.text = wayText(result.metres) + tr("   ·   φορτίο ", "   ·   load ") + format("%.0f %%", double(m_state * 100)) + (fast ? tr("   ·   γρήγορα +30 %", "   ·   fast +30 %") : "");
        result.money = std::floor(m_job.pay * (0.2 + 0.8 * double(m_state)) * (fast ? 1.3 : 1.0));
        garage.finishedJob(false);
    } else {
        bool parcel = m_job.kind == JobKind::Parcel;
        double part = parcel ? 0.25 + 0.75 * double(m_state) : 0.35 + 0.85 * double(m_comfort);
        bool express = parcel && m_time <= m_job.express;
        if (express) part += 0.3;
        result.title = parcel ? tr("Παραδόθηκε", "Delivered") : tr("Έφτασαν", "They have arrived");
        result.text = parcel ? tr("Κατάσταση ", "Condition ") + format("%.0f %%", double(m_state * 100)) + (express ? tr("   ·   γρήγορη παράδοση +30 %", "   ·   fast delivery +30 %") : "")
                             : tr("Άνεση ", "Comfort ") + format("%.0f %%", double(m_comfort * 100)) + (m_comfort > 0.85f ? tr("   ·   καλό φιλοδώρημα", "   ·   good tip") : "");
        result.money = std::floor(m_job.pay * part);
        result.good = true;
        garage.finishedJob(false);
    }
    if (!isRace(m_job.kind)) { // one good job after the other is paid better and better
        const double extra = result.good ? std::floor(result.money * double(bonus())) : 0;
        if (extra >= 1) result.text += "   ·   " + std::to_string(m_run + 1) + tr("η στη σειρά +", " in a row +") + format("%.0f %%", double(bonus() * 100)), result.money += extra;
        m_run = result.good ? m_run + 1 : 0;
    }
    garage.earn(result.money, m_job.cargo);
    m_phase = Phase::None;
    navigation.stop();
}

void MissionSystem::update(DVec3 car, float speed, Vec3 felt, float dt, NavigationSystem& navigation, GarageSystem& garage) {
    if (m_calls >= 0 && !m_search) { // the race against a legend has a road now
        const bool good = !m_offers.empty() && m_offers[0].legend == m_calls;
        m_calls = -1;
        if (good) accept(0, navigation);
    }
    if (!active()) return;
    auto away = [&](double x, double z) { return float(std::hypot(x - car.x, z - car.z)); };
    const Route& way = *this->way();
    const float reach = 22;
    float fast = std::fabs(speed);
    switch (m_phase) {
        case Phase::Approach:
            if (away(m_stopX, m_stopZ) < reach && fast < 0.7f) {
                if (isRace(m_job.kind)) {
                    m_phase = Phase::Countdown;
                    m_wait = 4;
                    place = true;
                    navigation.take(this->way(), to());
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
                if (!m_stage) m_time = 0, m_styleFrom = style;
                aim(navigation);
            }
            break;
        case Phase::Under: {
            m_time += dt;
            const float g = std::hypot(felt.x, felt.z) / 9.81f;
            if ((m_job.kind == JobKind::Passenger || (m_job.kind == JobKind::Taxi && m_stage % 2 == 0)) && g > 0.45f) // hard braking, fast corners
                m_comfort = std::max(m_comfort - (g - 0.45f) * (m_job.kind == JobKind::Taxi ? 0.13f : 0.22f) * dt, 0.0f);
            if (m_job.kind == JobKind::Vip && g > 0.38f) m_comfort = std::max(m_comfort - (g - 0.38f) * 0.26f * dt, 0.0f);
            if (m_job.kind == JobKind::Fragile && g > 0.42f) m_state = std::max(m_state - (g - 0.42f) * 0.40f * dt, 0.0f);
            if (m_job.kind == JobKind::Urgent && m_time > m_job.express) {
                result = Result();
                result.fresh = true, result.kind = m_job.kind;
                result.title = tr("Δεν πρόλαβες", "Too late");
                result.text = tr("Το πήρε άλλος οδηγός", "Another driver took over");
                m_run = 0;
                m_phase = Phase::None;
                navigation.stop();
                break;
            }
            if (away(way.end.x, way.end.z) < reach && fast < 0.7f) {
                if (m_stage + 1 < stages()) {
                    m_stopX = way.end.x, m_stopZ = way.end.z;
                    m_stage++;
                    m_phase = Phase::Loading;
                    m_wait = 2.5f;
                } else {
                    finish(navigation, garage);
                }
            }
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
        case Phase::Break:
            m_wait -= dt;
            if (m_wait <= 0) {
                m_phase = Phase::Countdown;
                m_wait = 4;
                place = true;
                m_time = m_away = 0;
                navigation.take(this->way(), to());
                navigation.stay(true);
                m_line = {1e18, 0, 0};
            }
            break;
        case Phase::Race:
            m_time += dt;
            m_away = navigation.beside() > 45 ? m_away + dt : 0;
            if (navigation.route() && navigation.left() < 14 && navigation.beside() < 30) {
                finish(navigation, garage);
            } else if (m_away > 12 || m_time > way.time * 2.85f + 60) {
                result = Result();
                result.fresh = true, result.kind = m_job.kind, result.legend = m_job.legend;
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

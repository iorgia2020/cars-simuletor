#include "garage/GarageSystem.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

std::string euro(double amount) {
    long long v = llround(std::fabs(amount));
    std::string s = std::to_string(v), o;
    for (size_t i = 0; i < s.size(); i++) {
        if (i && (s.size() - i) % 3 == 0) o += Language::now ? ',' : '.';
        o += s[i];
    }
    return (amount < -0.5 ? "-" : "") + o + " €";
}

std::string kilometres(double v) {
    std::string s = euro(v);
    return s.substr(0, s.rfind(' ')) + " km"; // the same groups of digits
}

std::string DailyChallenge::text() const {
    std::string n = format("%.0f", double(goal));
    switch (kind) {
        case Challenge::Drive: return tr("Οδήγησε ", "Drive ") + n + " km";
        case Challenge::Jobs: return tr("Τελείωσε δουλειές: ", "Finish jobs: ") + n;
        case Challenge::Clean: return tr("Χωρίς χτύπημα και μέσα στο όριο: ", "Without a hit and within the limit: ") + n + " km";
        case Challenge::Race: return tr("Μετάλλιο σε αγώνες: ", "Medals in races: ") + n;
        case Challenge::Night: return tr("Οδήγησε νύχτα ", "Drive at night ") + n + " km";
        case Challenge::Dirt: return tr("Οδήγησε σε χωματόδρομο ", "Drive on dirt roads ") + n + " km";
    }
    return n;
}

void GarageSystem::begin(Mode mode) {
    m_mode = mode;
    m_owned.clear();
    m_challenges.clear();
    m_date = 0;
    m_bookings.clear();
    m_active = 0;
    m_earned = m_spent = m_clean = 0;
    m_owed = 0;
    m_money = 0;
    if (mode == Mode::Career) {
        const CarOffer& first = m_cars->get("nissan_micra_2014");
        m_owned.push_back({first.id, 0, 0, first.usedKilometres(), first.usedKilometres(), 0.6f, 1});
        m_money = kStart;
        book(tr("Οι οικονομίες σου", "Your savings"), kStart);
    } else {
        for (const CarOffer& o : m_cars->all()) {
            m_owned.push_back({o.id, int(m_owned.size()) % 9, 0, o.usedKilometres(), o.usedKilometres(), 1, 1});
            if (o.id == CarCatalogue::kM4) m_active = int(m_owned.size()) - 1, m_owned.back().paint = 0;
        }
    }
}

void GarageSystem::book(const std::string& text, double amount) {
    m_bookings.push_front({text, amount});
    if (m_bookings.size() > 30) m_bookings.pop_back();
}
void GarageSystem::pay(double price, const std::string& what) {
    if (!career() || price <= 0) return;
    m_money = std::max(m_money - price, 0.0);
    m_spent += price;
    book(what, -price);
}
void GarageSystem::earn(double amount, const std::string& what) {
    if (!career() || amount <= 0) return;
    m_money += amount;
    m_earned += amount;
    book(what, amount);
    if (const double part = std::floor(std::min(m_owed, amount * 0.4)); part > 0) { // an instalment of the card
        m_owed -= part;
        pay(part, tr("Δόση κάρτας", "Instalment of the card"));
    }
}
bool GarageSystem::payCard(double price, const std::string& what) {
    if (!career() || price <= 0) return true;
    if (!canCard(price)) return false;
    const double now = std::ceil(price / 3);
    pay(now, what + tr("  (1η δόση)", "  (1st instalment)"));
    m_owed += price - now;
    return true;
}
void GarageSystem::settle() {
    const double part = std::min(m_owed, std::floor(m_money));
    if (part <= 0) return;
    m_owed -= part;
    pay(part, tr("Εξόφληση κάρτας", "Card paid off"));
}

bool GarageSystem::owns(const std::string& id) const {
    for (const OwnedCar& c : m_owned)
        if (c.id == id) return true;
    return false;
}
bool GarageSystem::buy(const std::string& id, int paint) {
    const CarOffer& o = m_cars->get(id);
    if (!m_cars->has(id) || !can(o.price)) return false;
    pay(o.price, tr("Αγορά: ", "Bought: ") + o.title);
    m_owned.push_back({id, paint, 0, o.usedKilometres(), o.usedKilometres(), 0, 1, 1});
    m_active = int(m_owned.size()) - 1;
    return true;
}
bool GarageSystem::gift(const std::string& id, int paint, float condition) {
    if (!m_cars->has(id) || !career()) return false;
    const CarOffer& o = m_cars->get(id);
    m_owned.push_back({id, paint, 0, o.usedKilometres(), o.usedKilometres(), 0, condition < 0.9f ? 0.12f : 1.0f, clamp(condition, 0.05f, 1)});
    return true;
}
void GarageSystem::lend(const std::string& id, int paint) {
    if (m_cars->has(id)) m_trial = OwnedCar{id, paint, 0, 640, 640, 0, 0.8f, 1};
}
double GarageSystem::giveBack(const std::string& title) {
    if (!m_trial) return 0;
    const double fee = career() ? std::min({std::ceil(repairPrice(*m_trial)), kExcess, std::max(std::floor(m_money), 0.0)}) : 0;
    m_trial.reset();
    if (fee > 0) pay(fee, tr("Ζημιά σε test drive: ", "Damage on a test drive: ") + title);
    return fee;
}
double GarageSystem::value(const OwnedCar& c) const {
    const CarOffer& o = m_cars->get(c.id);
    double driven = std::max(c.kilometres - c.bought, 0.0);
    double v = o.price * 0.85 * std::max(1 - driven / 60000, 0.35) + tuneWorth(c.tuning, o.data) - repairPrice(c) * 1.1;
    if (c.paid > 0 && c.condition < 0.9f) v = std::min(v, c.paid * 0.95); // a tired one that was just bought: nobody pays more before it is repaired
    return std::max(std::floor(v / 10) * 10, 150.0);
}
bool GarageSystem::sell(int index) {
    if (m_owned.size() < 2 || index < 0 || index >= int(m_owned.size())) return false;
    const OwnedCar c = m_owned[size_t(index)];
    earn(value(c), tr("Πώληση: ", "Sold: ") + m_cars->get(c.id).title);
    if (c.paid > 0) m_flipped += std::max(value(c) - c.paid, 0.0);
    m_owned.erase(m_owned.begin() + index);
    if (m_active >= index) m_active = std::max(m_active - 1, 0);
    return true;
}

void GarageSystem::advertise() {
    if (!m_used.empty() || !m_cars || m_cars->all().empty()) return;
    Random r{m_usedSeed * 2654435761u + uint32_t(m_usedDate) * 31u + 5};
    const auto& all = m_cars->all();
    for (int i = 0; i < 6; i++) {
        UsedCar u;
        const CarOffer* o = nullptr;
        for (int tries = 0; tries < 40; tries++) { // two that everybody can pay, two in the middle, two expensive ones
            o = &all[size_t(r.next() % uint32_t(all.size()))];
            const bool fits = i < 2 ? o->price < 15000 : (i < 4 ? o->price >= 12000 && o->price < 60000 : o->price >= 45000);
            bool twice = false;
            for (const UsedCar& q : m_used) twice |= q.id == o->id;
            if (fits && !twice) break;
        }
        u.id = o->id;
        u.paint = int(r.next() % 9u);
        if (!CarCatalogue::detailed(u.id)) u.paint = int(r.next() % uint32_t(streetPaints().size()));
        u.condition = r.range(0.25f, 0.8f);
        u.kilometres = o->usedKilometres() + std::floor(double(r.range(20, 160))) * 1000;
        OwnedCar c;
        c.id = u.id, c.condition = u.condition, c.kilometres = c.bought = u.kilometres;
        u.repair = repairPrice(c);
        const double tired = value(c);
        c.condition = 1;
        u.worth = value(c);
        u.price = std::max(std::floor(tired * double(r.range(0.66f, 0.95f)) / 50) * 50, 200.0);
        m_used.push_back(u);
    }
}
bool GarageSystem::buyUsed(int number) {
    if (number < 0 || number >= int(m_used.size()) || m_used[size_t(number)].sold) return false;
    UsedCar& u = m_used[size_t(number)];
    if (!can(u.price)) return false;
    pay(u.price, tr("Μεταχειρισμένο: ", "Used car: ") + m_cars->get(u.id).title);
    OwnedCar c;
    c.id = u.id, c.paint = u.paint, c.condition = u.condition, c.kilometres = c.bought = u.kilometres, c.fuel = 0.3f, c.paid = u.price;
    m_owned.push_back(c);
    u.sold = true;
    return true;
}

float GarageSystem::worth() const { return clamp(1 + 0.27f * std::log2(float(m_cars->get(active().id).price) / 7900), 0.8f, 2.0f); }
double GarageSystem::fuelPrice(const OwnedCar& c) const { return m_cars->get(c.id).electric ? 0.55 : 1.79; }
double GarageSystem::fillPrice(const OwnedCar& c, bool delivered) const {
    double liters = double((1 - c.fuel) * m_cars->get(c.id).tank);
    return liters < 0.3 ? 0 : liters * fuelPrice(c) + (delivered ? kDelivery : 0);
}
bool GarageSystem::fill(bool delivered) {
    OwnedCar& c = active();
    const CarOffer& o = m_cars->get(c.id);
    double all = fillPrice(c, delivered), extra = delivered ? kDelivery : 0;
    if (all <= 0) return false;
    if (can(all)) {
        pay(all, o.electric ? tr("Φόρτιση", "Charging") : tr("Βενζίνη", "Petrol"));
        c.fuel = 1;
        return true;
    }
    double liters = std::max(m_money - extra, 0.0) / fuelPrice(c);
    if (liters < 1) { // nobody stays on the road: a few litres are a present
        if (c.fuel > 0.05f) return false;
        c.fuel = std::max(c.fuel, 5 / o.tank);
        news.push_back(tr("Η οδική βοήθεια σου έβαλε 5 λίτρα δωρεάν", "Road assistance gave you 5 litres for free"));
        return true;
    }
    pay(m_money, o.electric ? tr("Φόρτιση", "Charging") : tr("Βενζίνη", "Petrol"));
    c.fuel = std::min(c.fuel + float(liters) / o.tank, 1.0f);
    return true;
}
double GarageSystem::repairPrice(const OwnedCar& c) const {
    double broken = double(1 - c.condition);
    return broken < 0.005 ? 0 : std::ceil(broken * (250 + m_cars->get(c.id).price * 0.30) / 5) * 5;
}
bool GarageSystem::repair() {
    double price = repairPrice(active());
    if (price <= 0 || !can(price)) return false;
    pay(price, tr("Επισκευή", "Repair"));
    active().condition = 1;
    active().damage.repair();
    return true;
}
double GarageSystem::tyrePrice(const OwnedCar& c) const {
    const CarData& d = m_cars->get(c.id).data;
    double sum = 0;
    for (int a = 0; a < 2; a++)
        if (std::max(c.tyres[size_t(a * 2)], c.tyres[size_t(a * 2 + 1)]) > 0.08f) // wide and sticky ones cost more
            sum += 2 * std::ceil((40 + 1100 * double(sqr(d.axle[a].tyre.width)) * (d.axle[a].tyre.radius > 0.33f ? 1.5 : 1.0) * (1 + 0.6 * double(c.tuning[Tune::Tyres]))) / 5) * 5;
    return sum;
}
bool GarageSystem::changeTyres() {
    const double price = tyrePrice(active());
    if (price <= 0 || !can(price)) return false;
    pay(price, tr("Καινούρια λάστιχα", "New tyres"));
    for (int a = 0; a < 2; a++)
        if (std::max(active().tyres[size_t(a * 2)], active().tyres[size_t(a * 2 + 1)]) > 0.08f) active().tyres[size_t(a * 2)] = active().tyres[size_t(a * 2 + 1)] = 0;
    return true;
}
float GarageSystem::hit(float speed) {
    if (speed < 2.2f || m_owned.empty()) return 0;
    float damage = std::min(sqr(speed - 1.2f) * 0.0021f, 0.75f);
    OwnedCar& c = active();
    damage = std::min(damage, c.condition);
    c.condition -= damage;
    m_clean = 0;
    return damage;
}

void GarageSystem::progress(Challenge kind, float amount) {
    if (!career()) return;
    for (DailyChallenge& c : m_challenges) {
        if (c.kind != kind || c.paid) continue;
        c.done = std::min(c.done + amount, c.goal);
        if (c.done >= c.goal - 1e-4f) {
            c.paid = true;
            earn(c.reward, tr("Πρόκληση ημέρας", "Daily challenge"));
            news.push_back(tr("Πρόκληση ημέρας: ", "Daily challenge: ") + c.text() + "   +" + euro(c.reward));
        }
    }
}
void GarageSystem::drive(float metres, bool clean, bool night, bool dirt) {
    if ((m_usedKm += metres / 1000) >= 25) m_usedKm = 0, m_usedSeed = m_usedSeed % 1000000 + 1, m_used.clear(); // other cars are for sale now
    float km = metres * 0.001f;
    progress(Challenge::Drive, km);
    if (night) progress(Challenge::Night, km);
    if (dirt) progress(Challenge::Dirt, km);
    if (!clean || !career()) return;
    progress(Challenge::Clean, km);
    m_clean += km;
    if (m_clean >= 5) {
        m_clean = 0;
        earn(90, tr("Σωστή οδήγηση 5 km", "Good driving, 5 km"));
        news.push_back(tr("5 km χωρίς χτύπημα και μέσα στο όριο   +", "5 km without a hit and within the limit   +") + euro(90));
    }
}
void GarageSystem::finishedJob(bool race) { progress(race ? Challenge::Race : Challenge::Jobs, 1); }

void GarageSystem::newDay(int date) {
    if (date != m_usedDate) m_usedDate = date, m_used.clear();
    if (date == m_date && m_challenges.size() == 3) return;
    m_date = date;
    m_challenges.clear();
    Random r{uint32_t(date) * 2654435761u + 77};
    struct Pattern {
        Challenge kind;
        float goal[3];
        int reward[3];
    };
    static const Pattern all[] = {{Challenge::Drive, {15, 25, 40}, {250, 400, 650}}, {Challenge::Jobs, {2, 3, 4}, {300, 450, 650}}, {Challenge::Clean, {8, 12, 20}, {250, 380, 600}},
                                  {Challenge::Race, {1, 2, 3}, {300, 600, 900}},     {Challenge::Night, {8, 12, 20}, {250, 350, 550}}, {Challenge::Dirt, {2, 4, 6}, {250, 420, 600}}};
    std::vector<int> left = {0, 1, 2, 3, 4, 5};
    for (int i = 0; i < 3; i++) {
        size_t k = size_t(r.unit() * float(left.size())) % left.size();
        const Pattern& p = all[left[k]];
        left.erase(left.begin() + ptrdiff_t(k));
        DailyChallenge c;
        c.kind = p.kind;
        c.goal = p.goal[i];
        c.reward = p.reward[i];
        m_challenges.push_back(c);
    }
}

void GarageSystem::load(const Ini& f) {
    std::string mode = f.text("garage", "mode");
    m_mode = mode == "career" ? Mode::Career : (mode == "free" ? Mode::Free : Mode::None);
    m_owned.clear();
    m_bookings.clear();
    m_challenges.clear();
    m_active = m_date = 0;
    m_trial.reset();
    if (m_mode != Mode::None) {
        auto real = [&](const std::string& s, const char* n, double otherwise) { return f.has(s, n) ? std::strtod(f.text(s, n).c_str(), nullptr) : otherwise; };
        m_money = std::clamp(real("garage", "money", 0), 0.0, 1e9);
        m_owed = std::clamp(real("garage", "owed", 0), 0.0, kCardLimit * 2);
        m_earned = real("garage", "earned", 0);
        m_spent = real("garage", "spent", 0);
        m_clean = f.number("garage", "clean", 0);
        m_usedSeed = uint32_t(std::max(f.integer("used", "seed", 1), 1));
        m_usedKm = std::max(f.number("used", "kilometres", 0), 0.0f);
        m_flipped = std::max(real("used", "flipped", 0), 0.0);
        m_used.clear();
        const int gone = f.integer("used", "sold", 0), of = f.integer("used", "date", 0);
        if (of) {
            m_usedDate = of;
            advertise();
            for (size_t i = 0; i < m_used.size(); i++) m_used[i].sold = gone >> i & 1;
        }
        for (int i = 0; i < f.integer("garage", "cars", 0) && i < 500; i++) {
            std::string s = "owned" + std::to_string(i);
            OwnedCar c;
            c.id = f.text(s, "car");
            if (!m_cars->has(c.id)) continue; // a car that this version does not know
            c.paint = std::clamp(f.integer(s, "paint", 0), 0, 8);
            if (!CarCatalogue::detailed(c.id)) c.paint = std::clamp(f.integer(s, "paint", 0), 0, int(streetPaints().size()) - 1);
            c.leather = std::clamp(f.integer(s, "leather", 0), 0, 3);
            c.kilometres = std::max(real(s, "kilometres", 0), 0.0);
            c.bought = real(s, "bought", c.kilometres);
            c.paid = real(s, "paid", 0);
            c.fuel = clamp(f.number(s, "fuel", 1), 0, 1);
            c.condition = clamp(f.number(s, "condition", 1), 0, 1);
            if (c.condition < 0.999f) c.damage.load(f, s);
            for (int k = 0; k < 4; k++) c.tyres[size_t(k)] = clamp(f.number(s, "tyre" + std::to_string(k), 0), 0, 1.25f);
            const CarData& data = m_cars->get(c.id).data;
            for (int k = 0; k < kTunes; k++) {
                const TunePlace& place = tunePlace(Tune(k));
                const int option = f.integer(s, place.id, 0);
                if (tuneFits(Tune(k), option, data, c.id)) c.tuning[Tune(k)] = option;
            }
            c.tuning.ecu.load(f.text(s, "ecu_map"));
            m_owned.push_back(c);
        }
        m_presets.clear();
        for (int i = 0; i < 12 && f.has("ecu", "name" + std::to_string(i)); i++) {
            EcuPreset p{f.text("ecu", "name" + std::to_string(i)), {}};
            p.map.load(f.text("ecu", "map" + std::to_string(i)));
            m_presets.push_back(p);
        }
        if (m_mode == Mode::Free) // cars that came with a newer version of the game
            for (const CarOffer& o : m_cars->all())
                if (!owns(o.id)) m_owned.push_back({o.id, 0, 0, o.usedKilometres(), o.usedKilometres(), 1, 1});
        m_active = std::clamp(f.integer("garage", "active", 0), 0, std::max(int(m_owned.size()) - 1, 0));
        for (int i = 29; i >= 0; i--) {
            std::string n = std::to_string(i);
            if (f.has("bookings", "text" + n)) m_bookings.push_front({f.text("bookings", "text" + n), real("bookings", ("amount" + n).c_str(), 0)});
        }
        m_date = f.integer("challenges", "date", 0);
        for (int i = 0; i < 3 && f.has("challenges", "kind" + std::to_string(i)); i++) {
            std::string n = std::to_string(i);
            DailyChallenge c;
            c.kind = Challenge(std::clamp(f.integer("challenges", "kind" + n), 0, 5));
            c.goal = std::max(f.number("challenges", "goal" + n, 1), 0.1f);
            c.done = f.number("challenges", "done" + n, 0);
            c.reward = f.integer("challenges", "reward" + n, 0);
            c.paid = f.flag("challenges", "paid" + n, false);
            m_challenges.push_back(c);
        }
    }
    if (m_owned.empty()) { // before the choice: the M4 stands in the picture
        m_mode = Mode::None;
        const CarOffer& o = m_cars->get(CarCatalogue::kM4);
        m_owned.push_back({o.id, 0, 0, o.usedKilometres(), o.usedKilometres(), 1, 1});
        m_active = 0;
    }
}

void GarageSystem::save(Ini& f) const {
    if (m_mode == Mode::None) return;
    f.set("garage", "mode", std::string(career() ? "career" : "free"));
    f.set("garage", "money", format("%.2f", m_money));
    f.set("garage", "owed", format("%.2f", m_owed));
    f.set("garage", "earned", format("%.2f", m_earned));
    f.set("garage", "spent", format("%.2f", m_spent));
    f.set("garage", "clean", m_clean);
    int gone = 0;
    for (size_t i = 0; i < m_used.size(); i++) gone |= int(m_used[i].sold) << i;
    f.set("used", "seed", int(m_usedSeed)), f.set("used", "kilometres", m_usedKm), f.set("used", "sold", gone), f.set("used", "date", m_usedDate);
    f.set("used", "flipped", format("%.2f", m_flipped));
    f.set("garage", "cars", int(m_owned.size()));
    f.set("garage", "active", m_active);
    for (size_t i = 0; i < m_owned.size(); i++) {
        const OwnedCar& c = m_owned[i];
        std::string s = "owned" + std::to_string(i);
        f.set(s, "car", c.id);
        f.set(s, "paint", c.paint);
        f.set(s, "leather", c.leather);
        f.set(s, "kilometres", format("%.3f", c.kilometres));
        f.set(s, "bought", format("%.3f", c.bought));
        if (c.paid > 0) f.set(s, "paid", format("%.2f", c.paid));
        f.set(s, "fuel", c.fuel);
        f.set(s, "condition", c.condition);
        c.damage.save(f, s);
        for (int k = 0; k < 4; k++) f.set(s, "tyre" + std::to_string(k), c.tyres[size_t(k)]);
        for (int k = 0; k < kTunes; k++)
            if (c.tuning[Tune(k)]) f.set(s, tunePlace(Tune(k)).id, c.tuning[Tune(k)]);
        if (!(c.tuning.ecu == EcuMap())) f.set(s, "ecu_map", c.tuning.ecu.save());
    }
    for (size_t i = 0; i < m_presets.size(); i++) f.set("ecu", "name" + std::to_string(i), m_presets[i].name), f.set("ecu", "map" + std::to_string(i), m_presets[i].map.save());
    for (size_t i = 0; i < m_bookings.size(); i++) {
        f.set("bookings", "text" + std::to_string(i), m_bookings[i].text);
        f.set("bookings", "amount" + std::to_string(i), format("%.2f", m_bookings[i].amount));
    }
    f.set("challenges", "date", m_date);
    for (size_t i = 0; i < m_challenges.size(); i++) {
        const DailyChallenge& c = m_challenges[i];
        std::string n = std::to_string(i);
        f.set("challenges", "kind" + n, int(c.kind));
        f.set("challenges", "goal" + n, c.goal);
        f.set("challenges", "done" + n, c.done);
        f.set("challenges", "reward" + n, c.reward);
        f.set("challenges", "paid" + n, c.paid);
    }
}

} // namespace gcs

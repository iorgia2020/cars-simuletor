// Menu pages of the player's career: way to play, dealership, garage, work, money, navigation; and the task over the driving picture
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include "vehicle/CarRenderer.h"

namespace gcs {
using namespace look;

namespace {
std::string category(const CarOffer& o) { return o.category[size_t(Language::now)]; }
std::string number(float v, int digits) {
    std::string s = digits ? format("%.1f", double(v)) : format("%.0f", double(v));
    if (!Language::now) std::replace(s.begin(), s.end(), '.', ',');
    return s;
}
std::string driveName(const CarOffer& o) { return o.drive == "RWD" ? tr("Πίσω τροχοί", "Rear wheels") : (o.drive == "FWD" ? tr("Μπροστινοί τροχοί", "Front wheels") : tr("4 τροχοί", "All wheels")); }
std::string shortDrive(const CarOffer& o) { return o.drive == "RWD" ? tr("πίσω", "rear") : (o.drive == "FWD" ? tr("μπροστά", "front") : "4×4"); }
std::string conditionText(float v) { return format("%.0f %%", double(v * 100)); }
} // namespace

void UIManager::balance(UiContext& c) { // top right on every page of the career
    if (!c.garage.career() || m_page == Page::Mode) return;
    float s = m_s;
    std::string t = euro(c.garage.money());
    m_draw.digits(Font::Head, 44 * s, m_w - 90 * s, 58 * s, t, c.garage.money() < 50 ? kRed : kWhite, Align::Right);
    m_draw.text(Font::Text, 19 * s, m_w - 90 * s, 104 * s, tr("Το υπόλοιπό σου", "Your balance"), kSoft, Align::Right);
}

void UIManager::carPanel(const CarOffer& o, const CarOffer* other) {
    float s = m_s, w = 560 * s, x = m_w - w - 90 * s, h = (other ? 470 : 440) * s, y = m_h - h - 100 * s;
    if (m_w < 1500 * s) return;
    m_draw.noClip();
    m_draw.box(x, y, w, h, kPanel, 14 * s);
    m_draw.text(Font::Head, 40 * s, x + 30 * s, y + 30 * s, o.title, kWhite);
    m_draw.text(Font::Text, 19 * s, x + 30 * s, y + 76 * s, category(o) + format("  ·  %d", o.year), kSoft);
    float line = m_draw.paragraph(Font::Text, 18 * s, x + 30 * s, y + 104 * s, w - 60 * s, o.text[size_t(Language::now)], kSoft);
    struct Row {
        std::string name, value;
        float a, b;     // for the comparison
        int better;     // 1 more is better, -1 less is better, 0 none
        std::string other;
    };
    auto fuel = [](const CarOffer& q) { return q.electric ? number(q.tank, 0) + " kWh" : number(q.tank, 0) + tr(" λίτρα", " l"); };
    const CarOffer& q = other ? *other : o;
    const Row rows[] = {
        {tr("Ισχύς", "Power"), format("%d PS", o.power), float(o.power), float(q.power), 1, format("%d PS", q.power)},
        {tr("Ροπή", "Torque"), format("%d Nm", o.torque), float(o.torque), float(q.torque), 1, format("%d Nm", q.torque)},
        {"0 – 100 km/h", number(o.t100, 1) + " s", o.t100, q.t100, -1, number(q.t100, 1) + " s"},
        {tr("Τελική ταχύτητα", "Top speed"), number(o.top, 0) + " km/h", o.top, q.top, 1, number(q.top, 0) + " km/h"},
        {tr("Βάρος", "Weight"), format("%d kg", o.mass), float(o.mass), float(q.mass), -1, format("%d kg", q.mass)},
        {tr("Κίνηση", "Driven wheels"), other ? shortDrive(o) : driveName(o), 0, 0, 0, shortDrive(q)},
        {o.electric ? tr("Μπαταρία", "Battery") : tr("Ρεζερβουάρ", "Tank"), fuel(o), 0, 0, 0, fuel(q)},
    };
    y += 104 * s + std::max(line, 30 * s) + 12 * s;
    if (other) {
        m_draw.text(Font::Text, 16 * s, x + w - 30 * s, y, tr("το δικό σου", "yours"), kFaint, Align::Right);
        y += 24 * s;
    }
    for (const Row& r : rows) {
        m_draw.box(x + 30 * s, y - 7 * s, w - 60 * s, 1 * s, Colour{1, 1, 1, 0.10f});
        m_draw.text(Font::Text, 19 * s, x + 30 * s, y + 6 * s, r.name, kSoft);
        Colour k = !other || !r.better || r.a == r.b ? kWhite : ((r.a > r.b) == (r.better > 0) ? kGreen : kAmber);
        m_draw.text(Font::Strong, 19 * s, other ? x + w * 0.70f : x + w - 30 * s, y + 6 * s, r.value, k, Align::Right);
        if (other) m_draw.text(Font::Text, 19 * s, x + w - 30 * s, y + 6 * s, r.other, kSoft, Align::Right);
        y += 35 * s;
    }
}

void UIManager::paintRow(const std::string& id, int& paint) {
    std::vector<Colour> colours;
    std::vector<std::string> names;
    if (CarCatalogue::detailed(id))
        for (const CarPaint& p : carPaints(id)) colours.push_back(Colour::linear(p.colour)), names.push_back(p.name);
    else
        for (const StreetPaint& p : streetPaints()) colours.push_back(Colour::linear(p.colour)), names.push_back(tr(p.greek, p.english));
    paint = std::clamp(paint, 0, int(colours.size()) - 1);
    m_menu.colours(tr("Χρώμα", "Paint"), paint, colours, names);
}

void UIManager::careerPage(UiContext& c, float x, float y, float w, float bottom) {
    float s = m_s;
    GarageSystem& g = c.garage;
    const auto& list = g.catalogue().all();
    m_leather = false;
    switch (m_page) {
        case Page::Mode: {
            logo(98 * s, 110 * s, 84 * s);
            m_menu.area(x, 250 * s, w, bottom);
            m_menu.heading(tr("ΠΩΣ ΘΕΛΕΙΣ ΝΑ ΠΑΙΞΕΙΣ;", "HOW DO YOU WANT TO PLAY?"));
            if (m_menu.button(tr("Καριέρα", "Career"), euro(GarageSystem::kStart))) send(Event::Career);
            m_menu.note(tr("Ξεκινάς με ένα μεταχειρισμένο Nissan Micra και λίγα χρήματα. Με δουλειές και αγώνες αγοράζεις καλύτερα αυτοκίνητα. Η βενζίνη και οι ζημιές κοστίζουν.",
                           "You start with a used Nissan Micra and a little money. With work and races you buy better cars. Petrol and damage cost money."));
            if (m_menu.button(tr("Ελεύθερη οδήγηση", "Free driving"), format("%zu ", list.size()) + tr("αυτοκίνητα", "cars"))) send(Event::Free);
            m_menu.note(tr("Όλα τα αυτοκίνητα είναι δικά σου από την αρχή και τίποτα δεν κοστίζει. Αλλάζεις όποτε θέλεις από τις Ρυθμίσεις, το καθένα αποθηκεύεται χωριστά.",
                           "All cars are yours from the start and nothing costs money. Change at any time in the settings, each is saved on its own."));
            break;
        }
        case Page::NewCareer: {
            title(tr("Νέα καριέρα;", "New career?"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(tr("Τα αυτοκίνητα και τα χρήματα της τωρινής καριέρας θα χαθούν.", "The cars and the money of the present career will be lost."));
            if (m_menu.button(tr("Όχι, πίσω", "No, back"), " ")) m_next = Page::None;
            if (m_menu.button(tr("Ναι, από την αρχή", "Yes, from the start"), " ")) send(Event::NewCareer);
            break;
        }
        case Page::Dealer: {
            title(tr("Αντιπροσωπεία", "Dealership"));
            m_menu.area(x, y, w, bottom);
            showOpen = false;
            m_offer = std::clamp(m_offer, 0, int(list.size()) - 1);
            paintRow(list[size_t(m_offer)].id, m_paint);
            int focus = m_menu.focus();
            for (size_t i = 0; i < list.size(); i++) {
                const CarOffer& o = list[i];
                bool chosen = m_menu.button(o.title + format("  %d", o.year), (g.owns(o.id) ? tr("έχεις ένα  ·  ", "you have one  ·  ") : category(o) + "  ·  ") + euro(o.price));
                if (chosen || focus == int(i) + 1) {
                    if (m_offer != int(i)) m_offer = int(i), m_paint = std::clamp(m_paint, 0, CarCatalogue::detailed(list[i].id) ? int(carPaints(list[i].id).size()) - 1 : int(streetPaints().size()) - 1);
                }
                if (chosen) to(Page::Buy);
            }
            const CarOffer& o = list[size_t(m_offer)];
            look = {o.id, m_paint, 0, {}, {}};
            if (g.career() && g.cars().size() > 1 && m_menu.button(tr("Πούλησε ένα δικό σου", "Sell one of yours"), " ")) to(Page::Garage);
            carPanel(o, &g.catalogue().get(g.active().id));
            break;
        }
        case Page::Buy: {
            const CarOffer& o = list[size_t(std::clamp(m_offer, 0, int(list.size()) - 1))];
            title(o.title);
            m_menu.area(x, y, w, bottom);
            look = {o.id, m_paint, 0, {}, {}};
            paintRow(o.id, m_paint);
            look.paint = m_paint;
            bool enough = g.can(o.price);
            if (CarCatalogue::detailed(o.id) && m_menu.button(showOpen ? tr("Κλείσε πόρτες, καπό και πορτμπαγκάζ", "Close doors, hood and boot") : tr("Άνοιξε πόρτες, καπό και πορτμπαγκάζ", "Open doors, hood and boot"), " ")) showOpen = !showOpen;
            if (g.career()) m_menu.note(tr("Τιμή ", "Price ") + euro(o.price) + "   ·   " + (enough ? tr("θα σου μείνουν ", "you will have left ") + euro(g.money() - o.price) : tr("σου λείπουν ", "you need another ") + euro(o.price - g.money())) +
                        "   ·   " + tr("ο μετρητής γράφει ", "the clock shows ") + kilometres(o.usedKilometres()));
            if (enough) {
                if (!g.career()) { // all cars belong to the player already
                    if (m_menu.button(tr("Πάρ' το", "Take it"), " "))
                        for (size_t k = 0; k < g.cars().size(); k++)
                            if (g.cars()[k].id == o.id) {
                                g.cars()[k].paint = m_paint;
                                g.use(int(k));
                                send(Event::Bought);
                                break;
                            }
                } else if (m_menu.button(tr("Αγορά και παραλαβή", "Buy it and take it"), euro(o.price)) && g.buy(o.id, m_paint)) {
                    send(Event::Bought);
                    break;
                }
            } else {
                m_menu.note(tr("Μάζεψε χρήματα με δουλειές και αγώνες, ή πούλησε ένα αυτοκίνητο στο Γκαράζ.", "Earn money with work and races, or sell a car in the garage."));
            }
            if (m_menu.button(tr("Πίσω", "Back"), " ")) m_next = Page::None;
            carPanel(o, &g.catalogue().get(g.active().id));
            break;
        }
        case Page::Garage: {
            title(g.career() ? tr("Γκαράζ", "Garage") : tr("Συλλογή αυτοκινήτων", "Car collection"));
            m_menu.area(x, y, w, bottom);
            auto& cars = g.cars();
            int focus = std::clamp(m_menu.focus(), 0, int(cars.size()) - 1);
            for (size_t i = 0; i < cars.size(); i++) {
                const CarOffer& o = g.catalogue().get(cars[i].id);
                if (m_menu.button(o.title + format("  %d", o.year), int(i) == g.activeIndex() ? tr("το οδηγείς", "you drive it") : kilometres(cars[i].kilometres))) {
                    m_own = int(i);
                    m_tryCar = -1;
                    to(Page::OwnCar);
                }
            }
            const OwnedCar& q = cars[size_t(focus)];
            look = {q.id, q.paint, q.leather, q.tuning, q.damage};
            carPanel(g.catalogue().get(q.id), nullptr);
            break;
        }
        case Page::OwnCar: {
            m_own = std::clamp(m_own, 0, int(g.cars().size()) - 1);
            OwnedCar& q = g.cars()[size_t(m_own)];
            const CarOffer& o = g.catalogue().get(q.id);
            const bool active = m_own == g.activeIndex();
            title(o.title);
            m_menu.area(x, y, w, bottom);
            if (active) m_menu.note(tr("Αυτό οδηγείς τώρα.", "You are driving this one now."));
            else if (m_menu.button(tr("Οδήγησε αυτό", "Drive this one"), " ")) {
                g.use(m_own);
                send(Event::Traded);
                message(o.title, 2);
            }
            if (g.career()) {
                if (active) {
                    const double fill = g.fillPrice(q, true);
                    if (fill > 0 && !c.shop) {
                        if (m_menu.button(o.electric ? tr("Φόρτιση εδώ που είσαι", "Charge where you are") : tr("Βενζίνη εδώ που είσαι", "Petrol where you are"), conditionText(q.fuel) + "   ·   " + euro(fill))) {
                            if (g.fill(true)) send(Event::Traded);
                            else message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
                        }
                        m_menu.note(tr("Μαζί με 25 € για τη μεταφορά. Στο βενζινάδικο είναι φθηνότερα.", "With 25 € for the delivery. It is cheaper at a petrol station."));
                    }
                }
                if (c.shop == 1 && g.cars().size() > 1) {
                    if (m_menu.button(tr("Πώληση", "Sell"), euro(g.value(q)))) to(Page::Sell);
                }
                m_menu.note(tr("Κατάσταση ", "Condition ") + conditionText(q.condition) + "   ·   " + kilometres(q.kilometres) + "   ·   " + tr("αξία ", "worth ") + euro(g.value(q)));
            }
            if (!c.shop) {
                if (m_menu.button(tr("GPS στο κοντινότερο συνεργείο", "GPS to the nearest workshop"), tr("επισκευή, βαφή, μετατροπές", "repair, paint, tuning"))) send(Event::ToWorkshop);
                if (m_menu.button(tr("GPS στην κοντινότερη αντιπροσωπεία", "GPS to the nearest car dealer"), tr("αγορά, πώληση", "buy, sell"))) send(Event::ToDealer);
            }
            look = {q.id, q.paint, q.leather, q.tuning, q.damage};
            carPanel(o, nullptr);
            break;
        }
        case Page::Tune: tunePage(c, x, y, w, bottom); break;
        case Page::Workshop: workshopPage(c, x, y, w, bottom); break;
        case Page::Ecu: ecuPage(c, x, y, w, bottom); break;
        case Page::Collection: collection(c, x, y, w, bottom); break;
        case Page::Sell: {
            m_own = std::clamp(m_own, 0, int(g.cars().size()) - 1);
            const OwnedCar q = g.cars()[size_t(m_own)];
            const CarOffer& o = g.catalogue().get(q.id);
            title(tr("Πώληση;", "Sell it?"));
            m_menu.area(x, y, w, bottom);
            look = {q.id, q.paint, q.leather, q.tuning, q.damage};
            m_menu.note(o.title + "   ·   " + kilometres(q.kilometres) + "   ·   " + tr("κατάσταση ", "condition ") + conditionText(q.condition));
            if (m_menu.button(tr("Όχι, το κρατάω", "No, I keep it"), " ")) m_next = Page::None;
            if (m_menu.button(tr("Ναι, πούλησέ το", "Yes, sell it"), euro(g.value(q)))) {
                double v = g.value(q);
                if (g.sell(m_own)) {
                    message(tr("Πουλήθηκε   +", "Sold   +") + euro(v), 4);
                    send(Event::Bought); // the car that is left stands outside
                    m_tryCar = -1;
                }
            }
            break;
        }
        case Page::Work: {
            title(tr("Δουλειές και αγώνες", "Work and races"));
            m_menu.area(x, y, w + 60 * s, bottom);
            const auto& jobs = c.missions.offers();
            if (c.missions.looking()) m_menu.note(tr("Ψάχνω δουλειές στους δρόμους γύρω σου…", "Looking for work in the streets around you…"));
            else if (jobs.empty()) m_menu.note(tr("Δεν βρέθηκαν δουλειές εδώ κοντά.", "No work was found near here."));
            for (size_t i = 0; i < jobs.size(); i++) {
                const Job& j = jobs[i];
                std::string kind = j.kind == JobKind::Parcel ? tr("Δέμα: ", "Parcel: ") : (j.kind == JobKind::Passenger ? tr("Επιβάτες: ", "Passengers: ") : "");
                if (m_menu.button(kind + j.cargo, wayText(j.route->length) + (g.career() ? "   ·   " + euro(j.pay) : ""))) {
                    place = int(i);
                    send(Event::Job);
                }
                std::string note = j.from + "  →  " + j.to;
                if (j.rivals) note += ".  " + std::to_string(j.rivals) + (j.rivals == 1 ? tr(" αντίπαλος", " rival") : tr(" αντίπαλοι", " rivals")) + tr(", κλειστός δρόμος. 2ος 60 %, τελευταίος 20 %", ", closed road. 2nd 60 %, last 20 %");
                else if (j.kind == JobKind::Race) note += tr(".  Χρυσό ", ".  Gold ") + clockText(j.gold) + tr(", ασημένιο ", ", silver ") + clockText(j.silver) + tr(", χάλκινο ", ", bronze ") + clockText(j.bronze);
                m_menu.note(note);
            }
            if (!c.missions.looking() && m_menu.button(tr("Άλλες δουλειές", "Other work"), " ")) send(Event::Look);
            break;
        }
        case Page::Money: {
            title(tr("Οικονομικά", "Money"));
            m_menu.area(x, y, w, bottom);
            double cars = 0;
            for (const OwnedCar& q : g.cars()) cars += g.value(q);
            m_menu.note(tr("Έσοδα ", "Earned ") + euro(g.earned()) + tr("   ·   έξοδα ", "   ·   spent ") + euro(g.spent()) + tr("   ·   αξία αυτοκινήτων ", "   ·   your cars are worth ") + euro(cars));
            m_menu.heading(tr("ΠΡΟΚΛΗΣΕΙΣ ΤΗΣ ΗΜΕΡΑΣ", "CHALLENGES OF TODAY"));
            for (const DailyChallenge& q : g.challenges()) {
                m_menu.bar(q.text() + "   +" + euro(q.reward) + (q.paid ? tr("   έγινε", "   done") : ""), q.done, 0, q.goal);
            }
            m_menu.gap(10);
            m_menu.heading(tr("ΚΙΝΗΣΕΙΣ", "STATEMENT"));
            m_menu.scroll(c.input);
            for (const Booking& b : g.bookings()) m_menu.line(b.text, (b.amount > 0 ? "+" : "") + euro(b.amount), b.amount > 0 ? kGreen : kAmber);
            break;
        }
        case Page::Navigation: {
            title(tr("Πλοήγηση GPS", "GPS navigation"));
            m_menu.area(x, y, w, bottom);
            if (c.missions.active()) {
                m_menu.note(tr("Η πλοήγηση δείχνει τον δρόμο της δουλειάς σου.", "The navigation shows the way of your job."));
                break;
            }
            if (c.navigation.active() && m_menu.button(tr("Σταμάτα την πλοήγηση", "Stop the navigation"), c.navigation.name())) send(Event::StopNavigation);
            const DVec3 car = c.car.pose().position;
            struct Town {
                const Place* place;
                double way;
            };
            std::vector<Town> near;
            for (const Place& p : c.file.places()) {
                double d = std::hypot(p.x - car.x, p.z - car.z);
                if (d > 400 && d < 90000 && p.kind != "island" && p.kind != "mountain" && p.kind != "area") near.push_back({&p, d});
            }
            std::sort(near.begin(), near.end(), [](const Town& a, const Town& b) { return a.way < b.way; });
            m_menu.heading(tr("ΥΠΗΡΕΣΙΕΣ", "SERVICES"));
            if (m_menu.button(tr("Κοντινότερο βενζινάδικο", "Nearest petrol station"), conditionText(c.car.fuel))) send(Event::ToFuel);
            if (m_menu.button(tr("Κοντινότερο συνεργείο", "Nearest workshop"), " ")) send(Event::ToWorkshop);
            if (m_menu.button(tr("Κοντινότερη αντιπροσωπεία", "Nearest car dealer"), " ")) send(Event::ToDealer);
            m_menu.heading(tr("ΚΟΝΤΑ ΣΟΥ", "NEAR YOU"));
            auto row = [&](const Town& t) {
                if (m_menu.button(t.place->title(Language::now), wayText(float(t.way)))) {
                    target = {t.place->x, 0, t.place->z};
                    targetName = t.place->title(Language::now);
                    send(Event::Navigate);
                }
            };
            for (size_t i = 0; i < near.size() && i < 14; i++) row(near[i]);
            m_menu.heading(tr("ΜΕΓΑΛΥΤΕΡΑ ΜΕΡΗ", "LARGER PLACES"));
            std::vector<Town> large;
            for (size_t i = 14; i < near.size(); i++) large.push_back(near[i]);
            std::sort(large.begin(), large.end(), [](const Town& a, const Town& b) { return a.place->weight > b.place->weight; });
            if (large.size() > 16) large.resize(16);
            std::sort(large.begin(), large.end(), [](const Town& a, const Town& b) { return a.way < b.way; });
            for (const Town& t : large) row(t);
            break;
        }
        default: break;
    }
}

void UIManager::work(UiContext& c, float dt) {
    float s = m_s;
    const MissionSystem& m = c.missions;
    const NavigationSystem& n = c.navigation;
    using Phase = MissionSystem::Phase;
    // Speed limit beside the dial
    if (c.settings.view.instruments > 0) {
        const float limit = float(c.map.limit), v = std::fabs(c.car.physics().speed()) * 3.6f, cx = m_w - 330 * s, cy = m_h - 238 * s, r = 27 * s;
        m_draw.disc(cx, cy, r, Colour::hex(0xC8161D));
        m_draw.disc(cx, cy, r * 0.78f, v > limit + 12 ? Colour::hex(0xFFD9D9) : kWhite);
        m_draw.text(Font::Strong, 24 * s, cx, cy - 8 * s, format("%.0f", double(c.settings.view.miles ? limit * 0.621371f : limit)), Colour::hex(0x111418), Align::Centre);
    }
    // Task
    float y = 40 * s;
    if (m.active()) {
        std::string head = m.headline(), task = m.task();
        float w = std::max({m_draw.width(Font::Head, 34 * s, head) + 210 * s, m_draw.width(Font::Text, 20 * s, task) + 60 * s, 420 * s}), x = m_w / 2 - w / 2;
        m_draw.box(x, y, w, 104 * s, kPanel, 12 * s);
        m_draw.box(x, y, 6 * s, 104 * s, kAccent, 3 * s);
        m_draw.text(Font::Head, 34 * s, x + 28 * s, y + 22 * s, head, kWhite);
        m_draw.text(Font::Text, 20 * s, x + 28 * s, y + 66 * s, task, kSoft);
        std::string right;
        Colour k = kWhite;
        if (m.phase() == Phase::Race) {
            right = clockText(m.time());
            const Job& j = m.job();
            if (!j.rivals) k = m.time() < j.gold ? kAmber : (m.time() < j.silver ? kWhite : (m.time() < j.bronze ? Colour::hex(0xD08B55) : kSoft));
        } else if (m.phase() == Phase::Under) {
            right = m.job().kind == JobKind::Passenger ? format("%.0f %%", double(m.comfort() * 100)) : clockText(m.time());
            float good = m.job().kind == JobKind::Passenger ? m.comfort() : m.state();
            k = good > 0.7f ? kWhite : (good > 0.4f ? kAmber : kRed);
        }
        if (!right.empty()) m_draw.digits(Font::Head, 34 * s, x + w - 26 * s, y + 22 * s, right, k, Align::Right);
        y += 116 * s;
        if (c.rivals && c.rivals->present() && m.closedRoad()) { // the order in the race
            const RivalSystem& r = *c.rivals;
            const float left = 40 * s, row = 40 * s;
            float top = 40 * s;
            m_draw.box(left, top, 300 * s, 96 * s, kPanel, 12 * s);
            m_draw.box(left, top, 6 * s, 96 * s, kAccent, 3 * s);
            m_draw.digits(Font::Title, 70 * s, left + 28 * s, top + 16 * s, std::to_string(r.place()), kWhite);
            m_draw.text(Font::Head, 34 * s, left + 84 * s, top + 40 * s, "/ " + std::to_string(r.count()), kSoft);
            m_draw.text(Font::Strong, 18 * s, left + 276 * s, top + 40 * s, tr("ΘΕΣΗ", "PLACE"), kSoft, Align::Right);
            top += 106 * s;
            for (int p = 1; p <= r.count(); p++, top += row) {
                const std::string who = r.name(p);
                const bool own = who.empty();
                m_draw.box(left, top, 300 * s, row - 4 * s, own ? kAccent.fade(0.55f) : kPanel, 8 * s);
                m_draw.text(Font::Strong, 18 * s, left + 18 * s, top + 9 * s, std::to_string(p), own ? kWhite : kSoft);
                m_draw.text(Font::Text, 19 * s, left + 48 * s, top + 8 * s, own ? tr("Εσύ", "You") : who, kWhite);
                const float gap = r.gap(p);
                if (!own && std::fabs(gap) < 5000 && m.phase() == Phase::Race) m_draw.text(Font::Text, 17 * s, left + 282 * s, top + 10 * s, format("%+.0f m", double(gap)), kSoft, Align::Right);
            }
        }
        if (m.phase() == Phase::Countdown) m_draw.digits(Font::Title, 200 * s, m_w / 2, m_h * 0.30f, std::to_string(std::clamp(int(std::ceil(m.countdown())), 1, 3)), kWhite, Align::Centre);
        if (m.phase() == Phase::Race && m.time() < 1.2f) m_draw.text(Font::Title, 170 * s, m_w / 2, m_h * 0.30f, tr("ΠΑΜΕ!", "GO!"), kGreen.fade(saturate((1.2f - m.time()) * 2)), Align::Centre);
    }
    // The next turn and the way that is left
    if (n.active()) {
        float x = 40 * s, w = 330 * s, h = 84 * s, top = m_h - 214 * s - 44 * s - h - 12 * s;
        if (!c.settings.view.map) top = m_h - h - 44 * s;
        m_draw.box(x, top, w, h, kPanel, 12 * s);
        if (n.searching()) {
            m_draw.text(Font::Text, 20 * s, x + 24 * s, top + 33 * s, tr("Υπολογίζω τη διαδρομή…", "Finding the way…"), kSoft);
        } else if (n.route()) {
            const Turn* t = n.next();
            const float cx = x + 46 * s, cy = top + h / 2;
            const float a = t ? (t->roundabout ? 0 : clamp(t->angle, -2.4f, 2.4f)) : 0;
            // an arrow: from below, bent by the angle
            Vec2 end{cx + std::sin(a) * 24 * s, cy - std::cos(a) * 24 * s + 2 * s}, d{std::sin(a), -std::cos(a)}, q{-d.y, d.x};
            m_draw.line(cx, cy + 26 * s, cx, cy + 2 * s, 7 * s, kAccent);
            m_draw.line(cx, cy + 2 * s, end.x, end.y, 7 * s, kAccent);
            m_draw.triangle(end + d * (12 * s), end + q * (11 * s) - d * (3 * s), end - q * (11 * s) - d * (3 * s), kAccent);
            if (t && t->roundabout) m_draw.ring(cx, cy + 4 * s, 13 * s, 5 * s, -kPi, kPi, kAccent);
            m_draw.text(Font::Head, 32 * s, x + 92 * s, top + 16 * s, wayText(t ? n.toTurn() : n.left()), kWhite);
            m_draw.text(Font::Text, 17 * s, x + w - 18 * s, top + 24 * s, wayText(n.left()), kSoft, Align::Right);
            std::string where = t ? (t->street.empty() ? (t->roundabout ? tr("Κυκλικός κόμβος", "Roundabout") : tr("Στρίψε", "Turn")) : t->street) : n.name();
            while (where.size() > 8 && m_draw.width(Font::Text, 18 * s, where) > w - 110 * s) { // too long
                size_t k = where.size() - 1;
                while (k > 0 && (static_cast<unsigned char>(where[k]) & 0xC0) == 0x80) k--;
                where.resize(k);
            }
            m_draw.text(Font::Text, 18 * s, x + 92 * s, top + 54 * s, where, kSoft);
            if (m.phase() == Phase::Race && n.beside() > 45) m_draw.text(Font::Head, 40 * s, m_w / 2, y + 10 * s, tr("Γύρνα στη διαδρομή!", "Back to the route!"), kRed, Align::Centre);
        }
    }
    // The end of the way in the picture
    if (c.targetNear && c.camera && n.route() && !c.inside) {
        const Camera& q = *c.camera;
        Vec3 d = c.target + Vec3{0, 2.6f, 0} - q.position, f = normalize(q.forward), r = normalize(cross(f, q.up)), u = cross(r, f);
        float z = dot(d, f);
        if (z > 2) {
            float k = m_h * 0.5f / std::tan(q.fovY * 0.5f) / z, px = m_w / 2 + dot(d, r) * k, py = m_h / 2 - dot(d, u) * k, way = length(d);
            if (px > 60 * s && px < m_w - 60 * s && py > 170 * s && py < m_h - 60 * s) {
                Colour k2 = m.phase() == Phase::Race ? kWhite : kAmber;
                m_draw.triangle({px, py}, {px - 15 * s, py - 24 * s}, {px + 15 * s, py - 24 * s}, k2);
                m_draw.shadow(px - 40 * s, py - 60 * s, 80 * s, 30 * s, Colour{0, 0, 0, 0.45f}, 10 * s, 12 * s);
                m_draw.text(Font::Strong, 21 * s, px, py - 54 * s, wayText(way), kWhite, Align::Centre);
            }
        }
    }
    // At the petrol pump
    if (c.station < 9 && c.foot.task.empty() && !c.foot.outside && std::fabs(c.car.physics().speed()) < 0.5f && c.car.fuel < 0.99f && m_resultTime <= 0) {
        OwnedCar q = c.garage.active();
        q.fuel = c.car.fuel;
        std::string t = (c.input.device() == InputDevice::Gamepad ? "A" : InputManager::keyName(c.input.key(Action::Use, 0))) + "   " + (c.garage.catalogue().get(q.id).electric ? tr("Φόρτιση", "Charge") : tr("Γέμισμα βενζίνης", "Fill the tank"));
        if (c.garage.career()) t += "   ·   " + euro(c.garage.fillPrice(q, false));
        float w = m_draw.width(Font::Strong, 24 * s, t) + 56 * s;
        m_draw.box(m_w / 2 - w / 2, m_h - 260 * s, w, 56 * s, kPanel, 12 * s);
        m_draw.text(Font::Strong, 24 * s, m_w / 2, m_h - 240 * s, t, kWhite, Align::Centre);
    }
    // What a finished job has brought
    if (m_resultTime > 0) {
        m_resultTime -= dt;
        float a = saturate(m_resultTime * 2) * saturate((7 - m_resultTime) * 3), w = std::max(m_draw.width(Font::Text, 24 * s, m_result.text) + 90 * s, 620 * s), h = 190 * s, x = m_w / 2 - w / 2, top = m_h * 0.24f;
        static const Colour medals[4] = {kWhite, Colour::hex(0xFFC93C), Colour::hex(0xD5DCE4), Colour::hex(0xD08B55)};
        m_draw.box(x, top, w, h, kPanel.fade(a), 16 * s);
        m_draw.box(x, top, w, 6 * s, medals[m_result.medal].fade(a), 3 * s);
        m_draw.text(Font::Head, 54 * s, m_w / 2, top + 32 * s, m_result.title, medals[m_result.medal].fade(a), Align::Centre);
        m_draw.text(Font::Text, 24 * s, m_w / 2, top + 92 * s, m_result.text, kSoft.fade(a), Align::Centre);
        if (c.garage.career() && m_result.money > 0) m_draw.text(Font::Head, 44 * s, m_w / 2, top + 130 * s, "+" + euro(m_result.money), kGreen.fade(a), Align::Centre);
    }
}

void UIManager::tunePage(UiContext& c, float x, float y, float w, float bottom) {
    GarageSystem& g = c.garage;
    if (m_own < 0) m_own = g.activeIndex(); // from the main page: the car that is driven
    m_own = std::clamp(m_own, 0, int(g.cars().size()) - 1);
    OwnedCar& q = g.cars()[size_t(m_own)];
    const CarOffer& o = g.catalogue().get(q.id);
    const bool m4 = CarCatalogue::detailed(q.id);
    if (m_tryCar != m_own) m_tryCar = m_own, m_tryPaint = q.paint, m_tryLeather = q.leather, m_try = q.tuning;
    title(tr("Μετατροπή", "Customise"));
    m_menu.area(x, y, w, bottom);

    auto cost = [&] {
        double v = tunePrice(q.tuning, m_try, o.data);
        return v + (q.paint != m_tryPaint ? GarageSystem::kPaintPrice : 0) + (q.leather != m_tryLeather ? GarageSystem::kLeatherPrice : 0);
    };
    auto same = [&] { return q.paint == m_tryPaint && q.leather == m_tryLeather && q.tuning == m_try; };
    auto apply = [&] { q.paint = m_tryPaint, q.leather = m_tryLeather, q.tuning = m_try; };
    int rows = 0;
    m_side = Side::Free;
    if (g.career()) {
        double v = cost();
        if (m_menu.button(same() ? tr("Διάλεξε τι θα αλλάξεις", "Choose what to change") : tr("Κάνε τις αλλαγές", "Make the changes"), same() ? " " : (g.can(v) ? euro(v) : tr("Δεν φτάνουν: ", "Not enough: ") + euro(v))) && !same()) {
            if (g.can(v)) {
                if (v > 0) g.pay(v, tr("Μετατροπή: ", "Customising: ") + o.title);
                apply();
                send(Event::Traded);
                message(tr("Έτοιμο! ", "Done! ") + o.title, 3);
            } else {
                message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
            }
        }
        rows++;
    }
    auto seen = [&](Side side) { // called after every row
        if (m_menu.focus() == rows++) m_side = side;
    };
    auto place = [&](Tune t, Side side) {
        if (!tuneFits(t, o.data, q.id)) return;
        const TunePlace& p = tunePlace(t);
        std::vector<std::string> options;
        for (const TuneOption& n : p.options) options.push_back(tr(n.greek, n.english));
        int v = m_try[t];
        if (m_menu.choice(tr(p.greek, p.english), v, options)) m_try[t] = v;
        seen(side);
    };
    m_menu.heading(tr("ΕΜΦΑΝΙΣΗ", "LOOKS"));
    paintRow(q.id, m_tryPaint);
    seen(Side::Free);
    place(Tune::Finish, Side::Free);
    place(Tune::Wheels, Side::Wheel);
    place(Tune::RimColour, Side::Wheel);
    place(Tune::Calipers, Side::Wheel);
    place(Tune::Tint, Side::Flank);
    place(Tune::Hood, Side::Front);
    place(Tune::Bumper, Side::Front);
    place(Tune::Splitter, Side::Front);
    place(Tune::Fenders, Side::Flank);
    place(Tune::Skirts, Side::Flank);
    place(Tune::Spoiler, Side::Rear);
    place(Tune::Diffuser, Side::Rear);
    place(Tune::Tips, Side::Rear);
    m_menu.heading(tr("ΕΠΙΔΟΣΕΙΣ", "PERFORMANCE"));
    place(Tune::Swap, Side::Front);
    place(Tune::Engine, Side::Free);
    place(Tune::Charger, Side::Front);
    place(Tune::Cooler, Side::Front);
    place(Tune::Exhaust, Side::Rear);
    place(Tune::Ecu, Side::Free);
    if (m_try[Tune::Ecu]) {
        if (m_menu.button(tr("Γράψε το πρόγραμμα του ECU", "Write the ECU programme"), m_try.ecu == EcuMap() ? tr("όπως του εργοστασίου", "as from the factory") : tr("δικό σου", "your own"))) to(Page::Ecu);
        seen(Side::Free);
    }
    place(Tune::Gearbox, Side::Free);
    place(Tune::Tyres, Side::Wheel);
    place(Tune::Brakes, Side::Wheel);
    place(Tune::Height, Side::Flank);
    if (m4) {
        m_menu.heading(tr("ΚΑΜΠΙΝΑ", "CABIN"));
        std::vector<Colour> colours;
        std::vector<std::string> names;
        for (const CarLeather& p : carLeathers(q.id)) colours.push_back(Colour::linear(p.colour)), names.push_back(p.name);
        m_menu.colours(tr("Δέρμα", "Leather"), m_tryLeather, colours, names);
        seen(Side::Cabin);
        place(Tune::Ambient, Side::Cabin);
    }
    if (!g.career() && !same()) {
        if (c.shop != 2) apply();
        else if (m_menu.button(tr("Βάλε τα εξαρτήματα", "Fit the parts"), " ")) apply(), send(Event::Traded);
    }
    m_leather = m_side == Side::Cabin;
    look = {q.id, m_tryPaint, m_tryLeather, m_try, q.damage};
    if (m_side == Side::Free && !o.electric) curves(o, q.tuning, m_try);
    if (!m_leather) tunePanel(o, q.tuning, g.career() && !same() ? cost() : -1);
}

void UIManager::shopOffer(const CarCatalogue& cars, const std::string& id) {
    m_own = m_tryCar = -1;
    for (size_t i = 0; i < cars.all().size(); i++)
        if (cars.all()[i].id == id) m_offer = int(i), m_paint = 0, to(Page::Buy);
    if (!id.empty()) m_path = {Page::Dealer}, m_page = Page::Buy;
}

void UIManager::workshopPage(UiContext& c, float x, float y, float w, float bottom) {
    GarageSystem& g = c.garage;
    OwnedCar& q = g.active();
    const CarOffer& o = g.catalogue().get(q.id);
    title(tr("Συνεργείο", "Workshop"));
    m_menu.area(x, y, w, bottom);
    const double repair = g.repairPrice(q);
    const bool broken = q.condition < 0.995f || q.damage.any();
    if (broken) {
        if (m_menu.button(tr("Πλήρης επισκευή", "Full repair"), g.career() ? euro(repair) : " ")) {
            if (!g.career()) q.condition = 1, q.damage.repair(), send(Event::RepairHere);
            else if (repair <= 0) q.damage.repair(), send(Event::RepairHere);
            else if (g.repair()) send(Event::RepairHere);
            else message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
        }
        m_menu.note(tr("Το αυτοκίνητο ανεβαίνει στο ανυψωτικό και ο μηχανικός το κάνει σαν καινούργιο. Ή φτιάξε μόνος σου τα απλά: βγες, στάσου δίπλα στη ζημιά και πάτα Y.",
                       "The car goes on the lift and the mechanic makes it like new. Or mend simple things yourself: stand beside the damage and press Y."));
    } else m_menu.note(tr("Το αυτοκίνητο δεν έχει ζημιές.", "The car has no damage."));
    m_menu.gap(8);
    if (q.tyreWear() > 0.08f) {
        const double price = g.tyrePrice(q);
        if (m_menu.button(tr("Καινούρια λάστιχα", "New tyres"), g.career() ? euro(price) : " ")) {
            if (!g.career()) q.tyres = {}, send(Event::TyresHere);
            else if (g.changeTyres()) send(Event::TyresHere);
            else message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
        }
        m_menu.gap(8);
    }
    if (m_menu.button(tr("Μετατροπές και βάψιμο", "Tuning and paint"), CarCatalogue::detailed(q.id) ? tr("εμφάνιση, επιδόσεις, καμπίνα", "looks, performance, cabin") : tr("χρώμα και επιδόσεις", "paint and performance"))) {
        m_own = m_tryCar = -1;
        to(Page::Tune);
    }
    m_menu.gap(16);
    m_menu.heading(tr("ΚΑΤΑΣΤΑΣΗ", "CONDITION"));
    const CarDamage::State& d = q.damage.state();
    auto line = [&](const std::string& name, float v) { m_menu.line(name, v < 0.02f ? tr("εντάξει", "fine") : format("%.0f %%", double(v * 100)), v < 0.02f ? kGreen : (v < 0.4f ? kAmber : kRed)); };
    if (!o.electric) line(tr("Κινητήρας", "Engine"), d.engine), line(tr("Ψυγείο νερού", "Cooler"), d.radiator);
    static const char* const names[2][4] = {{"Μπροστά αριστερή ρόδα", "Μπροστά δεξιά ρόδα", "Πίσω αριστερή ρόδα", "Πίσω δεξιά ρόδα"}, {"Front left wheel", "Front right wheel", "Rear left wheel", "Rear right wheel"}};
    for (size_t i = 0; i < 4; i++) line(names[Language::now][i], d.wheel[i]);
    line(tr("Αμάξωμα", "Body"), 1 - q.condition);
    for (int a = 0; a < 2; a++) {
        TyreState worst;
        worst.wear = std::max(q.tyres[size_t(a * 2)], q.tyres[size_t(a * 2 + 1)]);
        m_menu.line(a ? tr("Προφίλ πίσω λάστιχων", "Profile of the rear tyres") : tr("Προφίλ μπροστινών λάστιχων", "Profile of the front tyres"), format("%.1f mm", double(worst.depth())), worst.wear < 0.7f ? kGreen : (worst.wear < 0.95f ? kAmber : kRed));
    }
    m_menu.gap(8);
    if (m_menu.button(tr("Φύγε", "Leave"), " ")) send(Event::Resume);
    look = {q.id, q.paint, q.leather, q.tuning, q.damage};
}

// Torque and power over the engine speed: before and after
void UIManager::curves(const CarOffer& o, const CarTuning& now, const CarTuning& then) {
    const float s = m_s, w = 620 * s, h = 400 * s, x = m_w - w - 90 * s, y = 170 * s;
    const EngineData a = tuned(o.data, now).engine, b = tuned(o.data, then).engine;
    if (m_w < 1500 * s || a.electric) return;
    m_draw.noClip();
    m_draw.box(x, y, w, h, kPanel, 14 * s);
    const float left = x + 62 * s, right = x + w - 62 * s, top = y + 74 * s, low = y + h - 48 * s, last = std::ceil(std::max(a.limit, b.limit) / 1000) * 1000;
    float nm = 100, ps = 50;
    struct Best { float torque = 0, atT = 0, power = 0, atP = 0; } best[2];
    for (int k = 0; k < 2; k++) {
        const EngineData& e = k ? b : a;
        for (float n = 1000; n <= e.limit; n += 50) {
            const float t = std::max(steadyTorque(e, n), 0.0f), p = t * n * kPi / 30 / 735.5f;
            if (t > best[k].torque) best[k].torque = t, best[k].atT = n;
            if (p > best[k].power) best[k].power = p, best[k].atP = n;
        }
        nm = std::max(nm, best[k].torque), ps = std::max(ps, best[k].power);
    }
    nm = std::ceil(nm * 1.08f / 50) * 50, ps = std::ceil(ps * 1.08f / 50) * 50;
    for (int i = 0; i <= 4; i++) {
        const float gy = lerp(low, top, float(i) / 4);
        m_draw.box(left, gy, right - left, 1 * s, Colour{1, 1, 1, i ? 0.08f : 0.25f});
        m_draw.text(Font::Text, 15 * s, left - 10 * s, gy - 7 * s, format("%.0f", double(nm * float(i) / 4)), kSoft, Align::Right);
        m_draw.text(Font::Text, 15 * s, right + 10 * s, gy - 7 * s, format("%.0f", double(ps * float(i) / 4)), kAccent);
    }
    for (float n = 1000; n <= last; n += 1000) m_draw.text(Font::Text, 15 * s, lerp(left, right, n / last), low + 12 * s, format("%.0f", double(n / 1000)), kFaint, Align::Centre);
    m_draw.text(Font::Text, 16 * s, left - 44 * s, y + 24 * s, tr("Ροπή, Nm", "Torque, Nm"), kSoft);
    m_draw.text(Font::Text, 16 * s, right + 44 * s, y + 24 * s, tr("Ισχύς, PS", "Power, PS"), kAccent, Align::Right);
    m_draw.text(Font::Text, 15 * s, (left + right) / 2, y + h - 20 * s, tr("στροφές × 1000", "rpm × 1000"), kFaint, Align::Centre);
    for (int k = 0; k < 2; k++) {
        const EngineData& e = k ? b : a;
        Vec2 oldT, oldP;
        for (float n = 1000; n <= e.limit + 1; n += 100) {
            const float t = std::max(steadyTorque(e, n), 0.0f), p = t * n * kPi / 30 / 735.5f, px = lerp(left, right, n / last);
            const Vec2 qt{px, lerp(low, top, t / nm)}, qp{px, lerp(low, top, p / ps)};
            if (n > 1000) {
                m_draw.line(oldT.x, oldT.y, qt.x, qt.y, (k ? 3.0f : 2.0f) * s, k ? kWhite : kWhite.fade(0.28f));
                m_draw.line(oldP.x, oldP.y, qp.x, qp.y, (k ? 3.0f : 2.0f) * s, k ? kAccent : kAccent.fade(0.32f));
            }
            oldT = qt, oldP = qp;
        }
    }
    m_draw.text(Font::Strong, 21 * s, (left + right) / 2, y + 22 * s, format("%.0f PS  ·  %.0f Nm", double(best[1].power), double(best[1].torque)), kWhite, Align::Centre);
    m_draw.text(Font::Text, 15 * s, (left + right) / 2, y + 48 * s, format("%.0f rpm  ·  %.0f rpm", double(best[1].atP), double(best[1].atT)), kFaint, Align::Centre);
}

void UIManager::ecuPage(UiContext& c, float x, float y, float w, float bottom) {
    GarageSystem& g = c.garage;
    m_own = std::clamp(m_own < 0 ? g.activeIndex() : m_own, 0, int(g.cars().size()) - 1);
    OwnedCar& q = g.cars()[size_t(m_own)];
    const CarOffer& o = g.catalogue().get(q.id);
    title(tr("Πρόγραμμα ECU", "ECU programme"));
    m_menu.area(x, y, w, bottom);
    EcuMap& m = m_try.ecu;
    const EngineData e = tuned(o.data, m_try).engine;
    const bool pressed = e.boost > 0.05f || e.super > 0.05f;
    auto value = [&](const std::string& name, int& v, int lo, int hi, int step, const std::function<std::string(float)>& text) {
        float f = float(v);
        m_menu.slider(name, f, float(lo), float(hi), float(step), text);
        v = int(std::lround(f));
    };
    auto sign = [](const char* unit) { return [unit](float v) { return v == 0 ? std::string("0") : format("%+.0f%s", double(v), unit); }; };
    m_menu.heading(tr("ΧΑΡΤΗΣ", "MAP"));
    if (pressed) value(tr("Πίεση υπερπλήρωσης", "Boost pressure"), m.boost, -20, 30, 2, [&](float v) { return format("%+.0f %%   %.2f bar", double(v), double(e.boost + e.super)); });
    value(tr("Ανάφλεξη", "Ignition timing"), m.timing, -4, 6, 1, sign("°"));
    value(tr("Μείγμα βενζίνης", "Petrol in the mixture"), m.mixture, -10, 10, 1, [](float v) { return (v == 0 ? std::string("0") : format("%+.0f %%", double(v))) + (v < -2 ? tr("   φτωχό", "   lean") : (v > 5 ? tr("   πλούσιο", "   rich") : "")); });
    value(tr("Κόφτης στροφών", "Rev limiter"), m.limit, -500, 800, 100, [&](float) { return format("%.0f rpm", double(e.limit)); });
    m_menu.choice(tr("Απόκριση γκαζιού", "Throttle response"), m_response = m.response + 2, {tr("πολύ απαλή", "very soft"), tr("απαλή", "soft"), tr("εργοστασίου", "factory"), tr("γρήγορη", "quick"), tr("αγωνιστική", "racing")});
    m.response = m_response - 2;
    m_menu.choice(tr("Σκασίματα στην εξάτμιση", "Pops and bangs"), m.pops, {tr("χωρίς", "none"), tr("λίγα", "a few"), tr("πολλά", "many"), tr("δυνατά", "loud")});
    int hold = m.launch ? (m.launch - 2000) / 500 + 1 : 0;
    m_menu.choice(tr("Launch control", "Launch control"), hold, {tr("εργοστασίου", "factory"), "2000 rpm", "2500 rpm", "3000 rpm", "3500 rpm", "4000 rpm", "4500 rpm", "5000 rpm"});
    m.launch = hold ? 1500 + hold * 500 : 0;
    m_menu.toggle(tr("Κόφτης ταχύτητας", "Speed limiter"), m.open, tr("μένει", "stays"), tr("χωρίς", "removed"));
    const float hot = tuned(o.data, m_try).engine.strain;
    m_menu.bar(tr("Καταπόνηση κινητήρα", "Strain on the engine"), hot, 0, 1);
    if (hot > 0.25f) m_menu.note(hot > 0.55f ? tr("Με πατημένο γκάζι ο κινητήρας θα βράσει. Βάλε intercooler ή χαμήλωσε πίεση και ανάφλεξη.", "At full throttle the engine will boil. Fit an intercooler or lower boost and timing.") : tr("Ζεσταίνεται περισσότερο όταν τον πιέζεις για ώρα.", "It gets hotter when you push it for long."));
    m_menu.heading(tr("ΤΑ ΠΡΟΓΡΑΜΜΑΤΑ ΣΟΥ", "YOUR PROGRAMMES"));
    static const char* const names[2][8] = {{"Δρόμος", "Πίστα", "Ντριφτ", "Οικονομία", "Βροχή", "Κόντρα", "Βουνό", "Ταξίδι"}, {"Road", "Track", "Drift", "Economy", "Rain", "Drag", "Mountain", "Journey"}};
    std::vector<std::string> list(std::begin(names[Language::now]), std::end(names[Language::now]));
    m_menu.choice(tr("Όνομα", "Name"), m_ecuName, list);
    auto& all = g.presets();
    const std::string name = list[size_t(m_ecuName)];
    if (m_menu.button(tr("Αποθήκευσε αυτό το πρόγραμμα", "Save this programme"), name)) {
        auto at = std::find_if(all.begin(), all.end(), [&](const EcuPreset& p) { return p.name == name; });
        if (at == all.end()) all.push_back({name, m});
        else at->map = m;
        message(tr("Αποθηκεύτηκε: ", "Saved: ") + name, 2);
        send(Event::Accepted), send(Event::Saved);
    }
    for (const EcuPreset& p : all)
        if (m_menu.button(tr("Φόρτωσε: ", "Load: ") + p.name, p.map == m ? tr("ενεργό", "in use") : format("%+d %%  ·  %+d°", p.map.boost, p.map.timing))) m = p.map;
    if (m_menu.button(tr("Επαναφορά εργοστασίου", "Back to the factory map"), " ")) m = EcuMap();
    if (m_menu.button(tr("Τέλος, πίσω στα εξαρτήματα", "Done, back to the parts"), " ")) m_next = Page::None;
    look = {q.id, m_tryPaint, m_tryLeather, m_try, q.damage};
    curves(o, q.tuning, m_try);
}

void UIManager::tunePanel(const CarOffer& o, const CarTuning& now, double cost) { // what the parts change
    float s = m_s, w = 560 * s, x = m_w - w - 90 * s, h = (cost >= 0 ? 400 : 340) * s, y = m_h - h - 100 * s;
    if (m_w < 1500 * s) return;
    const CarData a = tuned(o.data, now), b = tuned(o.data, m_try);
    auto force = [](const CarData& d) { // kg that the air presses the car down at 200 km/h
        return -(d.axle[0].lift + d.axle[1].lift) * 0.5f * 1.2f * sqr(200 / 3.6f) / 9.81f;
    };
    auto grip = [](const CarData& d) { return (d.axle[0].tyre.gripY + d.axle[1].tyre.gripY) * 0.5f; };
    auto brake = [](const CarData& d) { return d.axle[0].brake + d.axle[1].brake; };
    struct Row {
        std::string name;
        float now, then;
        int digits;
        const char* unit;
        int better;
    };
    const float ps = 1 / 735.5f;
    const Row rows[] = {
        {tr("Ισχύς", "Power"), a.engine.power * ps, b.engine.power * ps, 0, " PS", 1},
        {tr("Ροπή", "Torque"), a.engine.torque, b.engine.torque, 0, " Nm", 1},
        {tr("Πρόσφυση ελαστικών", "Grip of the tyres"), 100 * grip(a) / grip(o.data), 100 * grip(b) / grip(o.data), 0, " %", 1},
        {tr("Δύναμη φρένων", "Brake force"), 100 * brake(a) / brake(o.data), 100 * brake(b) / brake(o.data), 0, " %", 1},
        {tr("Πίεση αέρα στα 200 km/h", "Downforce at 200 km/h"), force(a), force(b), 0, " kg", 1},
        {tr("Ύψος αμαξώματος", "Ride height"), -tunedLower(now) * 1000, -tunedLower(m_try) * 1000, 0, " mm", 0},
    };
    m_draw.noClip();
    m_draw.box(x, y, w, h, kPanel, 14 * s);
    m_draw.text(Font::Head, 34 * s, x + 30 * s, y + 28 * s, o.title, kWhite);
    float line = y + 86 * s;
    for (const Row& r : rows) {
        m_draw.box(x + 30 * s, line - 7 * s, w - 60 * s, 1 * s, Colour{1, 1, 1, 0.10f});
        m_draw.text(Font::Text, 19 * s, x + 30 * s, line + 6 * s, r.name, kSoft);
        float d = r.then - r.now;
        bool changed = std::fabs(d) > 0.5f;
        Colour k = !changed || !r.better ? kWhite : (d * float(r.better) > 0 ? kGreen : kAmber);
        std::string text = number(r.then == 0 ? 0 : r.then, r.digits) + r.unit;
        if (changed) text = number(r.now, r.digits) + "  →  " + text;
        m_draw.text(Font::Strong, 19 * s, x + w - 30 * s, line + 6 * s, text, k, Align::Right);
        line += 37 * s;
    }
    if (cost >= 0) {
        m_draw.text(Font::Strong, 24 * s, x + 30 * s, line + 14 * s, tr("Κόστος", "Cost"), kWhite);
        m_draw.text(Font::Strong, 24 * s, x + w - 30 * s, line + 14 * s, euro(cost), kAccent, Align::Right);
    }
}

} // namespace gcs

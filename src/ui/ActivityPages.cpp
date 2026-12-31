// Things to do: their pages in the menu, and what is shown of them over the driving picture
#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "activities/PoliceSystem.h"
#include "activities/SkillChain.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include "core/Log.h"

namespace gcs {
using namespace look;

namespace {
const Colour kGold = Colour::hex(0xFFC93C), kViolet = Colour::hex(0xB47BFF), kOrange = Colour::hex(0xFF8A2A), kPink = Colour::hex(0xFF5FA8);

std::string starText(int n) { return std::to_string(n) + tr(" / 3 αστέρια", " / 3 stars"); } // for the rows of the menu
double away(const UiContext& c, double x, double z) { return std::hypot(x - c.car.pose().position.x, z - c.car.pose().position.z); }
std::string cut(UiDraw& d, Font f, float size, std::string s, float room) { // whole letters only
    if (d.width(f, size, s) <= room) return s;
    while (!s.empty() && d.width(f, size, s + "…") > room) {
        do s.pop_back();
        while (!s.empty() && (uint8_t(s.back()) & 0xC0) == 0x80);
        if (!s.empty() && uint8_t(s.back()) >= 0xC0) s.pop_back();
    }
    return s + "…";
}
void star(UiDraw& d, float x, float y, float r, Colour c) { // five points around x, y
    Vec2 out[5], in[5];
    for (int i = 0; i < 5; i++) {
        const float a = float(i) * 2 * kPi / 5, b = a + kPi / 5;
        out[i] = {x + std::sin(a) * r, y - std::cos(a) * r}, in[i] = {x + std::sin(b) * r * 0.42f, y - std::cos(b) * r * 0.42f};
    }
    for (int i = 0; i < 5; i++) d.triangle(out[i], in[i], in[(i + 4) % 5], c), d.triangle({x, y}, in[i], in[(i + 4) % 5], c);
}
} // namespace

void UIManager::stars(float x, float y, float size, int have, float a) { // three beside each other, x: middle of the first one
    for (int i = 0; i < 3; i++) star(m_draw, x + float(i) * size * 2.3f, y, size, i < have ? kGold.fade(a) : Colour{1, 1, 1, 0.20f * a});
}

void UIManager::gain(const std::string& what, double xp, double money) {
    if (m_gains.size() > 5) m_gains.erase(m_gains.begin());
    m_gains.push_back({what, xp, money, 0});
}

void UIManager::activityPage(UiContext& c, float x, float y, float w, float bottom) {
    DriverLog& log = *c.log;
    Discoveries& finds = *c.finds;
    const bool busy = c.missions.active() || c.story.playing, career = c.garage.career();
    const DVec3 me = c.car.pose().position;
    auto noWay = [&] { m_menu.note(tr("Έχεις δουλειά τώρα. Το GPS ελευθερώνεται όταν την τελειώσεις.", "You have a job now. The GPS is free when it is done.")); };
    auto navigate = [&](double px, double pz, const std::string& name) {
        if (busy) return message(tr("Τελείωσε πρώτα τη δουλειά σου", "Finish your job first"));
        if (!c.file.covers(px, pz)) return message(tr("Αυτό το μέρος δεν υπάρχει σε αυτή την έκδοση του χάρτη", "This place is not in this edition of the map"));
        goTo(px, pz, name);
    };
    switch (m_page) {
        case Page::Todo: {
            title(tr("Πράγματα να κάνεις", "Things to do"));
            m_menu.area(x, y, w, bottom);
            m_menu.progress(tr("Επίπεδο ", "Level ") + std::to_string(log.level()) + "   ·   " + log.rank(), format("%.0f / %.0f xp", log.xp(), DriverLog::need(log.level())), float(log.xp() / DriverLog::need(log.level())));
            const auto& list = chapters();
            if (log.chapter() < int(list.size())) {
                const Chapter& q = list[size_t(log.chapter())];
                m_menu.heading(tr("ΚΕΦΑΛΑΙΟ ", "CHAPTER ") + std::to_string(log.chapter() + 1) + " / " + std::to_string(list.size()) + ":  " + tr(q.greek, q.english));
                for (const Goal& g : q.goals) m_menu.progress(g.text(), log.done(g) >= g.target ? tr("έγινε", "done") : statText(g.stat, log.done(g)), float(log.done(g) / g.target), log.done(g) >= g.target ? kGreen : kAccent);
                m_menu.note(tr("Δώρο: ", "Reward: ") + (career ? euro(q.money) + "   ·   " : "") + format("%d xp", q.xp) + (q.car && career ? "   ·   " + c.garage.catalogue().get(q.car).title : ""));
            } else {
                m_menu.heading(tr("ΟΛΑ ΤΑ ΚΕΦΑΛΑΙΑ ΕΓΙΝΑΝ", "ALL CHAPTERS ARE DONE"));
            }
            int seen = 0, cars = 0, beaten = 0, own = 0;
            for (size_t i = 0; i < sights().size(); i++) seen += finds.sightSeen(i);
            for (size_t i = 0; i < barnFinds().size(); i++) cars += finds.barnFound(i);
            for (size_t i = 0; i < legends().size(); i++) beaten += log.beaten(int(i));
            for (int i = 0; i < kBusinesses; i++) own += log.owns(i) > 0;
            auto of = [](size_t a, size_t b) { return format("%zu / %zu", a, b); };
            m_menu.heading(tr("ΔΙΑΛΕΞΕ", "CHOOSE"));
            if (!busy && m_menu.button(tr("Ιστορία: Νύχτες Ασφάλτου", "Story: Nights of Asphalt"), of(size_t(c.progressOfStory->next()), storyMissions().size()))) to(Page::Story);
            if (!busy && m_menu.button(tr("Δουλειές, αγώνες, κύπελλα", "Work, races, cups"), " ")) {
                if (c.missions.offers().empty()) send(Event::Look);
                to(Page::Work);
            }
            if (career && m_menu.button(tr("Μεταχειρισμένα αυτοκίνητα", "Used cars"), tr("αγόρασε, επισκεύασε, πούλησε", "buy, repair, sell"))) to(Page::Ads);
            if (m_menu.button(tr("Θρύλοι των δρόμων", "Legends of the streets"), of(size_t(beaten), legends().size()))) to(Page::Legends);
            if (m_menu.button(tr("Αξιοθέατα της Ελλάδας", "Sights of Greece"), of(size_t(seen), sights().size()))) to(Page::Sights);
            if (m_menu.button(tr("Κάμερες, ζώνες ταχύτητας και ντριφτ", "Speed cameras, speed and drift zones"), statText(Stat::FullStars, log.value(Stat::FullStars)) + tr(" με 3 αστέρια", " with 3 stars"))) to(Page::RoadSpots);
            if (m_menu.button(tr("Ξεχασμένα αυτοκίνητα", "Forgotten cars"), of(size_t(cars), barnFinds().size()))) to(Page::Barns);
            if (m_menu.button(tr("Επιχειρήσεις", "Businesses"), career && log.till() >= 1 ? tr("σε περιμένουν ", "waiting ") + euro(std::floor(log.till())) : of(size_t(own), size_t(kBusinesses)))) to(Page::Businesses);
            if (m_menu.button(tr("Προκλήσεις ημέρας και εβδομάδας", "Challenges of the day and the week"), format("%d", log.streak()) + (log.streak() == 1 ? tr(" μέρα στη σειρά", " day in a row") : tr(" μέρες στη σειρά", " days in a row")))) to(Page::Week);
            if (m_menu.button(tr("Επιτεύγματα", "Achievements"), of(size_t(log.achieved()), achievements().size()))) to(Page::Achievements);
            if (m_menu.button(tr("Τα στατιστικά σου", "Your statistics"), " ")) to(Page::Statistics);
            break;
        }
        case Page::Sights: {
            title(tr("Αξιοθέατα της Ελλάδας", "Sights of Greece"));
            m_menu.area(x, y, w, bottom);
            if (busy) noWay();
            else m_menu.note(tr("Διάλεξε ένα και το GPS σε πάει. Για την ανακάλυψη παίρνεις χρήματα και xp, και άλλα τόσα αν το φωτογραφίσεις εκεί με το ", "Choose one and the GPS takes you there. You earn money and xp for finding it, and more for a photo there with ") + InputManager::keyName(c.input.key(Action::Photo, 0)) + ".");
            std::vector<std::pair<double, size_t>> order;
            for (size_t i = 0; i < sights().size(); i++) order.push_back({away(c, sights()[i].x, sights()[i].z), i});
            std::sort(order.begin(), order.end());
            const int focus = m_menu.focus();
            int row = 0;
            for (const auto& [d, i] : order) {
                const Sight& q = sights()[i];
                const bool seen = finds.sightSeen(i);
                if (m_menu.button((seen ? "✓  " : "") + std::string(tr(q.greek, q.english)), (finds.sightPhoto(i) ? tr("φωτογραφία  ·  ", "photo  ·  ") : "") + wayText(float(d)))) navigate(q.x, q.z, tr(q.greek, q.english));
                if (focus == row++ && seen) m_menu.note(tr(q.text, q.textEnglish));
            }
            break;
        }
        case Page::RoadSpots: {
            title(tr("Κάμερες και ζώνες", "Cameras and zones"));
            m_menu.area(x, y, w, bottom);
            if (!finds.ready()) {
                m_menu.note(tr("Ψάχνω τους δρόμους…", "Looking at the roads…"));
                break;
            }
            m_menu.note(tr("Πέρνα από την κάμερα όσο πιο γρήγορα μπορείς. Στις ζώνες ταχύτητας μετράει η μέση ταχύτητα, στις ζώνες ντριφτ οι πόντοι από το πλάι.",
                           "Pass the camera as fast as you can. Speed zones count your average speed, drift zones the points for going sideways."));
            const struct {
                SpotKind kind;
                const char *greek, *english;
            } kinds[] = {{SpotKind::Trap, "ΚΑΜΕΡΕΣ ΤΑΧΥΤΗΤΑΣ", "SPEED CAMERAS"}, {SpotKind::Speed, "ΖΩΝΕΣ ΤΑΧΥΤΗΤΑΣ", "SPEED ZONES"}, {SpotKind::Drift, "ΖΩΝΕΣ ΝΤΡΙΦΤ", "DRIFT ZONES"}};
            for (const auto& k : kinds) {
                m_menu.heading(tr(k.greek, k.english) + format("   ·   %zu", finds.count(k.kind)));
                int n = 0;
                for (const Spot* s : finds.around(k.kind, me, 8)) {
                    const Discoveries::Record r = finds.record(s->id);
                    float goal[3];
                    Discoveries::goals(*s, goal);
                    const std::string unit = k.kind == SpotKind::Drift ? "" : " km/h", name = std::to_string(++n) + ".  " + wayText(float(away(c, s->x, s->z))) + tr(" μακριά", " away");
                    if (m_menu.button(name, starText(r.stars) + "   " + (r.stars < 3 ? tr("επόμενο ", "next ") + format("%.0f", double(goal[r.stars])) + unit : tr("ρεκόρ ", "record ") + format("%.0f", double(r.best)) + unit)))
                        navigate(s->x, s->z, k.kind == SpotKind::Trap ? tr("Κάμερα ταχύτητας", "Speed camera") : (k.kind == SpotKind::Speed ? tr("Ζώνη ταχύτητας", "Speed zone") : tr("Ζώνη ντριφτ", "Drift zone")));
                }
            }
            break;
        }
        case Page::Barns: {
            title(tr("Ξεχασμένα αυτοκίνητα", "Forgotten cars"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(tr("Κάπου δίπλα στον δρόμο, σκονισμένα και με μισάνοιχτο καπό. Όποιο βρεις είναι δικό σου. Το GPS σε πάει μόνο μέχρι το χωριό, μετά ψάχνεις στους δρόμους γύρω.",
                           "Somewhere beside the road, dusty, the hood half open. Whatever you find is yours. The GPS only takes you to the village, then you search the roads around it."));
            for (size_t i = 0; i < barnFinds().size(); i++) {
                const BarnFind& b = barnFinds()[i];
                const bool found = finds.barnFound(i);
                if (m_menu.button((found ? "✓  " : "") + (found ? c.garage.catalogue().get(b.car).title : std::string(tr(b.greek, b.english))), found ? tr(b.greek, b.english) : wayText(float(away(c, b.x, b.z)))) && !found) navigate(b.x, b.z, tr(b.greek, b.english));
                if (!found) m_menu.note(tr(b.text, b.textEnglish));
            }
            break;
        }
        case Page::Legends: {
            title(tr("Θρύλοι των δρόμων", "Legends of the streets"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(tr("Ένας εναντίον ενός, σε κλειστό δρόμο της πόλης τους. Κερδίζεις μόνο αν τερματίσεις πρώτος.", "One against one, on a closed road of their town. You only win when you finish first."));
            for (size_t i = 0; i < legends().size(); i++) {
                const Legend& l = legends()[i];
                const bool beaten = log.beaten(int(i)), locked = log.level() < l.level;
                if (m_menu.button((beaten ? "✓  " : "") + std::string(tr(l.greek, l.english)), locked ? tr("από επίπεδο ", "from level ") + std::to_string(l.level) : (career ? euro(l.money * (beaten ? 0.25 : 1.0)) : wayText(float(away(c, l.x, l.z)))))) {
                    if (locked) message(tr("Χρειάζεσαι επίπεδο ", "You need level ") + std::to_string(l.level));
                    else if (busy) message(tr("Τελείωσε πρώτα τη δουλειά σου", "Finish your job first"));
                    else if (!c.file.covers(l.x, l.z)) message(tr("Αυτή η πόλη δεν υπάρχει σε αυτή την έκδοση του χάρτη", "This town is not in this edition of the map"));
                    else place = int(i), send(Event::Legend);
                }
                m_menu.note(std::string(tr(l.town, l.townEnglish)) + "   ·   " + c.garage.catalogue().get(l.car).title + (l.tuned < 0.85f ? tr(" φτιαγμένο", ", tuned") : "") + "   ·   «" + tr(l.text, l.textEnglish) + "»");
            }
            break;
        }
        case Page::Achievements: {
            title(tr("Επιτεύγματα", "Achievements"));
            m_menu.area(x, y, w, bottom);
            m_menu.scroll(c.input);
            const auto& list = achievements();
            for (int pass = 0; pass < 2; pass++) { // the open ones first, the nearest on top
                std::vector<std::pair<double, size_t>> order;
                for (size_t i = 0; i < list.size(); i++)
                    if (log.has(i) == (pass == 1)) order.push_back({-log.value(list[i].stat) / list[i].target, i});
                std::sort(order.begin(), order.end());
                if (!order.empty()) m_menu.heading(pass ? tr("ΤΑ ΕΧΕΙΣ", "YOURS") : tr("ΑΝΟΙΧΤΑ", "OPEN"));
                for (const auto& [share, i] : order) {
                    const Achievement& a = list[i];
                    const std::string what = std::string(tr(statInfo(a.stat).greek, statInfo(a.stat).english)) + "  " + (pass ? statText(a.stat, a.target) : statText(a.stat, std::min(log.value(a.stat), a.target)) + " / " + statText(a.stat, a.target));
                    if (pass) m_menu.line("✓  " + a.title(), what, kGreen);
                    else m_menu.progress(a.title() + "   ·   " + tr(statInfo(a.stat).greek, statInfo(a.stat).english), statText(a.stat, std::min(log.value(a.stat), a.target)) + " / " + statText(a.stat, a.target) + (career ? "   +" + euro(a.money) : ""), float(std::min(log.value(a.stat) / a.target, 1.0)));
                }
            }
            break;
        }
        case Page::Businesses: {
            title(tr("Επιχειρήσεις", "Businesses"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(career ? tr("Βγάζουν χρήματα όσο οδηγείς. Το ταμείο χωράει τα έσοδα τριών ωρών, μετά πρέπει να το αδειάσεις.", "They earn money while you drive. The till holds the income of three hours, then you must empty it.")
                               : tr("Στην ελεύθερη οδήγηση είναι δωρεάν, αλλά δεν βγάζουν χρήματα.", "In free driving they cost nothing and earn no money."));
            if (career && log.perHour() > 0) {
                m_menu.progress(tr("Ταμείο, την ώρα ", "Till, an hour ") + euro(log.perHour()), euro(std::floor(log.till())) + " / " + euro(log.most()), float(log.till() / std::max(log.most(), 1.0)));
                if (log.till() >= 1 && m_menu.button(tr("Άδειασε το ταμείο", "Empty the till"), "+" + euro(std::floor(log.till())))) {
                    message("+" + euro(log.empty(c.garage)), 3);
                    send(Event::Saved);
                }
            }
            std::array<int, kBusinesses> order;
            for (int i = 0; i < kBusinesses; i++) order[size_t(i)] = i;
            std::stable_sort(order.begin(), order.end(), [](int a, int b) { return businesses()[size_t(a)].price < businesses()[size_t(b)].price; });
            for (const int i : order) {
                const Business& b = businesses()[size_t(i)];
                const int size = log.owns(i);
                const bool locked = log.level() < b.level, full = size >= kBusinessLevels;
                std::string value = full ? tr("όσο μεγάλη γίνεται", "as large as can be") : (locked ? tr("από επίπεδο ", "from level ") + std::to_string(b.level) : (size ? tr("μεγάλωσέ το  ", "make it larger  ") : "") + (career ? euro(log.price(i)) : tr("δωρεάν", "free")));
                if (m_menu.button(std::string(tr(b.greek, b.english)) + (size ? "   " + std::string(size == 1 ? "I" : (size == 2 ? "II" : "III")) : ""), value) && !full) {
                    if (locked) message(tr("Χρειάζεσαι επίπεδο ", "You need level ") + std::to_string(b.level));
                    else if (log.open(i, c.garage)) message(size ? tr("Μεγάλωσε: ", "Larger now: ") + tr(b.greek, b.english) : tr("Δικό σου: ", "It is yours: ") + tr(b.greek, b.english), 4), send(Event::Saved);
                    else message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
                }
                m_menu.note(std::string(tr(b.text, b.textEnglish)) + "   " + (size ? tr("Βγάζει ", "It earns ") + euro(log.perHour(i, size)) + tr(" την ώρα.", " an hour.") + (full ? "" : tr("  Μετά: ", "  Then: ") + euro(log.perHour(i, size + 1)) + ".") : tr("Θα βγάζει ", "It would earn ") + euro(log.perHour(i, 1)) + tr(" την ώρα.", " an hour.")));
            }
            break;
        }
        case Page::Week: {
            title(tr("Προκλήσεις", "Challenges"));
            m_menu.area(x, y, w, bottom);
            m_menu.heading(tr("ΣΗΜΕΡΑ", "TODAY"));
            for (const DailyChallenge& q : c.garage.challenges()) m_menu.progress(q.text(), q.paid ? tr("έγινε", "done") : "+" + (career ? euro(q.reward) + "  " : "") + "200 xp", q.done / std::max(q.goal, 0.01f), q.paid ? kGreen : kAccent);
            m_menu.heading(tr("ΑΥΤΗ ΤΗΝ ΕΒΔΟΜΑΔΑ", "THIS WEEK"));
            for (const WeekGoal& g : log.week())
                m_menu.progress(std::string(tr(statInfo(g.stat).greek, statInfo(g.stat).english)) + "   " + statText(g.stat, log.done(g)) + " / " + statText(g.stat, g.target), g.paid ? tr("έγινε", "done") : "+" + (career ? euro(g.money) + "  " : "") + format("%d xp", g.xp), float(log.done(g) / g.target), g.paid ? kGreen : kAccent);
            m_menu.heading(tr("ΔΩΡΟ ΗΜΕΡΑΣ", "PRESENT OF THE DAY"));
            m_menu.note(tr("Κάθε μέρα που παίζεις παίρνεις δώρο, και κάθε μέρα στη σειρά μεγαλώνει, έως την έβδομη. Είσαι στη μέρα ", "Every day you play brings a present, and it grows with every day in a row, up to the seventh. You are at day ") + std::to_string(log.streak()) + ".");
            break;
        }
        case Page::Statistics: {
            title(tr("Τα στατιστικά σου", "Your statistics"));
            m_menu.area(x, y, w, bottom);
            m_menu.scroll(c.input);
            for (int i = 0; i < kStats; i++) m_menu.line(tr(statInfo(Stat(i)).greek, statInfo(Stat(i)).english), statText(Stat(i), log.value(Stat(i))), log.value(Stat(i)) > 0 ? kWhite : kFaint);
            break;
        }
        default: break;
    }
}

void UIManager::activityHud(UiContext& c, float dt) {
    const float s = m_s;
    const DriverLog& log = *c.log;
    const bool shown = c.settings.view.instruments > 0 || !c.inside, busy = c.missions.active() || c.story.playing, race = c.missions.closedRoad();
    if (c.flash > 0) { // of a speed camera
        const Colour f{1, 1, 1, saturate(c.flash / 0.22f) * 0.55f};
        m_draw.fill(0, 0, m_w, m_h, f, f, f, f);
    }
    float right = m_w - 40 * s, y = 40 * s + (c.settings.view.counter ? 34 * s : 0);
    // Level and what has just been earned
    if (shown && !race) {
        const float need = float(DriverLog::need(log.level())), now = float(log.xp());
        if (m_levelShown != log.level()) m_levelShown = log.level(), m_xpShown = 0;
        m_xpShown = damp(m_xpShown, now / need, 0.2f, dt);
        const float r = 30 * s, cx = right - r, cy = y + r;
        m_draw.shadow(cx - r, cy - r, r * 2, r * 2, Colour{0, 0, 0, 0.5f}, r, 18 * s);
        m_draw.disc(cx, cy, r, kPanel);
        m_draw.ring(cx, cy, r - 2 * s, 5 * s, 0, 2 * kPi, Colour{1, 1, 1, 0.16f});
        if (m_xpShown > 0.005f) m_draw.ring(cx, cy, r - 2 * s, 5 * s, 0, 2 * kPi * saturate(m_xpShown), kAccent);
        m_draw.digits(Font::Head, 30 * s, cx, cy - 10 * s, std::to_string(log.level()), kWhite, Align::Centre);
        m_draw.shadow(cx - r - 24 * s - m_draw.width(Font::Strong, 19 * s, log.rank()), cy - 28 * s, m_draw.width(Font::Strong, 19 * s, log.rank()) + 16 * s, 54 * s, Colour{0, 0, 0, 0.36f}, 14 * s, 18 * s);
        m_draw.text(Font::Strong, 19 * s, cx - r - 16 * s, cy - 20 * s, log.rank(), kWhite, Align::Right);
        m_draw.text(Font::Text, 17 * s, cx - r - 16 * s, cy + 6 * s, c.garage.career() ? euro(std::floor(c.garage.money())) : format("%.0f / %.0f xp", double(now), double(need)), kSoft, Align::Right);
        float gy = y + 2 * r + 12 * s;
        for (Gain& g : m_gains) {
            const float a = saturate((3.6f - g.age) * 2) * saturate(g.age * 6);
            std::string t = g.text + format("   +%.0f xp", g.xp);
            if (g.money > 0) t += "   +" + euro(g.money);
            const float gw = m_draw.width(Font::Strong, 18 * s, t) + 28 * s;
            m_draw.box(right - gw, gy, gw, 32 * s, kPanel.fade(a), 8 * s);
            m_draw.text(Font::Strong, 18 * s, right - 14 * s, gy + 10 * s, t, kGold.fade(a), Align::Right);
            gy += 38 * s * saturate((3.6f - g.age) * 3);
        }
        y = gy + 6 * s;
        // Goals of the chapter
        const auto& list = chapters();
        if (c.settings.view.goals && !busy && !c.navigation.active() && log.chapter() < int(list.size())) {
            const Chapter& q = list[size_t(log.chapter())];
            m_draw.shadow(right - m_draw.width(Font::Strong, 17 * s, tr(q.greek, q.english)) - 10 * s, y - 5 * s, m_draw.width(Font::Strong, 17 * s, tr(q.greek, q.english)) + 18 * s, 24 * s, Colour{0, 0, 0, 0.42f}, 10 * s, 14 * s);
            m_draw.text(Font::Strong, 17 * s, right, y, tr(q.greek, q.english), kGold, Align::Right);
            y += 26 * s;
            for (const Goal& g : q.goals) {
                const bool done = log.done(g) >= g.target - 1e-6;
                const std::string t = done ? g.text() : g.text() + (g.target > 1 ? "   (" + statText(g.stat, log.done(g)) + ")" : "");
                { const float gw = m_draw.width(Font::Text, 18 * s, t) + 36 * s; m_draw.shadow(right - gw, y - 5 * s, gw + 8 * s, 24 * s, Colour{0, 0, 0, 0.42f}, 10 * s, 14 * s); }
                m_draw.text(Font::Text, 18 * s, right - 22 * s, y, t, done ? kGreen : kWhite, Align::Right);
                if (done) m_draw.disc(right - 7 * s, y + 7 * s, 6 * s, kGreen);
                else m_draw.ring(right - 7 * s, y + 7 * s, 6 * s, 2 * s, 0, 2 * kPi, kSoft);
                y += 27 * s;
            }
        }
    }
    for (Gain& g : m_gains) g.age += dt;
    std::erase_if(m_gains, [](const Gain& g) { return g.age > 3.6f; });

    // The stretch that is driven now
    float top = busy ? 156 * s : 40 * s;
    const Discoveries::Run& run = c.finds->run();
    if (run.id && run.spot) {
        const bool drift = run.kind == SpotKind::Drift;
        const Colour k = drift ? kPink : kOrange;
        float goal[3];
        Discoveries::goals(*run.spot, goal);
        int have = 0;
        while (have < 3 && run.score >= goal[have]) have++;
        const float w = 520 * s, x = m_w / 2 - w / 2;
        m_draw.box(x, top, w, 104 * s, kPanel, 12 * s);
        m_draw.box(x, top, 6 * s, 104 * s, k, 3 * s);
        m_draw.text(Font::Head, 32 * s, x + 28 * s, top + 18 * s, drift ? tr("Ζώνη ντριφτ", "Drift zone") : tr("Ζώνη ταχύτητας", "Speed zone"), kWhite);
        m_draw.text(Font::Text, 18 * s, x + 28 * s, top + 56 * s, (have < 3 ? tr("αστέρι στα ", "star at ") + format("%.0f", double(goal[have])) + (drift ? "" : " km/h") : tr("όλα τα αστέρια", "all stars")) + "   ·   " + wayText(std::max(run.length - run.way, 0.0f)), kSoft);
        m_draw.digits(Font::Head, 44 * s, x + w - 26 * s, top + 16 * s, format("%.0f", double(run.score)), kWhite, Align::Right);
        stars(x + w - 82 * s, top + 70 * s, 11 * s, have, 1);
        m_draw.box(x + 28 * s, top + 88 * s, w - 56 * s, 4 * s, Colour{1, 1, 1, 0.15f}, 2 * s);
        m_draw.box(x + 28 * s, top + 88 * s, std::max((w - 56 * s) * saturate(run.way / std::max(run.length, 1.0f)), 4 * s), 4 * s, k, 2 * s);
        top += 116 * s;
    }
    // Police
    const PoliceSystem& police = *c.police;
    if (police.hunts()) {
        const float x = 40 * s, w = 330 * s, h = 112 * s, py = 40 * s, beat = std::fmod(police.time() * 1.6f, 1.0f);
        m_draw.box(x, py, w, h, kPanel, 12 * s);
        m_draw.box(x, py, w / 2, 6 * s, (beat < 0.5f ? kRed : Colour::hex(0x2B59FF)), 3 * s), m_draw.box(x + w / 2, py, w / 2, 6 * s, (beat < 0.5f ? Colour::hex(0x2B59FF) : kRed), 3 * s);
        m_draw.text(Font::Head, 32 * s, x + 24 * s, py + 24 * s, tr("Καταδίωξη", "Pursuit"), kWhite);
        stars(x + w - 92 * s, py + 38 * s, 12 * s, police.heat(), 1);
        const bool caught = police.catching() > 0.01f;
        m_draw.text(Font::Text, 18 * s, x + 24 * s, py + 62 * s, caught ? tr("Σε πιάνουν! Φύγε!", "They have you! Go!") : (police.losing() > 0.01f ? tr("Τους χάνεις…", "You are losing them…") : tr("Απόσταση ", "Distance ") + wayText(police.nearest())), caught ? kRed : kSoft);
        const float v = caught ? police.catching() : police.losing();
        m_draw.box(x + 24 * s, py + 92 * s, w - 48 * s, 6 * s, Colour{1, 1, 1, 0.15f}, 3 * s);
        if (v > 0.01f) m_draw.box(x + 24 * s, py + 92 * s, std::max((w - 48 * s) * v, 6 * s), 6 * s, caught ? kRed : kGreen, 3 * s);
    } else if (police.attention() > 0.35f && shown && !race) {
        const std::string t = tr("Η αστυνομία σε προσέχει", "The police are watching you");
        const float a = saturate((police.attention() - 0.35f) * 5), w = m_draw.width(Font::Text, 18 * s, t) + 40 * s;
        m_draw.box(40 * s, 40 * s, w, 52 * s, kPanel.fade(a), 10 * s);
        m_draw.text(Font::Text, 18 * s, 60 * s, 52 * s, t, kAmber.fade(a));
        m_draw.box(60 * s, 78 * s, (w - 40 * s) * police.attention(), 4 * s, (police.attention() > 0.75f ? kRed : kAmber).fade(a), 2 * s);
    }
    if (c.trial && !c.missions.active()) top = std::max(top, 152 * s);
    const float free = top; // below the panels
    if (m_resultTime <= 0 && !m_toasts.empty()) top += 236 * s;
    // Points for the driving
    const SkillChain& skill = *c.skill;
    if (skill.open() || skill.drift() > 60 || skill.last().age < 1.6f) {
        const float cx = m_w / 2;
        float sy = std::max(top + 14 * s, m_messageTime > 0 ? 236 * s : 0.0f);
        const bool now = skill.open() || skill.drift() > 60;
        if (now) {
            const float sum = skill.points() + skill.drift();
            const std::string a = format("%.0f", double(sum)), b = format("×%.1f", double(skill.factor()));
            const float wa = m_draw.width(Font::Title, 64 * s, a), wb = m_draw.width(Font::Head, 40 * s, b), x = cx - (wa + wb + 16 * s) / 2;
            m_draw.shadow(x - 10 * s, sy, wa + wb + 36 * s, 54 * s, Colour{0, 0, 0, 0.32f}, 26 * s, 40 * s);
            m_draw.text(Font::Title, 64 * s, x, sy, a, kWhite);
            m_draw.text(Font::Head, 40 * s, x + wa + 16 * s, sy + 16 * s, b, kGold);
            sy += 60 * s;
            m_draw.box(cx - 110 * s, sy, 220 * s, 4 * s, Colour{0, 0, 0, 0.4f}, 2 * s);
            m_draw.box(cx - 110 * s, sy, std::max(220 * s * (skill.open() ? skill.rest() : 1), 4 * s), 4 * s, kGold, 2 * s);
            sy += 14 * s;
            if (skill.drift() > 60) m_draw.text(Font::Strong, 22 * s, cx, sy, tr("Ντριφτ ", "Drift ") + format("%.0f", double(skill.drift())), kPink, Align::Centre), sy += 28 * s;
            for (size_t i = skill.lines().size(); i-- > 0;) {
                const SkillChain::Line& l = skill.lines()[i];
                const float f = saturate((2.6f - l.age) * 2);
                if (f <= 0) continue;
                m_draw.text(Font::Strong, 20 * s, cx, sy, l.text + format("  +%.0f", double(l.points)), kWhite.fade(f), Align::Centre);
                sy += 26 * s;
            }
        } else if (skill.last().points >= 60) {
            const float f = saturate((1.6f - skill.last().age) * 2.5f);
            m_draw.text(Font::Title, 60 * s, cx, sy, format("%.0f", double(skill.last().points)), (skill.last().lost ? kRed : kGold).fade(f), Align::Centre);
            m_draw.text(Font::Strong, 21 * s, cx, sy + 56 * s, skill.last().lost ? tr("Χτύπησες, χάθηκαν οι πόντοι", "You hit something, the points are lost") : format("+%.0f xp", double(skill.last().xp)), kWhite.fade(f), Align::Centre);
        }
    }
    // Places in the picture
    if (c.camera && !race) {
        const Camera& q = *c.camera;
        const Vec3 f = normalize(q.forward), r = normalize(cross(f, q.up)), u = cross(r, f);
        const float scale = m_h * 0.5f / std::tan(q.fovY * 0.5f);
        for (const Discoveries::Near& n : c.finds->near()) {
            if (!n.placed || n.spot->kind == SpotKind::Coin || n.spot->kind == SpotKind::Barn) continue;
            const bool zone = n.spot->kind != SpotKind::Trap;
            if (zone && run.id == n.spot->id) continue;
            DVec3 at = n.place;
            if (zone && length(Vec3(n.line.back() - q.position)) < length(Vec3(at - q.position))) at = n.line.back(); // it can be driven from both ends
            const Vec3 d = at + Vec3{0, zone ? 5.6f : 4.4f, 0} - q.position;
            const float z = dot(d, f), way = length(d);
            if (z < 6 || way > 330) continue;
            const float px = m_w / 2 + dot(d, r) * scale / z, py = m_h / 2 - dot(d, u) * scale / z, a = saturate((330 - way) / 80) * saturate((z - 6) / 10);
            if (px < 70 * s || px > m_w - 70 * s || py < 170 * s || py > m_h - 80 * s) continue;
            const Colour k = n.spot->kind == SpotKind::Trap ? kViolet : (n.spot->kind == SpotKind::Speed ? kOrange : kPink);
            const std::string t = n.spot->kind == SpotKind::Trap ? tr("Κάμερα", "Camera") : (n.spot->kind == SpotKind::Speed ? tr("Ταχύτητα", "Speed") : tr("Ντριφτ", "Drift"));
            m_draw.shadow(px - 46 * s, py - 46 * s, 92 * s, 50 * s, Colour{0, 0, 0, 0.42f * a}, 10 * s, 14 * s);
            m_draw.text(Font::Strong, 18 * s, px, py - 44 * s, t, k.fade(a), Align::Centre);
            stars(px - 19 * s, py - 16 * s, 8 * s, c.finds->record(n.spot->id).stars, a);
            m_draw.triangle({px, py + 6 * s}, {px - 8 * s, py - 4 * s}, {px + 8 * s, py - 4 * s}, k.fade(a));
        }
    }
    // Something good has happened
    top = free;
    if (m_resultTime <= 0 && !m_toasts.empty()) {
        const Toast& t = m_toasts.front();
        m_toastTime += dt;
        const float a = saturate(m_toastTime * 4) * saturate((t.seconds - m_toastTime) * 3), rise = (1 - saturate(m_toastTime * 4)) * 24 * s;
        const Colour k = Colour::hex(t.colour);
        const float most = std::min(900 * s, m_w - 700 * s), size = 21 * s;
        const std::string text = t.text;
        const float one = m_draw.width(Font::Text, size, text), w = clamp(std::max({m_draw.width(Font::Head, 46 * s, t.title) + 110 * s, one + 80 * s, 460 * s}), 460 * s, std::max(most, 460 * s));
        std::string low;
        if (t.money > 0) low = "+" + euro(t.money);
        if (t.xp > 0) low += (low.empty() ? "" : "     ") + format("+%.0f xp", t.xp);
        const int lines = text.empty() ? 0 : (one <= w - 79 * s ? 1 : int(std::ceil(one / (w - 80 * s) * 1.06f)));
        const float h = (100 + 30 * float(lines) + (t.showStars ? 44 : 0) + (low.empty() ? 0 : 42)) * s, x = m_w / 2 - w / 2, ty = top + (m_messageTime > 0 && !busy ? 90 : 14) * s - rise; // above the road, not over the car
        m_draw.shadow(x, ty, w, h, Colour{0, 0, 0, 0.35f * a}, 16 * s, 34 * s);
        m_draw.box(x, ty, w, h, Colour::hex(0x0A0E14, 0.88f * a), 16 * s);
        m_draw.box(x, ty, w, 5 * s, k.fade(a), 2.5f * s);
        m_draw.text(Font::Strong, 17 * s, m_w / 2, ty + 24 * s, t.head, k.fade(a), Align::Centre, 1.5f * s);
        m_draw.text(Font::Head, 46 * s, m_w / 2, ty + 50 * s, cut(m_draw, Font::Head, 46 * s, t.title, w - 60 * s), kWhite.fade(a), Align::Centre);
        float ly = ty + 100 * s;
        if (t.showStars) stars(m_w / 2 - 37 * s, ly + 14 * s, 16 * s, std::min(t.stars, int(m_toastTime * 4)), a), ly += 44 * s;
        if (lines == 1) m_draw.text(Font::Text, size, m_w / 2, ly, text, kSoft.fade(a), Align::Centre), ly += 30 * s;
        else if (lines > 1) m_draw.paragraph(Font::Text, size, x + 40 * s, ly, w - 80 * s, text, kSoft.fade(a)), ly += 30 * s * float(lines);
        if (!low.empty()) m_draw.text(Font::Head, 32 * s, m_w / 2, ly + 6 * s, low, kGreen.fade(a), Align::Centre);
        if (m_toastTime >= t.seconds) m_toasts.pop_front(), m_toastTime = 0;
    }
}

} // namespace gcs

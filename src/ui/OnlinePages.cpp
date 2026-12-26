// The pages for playing with other people, and what is seen of it while driving: names, chat, the race
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include <SDL3/SDL.h>

namespace gcs {
using namespace look;

namespace {
std::string pingText(float ms) { return format("%.0f ms", double(ms)); }
Colour of(Vec3 c, float a = 1) { return {c.x, c.y, c.z, a}; }
} // namespace

void UIManager::onlinePage(UiContext& c, float x, float y, float w, float bottom) {
    OnlinePlay& o = c.online;
    OnlineSettings& me = c.settings.online;
    title("Online");
    m_menu.area(x, y, w, bottom);
    if (me.name.empty()) me.name = tr("Οδηγός ", "Driver ") + std::to_string(100 + SDL_rand(900));
    const online::World world{c.progress.hour, c.progress.timeSpeed, uint16_t(c.progress.day), uint8_t(c.progress.weather)};

    if (o.busy()) {
        m_menu.note(tr("Μπαίνω στο δωμάτιο…", "Going into the room…"));
        if (m_menu.button(tr("Άκυρο", "Cancel"), " ")) o.leave();
        return;
    }
    if (!o.on()) {
        if (!o.trouble.empty()) m_menu.note(o.trouble);
        if (m_menu.text(tr("Το όνομά σου", "Your name"), me.name, online::kNameBytes, tr("γράψε ένα όνομα", "write a name"))) me.name = online::clean(me.name, online::kNameBytes), m_changed = true;
        m_menu.heading(tr("ΑΝΟΙΞΕ ΔΩΜΑΤΙΟ", "OPEN A ROOM"));
        if (m_menu.button(tr("Για φίλους από το internet", "For friends from the internet"), tr("με κωδικό", "with a code"))) o.host(me.name, packLook(c.shown), world, true);
        if (m_menu.button(tr("Μόνο σε αυτό το δίκτυο", "Only in this network"), tr("internet café, σπίτι", "internet café, home"))) o.host(me.name, packLook(c.shown), world, false);
        m_menu.heading(tr("ΜΠΕΣ ΣΕ ΔΩΜΑΤΙΟ", "GO INTO A ROOM"));
        if (m_menu.text(tr("Κωδικός φίλου", "Code of a friend"), me.address, 80, "XXXX-XXXX-XXXX") && !me.address.empty()) {
            m_changed = true;
            o.join(online::clean(me.address, 80), me.name, packLook(c.shown));
        } else if (!me.address.empty() && !c.input.typing() && m_menu.button(tr("Σύνδεση", "Connect"), me.address)) {
            o.join(online::clean(me.address, 80), me.name, packLook(c.shown));
        }
        for (const online::Browser::Room& r : o.browser.rooms()) {
            const std::string info = format("%d / %d  ·  ", r.players, r.most) + (r.right ? pingText(r.ping) : tr("άλλη έκδοση", "other version"));
            if (m_menu.button(r.name, info) && r.right) o.join(r.address.text(), me.name, packLook(c.shown));
        }
        if (o.browser.rooms().empty()) m_menu.note(tr("Ψάχνω δωμάτια στο δίκτυό σου… Όποιο ανοίξει, εμφανίζεται εδώ μόνο του.", "Looking for rooms in your network… Any that opens shows up here by itself."));
        m_menu.note(tr("Αν ρωτήσει το τείχος προστασίας των Windows, πάτα «Να επιτρέπεται η πρόσβαση». Όποιος έχει τον κωδικό σου, έχει και τη διεύθυνση IP σου: δώσ' τον μόνο σε φίλους.",
                       "When the Windows firewall asks, choose “Allow access”. Whoever has your code also has your IP address: give it to friends only."));
        return;
    }

    // ---- inside
    const online::Client& q = o.client;
    m_menu.heading(o.hosting() ? tr("ΤΟ ΔΩΜΑΤΙΟ ΣΟΥ", "YOUR ROOM") : tr("ΔΩΜΑΤΙΟ: ", "ROOM: ") + q.room());
    if (o.hosting()) {
        const std::string code = o.code();
        if (!code.empty() && m_menu.button(tr("Κωδικός για φίλους", "Code for friends"), code)) SDL_SetClipboardText(code.c_str()), message(tr("Αντιγράφηκε. Στείλ' τον στους φίλους σου.", "Copied. Send it to your friends."));
        m_menu.note(o.doorText());
    }
    m_menu.heading(tr("ΠΑΙΚΤΕΣ", "PLAYERS") + format("  %zu / %d", q.others().size() + 1, q.most()));
    m_menu.line(q.name() + tr("  (εσύ)", "  (you)"), pingText(q.ping()), kSoft);
    for (const online::Remote& r : q.others()) {
        const OnlinePlay::Tag* t = nullptr;
        for (const OnlinePlay::Tag& k : o.tags)
            if (k.id == r.id) t = &k;
        std::string info = t ? t->car : "…";
        if (t) info += "  ·  " + (t->far < 1000 ? format("%.0f m", double(t->far)) : format("%.0f km", double(t->far / 1000)));
        if (m_menu.button(r.name + (r.owner ? " ★" : ""), info)) m_onlinePlayer = r.name, to(Page::Player);
    }
    if (q.others().empty()) m_menu.note(tr("Είσαι μόνος προς το παρόν. Μπορείς να οδηγείς όσο περιμένεις.", "You are alone for now. You can drive while you wait."));
    m_menu.heading(tr("ΑΓΩΝΑΣ", "RACE"));
    const online::Race& race = q.race();
    if (race.phase == online::Race::None || race.phase == online::Race::Results) {
        if (m_menu.button(tr("Κοντινός αγώνας από εδώ", "Race nearby from here"), "2 - 5 km")) o.race = OnlinePlay::Wish::Near, send(Event::Resume);
        if (c.navigation.route() && m_menu.button(tr("Αγώνας μέχρι τον προορισμό του GPS", "Race to the target of the GPS"), c.navigation.name())) o.race = OnlinePlay::Wish::ToTarget, send(Event::Resume);
        m_menu.note(tr("Όλοι στο δωμάτιο το βλέπουν και μπαίνουν με F3.", "Everybody in the room sees it and joins with F3."));
    } else {
        m_menu.line(race.title, format("%zu ", race.drivers.size()) + tr("οδηγοί", "drivers"), kAmber);
        if (q.inRace() && m_menu.button(tr("Εγκατάλειψε τον αγώνα", "Give up the race"), " ")) o.client.quitRace();
        else if ((q.owner() || int(race.owner) == q.id()) && m_menu.button(tr("Σταμάτα τον αγώνα για όλους", "Stop the race for everybody"), " ")) o.client.endRace();
    }
    m_menu.gap(10);
    if (m_menu.toggle(tr("Μηνύματα (Enter για να γράψεις)", "Messages (Enter to write)"), c.settings.online.chat, tr("Όχι", "Off"), tr("Ναι", "On"))) m_changed = true;
    if (m_menu.button(o.hosting() ? tr("Κλείσε το δωμάτιο", "Close the room") : tr("Φύγε από το δωμάτιο", "Leave the room"), " ")) o.leave();
}

void UIManager::playerPage(UiContext& c, float x, float y, float w, float bottom) {
    OnlinePlay& o = c.online;
    title(m_onlinePlayer);
    m_menu.area(x, y, w, bottom);
    const online::Remote* r = nullptr;
    for (const online::Remote& q : o.client.others())
        if (q.name == m_onlinePlayer) r = &q;
    if (!r) return m_menu.note(tr("Αυτός ο παίκτης έφυγε.", "This player has left."));
    for (const OnlinePlay::Tag& t : o.tags)
        if (t.id == r->id) m_menu.note(t.car);
    const bool racing = o.client.inRace();
    if (!racing && m_menu.button(tr("Πήγαινε δίπλα", "Go there"), tr("αμέσως", "at once"))) o.goTo = r->id;
    if (!racing && !c.missions.active() && m_menu.button(tr("GPS μέχρι εκεί", "GPS to there"), " ")) o.wayTo = r->id;
    bool mute = o.muted.count(r->name) > 0;
    if (m_menu.toggle(tr("Σίγαση μηνυμάτων", "Mute messages"), mute, tr("Όχι", "Off"), tr("Ναι", "On"))) mute ? (void)o.muted.insert(r->name) : (void)o.muted.erase(r->name);
    if (o.client.owner() && m_menu.button(tr("Βγάλε τον παίκτη από το δωμάτιο", "Send the player out of the room"), " ")) o.client.kick(r->id);
}

void UIManager::online(UiContext& c, float dt) {
    (void)dt;
    OnlinePlay& o = c.online;
    const float s = m_s;
    if (o.busy()) {
        m_draw.text(Font::Strong, 20 * s, m_w / 2, 30 * s, tr("Σύνδεση…", "Connecting…"), kSoft, Align::Centre);
        return;
    }
    // ---- names over the cars
    if (c.camera) {
        const Camera& q = *c.camera;
        const Vec3 f = normalize(q.forward), r = normalize(cross(f, q.up)), u = cross(r, f);
        std::vector<const OnlinePlay::Tag*> list; // near ones first; the others move up out of their way
        for (const OnlinePlay::Tag& t : o.tags) list.push_back(&t);
        std::sort(list.begin(), list.end(), [](const auto* a, const auto* b) { return a->far < b->far; });
        std::vector<Vec4> taken;
        for (const OnlinePlay::Tag* tag : list) {
            const OnlinePlay::Tag& t = *tag;
            const Vec3 d = t.place - q.position;
            const float z = dot(d, f);
            if (z < 1.5f || t.far > (t.racing ? 3000 : 1200)) continue;
            const float k = m_h * 0.5f / std::tan(q.fovY * 0.5f) / z, px = m_w / 2 + dot(d, r) * k, py = m_h / 2 - dot(d, u) * k;
            if (px < 0 || px > m_w || py < 0 || py > m_h) continue;
            const float near = 1 - smoothstep(60, 700, t.far), size = lerp(15, 23, near) * s, a = lerp(0.55f, 1, near);
            const std::string far = t.far > 40 ? (t.far < 1000 ? format("  %.0f m", double(t.far)) : format("  %.1f km", double(t.far / 1000))) : "", name = t.name + (t.away ? tr("  (μενού)", "  (menu)") : "");
            const float wide = m_draw.width(Font::Strong, size, name) + m_draw.width(Font::Text, size * 0.82f, far) + 18 * s, left = px - wide / 2, high = size * 1.45f;
            float top = py - size * 1.9f;
            for (int round = 0; round < 12; round++)
                for (const Vec4& k2 : taken)
                    if (left < k2.x + k2.z && left + wide > k2.x && top < k2.y + k2.w && top + high > k2.y) top = k2.y - high - 3 * s;
            taken.push_back({left, top, wide, high});
            m_draw.box(left, top, wide, size * 1.45f, Colour::hex(0x05080D, 0.55f * a), 7 * s);
            m_draw.box(left, top, 3 * s, size * 1.45f, of(t.colour, a), 1.5f * s);
            const float at = m_draw.text(Font::Strong, size, left + 10 * s, top + size * 0.38f, name, kWhite.fade(a));
            if (!far.empty()) m_draw.text(Font::Text, size * 0.82f, left + 10 * s + at, top + size * 0.48f, far, kSoft.fade(a));
        }
    }
    // ---- the room in one line
    const online::Client& q = o.client;
    float right = m_w - 36 * s;
    if (!c.settings.view.analysis) {
        const std::string text = format("%zu ", q.others().size() + 1) + (q.others().empty() ? tr("παίκτης", "player") : tr("παίκτες", "players")) + "  ·  " + pingText(q.ping());
        right -= m_draw.text(Font::Text, 17 * s, right, 26 * s, text, kSoft, Align::Right);
        m_draw.disc(right - 14 * s, 33 * s, 5 * s, q.ping() < 90 ? kGreen : (q.ping() < 200 ? kAmber : kRed));
    }

    // ---- the race
    const online::Race& race = q.race();
    using Race = online::Race;
    const bool mine = q.inRace();
    if (race.phase == Race::Gather && !c.missions.active()) {
        const std::string who = q.nameOf(race.owner), head = (int(race.owner) == q.id() ? tr("Ο αγώνας σου: ", "Your race: ") : who + tr(" ξεκινά αγώνα: ", " starts a race: ")) + race.title + (o.raceWay > 0 ? format("  ·  %.1f km", double(o.raceWay / 1000)) : "");
        const std::string key = InputManager::keyName(c.input.key(Action::Join, 0));
        const std::string task = !o.racePossible ? tr("Αυτοί οι δρόμοι δεν υπάρχουν στον χάρτη σου", "These roads are not in your map") : (mine ? tr("Είσαι μέσα. Ξεκινά σε ", "You are in. It starts in ") : tr("Πάτα ", "Press ") + key + tr(" για συμμετοχή. Ξεκινά σε ", " to join. It starts in "));
        const std::string time = o.racePossible ? format("%.0f", double(std::max(q.untilRace(), 0.0f))) : "";
        const float w = std::max({m_draw.width(Font::Head, 32 * s, head), m_draw.width(Font::Text, 20 * s, task + time), 420 * s}) + 60 * s, x = m_w / 2 - w / 2, y = 60 * s;
        m_draw.box(x, y, w, 104 * s, kPanel, 12 * s);
        m_draw.box(x, y, 6 * s, 104 * s, mine ? kGreen : kAmber, 3 * s);
        m_draw.text(Font::Head, 32 * s, x + 30 * s, y + 22 * s, head, kWhite);
        m_draw.text(Font::Text, 20 * s, x + 30 * s, y + 66 * s, task + time + format("   ·   %zu ", race.drivers.size()) + tr("μέσα", "in"), kSoft);
    }
    if (race.phase >= Race::Countdown && !o.order.empty()) { // who is where
        const float left = 40 * s, row = 40 * s;
        float top = 40 * s;
        const bool over = race.phase == Race::Results;
        std::string head = over ? tr("Αποτελέσματα", "Results") : race.title;
        if (race.phase == Race::Run) head = clockText(std::max(q.untilRace(), 0.0f));
        m_draw.box(left, top, 340 * s, 52 * s, kPanel, 10 * s);
        m_draw.box(left, top, 6 * s, 52 * s, kAccent, 3 * s);
        m_draw.digits(Font::Head, 30 * s, left + 24 * s, top + 16 * s, head, kWhite);
        top += 58 * s;
        int place = 0;
        for (const OnlinePlay::Order& k : o.order) {
            place++;
            m_draw.box(left, top, 340 * s, row - 4 * s, k.own ? kAccent.fade(0.55f) : kPanel, 8 * s);
            m_draw.text(Font::Strong, 18 * s, left + 18 * s, top + 9 * s, std::to_string(place), k.own ? kWhite : kSoft);
            m_draw.text(Font::Text, 19 * s, left + 48 * s, top + 8 * s, k.name, kWhite);
            const std::string info = k.done ? clockText(float(k.time) / 1000) : (k.gap < -5e6f ? tr("εκτός", "out") : (k.own || race.phase != Race::Run || std::fabs(k.gap) > 50000 ? "" : format("%+.0f m", double(k.gap))));
            m_draw.digits(Font::Text, 17 * s, left + 322 * s, top + 10 * s, info, k.done ? kGreen : kSoft, Align::Right);
            top += row;
        }
    }
    if (race.phase == Race::Countdown && mine) {
        const float left = q.untilRace();
        if (left > 3.2f) m_draw.text(Font::Head, 46 * s, m_w / 2, m_h * 0.32f, tr("Ξεκινάμε σε ", "Start in ") + format("%.0f", double(std::ceil(left))), kWhite, Align::Centre);
        else m_draw.digits(Font::Title, 200 * s, m_w / 2, m_h * 0.30f, std::to_string(std::clamp(int(std::ceil(left)), 1, 3)), kWhite, Align::Centre);
    }
    if (race.phase == Race::Run && mine && q.untilRace() < 1.4f) m_draw.text(Font::Title, 170 * s, m_w / 2, m_h * 0.30f, tr("ΠΑΜΕ!", "GO!"), kGreen.fade(saturate((1.4f - q.untilRace()) * 2)), Align::Centre);

    // ---- the chat, above the map
    if (!c.settings.online.chat) return;
    if (m_writing && !c.input.typing()) {
        if (c.input.typedNow == InputManager::Typed::Done) o.client.say(c.input.typed());
        m_writing = false;
    } else if (!m_writing && !c.input.typing() && !c.foot.menu && c.input.pressed(Action::Chat)) {
        c.input.type("", online::kChatBytes);
        m_writing = true;
    }
    float y = m_h - (c.settings.view.map ? 214 + 44 : 44) * s - (c.navigation.active() ? 96 * s : 0) - 22 * s;
    const float x = 40 * s, wide = 520 * s;
    if (m_writing) {
        y -= 44 * s;
        m_draw.box(x, y, wide, 40 * s, Colour::hex(0x0A0E14, 0.88f), 8 * s);
        m_draw.frame(x, y, wide, 40 * s, kAccent, 8 * s, 2 * s);
        m_draw.clip(x + 10 * s, y, wide - 20 * s, 40 * s);
        const std::string& t = c.input.typed();
        const float long_ = m_draw.width(Font::Text, 20 * s, t), shift = std::max(long_ - (wide - 34 * s), 0.0f);
        if (t.empty()) m_draw.text(Font::Text, 19 * s, x + 18 * s, y + 12 * s, tr("Γράψε και πάτα Enter", "Write and press Enter"), kFaint);
        m_draw.text(Font::Text, 20 * s, x + 14 * s - shift, y + 11 * s, t, kWhite);
        m_draw.box(x + 15 * s - shift + long_, y + 9 * s, 2 * s, 22 * s, kAccent);
        m_draw.noClip();
        y -= 6 * s;
    }
    int shown = 0;
    for (size_t i = o.chat.size(); i-- > 0 && shown < 7; shown++) {
        const OnlinePlay::ChatLine& l = o.chat[i];
        const float a = m_writing ? 1 : saturate((10 - l.age) * 1.5f);
        if (a <= 0) break;
        // Long lines are broken
        std::vector<std::string> rows{""};
        const std::string head = l.room ? "" : l.name + ": ";
        float used = m_draw.width(Font::Strong, 18 * s, head);
        std::string word;
        for (char k : l.text + " ") {
            if (k != ' ') {
                word += k;
                continue;
            }
            const float ww = m_draw.width(Font::Text, 18 * s, word + " ");
            if (used + ww > wide - 24 * s && !rows.back().empty()) rows.push_back(""), used = 0;
            rows.back() += word + " ", used += ww, word.clear();
        }
        y -= (float(rows.size()) * 25 + 7) * s;
        m_draw.box(x, y, wide, (float(rows.size()) * 25 + 5) * s, Colour::hex(0x0A0E14, 0.55f * a), 6 * s);
        m_draw.clip(x, y, wide, float(rows.size()) * 25 * s + 6 * s);
        Colour own = kAccent;
        for (const OnlinePlay::Tag& t : o.tags)
            if (t.name == l.name) own = of(t.colour);
        float at = x + 12 * s;
        if (!l.room) at += m_draw.text(Font::Strong, 18 * s, at, y + 8 * s, head, own.fade(a));
        for (size_t k = 0; k < rows.size(); k++) m_draw.text(Font::Text, 18 * s, k ? x + 12 * s : at, y + (8 + 25 * float(k)) * s, rows[k], (l.room ? kSoft : kWhite).fade(a));
        m_draw.noClip();
    }
}

} // namespace gcs

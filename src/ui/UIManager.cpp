#include "ui/UIManager.h"
#include "core/Files.h"
#include "core/Log.h"
#include "ui/Language.h"
#include "vehicle/CarRenderer.h"
#include <cstring>

namespace gcs {
using namespace look;

std::vector<StartPlace>& startPlaces() {
    static std::vector<StartPlace> list = {
        {"Ανάβυσσος – Σούνιο", "Anavyssos – Sounio", "Ο παραλιακός δρόμος Αθηνών – Σουνίου, με στροφές πάνω από τη θάλασσα", "The coast road from Athens to Sounio, bends above the sea", -7990, 75042, 140},
        {"Αθήνα – κέντρο", "Athens – centre", "Οδός Ακαδημίας, στο κέντρο της πόλης", "Akadimias Street in the middle of the city", -23643, 45725, 330},
        {"Αθήνα – Σύνταγμα", "Athens – Syntagma", "Λεωφόρος Αμαλίας, μπροστά στη Βουλή", "Amalias Avenue before the Parliament", -23211, 46867, 9},
        {"Αθήνα – Στύλοι του Ολυμπίου Διός", "Athens – Temple of Zeus", "Λεωφόρος Αμαλίας, κάτω από την Ακρόπολη", "Amalias Avenue below the Acropolis", -23454, 47389, 35},
        {"Αθήνα – ΟΑΚΑ", "Athens – Olympic stadium", "Μπροστά στο Ολυμπιακό Στάδιο του Μαρουσιού", "Before the Olympic stadium of Marousi", -18678, 40368, 272},
        {"Αθήνα – Λεωφόρος Συγγρού", "Athens – Syngrou Avenue", "Η μεγάλη λεωφόρος από το κέντρο προς τη θάλασσα", "The great avenue from the centre to the sea", -24186, 48271, 215},
        {"Πειραιάς", "Piraeus", "Στους δρόμους του μεγαλύτερου λιμανιού", "The streets of the largest port", -31011, 50433, 200},
        {"Πειραιάς – Πασαλιμάνι", "Piraeus – Zea marina", "Ακτή Μουτσοπούλου, πάνω από τα σκάφη", "Akti Moutsopoulou above the boats", -30691, 51042, 180},
        {"Ναός του Ποσειδώνα", "Temple of Poseidon", "Το ακρωτήριο Σούνιο, στο νότιο άκρο της Αττικής", "Cape Sounio, the southern end of Attica", 1673, 81976, 200},
        {"Θεσσαλονίκη", "Thessaloniki", "Λεωφόρος Νίκης, δίπλα στον Θερμαϊκό", "Nikis Avenue beside the Thermaic Gulf", -89801, -248597, 130},
        {"Πάτρα", "Patras", "Όθωνος και Αμαλίας, μπροστά στο λιμάνι", "Othonos and Amalias Street in front of the port", -198042, 13763, 220},
        {"Γέφυρα Ρίου – Αντιρρίου", "Rio – Antirrio bridge", "Η γέφυρα Χαρίλαος Τρικούπης πάνω από τον Κορινθιακό", "The Charilaos Trikoupis bridge over the Gulf of Corinth", -193500, 8141, 307},
        {"Λάρισα", "Larissa", "Στο κέντρο της πόλης", "In the middle of the city", -135991, -138790, 0},
        {"Βόλος", "Volos", "Οδός Δημητριάδος, κάτω από το Πήλιο", "Dimitriados Street below Mount Pelion", -91266, -107696, 60},
        {"Ιωάννινα", "Ioannina", "Ακτή Μιαούλη, δίπλα στη λίμνη Παμβώτιδα", "Akti Miaouli beside Lake Pamvotida", -269350, -145180, 345},
        {"Καλαμάτα", "Kalamata", "Οδός Ναυαρίνου, στην παραλία", "Navarinou Street at the beach", -167919, 150699, 90},
        {"Μύκονος", "Mykonos", "Ο δρόμος πάνω από τη Χώρα", "The road above the town", 117689, 103525, 140},
        {"Μύκονος – Παλιό λιμάνι", "Mykonos – old port", "Ο παραλιακός της Χώρας με τις ταβέρνες", "The waterfront of the town with its tavernas", 117450, 104682, 270},
        {"Μύκονος – Ανεμόμυλοι", "Mykonos – windmills", "Μπροστά στους έξι Κάτω Μύλους", "Before the six mills of Kato Myli", 117373, 105024, 313},
        {"Σαντορίνη", "Santorini", "Φηρά, πάνω από την καλντέρα", "Fira, above the caldera", 128455, 217990, 310},
        {"Ηράκλειο", "Heraklion", "Στους δρόμους της πρωτεύουσας της Κρήτης", "The streets of the capital of Crete", 102110, 338512, 90},
        {"Χανιά", "Chania", "Κοντά στην παλιά πόλη", "Near the old town", 1567, 319986, 270},
        {"Ρόδος", "Rhodes", "Ακτή Κανάρη, δίπλα στη θάλασσα", "Akti Kanari beside the sea", 377890, 207876, 45},
        {"Κέρκυρα", "Corfu", "Λεωφόρος Δημοκρατίας, στον κόλπο της Γαρίτσας", "Dimokratias Avenue at the bay of Garitsa", -349935, -143455, 0},
        {"Καβάλα", "Kavala", "Στην πόλη με το υδραγωγείο", "The town with the aqueduct", 34040, -281756, 270},
        {"Ναύπλιο", "Nafplio", "Κάτω από το Παλαμήδι", "Below the Palamidi fortress", -105369, 91676, 270},
        {"Μετέωρα", "Meteora", "Ο δρόμος ανάμεσα στους βράχους και τα μοναστήρια", "The road between the rocks and the monasteries", -202661, -149827, 270},
        {"Εγνατία Οδός – Μέτσοβο", "Egnatia motorway – Metsovo", "Ο αυτοκινητόδρομος μέσα στην Πίνδο, με σήραγγες και γέφυρες", "The motorway through the Pindus mountains, tunnels and bridges", -248016, -155512, 290},
        {"Αράχοβα – Δελφοί", "Arachova – Delphi", "Ορεινός δρόμος στον Παρνασσό", "Mountain road on Parnassus", -124456, -10353, 270},
        {"Πόρος", "Poros", "Ο παραλιακός δρόμος του νησιού", "The seafront road of the island", -48353, 99569, 45},
        {"Μονεμβασιά", "Monemvasia", "Απέναντι από τον βράχο", "Opposite the rock", -85449, 189386, 90},
    };
    return list;
}

namespace {
std::string percent(float v) { return format("%.0f %%", double(v * 100)); }
std::string hourText(float v) {
    int m = int(v * 60 + 0.5f) % 1440;
    return format("%d:%02d", m / 60, m % 60);
}
std::vector<std::string> weatherNames() {
    return {tr("Ηλιοφάνεια", "Clear"),   tr("Λίγα σύννεφα", "Few clouds"), tr("Συννεφιά", "Cloudy"), tr("Βαριά συννεφιά", "Overcast"),
            tr("Ψιλόβροχο", "Drizzle"), tr("Βροχή", "Rain"),              tr("Καταιγίδα", "Storm"), tr("Ομίχλη", "Fog")};
}
const char* const kProgrammes[3] = {"COMFORT", "SPORT", "SPORT PLUS"};

std::string actionName(Action a) {
    static const char* const names[][2] = {
        {"Γκάζι", "Accelerate"}, {"Φρένο / όπισθεν", "Brake / reverse"}, {"Στροφή αριστερά", "Steer left"}, {"Στροφή δεξιά", "Steer right"}, {"Χειρόφρενο", "Hand brake"},
        {"Ανέβασμα ταχύτητας", "Shift up"}, {"Κατέβασμα ταχύτητας", "Shift down"}, {"Αλλαγή κάμερας", "Change camera"}, {"Κοίτα αριστερά", "Look left"}, {"Κοίτα δεξιά", "Look right"},
        {"Κοίτα πίσω", "Look back"}, {"Φώτα", "Lights"}, {"Μεγάλα φώτα", "High beam"}, {"Φλας αριστερά", "Indicator left"}, {"Φλας δεξιά", "Indicator right"},
        {"Αλάρμ", "Hazard lights"}, {"Κόρνα", "Horn"}, {"Υαλοκαθαριστήρες", "Wipers"}, {"Μηχανή εμπρός / σβηστή", "Engine start / stop"}, {"Αυτόματο / χειροκίνητο", "Automatic / manual"},
        {"Πρόγραμμα οδήγησης", "Driving programme"}, {"Ευστάθεια DSC", "Stability control DSC"}, {"Κιβώτιο P", "Selector P"}, {"Κιβώτιο R", "Selector R"}, {"Κιβώτιο N", "Selector N"}, {"Κιβώτιο D", "Selector D"},
        {"Επιστροφή στον δρόμο", "Back to the road"}, {"Οθόνη αυτοκινήτου", "Screen in the car"}, {"Μουσική στο αυτοκίνητο", "Music in the car"}, {"Χάρτης", "Map"}, {"Ανάλυση φυσικής", "Physics analysis"}, {"Μήνυμα (online)", "Message (online)"}, {"Συμμετοχή σε αγώνα (online)", "Join a race (online)"}, {"Φωτογραφία", "Photo"}, {"Χρήση, γέμισμα στο πρατήριο", "Use, fill up at the station"}, {"Επιλογές, έξοδος από το αυτοκίνητο", "Options, get out of the car"}, {"Τρέξιμο", "Run"}, {"Μενού", "Menu"}};
    static_assert(std::size(names) == size_t(kActions));
    return names[int(a)][Language::now];
}
} // namespace

void UIManager::init(Device& device, GraphicsPipeline& pipelines) {
    m_device = &device;
    m_draw.init(device, pipelines);
}

void UIManager::open(Page p) {
    m_path.clear();
    m_page = m_next = p;
    m_open = 0;
    m_fresh = true;
}

void UIManager::message(const std::string& text, float seconds) {
    m_message = text;
    m_messageTime = seconds;
}

void UIManager::logo(float x, float y, float size) {
    float w = m_draw.text(Font::Title, size, x, y, "GREECE", kWhite, Align::Left, size * 0.01f);
    m_draw.text(Font::Title, size, x + w + size * 0.24f, y, "CAR SIMULATOR", kAccent, Align::Left, size * 0.01f);
}

void UIManager::loading(Texture& target, float width, float height, float progress, const std::string& text) {
    m_draw.begin(width, height);
    float s = std::min(height / 1080, width / 1600);
    Colour top = Colour::hex(0x0B1420), low = Colour::hex(0x05080D);
    m_draw.fill(0, 0, width, height, top, top, low, low);
    if (m_travelling) { // a long way in the dark
        const float w = width - 220 * s, y = height * 0.52f, k = lerp(m_travel.from, m_travel.now, smoothstep(0, 1, progress)) / std::max(m_travel.all, 1.0f);
        m_draw.text(Font::Head, 64 * s, 110 * s, height * 0.36f, tr("Στον δρόμο για ", "On the way to ") + m_travel.to, kWhite);
        m_draw.box(110 * s, y, w, 6 * s, Colour{1, 1, 1, 0.14f}, 3 * s);
        m_draw.box(110 * s, y, std::max(w * k, 6 * s), 6 * s, kAccent, 3 * s);
        m_draw.disc(110 * s + w * k, y + 3 * s, 12 * s, kWhite);
        m_draw.text(Font::Strong, 26 * s, 110 * s, y + 34 * s, format("%.0f / %.0f km", double(k * m_travel.all / 1000), double(m_travel.all / 1000)), kSoft);
        m_draw.end(target);
        return;
    }
    logo(110 * s, height * 0.40f, 104 * s);
    m_draw.text(Font::Text, 26 * s, 114 * s, height * 0.40f + 108 * s, tr("Οι αληθινοί δρόμοι της Ελλάδας σε πραγματικό μέγεθος", "The real roads of Greece in real size"), kSoft);
    float w = width - 220 * s, y = height - 130 * s;
    m_draw.box(110 * s, y, w, 6 * s, Colour{1, 1, 1, 0.13f}, 3 * s);
    m_draw.box(110 * s, y, std::max(w * saturate(progress), 6 * s), 6 * s, kAccent, 3 * s);
    m_draw.text(Font::Text, 22 * s, 110 * s, y + 24 * s, text, kSoft);
    m_draw.digits(Font::Strong, 22 * s, 110 * s + w, y + 24 * s, format("%.0f %%", double(saturate(progress) * 100)), kWhite, Align::Right);
    m_draw.end(target);
}

void UIManager::journey(const std::string& to, float from, float now, float all, float progress) {
    m_travel = {to, from, now, all};
    m_travelling = progress < 1;
}

void UIManager::title(const std::string& text) {
    float s = m_s;
    m_draw.text(Font::Head, 66 * s, 100 * s, 96 * s, text, kWhite, Align::Left, 0.8f * s);
    m_draw.box(100 * s, 164 * s, 56 * s, 4 * s, kAccent, 2 * s);
}

void UIManager::footer(UiContext& c) {
    float s = m_s, y = m_h - 62 * s;
    bool pad = c.input.device() == InputDevice::Gamepad;
    float x = 100 * s;
    auto hint = [&](const std::string& key, const std::string& what) {
        float w = std::max(m_draw.width(Font::Strong, 17 * s, key) + 18 * s, 30 * s);
        m_draw.frame(x, y - 7 * s, w, 30 * s, kFaint, 6 * s, 1.5f * s);
        m_draw.text(Font::Strong, 17 * s, x + w * 0.5f, y + 2 * s, key, kSoft, Align::Centre);
        x += w + 10 * s;
        x += m_draw.text(Font::Text, 19 * s, x, y + 1 * s, what, kSoft) + 28 * s;
    };
    hint(pad ? "A" : "Enter", tr("Επιλογή", "Select"));
    hint(pad ? "B" : "Esc", m_page == Page::Main || m_page == Page::Mode ? tr("Έξοδος", "Quit") : (m_page == Page::Pause ? tr("Συνέχεια", "Continue") : tr("Πίσω", "Back")));
    hint(pad ? "D-pad" : "↑ ↓ ← →", tr("Μετακίνηση", "Move"));
    if (m_page == Page::Main) hint(pad ? "LB / RB" : "Q / E", tr("Καρτέλα", "Tab"));
    if (m_page == Page::Map) hint(pad ? "LT / RT" : tr("Ροδάκι, + −", "Wheel, + −"), tr("Μεγέθυνση", "Zoom"));
}

void UIManager::pausePage(UiContext& c) {
    float s = m_s;
    title(tr("Παύση", "Paused"));
    m_menu.area(100 * s, 210 * s, 620 * s, m_h - 100 * s);
    const bool story = c.story.playing, busy = c.missions.active() || story || c.trial, career = c.garage.career();
    if (m_menu.large(tr("Συνέχεια", "Continue"))) send(Event::Resume);
    if (story && m_menu.large(tr("Αποστολή από την αρχή", "Mission from the start"))) send(Event::StoryAgain);
    if (story && m_menu.large(tr("Παράτησε την αποστολή", "Give up the mission"))) send(Event::StoryLeave);
    if (c.trial && m_menu.large(tr("Τέλος του test drive", "End the test drive"))) send(Event::TryEnd);
    if (c.missions.active() && !story && m_menu.large(tr("Ακύρωση δουλειάς", "Cancel the job"))) send(Event::CancelJob);
    if (m_menu.large(tr("Επιστροφή στον δρόμο", "Back to the road"))) send(Event::Reset);
    if (m_menu.large(tr("Χάρτης", "Map"))) to(Page::Map);
    if (!busy && m_menu.large(tr("Ιστορία", "Story"))) to(Page::Story);
    if (!story && m_menu.large(tr("Πράγματα να κάνεις", "Things to do"))) to(Page::Todo);
    if (!busy) { // a job is finished with the car it was begun with
        if (m_menu.large(tr("Δουλειές και αγώνες", "Work and races"))) {
            if (c.missions.offers().empty()) send(Event::Look);
            to(Page::Work);
        }
        if (m_menu.large(tr("Πλοήγηση GPS", "GPS navigation"))) to(Page::Navigation);
    }
    if (career && m_menu.large(tr("Οικονομικά", "Money"))) to(Page::Money);
    if (m_menu.large(tr("Ώρα και καιρός", "Time and weather"))) to(Page::World);
    if (m_menu.large(tr("Ρυθμίσεις", "Settings"))) to(Page::Settings);
    if (m_menu.large(tr("Κεντρικό μενού", "Main menu"))) send(Event::MainMenu);
    if (m_menu.large(tr("Έξοδος", "Quit"))) to(Page::Quit);
}

void UIManager::page(UiContext& c, float dt) {
    float s = m_s;
    Settings& t = c.settings;
    const std::string off = tr("Όχι", "Off"), on = tr("Ναι", "On");
    const float x = 80 * s, y = 200 * s, w = 780 * s, bottom = m_h - 100 * s;
    const Settings before = t;
    look = CarLook();
    switch (m_page) {
        case Page::Main: mainPage(c, dt); break;
        case Page::Pause: pausePage(c); break;
        case Page::Map: mapPage(c, dt); break;
        case Page::Tune: tunePage(c, dt); break;
        case Page::Places: {
            title(tr("Επιλογή δρόμου", "Choose a road"));
            m_menu.area(x, y, w, bottom);
            const auto& list = startPlaces();
            for (size_t i = 0; i < list.size(); i++) {
                if (m_menu.button(Language::now ? list[i].english : list[i].greek)) {
                    place = int(i);
                    send(Event::Place);
                }
                m_menu.note(Language::now ? list[i].textEnglish : list[i].text);
            }
            break;
        }
        case Page::World: {
            title(tr("Ώρα και καιρός", "Time and weather"));
            m_menu.area(x, y, w, bottom);
            Progress& p = c.progress;
            m_menu.slider(tr("Ώρα", "Time"), p.hour, 0, 23.75f, 0.25f, hourText);
            static const float speeds[5] = {0, 1, 10, 30, 60};
            int k = 1;
            for (int i = 0; i < 5; i++)
                if (std::fabs(p.timeSpeed - speeds[i]) < 0.5f) k = i;
            if (m_menu.choice(tr("Πόσο γρήγορα περνάει η ώρα", "Speed of time"), k, {tr("Σταματημένη", "Stopped"), tr("Όπως στ' αλήθεια", "Real time"), "× 10", "× 30", "× 60"})) p.timeSpeed = speeds[k];
            static const int middle[12] = {15, 46, 74, 105, 135, 166, 196, 227, 258, 288, 319, 349};
            int month = 0;
            for (int i = 0; i < 12; i++)
                if (std::abs(middle[i] - p.day) < std::abs(middle[month] - p.day)) month = i;
            if (m_menu.choice(tr("Μήνας", "Month"), month,
                              {tr("Ιανουάριος", "January"), tr("Φεβρουάριος", "February"), tr("Μάρτιος", "March"), tr("Απρίλιος", "April"), tr("Μάιος", "May"), tr("Ιούνιος", "June"), tr("Ιούλιος", "July"),
                               tr("Αύγουστος", "August"), tr("Σεπτέμβριος", "September"), tr("Οκτώβριος", "October"), tr("Νοέμβριος", "November"), tr("Δεκέμβριος", "December")}))
                p.day = middle[month];
            if (m_menu.choice(tr("Καιρός", "Weather"), p.weather, weatherNames())) send(Event::Weather);
            break;
        }
        case Page::Settings: {
            title(tr("Ρυθμίσεις", "Settings"));
            m_menu.area(x, y, w, bottom);
            if (m_menu.button(tr("Γραφικά", "Graphics"))) to(Page::Graphics);
            if (m_menu.button(tr("Κάμερα και ενδείξεις", "Camera and displays"))) to(Page::View);
            if (m_menu.button(tr("Ήχος", "Sound"))) to(Page::Sound);
            if (m_menu.button(tr("Οδήγηση", "Driving"))) to(Page::Driving);
            if (m_menu.button(tr("Χειρισμός", "Controls"))) to(Page::Controls);
            m_menu.choice("Γλώσσα / Language", t.language, {"Ελληνικά", "English"});
            Language::now = t.language;
            if (m_page == Page::Settings && !c.missions.active()) {
                if (m_menu.button(tr("Τρόπος παιχνιδιού", "Way to play"), c.garage.career() ? tr("Καριέρα", "Career") : tr("Ελεύθερη οδήγηση", "Free driving"))) to(Page::Mode);
                if (c.garage.career() && m_menu.button(tr("Νέα καριέρα από την αρχή", "New career from the start"))) to(Page::NewCareer);
            }
            if (m_menu.button(tr("Συντελεστές και άδειες", "Credits and licences"))) to(Page::Credits);
            break;
        }
        case Page::Graphics: {
            title(tr("Γραφικά", "Graphics"));
            m_menu.area(x, y, w, bottom);
            const std::vector<std::string> four = {tr("Χαμηλά", "Low"), tr("Μεσαία", "Medium"), tr("Υψηλά", "High"), tr("Πολύ υψηλά", "Very high")};
            if (m_menu.toggle(tr("Πλήρης οθόνη", "Full screen"), t.screen.fullscreen, off, on)) send(Event::Screen);
            m_menu.toggle(tr("Κάθετος συγχρονισμός", "Vertical sync"), t.screen.vsync, off, on);
            if (c.device.hdrScreen() || c.device.hdr()) { // only where it does something
                if (m_menu.toggle(tr("Οθόνη HDR10", "HDR10 screen"), t.screen.hdr, off, on)) send(Event::Screen);
            } else m_menu.note(tr("Οθόνη HDR10: δεν βρέθηκε, ή το HDR είναι κλειστό στα Windows", "HDR10 screen: none found, or HDR is off in Windows"));
            static const int limits[6] = {0, 30, 60, 90, 120, 144};
            int k = 0;
            for (int i = 0; i < 6; i++)
                if (limits[i] == t.screen.limit) k = i;
            if (m_menu.choice(tr("Όριο εικόνων / δευτερόλεπτο", "Frame limit"), k, {tr("Κανένα", "None"), "30", "60", "90", "120", "144"})) t.screen.limit = limits[k];
            GraphicsSettings& g = t.graphics;
            const GraphicsSettings old = g;
            int look = t.screen.preset == 5 ? 4 : (t.screen.preset == 4 ? 5 : t.screen.preset); // 4 stands for the player's own choice in the saved settings
            const bool chosen = m_menu.choice(tr("Ποιότητα", "Quality"), look, {four[0], four[1], four[2], four[3], tr("4K μέγιστα", "4K maximum"), tr("Δική μου", "My own")});
            t.screen.preset = look == 4 ? 5 : (look == 5 ? 4 : look);
            if (chosen && t.screen.preset != 4) {
                float blur = g.motionBlur, bloom = g.bloom, sharp = g.sharpness, bright = g.brightness; // taste, not speed
                g = graphicsPreset(t.screen.preset);
                g.motionBlur = blur, g.bloom = bloom, g.sharpness = sharp, g.brightness = bright;
                send(Event::Graphics);
            }
            m_menu.heading(tr("ΛΕΠΤΟΜΕΡΕΙΕΣ", "DETAILS"));
            uint32_t dw = c.device.width(), dh = c.device.height();
            bool own = false;
            own |= m_menu.slider(tr("Ανάλυση εικόνας", "Render resolution"), g.renderScale, 0.5f, 2, 0.05f, [&](float v) {
                v = std::min(v, std::max(1.0f, 3840.0f / float(std::max(dw, 1u)))); // see Renderer::createTargets
                return format("%d × %d", int(float(dw) * v + 0.5f), int(float(dh) * v + 0.5f));
            });
            own |= m_menu.choice(tr("Σκιές", "Shadows"), g.shadows, four);
            own |= m_menu.choice(tr("Αντανακλάσεις", "Reflections"), g.reflections, {tr("Απλές", "Simple"), tr("Μεσαίες", "Medium"), tr("Υψηλές", "High"), tr("Πολύ υψηλές", "Very high")});
            own |= m_menu.choice(tr("Σκίαση γωνιών (AO)", "Ambient occlusion"), g.ambientOcclusion, {off, four[1], four[2], four[3]});
            own |= m_menu.choice(tr("Φως που αναπηδά", "Bounced light"), g.bounce, {off, four[1], four[2]});
            own |= m_menu.choice(tr("Σύννεφα", "Clouds"), g.clouds, four);
            own |= m_menu.slider(tr("Απόσταση θέασης", "View distance"), g.viewDistance, 0.4f, 2, 0.1f, percent);
            own |= m_menu.slider(tr("Δέντρα και χορτάρι", "Trees and grass"), g.vegetation, 0.3f, 2, 0.1f, percent);
            if (own) t.screen.preset = 4;
            m_menu.heading(tr("ΕΙΚΟΝΑ", "PICTURE"));
            m_menu.slider(tr("Θόλωμα κίνησης", "Motion blur"), g.motionBlur, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Οξύτητα", "Sharpness"), g.sharpness, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Φωτεινότητα", "Brightness"), g.brightness, 0.5f, 1.8f, 0.05f, percent);
            if (own || g.motionBlur != old.motionBlur || g.sharpness != old.sharpness || g.brightness != old.brightness) send(Event::Graphics);
            m_menu.note(c.device.adapterName() + format("  ·  %.1f GB  ·  %u × %u", double(c.device.videoMemory()) / 1e9, dw, dh));
            break;
        }
        case Page::View: {
            title(tr("Κάμερα και ενδείξεις", "Camera and displays"));
            m_menu.area(x, y, w, bottom);
            ViewSettings& v = t.view;
            m_menu.choice(tr("Όργανα στην εικόνα", "Instruments on the picture"), v.instruments, {tr("Ποτέ", "Never"), tr("Έξω από το αυτοκίνητο", "Outside the car"), tr("Πάντα", "Always")});
            m_menu.toggle(tr("Χάρτης στη γωνία", "Map in the corner"), v.map, off, on);
            m_menu.toggle(tr("Στόχοι του κεφαλαίου", "Goals of the chapter"), v.goals, off, on);
            m_menu.toggle(tr("Εικόνες ανά δευτερόλεπτο", "Frames per second"), v.counter, off, on);
            m_menu.toggle(tr("Ανάλυση φυσικής", "Physics analysis"), v.analysis, off, on);
            int miles = v.miles;
            if (m_menu.choice(tr("Μονάδες", "Units"), miles, {"km/h", "mph"})) v.miles = miles == 1;
            m_menu.heading(tr("ΜΕΣΑ ΣΤΟ ΑΥΤΟΚΙΝΗΤΟ", "INSIDE THE CAR"));
            m_menu.slider(tr("Οπτικό πεδίο", "Field of view"), v.fov, 40, 90, 1, [](float q) { return format("%.0f°", double(q)); });
            m_menu.slider(tr("Κίνηση κεφαλιού", "Head movement"), v.headMovement, 0, 1.5f, 0.1f, percent);
            break;
        }
        case Page::Sound: {
            title(tr("Ήχος", "Sound"));
            m_menu.area(x, y, w, bottom);
            m_menu.slider(tr("Συνολική ένταση", "Master volume"), t.sound.master, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Κινητήρας", "Engine"), t.sound.engine, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Λάστιχα, αέρας, αυτοκίνητο", "Tyres, wind, car"), t.sound.car, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Περιβάλλον", "Surroundings"), t.sound.world, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Μουσική στο αυτοκίνητο", "Music in the car"), t.sound.music, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Φωνές ανθρώπων", "Voices of people"), t.sound.voice, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Μενού", "Menu"), t.sound.menu, 0, 1, 0.05f, percent);
            break;
        }
        case Page::Online: onlinePage(c, x, y, w, bottom); break;
        case Page::Player: playerPage(c, x, y, w, bottom); break;
        case Page::Driving: {
            title(tr("Οδήγηση", "Driving"));
            m_menu.area(x, y, w, bottom);
            DrivingSettings& d = t.driving;
            int box = d.automatic ? 0 : 1, dsc = 2 - int(d.stability);
            if (m_menu.choice(tr("Κιβώτιο", "Gearbox"), box, {tr("Αυτόματο", "Automatic"), tr("Χειροκίνητο", "Manual")})) d.automatic = box == 0;
            m_menu.choice(tr("Πρόγραμμα", "Programme"), d.programme, {kProgrammes[0], kProgrammes[1], kProgrammes[2]});
            if (m_menu.choice(tr("Ευστάθεια (DSC)", "Stability (DSC)"), dsc, {tr("Ανοιχτό", "On"), "M Dynamic", tr("Κλειστό", "Off")})) d.stability = Stability(2 - dsc);
            m_menu.toggle("ABS", d.abs, off, on);
            m_menu.toggle(tr("Βοήθεια στο τιμόνι", "Steering help"), d.steeringHelp, off, on);
            m_menu.slider(tr("Κίνηση στους δρόμους", "Traffic"), d.traffic, 0, 1, 0.05f, percent);
            m_menu.slider(tr("Κόσμος στα πεζοδρόμια", "People on the pavements"), d.people, 0, 1, 0.05f, percent);
            if (c.online.on()) m_menu.note(tr("Online δεν υπάρχουν αυτοκίνητα του υπολογιστή, μόνο παίκτες.", "Online there are no computer cars, only players."));
            m_menu.toggle(tr("Η αστυνομία σε κυνηγάει όταν τρέχεις πολύ", "The police follow you when you go much too fast"), d.police, off, on);
            m_menu.toggle(tr("Σύντομα μακρινά ταξίδια (έως 10 λεπτά)", "Short long-distance trips (10 minutes at most)"), d.shortTrips, off, on);
            m_menu.toggle(tr("Όπισθεν με το φρένο", "Reverse with the brake pedal"), d.keySelector, off, on);
            m_menu.note(tr("Η βοήθεια στο τιμόνι δουλεύει με πληκτρολόγιο και χειριστήριο, ποτέ με τιμονιέρα.", "The steering help works with keys and a gamepad, never with a steering wheel."));
            break;
        }
        case Page::Controls: {
            title(tr("Χειρισμός", "Controls"));
            m_menu.area(x, y, w, bottom);
            ControlSettings& q = c.input.settings;
            const float sum = q.vibration + q.padDeadZone + q.mouseSpeed;
            if (m_menu.button(tr("Πλήκτρα", "Keys"))) to(Page::Keys);
            if (m_menu.button(tr("Τιμονιέρα", "Steering wheel"), c.input.haveWheel() ? c.input.wheelName() : tr("Δεν είναι συνδεδεμένη", "Not connected"))) to(Page::Wheel);
            m_menu.slider(tr("Ταχύτητα ποντικιού", "Mouse speed"), q.mouseSpeed, 0.2f, 3, 0.1f, percent);
            m_menu.heading(tr("ΧΕΙΡΙΣΤΗΡΙΟ", "GAMEPAD"));
            if (c.input.havePad()) {
                m_menu.slider(tr("Δόνηση", "Vibration"), q.vibration, 0, 1, 0.05f, percent);
                m_menu.slider(tr("Νεκρή ζώνη", "Dead zone"), q.padDeadZone, 0, 0.4f, 0.01f, percent);
            } else {
                m_menu.note(tr("Δεν είναι συνδεδεμένο. Σύνδεσέ το όποτε θέλεις, το παιχνίδι το βρίσκει μόνο του.", "Not connected. Plug it in at any time, the game finds it by itself."));
            }
            m_menu.note(tr("RT γκάζι · LT φρένο · αριστερός μοχλός τιμόνι · A χειρόφρενο · RB / LB ταχύτητες · Y κάμερα · B πίσω · X μεγάλα φώτα · σταυρός φλας, αλάρμ, φώτα · Start μενού",
                           "RT accelerate · LT brake · left stick steer · A hand brake · RB / LB gears · Y camera · B look back · X high beam · D-pad indicators, hazard, lights · Start menu"));
            if (sum != q.vibration + q.padDeadZone + q.mouseSpeed) m_changed = true;
            break;
        }
        case Page::Keys: {
            title(tr("Πλήκτρα", "Keys"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(tr("Διάλεξε ένα κουτί και πάτα το νέο πλήκτρο. Delete: κανένα πλήκτρο. Esc: άκυρο.", "Choose a box and press the new key. Delete: no key. Esc: cancel."));
            for (int i = 0; i < kActions; i++)
                if (Action(i) != Action::Menu && Action(i) != Action::Wipers) m_menu.keys(actionName(Action(i)), Action(i), tr("Πάτα πλήκτρο", "Press a key"));
            m_menu.gap(10);
            if (m_menu.button(tr("Αρχικά πλήκτρα", "Original keys"), " ")) c.input.resetKeys();
            m_changed = true;
            break;
        }
        case Page::Wheel: {
            title(tr("Τιμονιέρα", "Steering wheel"));
            m_menu.area(x, y, w, bottom);
            ControlSettings& q = c.input.settings;
            if (!c.input.haveWheel()) {
                m_menu.note(tr("Δεν βρέθηκε τιμονιέρα. Σύνδεσέ την με USB και εγκατάστησε τον οδηγό του κατασκευαστή. Το παιχνίδι θα τη δει αμέσως.",
                               "No steering wheel was found. Connect it by USB and install the driver of its manufacturer. The game will see it at once."));
                break;
            }
            m_menu.heading(c.input.wheelName());
            using Setup = InputManager::Setup;
            if (c.input.setup() == Setup::Off) {
                if (m_menu.button(tr("Ρύθμιση βήμα – βήμα", "Set up step by step"))) c.input.startSetup();
            } else {
                std::string todo;
                switch (c.input.setup()) {
                    case Setup::Steer: todo = tr("1 / 5   Στρίψε το τιμόνι δεξιά και μετά άφησέ το στη μέση.", "1 / 5   Turn the wheel to the right, then back to the middle."); break;
                    case Setup::Throttle: todo = tr("2 / 5   Πάτα τέρμα το γκάζι και μετά άφησέ το.", "2 / 5   Press the accelerator fully, then release it."); break;
                    case Setup::Brake: todo = tr("3 / 5   Πάτα τέρμα το φρένο και μετά άφησέ το.", "3 / 5   Press the brake fully, then release it."); break;
                    case Setup::PaddleUp: todo = tr("4 / 5   Πάτα τον δεξιό μοχλό ταχυτήτων.", "4 / 5   Press the right shift paddle."); break;
                    default: todo = tr("5 / 5   Πάτα τον αριστερό μοχλό ταχυτήτων.", "5 / 5   Press the left shift paddle."); break;
                }
                if (m_menu.button(todo, tr("Άκυρο", "Cancel"))) c.input.stopSetup();
                m_changed = true;
            }
            m_menu.bar(tr("Τιμόνι", "Steering"), c.input.wheelAngle(), -1, 1);
            m_menu.bar(tr("Γκάζι", "Accelerator"), c.input.wheelThrottle(), 0, 1);
            m_menu.bar(tr("Φρένο", "Brake"), c.input.wheelBrake(), 0, 1);
            m_menu.gap(14);
            const float sum = q.wheelDegrees + q.wheelForce;
            m_menu.slider(tr("Μοίρες από άκρη σε άκρη", "Degrees from stop to stop"), q.wheelDegrees, 180, 1440, 30, [](float v) { return format("%.0f°", double(v)); });
            if (c.input.haveForce()) {
                m_menu.slider(tr("Δύναμη στο τιμόνι", "Force feedback"), q.wheelForce, 0, 1, 0.05f, percent);
                if (m_menu.toggle(tr("Αντίστροφη δύναμη", "Reverse force"), q.wheelReverse, off, on)) m_changed = true;
            } else {
                m_menu.note(tr("Αυτή η τιμονιέρα δεν δίνει δύναμη στο τιμόνι.", "This wheel has no force feedback."));
            }
            m_menu.note(tr("Τα κουμπιά της τιμονιέρας ορίζονται στη σελίδα «Πλήκτρα»: διάλεξε κουτί και πάτα το κουμπί.", "Buttons of the wheel are set on the page “Keys”: choose a box and press the button."));
            if (sum != q.wheelDegrees + q.wheelForce) m_changed = true;
            break;
        }
        case Page::Credits: {
            title(tr("Συντελεστές και άδειες", "Credits and licences"));
            m_menu.area(x, y, w, bottom);
            static const std::string text = files::readText(files::gameFolder() + "CREDITS.txt");
            m_menu.scroll(c.input);
            m_menu.note(text.empty() ? tr("Λείπει το αρχείο CREDITS.txt.", "The file CREDITS.txt is missing.") : text);
            break;
        }
        case Page::Quit: {
            title(tr("Έξοδος από το παιχνίδι;", "Quit the game?"));
            m_menu.area(x, y, w, bottom);
            m_menu.note(tr("Η θέση και οι ρυθμίσεις σου αποθηκεύονται.", "Your place and your settings are saved."));
            if (m_menu.button(tr("Ναι, έξοδος", "Yes, quit"), " ")) send(Event::Quit);
            if (m_menu.button(tr("Όχι, μένω", "No, stay"), " ")) m_next = Page::None;
            break;
        }
        case Page::Todo:
        case Page::Sights:
        case Page::RoadSpots:
        case Page::Barns:
        case Page::Legends:
        case Page::Achievements:
        case Page::Businesses:
        case Page::Week:
        case Page::Statistics: activityPage(c, x, y, w, bottom); break;
        case Page::Story:
        case Page::StoryFailed:
        case Page::StoryDone: storyPage(c, x, y, w, bottom); break;
        case Page::None: break;
        default: careerPage(c, x, y, w, bottom);
    }
    if (std::memcmp(&before, &t, sizeof t) != 0) m_changed = true;
}

void UIManager::instruments(UiContext& c, float dt) {
    const ViewSettings& v = c.settings.view;
    const VehiclePhysics& p = c.car.physics();
    float s = m_s;
    bool show = v.instruments == 2 || (v.instruments == 1 && (!c.inside || !c.m4)); // only the M4 has working instruments
    float unit = v.miles ? 2.23694f : 3.6f;
    m_speed = damp(m_speed, std::fabs(p.speed()) * unit, 0.05f, dt);
    m_rpm = damp(m_rpm, p.engine().rpm(), 0.03f, dt);
    m_boost = damp(m_boost, p.engine().boost(), 0.05f, dt);

    if (show) {
        float cx = m_w - 178 * s, cy = m_h - 176 * s, r = 122 * s, from = radians(-128), to = radians(128);
        m_draw.shadow(cx - 100 * s, cy - 100 * s, 200 * s, 200 * s, Colour{0, 0, 0, 0.42f}, 100 * s, 90 * s);
        const EngineData& motor = p.data().engine;
        const bool electric = motor.electric;
        const float red = electric ? 1.0f : motor.limit / 1000, most = electric ? 1.0f : red * 1.055f;
        const float power = electric ? saturate(p.engine().torque() * p.engine().speed / motor.power) : m_rpm / 1000;
        float t = saturate(power / most), a = lerp(from, to, t), ar = lerp(from, to, red / most);
        m_draw.ring(cx, cy, r, 13 * s, from, to, Colour{1, 1, 1, 0.15f});
        m_draw.ring(cx, cy, r, 13 * s, ar, to, kRed.fade(0.55f));
        Colour hot = electric ? kGreen : (m_rpm > motor.limit * 0.93f ? kRed : (m_rpm > motor.limit * 0.82f ? kAmber : kWhite));
        m_draw.ring(cx, cy, r, 13 * s, from, a, hot);
        for (int i = 0; i <= (electric ? 4 : int(red + 0.05f)); i++) {
            float q = lerp(from, to, float(i) * (electric ? 0.25f : 1.0f) / most), sx = std::sin(q), sy = -std::cos(q);
            m_draw.line(cx + sx * (r - 14 * s), cy + sy * (r - 14 * s), cx + sx * (r - 8 * s), cy + sy * (r - 8 * s), 2 * s, kSoft);
            m_draw.text(Font::Head, 18 * s, cx + sx * (r - 27 * s), cy + sy * (r - 27 * s) - 6 * s, electric ? std::to_string(i * 25) : std::to_string(i), kSoft, Align::Centre);
        }
        m_draw.digits(Font::Head, 92 * s, cx, cy - 24 * s, format("%.0f", double(m_speed)), kWhite, Align::Centre);
        m_draw.text(Font::Strong, 18 * s, cx, cy + 56 * s, v.miles ? "mph" : "km/h", kSoft, Align::Centre);
        const Gearbox& g = p.gearbox();
        std::string gear;
        switch (g.selector()) {
            case Selector::Park: gear = "P"; break;
            case Selector::Reverse: gear = "R"; break;
            case Selector::Neutral: gear = "N"; break;
            case Selector::Drive: gear = (c.settings.driving.automatic && !g.manualNow() ? "D" : "M") + (electric ? "" : std::to_string(std::max(g.gear(), 1))); break;
        }
        m_draw.text(Font::Head, 46 * s, cx, cy - 74 * s, gear, m_rpm > motor.limit * 0.96f && !electric && !c.settings.driving.automatic ? kRed : kAccent, Align::Centre);
        float bw = 96 * s;
        if (motor.boost > 0.1f && !electric) { // boost
            float b = saturate(m_boost / motor.boost);
            m_draw.box(cx - bw / 2, cy + 84 * s, bw, 5 * s, Colour{1, 1, 1, 0.16f}, 2.5f * s);
            if (b > 0.01f) m_draw.box(cx - bw / 2, cy + 84 * s, std::max(bw * b, 5 * s), 5 * s, kAccent, 2.5f * s);
            m_draw.text(Font::Text, 15 * s, cx, cy + 97 * s, format("turbo %.1f bar", double(std::max(m_boost, 0.0f))), kSoft, Align::Centre);
        }
        { // fuel
            float fw = 150 * s, fy = cy + 124 * s;
            Colour low = c.car.fuel < 0.12f ? kRed : kSoft;
            m_draw.box(cx - fw / 2, fy, fw, 5 * s, Colour{1, 1, 1, 0.16f}, 2.5f * s);
            m_draw.box(cx - fw / 2, fy, std::max(fw * c.car.fuel, 5 * s), 5 * s, low, 2.5f * s);
            m_draw.text(Font::Text, 15 * s, cx, fy + 13 * s, format("%.0f ", double(c.car.fuel * c.car.tank())) + (electric ? "kWh" : tr("λίτρα", "l")), low, Align::Centre);
        }
        // Lamps on the left of the dial
        float x = cx - 176 * s, y = cy + 92 * s;
        auto lamp = [&](const std::string& name, Colour colour, bool lit) {
            if (!lit) return;
            float lw = m_draw.width(Font::Strong, 16 * s, name) + 18 * s;
            m_draw.box(x - lw, y, lw, 28 * s, Colour{0, 0, 0, 0.45f}, 6 * s);
            m_draw.text(Font::Strong, 16 * s, x - lw + 9 * s, y + 8 * s, name, colour);
            x -= lw + 8 * s;
        };
        lamp("ABS", kAmber, p.absWorks() || !c.settings.driving.abs);
        lamp(c.settings.driving.stability == Stability::Off ? "DSC OFF" : (c.settings.driving.stability == Stability::Dynamic ? "MDM" : "DSC"), kAmber,
             p.stabilityWorks() || c.settings.driving.stability != Stability::Full);
        lamp("P", kRed, p.controls.handBrake > 0.2f);
        lamp(tr("ΜΕΓΑΛΑ", "HIGH"), Colour::hex(0x6FA8FF), c.car.highBeam());
        if (c.car.indicatorLit()) {
            for (int side = -1; side <= 1; side += 2) {
                if (c.car.indicatorSide() == -side) continue;
                float ax = cx + float(side) * 112 * s, ay = cy - 128 * s, d = float(side) * 12 * s;
                m_draw.triangle({ax + d * 1.5f, ay}, {ax, ay - 14 * s}, {ax, ay + 14 * s}, kGreen);
                m_draw.box(std::min(ax, ax - d), ay - 6 * s, 12 * s, 12 * s, kGreen);
            }
        }
        if (p.launching()) m_draw.text(Font::Head, 44 * s, m_w / 2, m_h - 200 * s, "LAUNCH CONTROL", kAccent, Align::Centre, s);

        if (v.map) {
            float mw = 330 * s, mh = 214 * s, mx = 40 * s, my = m_h - mh - 44 * s;
            Vec3 f = rotate(c.car.pose().rotation, {0, 0, -1});
            m_draw.shadow(mx, my, mw, mh, Colour{0, 0, 0, 0.45f}, 12 * s, 22 * s);
            c.map.route = c.navigation.shared();
            c.map.routeAt = c.navigation.driven();
            c.map.finish = c.missions.phase() == MissionSystem::Phase::Race || c.missions.phase() == MissionSystem::Phase::Countdown;
            c.map.draw(m_draw, mx, my, mw, mh, c.car.pose().position, std::atan2(f.x, -f.z), 330 + std::fabs(p.speed()) * 9, 11 * s);
            m_draw.frame(mx - 2 * s, my - 2 * s, mw + 4 * s, mh + 4 * s, Colour{1, 1, 1, 0.30f}, 4 * s, 2 * s);
        }
    }
    work(c, dt);
    // Name of the road when it changes
    if (c.map.street != m_street) {
        m_streetWait += dt;
        if (m_streetWait > 0.8f) {
            m_street = c.map.street;
            m_streetTime = m_street.empty() ? 0.0f : 5.0f;
            m_streetWait = 0;
        }
    } else {
        m_streetWait = 0;
    }
    if (m_streetTime > 0 && v.instruments > 0) {
        m_streetTime -= dt;
        float a = saturate(m_streetTime * 2) * saturate((5 - m_streetTime) * 3);
        float tw = std::max(m_draw.width(Font::Head, 46 * s, m_street), m_draw.width(Font::Text, 22 * s, c.map.place)), tx = m_w / 2, ty = m_h - 150 * s;
        m_draw.shadow(tx - tw / 2, ty - 4 * s, tw, 70 * s, Colour{0, 0, 0, 0.35f * a}, 30 * s, 60 * s);
        m_draw.text(Font::Head, 46 * s, tx, ty, m_street, kWhite.fade(a), Align::Centre);
        m_draw.text(Font::Text, 22 * s, tx, ty + 48 * s, c.map.place, kSoft.fade(a), Align::Centre);
    }
    // The most important keys, at the start
    if (m_help > 0) {
        m_help -= dt;
        float a = saturate(m_help * 2), x = 44 * s, y = 44 * s;
        std::vector<std::pair<std::string, std::string>> rows;
        const InputManager& in = c.input;
        if (in.device() == InputDevice::Gamepad) {
            rows = {{"RT / LT", tr("Γκάζι / φρένο", "Accelerate / brake")}, {tr("Αριστερός μοχλός", "Left stick"), tr("Τιμόνι", "Steering")}, {"A", tr("Χειρόφρενο", "Hand brake")}, {"Y", tr("Κάμερα", "Camera")}, {"Start", tr("Μενού", "Menu")}};
        } else {
            auto k = [&](Action q) { return InputManager::keyName(in.key(q, 0)); };
            rows = {{k(Action::Throttle) + " / " + k(Action::Brake), tr("Γκάζι / φρένο", "Accelerate / brake")},
                    {k(Action::SteerLeft) + " / " + k(Action::SteerRight), tr("Τιμόνι", "Steering")},
                    {k(Action::HandBrake), tr("Χειρόφρενο", "Hand brake")},
                    {k(Action::Camera), tr("Κάμερα", "Camera")},
                    {k(Action::Use), tr("Βγες / μπες στο αυτοκίνητο", "Get out / in")},
                    {k(Action::Interact), tr("Πόρτες, καπό, επιλογές", "Doors, hood, options")},
                    {k(Action::Map), tr("Χάρτης και GPS", "Map and GPS")},
                    {k(Action::Music), tr("Μουσική", "Music")},
                    {k(Action::Reset), tr("Πίσω στον δρόμο", "Back to the road")},
                    {"Esc", tr("Μενού", "Menu")}};
        }
        float w = 400 * s, h = (float(rows.size()) * 36 + 24) * s;
        m_draw.box(x, y, w, h, kPanel.fade(0.8f * a), 12 * s);
        y += 24 * s;
        for (const auto& q : rows) {
            m_draw.text(Font::Strong, 19 * s, x + 22 * s, y, q.first, kWhite.fade(a));
            m_draw.text(Font::Text, 19 * s, x + w - 22 * s, y, q.second, kSoft.fade(a), Align::Right);
            y += 36 * s;
        }
    }
}

void UIManager::frame(UiContext& c, float dt) {
    m_w = float(c.device.width());
    m_h = float(c.device.height());
    m_s = std::min(m_h / 1080, m_w / 1600);
    events.clear();
    Language::now = c.settings.language;
    m_draw.begin(m_w, m_h);
    m_count = damp(m_count, c.pictures, 0.25f, dt);
    m_messageTime = std::max(m_messageTime - dt, 0.0f);
    if (m_page == Page::None || c.shop) m_saidTime = std::max(m_saidTime - dt, 0.0f), m_saidAge += dt;
    c.online.look(m_page == Page::Online && !c.online.on() && !c.online.busy());
    m_black = approach(m_black, 0, dt * 1.6f);
    if (hidden) return;
    float s = m_s;
    if (c.story.scene && m_page == Page::None) {
        storyScene(c);
        if (m_black > 0) {
            Colour k{0, 0, 0, smoothstep(0, 1, m_black)};
            m_draw.fill(0, 0, m_w, m_h, k, k, k, k);
        }
        return;
    }
    const bool fresh = m_fresh;
    m_fresh = false;
    if (fresh) c.input.menu = InputManager::Navigation();

    if (m_page == Page::None) {
        if (!c.foot.outside) instruments(c, dt), analysis(c, dt);
        activityHud(c, dt);
        storyHud(c);
        if (c.online.on() || c.online.busy()) online(c, dt);
        foot(c);
    } else {
        m_open = approach(m_open, 1, dt * 5);
        if (m_page == Page::Main) { // the car stands free between the tabs and the tiles
            Colour top = Colour::hex(0x05080D, 0.72f * m_open), low = Colour::hex(0x05080D, 0.90f * m_open), clear = Colour::hex(0x05080D, 0);
            m_draw.fill(0, 0, m_w, 300 * s, top, top, clear, clear);
            m_draw.fill(0, m_h - 560 * s, m_w, 330 * s, clear, clear, low, low);
            m_draw.fill(0, m_h - 230 * s, m_w, 230 * s, low, low, low, low);
        } else if (m_page != Page::Map && m_page != Page::Tune) {
            float wide = std::min(1180 * s, m_w), solid = std::floor(wide * 0.5f);
            Colour dark = Colour::hex(0x05080D, 0.86f * m_open), half = dark.fade(0.62f), clear = Colour::hex(0x05080D, 0);
            m_draw.fill(0, 0, solid, m_h, dark, dark, dark, dark);
            m_draw.fill(solid, 0, std::floor(wide * 0.2f), m_h, dark, half, dark, half);
            m_draw.fill(solid + std::floor(wide * 0.2f), 0, wide * 0.3f, m_h, half, clear, half, clear);
        }
        m_changed = false;
        m_leather = false;
        if (m_page == Page::Main) { // the tabs
            int step = c.input.menu.page ? c.input.menu.page : c.input.menu.y, before = m_tab;
            m_tab = (m_tab + step + kTabs) % kTabs;
            if (m_tab != before) m_slide = 0, send(Event::Moved);
        }
        if (m_page != Page::Map) m_mapOpen = false;
        const bool cards = m_page == Page::Main || m_page == Page::Tune; // left and right choose
        m_menu.begin(m_draw, c.input, m_page == Page::Main ? 1000 + m_tab : (m_page == Page::Tune ? 2000 + (m_group + 1) * 200 + (m_place == kNoPlace ? 0 : m_place + 10) : int(m_page)), s, dt, cards);
        page(c, dt);
        m_menu.end();
        footer(c);
        balance(c);
        if (m_menu.moved) send(Event::Moved);
        if (m_menu.accepted) send(Event::Accepted);
        if ((m_menu.back() || (m_page == Page::Map && !fresh && c.input.pressed(Action::Map))) && c.input.setup() == InputManager::Setup::Off) { // one page back
            if (m_page == Page::Tune && tuneBack()) {
            } else if (m_page == Page::StoryFailed) {
                send(Event::StoryLeave);
            } else if (m_page == Page::Pause || m_page == Page::StoryDone || (m_page == Page::TrialDone && !c.shop) || (m_page == Page::Map && m_path.empty()) || (c.shop && m_path.empty())) send(Event::Resume);
            else if (m_page == Page::Main || m_page == Page::Mode) to(Page::Quit);
            else m_next = Page::None;
            send(Event::Back);
        }
        if (m_next != m_page && m_page != Page::None) {
            if (m_next == Page::None) { // back
                m_page = m_path.empty() ? Page::Main : m_path.back();
                if (!m_path.empty()) m_path.pop_back();
                m_next = m_page;
            } else {
                m_path.push_back(m_page);
                m_page = m_next;
            }
        }
    }
    if (m_messageTime > 0) {
        float a = saturate(m_messageTime * 3), w = m_draw.width(Font::Strong, 24 * s, m_message) + 56 * s, y = (m_page == Page::None && (c.missions.active() || c.trial) ? 168 : 60) * s;
        m_draw.box(m_w / 2 - w / 2, y, w, 56 * s, kPanel.fade(a), 12 * s);
        m_draw.text(Font::Strong, 24 * s, m_w / 2, y + 20 * s, m_message, kWhite.fade(a), Align::Centre);
    }
    if (m_saidTime > 0 && !m_said.empty() && (m_page == Page::None || c.shop) && !c.story.scene) {
        const float a = saturate(m_saidTime * 4) * saturate(m_saidAge * 6), w = m_draw.width(Font::Strong, 28 * s, m_said), y = m_h - 236 * s;
        m_draw.shadow(m_w / 2 - w / 2 - 28 * s, y - 10 * s, w + 56 * s, 54 * s, Colour{0, 0, 0, 0.55f * a}, 22 * s, 40 * s);
        m_draw.text(Font::Strong, 28 * s, m_w / 2, y, m_said, kWhite.fade(a), Align::Centre);
    }
    if (c.settings.view.counter) m_draw.digits(Font::Strong, 22 * s, m_w - 40 * s, 36 * s, format("%.0f fps", double(m_count)), kGreen, Align::Right);
    if (m_black > 0) {
        Colour c{0, 0, 0, smoothstep(0, 1, m_black)};
        m_draw.fill(0, 0, m_w, m_h, c, c, c, c);
    }
}

} // namespace gcs

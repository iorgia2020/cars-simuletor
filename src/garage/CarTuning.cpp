#include "garage/CarTuning.h"
#include "core/Log.h"
#include "garage/CarCatalogue.h"
#include <sstream>

namespace gcs {

const TunePlace& tunePlace(Tune t) {
    static const std::vector<TunePlace> list = {
        {"engine", "Κινητήρας", "Engine", false, {{"εργοστασίου", "factory", 0}, {"Στάδιο 1: πρόγραμμα", "Stage 1: software", 1400}, {"Στάδιο 2: εισαγωγή, ψύξη", "Stage 2: intake, cooling", 4200}, {"Στάδιο 3: εσωτερικά, τούρμπο", "Stage 3: internals, turbos", 11500}}},
        {"exhaust", "Εξάτμιση", "Exhaust", false, {{"εργοστασίου", "factory", 0}, {"σπορ", "sports", 1600}, {"τιτανίου", "titanium", 5200}}},
        {"tyres", "Λάστιχα", "Tyres", false, {{"εργοστασίου", "factory", 0}, {"σπορ δρόμου", "sports, road", 900}, {"ημι-slick πίστας", "semi-slick, track", 1700}}},
        {"brakes", "Φρένα", "Brakes", false, {{"εργοστασίου", "factory", 0}, {"σπορ τακάκια, δίσκοι", "sports pads, discs", 1300}, {"μεγάλα, 6 έμβολα", "large, 6 pistons", 4600}}},
        {"height", "Ανάρτηση", "Suspension", false, {{"εργοστασίου", "factory", 0}, {"ελατήρια  -15 mm", "springs  -15 mm", 700}, {"ρυθμιζόμενη  -25 mm", "coilovers  -25 mm", 2300}, {"πίστας  -35 mm", "track  -35 mm", 4100}}},
        {"wheels", "Ζάντες", "Wheels", true, {{"εργοστασίου", "factory", 0}, {"σφυρήλατες, 5 διπλές", "forged, 5 twin spokes", 4200}, {"σφυρήλατες, πλέγμα Y", "forged, Y mesh", 4900}, {"πλατιές, 5 ακτίνες", "wide, 5 spokes", 3900}}},
        {"rims", "Χρώμα ζάντας", "Colour of the wheels", true, {{"σκούρο γκρι", "dark grey", 0}, {"μαύρο γυαλιστερό", "gloss black", 380}, {"ασημί", "silver", 380}, {"χρυσό", "gold", 420}, {"μπρονζέ ματ", "matt bronze", 420}, {"λευκό", "white", 380}, {"χρώμιο", "chrome", 650}, {"ροζ", "pink", 420}, {"λαχανί", "lime green", 420}}},
        {"calipers", "Δαγκάνες", "Brake calipers", true, {{"μπλε M", "M blue", 0}, {"κόκκινο", "red", 290}, {"κίτρινο", "yellow", 290}, {"μαύρο", "black", 290}, {"χρυσό", "gold", 340}}},
        {"finish", "Φινίρισμα βαφής", "Finish of the paint", true, {{"γυαλιστερό", "gloss", 0}, {"σατινέ", "satin", 1900}, {"ματ (frozen)", "matt (frozen)", 2600}}},
        {"tint", "Φιμέ τζάμια", "Window tint", true, {{"χωρίς", "none", 0}, {"ελαφρύ", "light", 220}, {"μεσαίο", "medium", 260}, {"σκούρο", "dark", 300}}},
        {"splitter", "Εμπρός σπλίτερ", "Front splitter", true, {{"χωρίς", "none", 0}, {"ανθρακόνημα", "carbon fibre", 1450}}},
        {"skirts", "Πλαϊνά", "Side skirts", true, {{"εργοστασίου", "factory", 0}, {"ανθρακόνημα", "carbon fibre", 1250}}},
        {"spoiler", "Αεροτομή", "Spoiler", true, {{"χωρίς", "none", 0}, {"χείλος, ανθρακόνημα", "lip, carbon fibre", 750}, {"πίστας, ανθρακόνημα", "track wing, carbon fibre", 3400}, {"τεράστια διπλή, με νέον", "huge, double, with neon", 3900}}},
        {"diffuser", "Διαχύτης", "Rear diffuser", true, {{"εργοστασίου", "factory", 0}, {"ανθρακόνημα", "carbon fibre", 1150}}},
        {"tips", "Απολήξεις εξάτμισης", "Exhaust tips", true, {{"ατσάλι", "steel", 0}, {"μαύρες", "black", 240}, {"μπλε τιτάνιο", "blue titanium", 480}}},
        {"ambient", "Φως καμπίνας", "Cabin light", true, {{"μπλε", "blue", 0}, {"λευκό", "white", 160}, {"κόκκινο", "red", 160}, {"πορτοκαλί", "orange", 160}, {"πράσινο", "green", 160}, {"μωβ", "purple", 160}}},
        {"swap", "Αλλαγή κινητήρα", "Engine swap", false, {{"εργοστασίου", "factory", 0}, {"2.0 Turbo, 4κύλινδρος", "2.0 turbo, 4 cylinders", 9500}, {"3.2 S54, 6 σε σειρά", "3.2 S54, straight six", 15500}, {"3.0 S58 Biturbo, 6 σε σειρά", "3.0 S58 twin turbo, straight six", 27000}, {"5.0 V8 ατμοσφαιρικός", "5.0 V8, no turbo", 21000}, {"4.0 V8 Biturbo", "4.0 V8 twin turbo", 38000}, {"1.3 Hayabusa, από μηχανή", "1.3 Hayabusa, from a motorcycle", 6900}}},
        {"charger", "Υπερπλήρωση", "Forced induction", false, {{"εργοστασίου", "factory", 0}, {"κομπρέσορας", "supercharger", 6800}, {"μεγάλο turbo", "large single turbo", 7900}, {"διπλά turbo", "twin turbos", 9600}}},
        {"cooler", "Intercooler", "Intercooler", false, {{"εργοστασίου", "factory", 0}, {"μεγάλο, μπροστά", "large, at the front", 1350}, {"αγωνιστικό με νερό", "racing, water cooled", 2900}}},
        {"ecu", "Εγκέφαλος (ECU)", "Control unit (ECU)", false, {{"εργοστασίου", "factory", 0}, {"δικό σου πρόγραμμα", "your own programme", 900}}},
        {"gearbox", "Κιβώτιο", "Gearbox", false, {{"εργοστασίου", "factory", 0}, {"κοντές σχέσεις", "short gears", 2100}, {"γρήγορες αλλαγές", "fast changes", 3200}, {"αγωνιστικό σειριακό", "racing, sequential", 12500}}},
        {"bumper", "Εμπρός προφυλακτήρας", "Front bumper", true, {{"εργοστασίου", "factory", 0}, {"με πτερύγια, ανθρακόνημα", "with wings, carbon fibre", 980}}},
        {"hood", "Καπό", "Hood", true, {{"εργοστασίου", "factory", 0}, {"ανθρακόνημα", "carbon fibre", 2400}, {"ανθρακόνημα με εξαγωγές αέρα", "carbon fibre with vents", 3300}, {"στο χρώμα, με εξαγωγές αέρα", "painted, with vents", 1700}}},
        {"fenders", "Φτερά", "Fenders", true, {{"εργοστασίου", "factory", 0}, {"φαρδιά  +25 mm", "wide  +25 mm", 3200}, {"πολύ φαρδιά  +50 mm", "very wide  +50 mm", 6400}}},
        {"kit", "Κιτ αμαξώματος", "Body kit", true, {{"εργοστασίου", "factory", 0}, {"BRABUS", "BRABUS", 2400}, {"BRABUS φαρδύ, με βίδες", "BRABUS wide body, screwed on", 4900}}},
        {"doorsound", "Ηχεία στις πόρτες", "Loudspeakers in the doors", true, {{"εργοστασίου", "factory", 0}, {"3 σε κάθε πόρτα", "3 in every door", 450}, {"6 σε κάθε πόρτα, μέσα και έξω", "6 in every door, inside and out", 1250}}},
        {"bootsound", "Ηχεία στο πορτμπαγκάζ", "Loudspeakers in the boot", true, {{"χωρίς", "none", 0}, {"subwoofer 30 cm, ενισχυτής", "30 cm subwoofer, amplifier", 690}, {"τοίχος 2 × 38 cm, LED", "wall, 2 × 38 cm, LED", 2350}}},
        {"nosesound", "Ηχεία στη μούρη", "Loudspeakers in the nose", true, {{"χωρίς", "none", 0}, {"4 ηχεία, LED", "4 loudspeakers, LED", 980}}},
        {"roofsound", "Ηχεία στην οροφή", "Loudspeakers on the roof", true, {{"χωρίς", "none", 0}, {"μπάρα με 4 ηχεία", "bar with 4 loudspeakers", 1400}, {"4 ηχεία, κόρνες, προβολείς", "4 loudspeakers, horns, lamps", 2100}}},
        {"neon", "Νέον", "Neon lights", true, {{"χωρίς", "none", 0}, {"μπλε", "blue", 350}, {"μωβ", "purple", 350}, {"πράσινο", "green", 350}, {"κόκκινο", "red", 350}, {"λευκό", "white", 350}, {"ουράνιο τόξο", "rainbow", 590}, {"χτυπάει με τη μουσική", "beats with the music", 790}}},
        {"horn", "Κόρνα", "Horn", true, {{"εργοστασίου", "factory", 0}, {"αέρος, από νταλίκα", "air horn of a lorry", 180}, {"La Cucaracha", "La Cucaracha", 260}}},
        {"frame", "Χρώμα πλαισίου", "Colour of the frame", true, {{"ασημί", "silver", 0}, {"μαύρο", "black", 600}, {"ίδιο με τη βαφή", "like the paint", 700}, {"λευκό", "white", 600}, {"χρυσό", "gold", 900}, {"ροζ", "pink", 900}, {"λαχανί", "lime green", 900}}},
        {"grille", "Γρίλια", "Grille", true, {{"μαύρη", "black", 0}, {"χρωμίου", "chrome", 980}, {"στο χρώμα της καμπίνας", "in the colour of the cab", 760}, {"κυψέλη", "honeycomb", 1150}, {"με νέον ανάμεσα", "neon between the bars", 1690}}},
        {"letters", "Γράμματα SCANIA, V8", "SCANIA and V8 letters", true, {{"χρωμίου", "chrome", 0}, {"κόκκινα", "red", 180}, {"μαύρα", "black", 180}, {"μπλε", "blue", 180}, {"με νέον", "neon", 420}, {"στο χρώμα του πλαισίου", "like the frame", 220}}},
        {"bull", "Μπάρες μπροστά", "Bull bars", true, {{"χωρίς", "none", 0}, {"χαμηλή, χρωμίου", "low, chrome", 890}, {"μεγάλη, χρωμίου", "large, chrome", 2150}, {"μαύρη με 4 προβολείς", "black with 4 lamps", 2750}, {"ολόκληρη, γύρω από τα φανάρια", "full, around the headlamps", 3100}}},
        {"lip", "Ποδιά προφυλακτήρα", "Bumper lip", true, {{"χωρίς", "none", 0}, {"στο χρώμα", "painted", 740}, {"ανθρακόνημα", "carbon fibre", 1480}, {"με νέον", "with neon", 1250}}},
        {"rooflamps", "Προβολείς οροφής", "Roof lamps", true, {{"χωρίς", "none", 0}, {"4 σε μπάρα χρωμίου", "4 on a chrome bar", 1380}, {"6 σε μαύρη μπάρα", "6 on a black bar", 1790}, {"μπάρα LED", "LED bar", 1560}, {"8 σε δύο σειρές", "8 in two rows", 2640}}},
        {"beacon", "Φάροι οροφής", "Beacons", true, {{"χωρίς", "none", 0}, {"2 πορτοκαλί", "2 orange", 240}, {"4 πορτοκαλί", "4 orange", 460}, {"μεγάλη μπάρα", "large bar", 890}}},
        {"marker", "Φώτα όγκου", "Marker lights", true, {{"εργοστασίου", "factory", 0}, {"πορτοκαλί, στα πλάγια", "orange, along the sides", 320}, {"λευκή γραμμή LED", "white LED line", 680}, {"γραμμή νέον", "neon line", 940}}},
        {"visor", "Αντηλιακό", "Sun visor", true, {{"μαύρο", "black", 0}, {"στο χρώμα", "painted", 390}, {"χρωμίου", "chrome", 720}, {"ανθρακόνημα", "carbon fibre", 1150}, {"μεγάλο με 7 φώτα", "large with 7 lamps", 1340}}},
        {"roofbox", "Αεροτομή οροφής", "Roof deflector", true, {{"χωρίς", "none", 0}, {"χαμηλή", "low", 980}, {"ψηλή", "high", 1490}, {"με φωτεινή επιγραφή", "with a lit sign", 2280}}},
        {"trumpets", "Τρομπέτες", "Trumpets", true, {{"χωρίς", "none", 0}, {"2 χρωμίου", "2 chrome", 480}, {"4 χρωμίου", "4 chrome", 860}}},
        {"antenna", "Κεραίες", "Aerials", true, {{"χωρίς", "none", 0}, {"δύο CB", "two CB", 140}, {"δύο με ελληνικές σημαίες", "two with Greek flags", 190}}},
        {"stacks", "Κάθετες εξατμίσεις", "Exhaust stacks", true, {{"χωρίς", "none", 0}, {"μία, χρωμίου", "one, chrome", 1650}, {"δύο, χρωμίου", "two, chrome", 2980}, {"τέσσερις, χρωμίου", "four, chrome", 4450}, {"δύο, μαύρες", "two, black", 2860}}},
        {"deck", "Πίσω από την καμπίνα", "Behind the cab", true, {{"εργοστασίου", "factory", 0}, {"πάτωμα χρωμίου", "chrome deck", 1120}, {"μπάρα με προβολείς εργασίας", "rack with work lamps", 1480}, {"κουτί εργαλείων", "tool box", 990}}},
        {"rear", "Πίσω μπάρα", "Rear bar", true, {{"εργοστασίου", "factory", 0}, {"χρωμίου, στρογγυλά φανάρια", "chrome, round lamps", 1280}, {"στο χρώμα, 8 φανάρια", "painted, 8 lamps", 1350}, {"μαύρη, γραμμή LED", "black, LED line", 1490}}},
        {"flaps", "Λασπωτήρες", "Mud flaps", true, {{"σκέτοι", "plain", 0}, {"SCANIA, λευκά γράμματα", "SCANIA, white letters", 90}, {"λευκοί SCANIA", "white SCANIA", 110}, {"V8 με βαρίδι χρωμίου", "V8 with chrome weight", 180}}},
        {"guards", "Φτερά πίσω τροχών", "Rear mudguards", true, {{"μαύρα", "black", 0}, {"στο χρώμα", "painted", 620}, {"χρωμίου", "chrome", 1180}, {"ανθρακόνημα", "carbon fibre", 1560}}},
        {"tanks", "Πλαϊνά και ντεπόζιτα", "Side panels and tanks", true, {{"καλύμματα εργοστασίου", "factory panels", 0}, {"ντεπόζιτα χρωμίου", "chrome tanks", 2450}, {"ντεπόζιτα στο χρώμα", "painted tanks", 1680}, {"ανθρακόνημα", "carbon fibre", 2980}, {"με σκαλιά και νέον", "with steps and neon", 2350}}},
        {"siderail", "Πλαϊνές μπάρες", "Side rails", true, {{"χωρίς", "none", 0}, {"διπλές, χρωμίου", "double, chrome", 1240}, {"διπλές, μαύρες", "double, black", 1090}, {"χοντρή με 20 φωτάκια", "thick with 20 lights", 1620}}},
        {"mirrors", "Καλύμματα καθρεφτών", "Mirror covers", true, {{"μαύρα", "black", 0}, {"χρωμίου", "chrome", 340}, {"στο χρώμα", "painted", 260}, {"ανθρακόνημα", "carbon fibre", 590}}},
        {"stripes", "Σχέδια καμπίνας", "Cab graphics", true, {{"χωρίς", "none", 0}, {"λευκές γραμμές", "white lines", 380}, {"μαύρη λωρίδα, κόκκινες γραμμές", "black band, red lines", 450}, {"φλόγες", "flames", 780}, {"πολλές λευκές γραμμές", "many white lines", 520}, {"κύμα χρωμίου", "chrome wave", 690}, {"μαύρη οροφή και λωρίδα", "black roof band", 610}}},
        {"sign", "Πινακίδα στο τζάμι", "Board in the window", true, {{"χωρίς", "none", 0}, {"HELLAS", "HELLAS", 120}, {"V8 POWER, νέον", "V8 POWER, neon", 160}, {"ATHENS", "ATHENS", 120}}},
        {"nuts", "Καπάκια μπουλονιών", "Nut covers", true, {{"χωρίς", "none", 0}, {"μυτερά, χρωμίου", "spikes, chrome", 220}, {"κόκκινα", "red", 140}, {"μαύρα", "black", 140}}},
    };
    return list[size_t(t)];
}

bool tuneFits(Tune t, int option, const CarData& data, const std::string& car) {
    if (option < 0 || option >= int(tunePlace(t).options.size())) return false;
    if (option == 0) return true;
    const bool smart = car == CarCatalogue::kSmart, fuel = !data.engine.electric;
    const bool lorry = car == CarCatalogue::kScania;
    if (int(t) >= kLorryTunes) return lorry;
    if (lorry) // its own places take the room of these
        switch (t) {
            case Tune::Swap: case Tune::Kit: case Tune::Splitter: case Tune::Skirts: case Tune::Diffuser: case Tune::Bumper: case Tune::Hood: case Tune::Fenders: case Tune::Spoiler: case Tune::Calipers: return false;
            case Tune::Frame: return true;
            default: break;
        }
    switch (t) {
        case Tune::Exhaust:
        case Tune::Ecu:
        case Tune::Gearbox: return fuel;
        case Tune::Swap: return fuel && (smart ? option == 1 || option == 6 : option < 6 || data.mass < 1150); // the engine of a motorcycle pulls only light cars
        case Tune::Charger: return fuel && (!smart || option == 2);
        case Tune::Cooler: return fuel && (!smart || option == 1);
        case Tune::Engine:
        case Tune::Tyres:
        case Tune::Brakes:
        case Tune::Height:
        case Tune::Neon:
        case Tune::Horn: return true;
        case Tune::Kit:
        case Tune::DoorSound:
        case Tune::BootSound:
        case Tune::NoseSound:
        case Tune::RoofSound:
        case Tune::Frame: return smart;
        case Tune::Splitter: // the kit of the Smart has all of these
        case Tune::Skirts:
        case Tune::Diffuser:
        case Tune::Bumper:
        case Tune::Hood:
        case Tune::Fenders: return !smart && CarCatalogue::detailed(car);
        case Tune::Spoiler: return smart || (option < 3 && CarCatalogue::detailed(car));
        default: return CarCatalogue::detailed(car);
    }
}
bool tuneFits(Tune t, const CarData& data, const std::string& car) {
    for (int k = 1; k < int(tunePlace(t).options.size()); k++)
        if (tuneFits(t, k, data, car)) return true;
    return false;
}

namespace {
double scale(Tune t, const CarData& data) { // parts for a strong and heavy car cost more than those for a small one
    if (t == Tune::Swap || t == Tune::Ecu) return 1;
    if (tunePlace(t).look) return 1;
    return std::clamp(double(data.engine.power) / 375000, 0.28, 1.0);
}
double price(Tune t, int k, const CarData& data) { return std::round(tunePlace(t).options[size_t(k)].price * scale(t, data) / 10) * 10; }
} // namespace

double tunePrice(const CarTuning& from, const CarTuning& to, const CarData& data) {
    double sum = 0;
    for (int i = 0; i < kTunes; i++)
        if (from[Tune(i)] != to[Tune(i)]) sum += price(Tune(i), to[Tune(i)], data);
    return sum;
}

double tuneWorth(const CarTuning& t, const CarData& data) { // the dealer pays little for it
    return tunePrice(CarTuning(), t, data) * 0.35;
}

Vec2 tunedWider(const CarTuning& t) {
    static const Vec2 wide[] = {{0, 0}, {0.022f, 0.028f}, {0.042f, 0.056f}};
    return t[Tune::Kit] == 2 ? Vec2{0.052f, 0.064f} : wide[t[Tune::Fenders]];
}

float tunedLower(const CarTuning& t) {
    static const float lower[] = {0, 0.015f, 0.025f, 0.035f};
    return lower[t[Tune::Height]];
}

CarSpeakers speakersOf(const CarTuning& t) {
    static const float inDoor[] = {0, 0.45f, 0.75f}, outDoor[] = {0, 0.05f, 0.45f}, inBoot[] = {0, 0.35f, 0.70f}, outBoot[] = {0, 0.12f, 0.38f}, outRoof[] = {0, 0.55f, 0.62f}, punch[] = {0, 0.45f, 0.95f};
    CarSpeakers s;
    s.inside += inDoor[t[Tune::DoorSound]] + inBoot[t[Tune::BootSound]];
    s.outside += outDoor[t[Tune::DoorSound]] + outBoot[t[Tune::BootSound]] + (t[Tune::NoseSound] ? 0.40f : 0.0f) + outRoof[t[Tune::RoofSound]];
    s.punch = std::min(punch[t[Tune::BootSound]] + (t[Tune::DoorSound] == 2 ? 0.15f : 0.0f), 1.0f);
    s.deep = t[Tune::BootSound] == 2 ? 24.0f : (t[Tune::BootSound] == 1 ? 34.0f : (t[Tune::DoorSound] ? 58.0f : 95.0f));
    s.horns = t[Tune::RoofSound] == 2;
    return s;
}

Vec3 neonColour(const CarTuning& t, float seconds, float beat) {
    static const Vec3 list[] = {{0.05f, 0.28f, 1.0f}, {0.04f, 0.22f, 1.0f}, {0.52f, 0.03f, 1.0f}, {0.05f, 1.0f, 0.10f}, {1.0f, 0.02f, 0.02f}, {0.85f, 0.90f, 1.0f}};
    const int k = t[Tune::Neon];
    if (k < 6) return list[k];
    const float h = std::fmod(k == 6 ? seconds * 0.12f : seconds * 0.045f, 1.0f) * 6; // around the circle of colours
    const Vec3 c{saturate(std::fabs(h - 3) - 1), saturate(2 - std::fabs(h - 2)), saturate(2 - std::fabs(h - 4))};
    return Vec3{c.x * c.x + 0.015f, c.y * c.y + 0.015f, c.z * c.z + 0.015f} * (k == 6 ? 1.0f : 0.10f + 1.25f * beat * beat);
}

// ------------------------------------------------ control unit
float EcuMap::strain() const { return clamp(std::max(boost, 0) / 30.0f * 0.42f + std::max(timing - 1, 0) / 5.0f * 0.34f + std::max(-mixture, 0) / 10.0f * 0.40f + std::max(limit, 0) / 800.0f * 0.10f - std::max(mixture, 0) / 10.0f * 0.16f, 0, 1); }

std::string EcuMap::save() const { return format("%d %d %d %d %d %d %d %d", boost, timing, limit, mixture, response, pops, launch, int(open)); }

void EcuMap::load(const std::string& text) {
    std::istringstream in(text);
    int v[8];
    for (int& k : v)
        if (!(in >> k)) return;
    boost = std::clamp(v[0], -20, 30), timing = std::clamp(v[1], -4, 6), limit = std::clamp(v[2], -500, 800), mixture = std::clamp(v[3], -10, 10);
    response = std::clamp(v[4], -2, 2), pops = std::clamp(v[5], 0, 3), launch = v[6] ? std::clamp(v[6], 2000, 5500) : 0, open = v[7] != 0;
}

float steadyTorque(const EngineData& e, float rpm) {
    if (e.electric) return std::min(e.torque, e.power / std::max(rpm * kPi / 30, 10.0f));
    const auto &x = e.fillingRpm, &y = e.filling;
    float fill = y.back();
    if (rpm <= x.front()) fill = y.front();
    else
        for (size_t i = 1; i < x.size(); i++)
            if (rpm < x[i]) {
                fill = lerp(y[i - 1], y[i], (rpm - x[i - 1]) / (x[i] - x[i - 1]));
                break;
            }
    // The turbochargers need exhaust gas: small ones and large engines have it early
    const float ready = e.boost > 0.05f ? smoothstep(0.35f, 1.0f, rpm / (1500 + 900 * clamp(e.turbine / (0.0075f * std::max(e.displacement * 1000, 0.5f)), 0.6f, 2.6f))) : 0;
    const float super = e.superBoost(rpm), gross = (1 + e.boost * ready + super) * e.air * fill;
    return std::min(gross - e.dragConstant - e.dragPerRpm * rpm - super * gross * 0.06f, std::min(e.torque, e.power / std::max(rpm * kPi / 30, 10.0f)));
}

// ------------------------------------------------ another engine
namespace {
struct Swap {
    int cylinders;
    float litres, torque, ps, idle, limit, inertia, drag, dragPerRpm, boost, turboEnergy, turbine, mass; // mass: kg with everything on it
    std::vector<float> rpm, filling;
};
const Swap& swapOf(int k) {
    static const Swap list[] = {
        {4, 1.998f, 400, 306, 780, 6800, 0.140f, 15.0f, 0.0062f, 1.45f, 1900, 0.0175f, 138, {600, 1000, 1500, 2000, 3000, 4000, 5000, 6200, 6800}, {0.80f, 0.87f, 0.92f, 0.95f, 0.98f, 1.00f, 0.99f, 0.93f, 0.84f}},
        {6, 3.246f, 365, 343, 850, 8000, 0.201f, 21.3f, 0.0091f, 0, 3000, 0.0300f, 175, {600, 1000, 1500, 2000, 3000, 4000, 5000, 7900, 8000}, {0.609f, 0.678f, 0.748f, 0.809f, 0.906f, 0.970f, 1.0f, 0.922f, 0.713f}},
        {6, 2.993f, 650, 510, 700, 7200, 0.190f, 20.0f, 0.0085f, 1.70f, 3500, 0.0385f, 187, {600, 1000, 2000, 3000, 4500, 5500, 6250, 7200}, {0.78f, 0.85f, 0.93f, 0.97f, 1.00f, 0.99f, 0.95f, 0.88f}},
        {8, 4.951f, 530, 450, 750, 7300, 0.255f, 30.0f, 0.0105f, 0, 3000, 0.0300f, 198, {600, 1000, 1500, 2000, 3000, 4000, 4900, 6500, 7300}, {0.66f, 0.73f, 0.80f, 0.86f, 0.94f, 0.99f, 1.00f, 0.95f, 0.80f}},
        {8, 3.993f, 800, 625, 720, 7000, 0.240f, 27.0f, 0.0098f, 1.45f, 4300, 0.0480f, 216, {600, 1000, 2000, 3000, 4500, 5500, 6300, 7000}, {0.78f, 0.85f, 0.93f, 0.98f, 1.00f, 0.99f, 0.95f, 0.87f}},
        {4, 1.340f, 155, 197, 1150, 10800, 0.052f, 9.5f, 0.0021f, 0, 3000, 0.0300f, 86, {600, 1500, 2500, 3500, 5000, 6500, 7200, 9500, 10800}, {0.58f, 0.70f, 0.80f, 0.87f, 0.94f, 0.99f, 1.00f, 0.95f, 0.82f}}}; // out of a motorcycle
    return list[size_t(k - 1)];
}
void exchange(CarData& d, int k) {
    const Swap& s = swapOf(k);
    EngineData& e = d.engine;
    const float before = 62 + e.displacement * 1000 * 36 + (e.boost > 0.05f ? 14.0f : 0.0f), more = s.mass - before; // kg
    d.frontShare = (d.mass * d.frontShare + more * (d.frontShare < 0.46f ? 0.06f : 0.93f)) / (d.mass + more); // where the engine is
    d.mass += more;
    const float grow = s.torque / e.torque, turns = s.limit / e.limit;
    e.cylinders = s.cylinders;
    e.displacement = s.litres * 0.001f;
    e.torque = s.torque, e.power = s.ps * 735.5f;
    e.idle = s.idle, e.limit = s.limit, e.inertia = s.inertia;
    e.dragConstant = s.drag, e.dragPerRpm = s.dragPerRpm;
    e.boost = s.boost, e.turboEnergy = s.turboEnergy, e.turbine = s.turbine;
    e.fillingRpm = s.rpm, e.filling = s.filling;
    // As much air as the largest torque needs, with a little to spare
    const float peak = s.boost > 0.05f ? 1 + s.boost * 0.97f : 1;
    e.air = (s.torque + s.drag + s.dragPerRpm * 4500) / peak * 1.012f;
    d.gearbox.converter *= grow;
    d.gearbox.final *= clamp(turns, 0.85f, k == 6 ? 1.70f : 1.25f) * (grow > 1.6f ? 0.86f : 1.0f); // longer behind an engine with much torque
    if (d.topSpeed > 60 || s.ps > 300) d.topSpeed = 460 / 3.6f; // the limiter was in the old control unit
}
} // namespace

CarData tuned(CarData d, const CarTuning& t) {
    if (t[Tune::Swap] && !d.engine.electric) exchange(d, t[Tune::Swap]);
    if (!d.engine.electric) {
        // Forced induction
        EngineData& e = d.engine;
        const float litres = e.displacement * 1000;
        const bool has = e.boost > 0.05f;
        auto gain = [&](float torque, float power) { e.torque *= torque, e.power *= power, d.gearbox.converter *= torque; };
        switch (t[Tune::Charger]) {
            case 1:
                e.super = has ? 0.32f : 0.58f;
                has ? gain(1.07f, 1.06f) : gain(1.42f, 1.44f);
                if (!has) e.air *= 1.03f;
                d.mass += 19;
                break;
            case 2:
                if (has) e.boost = (1 + e.boost) * 1.20f - 1, e.turboEnergy *= 1.9f, e.turbine *= 1.40f, gain(1.17f, 1.28f);
                else e.boost = 0.82f, e.turboEnergy = 980 * litres, e.turbine = 0.0120f * litres, gain(1.52f, 1.62f), e.air *= 1.02f;
                d.mass += has ? 6 : 26;
                break;
            case 3:
                if (has) e.boost = (1 + e.boost) * 1.12f - 1, e.turboEnergy *= 1.15f, e.turbine *= 1.08f, gain(1.12f, 1.15f);
                else e.boost = 0.62f, e.turboEnergy = 520 * litres, e.turbine = 0.0080f * litres, gain(1.44f, 1.44f), e.air *= 1.02f;
                d.mass += has ? 8 : 33;
                break;
            default: break;
        }
        const bool pressed = e.boost > 0.05f || e.super > 0.05f;
        const int cooler = t[Tune::Cooler];
        if (cooler && pressed) { // colder air is denser
            const float k = cooler == 1 ? 1.030f : 1.055f;
            gain(k, k), e.air *= k;
        }
        d.mass += cooler == 2 ? 11.0f : (cooler == 1 ? 6.0f : 0.0f);
        // The player's own programme
        if (t[Tune::Ecu]) {
            const EcuMap& m = t.ecu;
            const float more = float(m.boost) * 0.01f;
            float torque = 1, power = 1;
            if (pressed) {
                torque *= 1 + more * 0.62f, power *= 1 + more * 0.66f;
                e.boost = e.boost > 0.05f ? std::max((1 + e.boost) * (1 + more * 0.62f) - 1, 0.1f) : 0;
                e.super *= 1 + more;
            }
            const float spark = m.timing > 3 ? 0.027f - 0.012f * float(m.timing - 3) : 0.009f * float(m.timing), mix = 0.012f - sqr(float(m.mixture) - 3) * 0.00055f - 0.012f * float(m.mixture == 0);
            torque *= 1 + spark * 0.9f + mix, power *= 1 + spark * 1.15f + mix;
            gain(torque, power);
            e.air *= 1 + spark + std::max(mix, -0.05f);
            if (m.limit > 0) {
                e.fillingRpm.push_back(e.limit + float(m.limit)), e.filling.push_back(e.filling.back() * (1 - float(m.limit) * 0.00016f));
            }
            e.limit += float(m.limit);
            e.mixture = float(m.mixture) * 0.01f;
            e.response = float(m.response) * 0.5f;
            e.pops = std::max(e.pops, m.pops);
            e.strain = std::max(m.strain() - 0.16f * float(cooler), 0.0f);
            e.launch = float(m.launch);
            if (m.launch) d.launch = true;
            if (m.open && d.topSpeed > 40) d.topSpeed = 460 / 3.6f;
        }
        switch (t[Tune::Gearbox]) {
            case 1: d.gearbox.final *= 1.13f; break;
            case 2: d.gearbox.shiftTime *= 0.55f, d.gearbox.efficiency = std::min(d.gearbox.efficiency + 0.008f, 0.97f); break;
            case 3: { // seven gears close to each other
                const float first = d.gearbox.gears.front() * 0.80f, last = d.gearbox.gears.back() * 1.02f;
                d.gearbox.gears.clear();
                for (int i = 0; i < 7; i++) {
                    const float u = float(i) / 6;
                    d.gearbox.gears.push_back(first * std::pow(last / first, u * (1.12f - 0.12f * u)));
                }
                d.gearbox.shiftTime = 0.055f;
                d.gearbox.efficiency = std::min(d.gearbox.efficiency + 0.015f, 0.97f);
                d.mass -= 14;
                break;
            }
            default: break;
        }
    }
    // Engine: turbo engines gain far more than others
    const bool turbo = d.engine.boost > 0.05f && !d.engine.electric;
    static const float strongTurbo[] = {1, 1.14f, 1.26f, 1.42f}, strong[] = {1, 1.04f, 1.08f, 1.15f};
    float k = (turbo ? strongTurbo : strong)[t[Tune::Engine]];
    k *= 1 + 0.012f * float(t[Tune::Exhaust]);
    d.engine.torque *= k;
    d.engine.power *= k;
    if (turbo) d.engine.boost = (1 + d.engine.boost) * (1 + (k - 1) * 0.9f) - 1;
    d.engine.air *= turbo ? 1 + (k - 1) * 0.15f : k;
    d.gearbox.converter *= k;
    d.mass -= t[Tune::Exhaust] == 2 ? 14.0f : (t[Tune::Exhaust] == 1 ? 6.0f : 0.0f);
    if (t[Tune::Engine] > 1 && d.topSpeed > 60) d.topSpeed = std::max(d.topSpeed, 460 / 3.6f); // no electronic limit any more
    // Tyres, brakes, springs
    static const float grip[] = {1, 1.05f, 1.12f}, power[] = {1, 1.12f, 1.28f}, disc[] = {1, 1.05f, 1.35f}, spring[] = {1, 1.12f, 1.30f, 1.55f}, damper[] = {1, 1.10f, 1.28f, 1.50f};
    const float lower = tunedLower(t);
    for (CarData::Axle& a : d.axle) {
        a.tyre.gripX *= grip[t[Tune::Tyres]];
        a.tyre.gripY *= grip[t[Tune::Tyres]];
        a.brake *= power[t[Tune::Brakes]] * (1 + (grip[t[Tune::Tyres]] - 1) * 0.6f);
        a.discMass *= disc[t[Tune::Brakes]];
        a.spring *= spring[t[Tune::Height]];
        a.bar *= 1 + (spring[t[Tune::Height]] - 1) * 0.6f;
        a.bump *= damper[t[Tune::Height]];
        a.rebound *= damper[t[Tune::Height]];
        a.travelIn = std::max(a.travelIn - lower * 0.8f, 0.035f);
        a.travelOut = std::max(a.travelOut - lower * 0.3f, 0.045f);
        a.camber -= radians(18.0f * lower);
    }
    d.lower += lower;
    if (t[Tune::Fenders]) { // wheels further out: more grip in bends, more air to push away
        const Vec2 wide = tunedWider(t);
        d.axle[0].track += wide.x * 2, d.axle[1].track += wide.y * 2;
        for (CarData::Axle& a : d.axle) a.tyre.gripY *= 1 + 0.018f * float(t[Tune::Fenders]), a.tyre.gripX *= 1 + 0.008f * float(t[Tune::Fenders]);
        d.dragArea += 0.012f * float(t[Tune::Fenders]);
        d.half.x += wide.y;
    }
    if (t[Tune::Hood] == 1 || t[Tune::Hood] == 2) d.mass -= 9;
    if (t[Tune::Hood] >= 2) d.axle[0].lift -= 0.012f; // hot air leaves above instead of below
    if (t[Tune::Bumper]) d.axle[0].lift -= 0.022f, d.dragArea += 0.006f;
    // Air: pressed down instead of lifted
    if (t[Tune::Splitter]) d.axle[0].lift -= 0.055f, d.dragArea += 0.010f;
    if (t[Tune::Spoiler] == 1) d.axle[1].lift -= 0.050f, d.dragArea += 0.008f;
    if (t[Tune::Spoiler] == 2) d.axle[1].lift -= 0.260f, d.axle[0].lift += 0.030f, d.dragArea += 0.065f, d.mass += 5;
    if (t[Tune::Diffuser]) d.axle[1].lift -= 0.040f;
    if (t[Tune::Skirts]) d.axle[0].lift -= 0.010f, d.axle[1].lift -= 0.010f;
    if (t[Tune::Spoiler] == 3) d.axle[1].lift -= 0.330f, d.axle[0].lift += 0.055f, d.dragArea += 0.105f, d.mass += 11;
    // What was made for the Smart: it all weighs something and stands in the wind
    if (const int k = t[Tune::Kit]) {
        d.axle[0].lift -= k == 1 ? 0.030f : 0.045f, d.axle[1].lift -= k == 1 ? 0.024f : 0.038f, d.dragArea += k == 1 ? 0.010f : 0.042f, d.mass += k == 1 ? 16.0f : 34.0f;
        if (k == 2) {
            const Vec2 wide = tunedWider(t);
            d.axle[0].track += wide.x * 2, d.axle[1].track += wide.y * 2;
            for (CarData::Axle& a : d.axle) a.tyre.gripY *= 1.045f, a.tyre.gripX *= 1.02f;
            d.half.x += wide.y;
        }
    }
    static const float doors[] = {0, 9, 22}, boot[] = {0, 26, 64}, roof[] = {0, 15, 23}, wind[] = {0, 0.045f, 0.060f};
    const float behind = boot[t[Tune::BootSound]], ahead = t[Tune::NoseSound] ? 12.0f : 0.0f, side = doors[t[Tune::DoorSound]] + roof[t[Tune::RoofSound]], all = behind + ahead + side;
    if (all > 0) d.frontShare = (d.mass * d.frontShare + ahead * 1.05f + side * 0.5f + behind * 0.02f) / (d.mass + all), d.mass += all;
    d.dragArea += wind[t[Tune::RoofSound]];
    { // what hangs on the lorry: kg and square metres in the wind, of every option
        struct Load { Tune place; float mass[7], wind[7]; };
        static const Load loads[] = {{Tune::Bull, {0, 22, 58, 71, 76}, {0, 0.02f, 0.06f, 0.11f, 0.08f}}, {Tune::Lip, {0, 7, 4, 8}, {0, -0.05f, -0.05f, -0.05f}}, {Tune::RoofLamps, {0, 24, 33, 18, 46}, {0, 0.14f, 0.19f, 0.09f, 0.27f}},
                                     {Tune::Beacon, {0, 3, 6, 14}, {0, 0.03f, 0.06f, 0.08f}}, {Tune::Visor, {0, 2, 5, 0, 7}, {0, 0, 0, 0, 0.03f}}, {Tune::RoofBox, {0, 26, 38, 41}, {0, -0.16f, -0.24f, -0.10f}}, {Tune::Trumpets, {0, 6, 11}, {0, 0.03f, 0.06f}},
                                     {Tune::Antenna, {0, 1, 2}, {0, 0.01f, 0.03f}}, {Tune::Stacks, {0, 38, 74, 96, 74}, {0, 0.02f, 0.04f, 0.06f, 0.04f}}, {Tune::Deck, {0, 31, 44, 92}, {0, 0, 0.02f, 0.02f}}, {Tune::Rear, {0, 21, 21, 17}, {}},
                                     {Tune::Guards, {0, 4, 11, 2}, {}}, {Tune::Tanks, {0, 42, 42, -18, 36}, {0, 0.14f, 0.14f, 0, 0}}, {Tune::SideRail, {0, 34, 34, 41}, {0, 0.02f, 0.02f, 0.03f}}};
        for (const Load& l : loads) d.mass += l.mass[t[l.place]], d.dragArea += l.wind[t[l.place]];
    }
    if (t[Tune::Wheels]) // forged rims are lighter
        for (CarData::Axle& a : d.axle) a.unsprung -= 2.2f, a.inertia *= 0.95f;
    return d;
}

} // namespace gcs

#include "garage/CarTuning.h"

namespace gcs {

const TunePlace& tunePlace(Tune t) {
    static const std::vector<TunePlace> list = {
        {"engine", "Κινητήρας", "Engine", false, {{"εργοστασίου", "factory", 0}, {"Στάδιο 1: πρόγραμμα", "Stage 1: software", 1400}, {"Στάδιο 2: εισαγωγή, ψύξη", "Stage 2: intake, cooling", 4200}, {"Στάδιο 3: εσωτερικά, τούρμπο", "Stage 3: internals, turbos", 11500}}},
        {"exhaust", "Εξάτμιση", "Exhaust", false, {{"εργοστασίου", "factory", 0}, {"σπορ", "sports", 1600}, {"τιτανίου", "titanium", 5200}}},
        {"tyres", "Λάστιχα", "Tyres", false, {{"εργοστασίου", "factory", 0}, {"σπορ δρόμου", "sports, road", 900}, {"ημι-slick πίστας", "semi-slick, track", 1700}}},
        {"brakes", "Φρένα", "Brakes", false, {{"εργοστασίου", "factory", 0}, {"σπορ τακάκια, δίσκοι", "sports pads, discs", 1300}, {"μεγάλα, 6 έμβολα", "large, 6 pistons", 4600}}},
        {"height", "Ανάρτηση", "Suspension", false, {{"εργοστασίου", "factory", 0}, {"ελατήρια  -15 mm", "springs  -15 mm", 700}, {"ρυθμιζόμενη  -25 mm", "coilovers  -25 mm", 2300}, {"πίστας  -35 mm", "track  -35 mm", 4100}}},
        {"wheels", "Ζάντες", "Wheels", true, {{"εργοστασίου", "factory", 0}, {"σφυρήλατες, 5 διπλές", "forged, 5 twin spokes", 4200}, {"σφυρήλατες, πλέγμα Y", "forged, Y mesh", 4900}, {"πλατιές, 5 ακτίνες", "wide, 5 spokes", 3900}}},
        {"rims", "Χρώμα ζάντας", "Colour of the wheels", true, {{"σκούρο γκρι", "dark grey", 0}, {"μαύρο γυαλιστερό", "gloss black", 380}, {"ασημί", "silver", 380}, {"χρυσό", "gold", 420}, {"μπρονζέ ματ", "matt bronze", 420}, {"λευκό", "white", 380}}},
        {"calipers", "Δαγκάνες", "Brake calipers", true, {{"μπλε M", "M blue", 0}, {"κόκκινο", "red", 290}, {"κίτρινο", "yellow", 290}, {"μαύρο", "black", 290}, {"χρυσό", "gold", 340}}},
        {"finish", "Φινίρισμα βαφής", "Finish of the paint", true, {{"γυαλιστερό", "gloss", 0}, {"σατινέ", "satin", 1900}, {"ματ (frozen)", "matt (frozen)", 2600}}},
        {"tint", "Φιμέ τζάμια", "Window tint", true, {{"χωρίς", "none", 0}, {"ελαφρύ", "light", 220}, {"μεσαίο", "medium", 260}, {"σκούρο", "dark", 300}}},
        {"splitter", "Εμπρός σπλίτερ", "Front splitter", true, {{"χωρίς", "none", 0}, {"ανθρακόνημα", "carbon fibre", 1450}}},
        {"skirts", "Πλαϊνά", "Side skirts", true, {{"εργοστασίου", "factory", 0}, {"ανθρακόνημα", "carbon fibre", 1250}}},
        {"spoiler", "Αεροτομή", "Spoiler", true, {{"χωρίς", "none", 0}, {"χείλος, ανθρακόνημα", "lip, carbon fibre", 750}, {"πίστας, ανθρακόνημα", "track wing, carbon fibre", 3400}}},
        {"diffuser", "Διαχύτης", "Rear diffuser", true, {{"εργοστασίου", "factory", 0}, {"ανθρακόνημα", "carbon fibre", 1150}}},
        {"tips", "Απολήξεις εξάτμισης", "Exhaust tips", true, {{"ατσάλι", "steel", 0}, {"μαύρες", "black", 240}, {"μπλε τιτάνιο", "blue titanium", 480}}},
        {"ambient", "Φως καμπίνας", "Cabin light", true, {{"μπλε", "blue", 0}, {"λευκό", "white", 160}, {"κόκκινο", "red", 160}, {"πορτοκαλί", "orange", 160}, {"πράσινο", "green", 160}, {"μωβ", "purple", 160}}},
    };
    return list[size_t(t)];
}

bool tuneFits(Tune t, const CarData& data, const std::string& car) {
    if (tunePlace(t).look) return car == "bmw_m4_competition_2022" || (car == "bmw_m3_e46_2003" && (t == Tune::RimColour || t == Tune::Calipers || t == Tune::Finish || t == Tune::Tint || t == Tune::Tips || t == Tune::Ambient));
    return t != Tune::Exhaust || !data.engine.electric;
}

namespace {
double scale(Tune t, const CarData& data) { // parts for a strong and heavy car cost more than those for a small one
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

float tunedLower(const CarTuning& t) {
    static const float lower[] = {0, 0.015f, 0.025f, 0.035f};
    return lower[t[Tune::Height]];
}

CarData tuned(CarData d, const CarTuning& t) {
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
    if (t[Tune::Engine] > 1 && d.topSpeed > 60) d.topSpeed = std::max(d.topSpeed, 290 / 3.6f); // no electronic limit any more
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
    // Air: pressed down instead of lifted
    if (t[Tune::Splitter]) d.axle[0].lift -= 0.055f, d.dragArea += 0.010f;
    if (t[Tune::Spoiler] == 1) d.axle[1].lift -= 0.050f, d.dragArea += 0.008f;
    if (t[Tune::Spoiler] == 2) d.axle[1].lift -= 0.260f, d.axle[0].lift += 0.030f, d.dragArea += 0.065f, d.mass += 5;
    if (t[Tune::Diffuser]) d.axle[1].lift -= 0.040f;
    if (t[Tune::Skirts]) d.axle[0].lift -= 0.010f, d.axle[1].lift -= 0.010f;
    if (t[Tune::Wheels]) // forged rims are lighter
        for (CarData::Axle& a : d.axle) a.unsprung -= 2.2f, a.inertia *= 0.95f;
    return d;
}

} // namespace gcs

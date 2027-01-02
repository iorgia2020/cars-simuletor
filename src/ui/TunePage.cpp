// The screen of the workshop: the car large in the middle, below it cards with pictures, on the right the basket with everything that was chosen
#include "assets/AssetManager.h"
#include "core/Ini.h"
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include "vehicle/CarRenderer.h"

namespace gcs {
using namespace look;

namespace {
constexpr int kPaint = -1, kLeather = -2; // places that are not in the list of the parts

struct Group {
    const char *picture, *greek, *english, *greekText, *englishText;
    uint32_t colour;
    UIManager::Side side;
    std::vector<int> places;
};
const std::vector<Group>& groups() {
    static const std::vector<Group> list = {
        {"group_fit", "Στήσιμο", "Fitment", "ύψος, φαρδιά φτερά, λάστιχα, φρένα", "height, wide wings, tyres, brakes", 0x5B6B7F, UIManager::Side::Flank, {int(Tune::Height), int(Tune::Fenders), int(Tune::Tyres), int(Tune::Brakes)}},
        {"group_look", "Εμφάνιση", "Body parts", "κιτ, προφυλακτήρες, αεροτομές, φιμέ", "kits, bumpers, spoilers, window tint", 0x1FA58C, UIManager::Side::Front,
         {int(Tune::Kit), int(Tune::Hood), int(Tune::Bumper), int(Tune::Splitter), int(Tune::Skirts), int(Tune::Spoiler), int(Tune::Diffuser), int(Tune::Tips), int(Tune::Tint)}},
        {"group_upgrades", "Αναβαθμίσεις", "Upgrades", "κινητήρας, turbo, εξάτμιση, ECU, κιβώτιο", "engine, turbo, exhaust, ECU, gearbox", 0xA23CC8, UIManager::Side::Free,
         {int(Tune::Swap), int(Tune::Engine), int(Tune::Charger), int(Tune::Cooler), int(Tune::Exhaust), int(Tune::Ecu), int(Tune::Gearbox)}},
        {"group_wheels", "Ζάντες", "Wheels", "σχέδιο, χρώμα και δαγκάνες", "design, colour and calipers", 0x7C8896, UIManager::Side::Wheel, {int(Tune::Wheels), int(Tune::RimColour), int(Tune::Calipers)}},
        {"group_paint", "Βαφείο", "Paint booth", "χρώμα και φινίρισμα", "colour and finish", 0xE0563C, UIManager::Side::Free, {kPaint, int(Tune::Frame), int(Tune::Finish)}},
        {"group_cabin", "Καμπίνα", "Cabin", "δέρμα και φως", "leather and light", 0xC98A2B, UIManager::Side::Cabin, {kLeather, int(Tune::Ambient)}},
        {"group_sound", "Ήχος και νέον", "Sound and neon", "ηχεία, κόρνα, φώτα κάτω από το αυτοκίνητο", "loudspeakers, horn, lights below the car", 0xE02F9E, UIManager::Side::Free, // kSoundGroup
         {int(Tune::DoorSound), int(Tune::BootSound), int(Tune::NoseSound), int(Tune::RoofSound), int(Tune::Neon), int(Tune::Horn)}},
        {"lorry_front", "Φορτηγό: μπροστά", "Lorry: front", "μπάρες, γρίλια, αντηλιακό, γράμματα", "bars, grille, visor, letters", 0xC0392B, UIManager::Side::Front,
         {int(Tune::Bull), int(Tune::Grille), int(Tune::Letters), int(Tune::Lip), int(Tune::Visor), int(Tune::Mirrors), int(Tune::Sign)}},
        {"lorry_roof", "Φορτηγό: οροφή, φώτα", "Lorry: roof and lights", "προβολείς, φάροι, τρομπέτες, αεροτομή", "lamps, beacons, trumpets, deflector", 0xD9912B, UIManager::Side::Front,
         {int(Tune::RoofLamps), int(Tune::Beacon), int(Tune::Marker), int(Tune::Trumpets), int(Tune::RoofBox), int(Tune::Antenna)}},
        {"lorry_side", "Φορτηγό: πλάι, πίσω", "Lorry: sides and rear", "εξατμίσεις, ντεπόζιτα, σχέδια, φτερά", "stacks, tanks, graphics, mudguards", 0x2B7FD9, UIManager::Side::Flank,
         {int(Tune::Stacks), int(Tune::Tanks), int(Tune::SideRail), int(Tune::Stripes), int(Tune::Deck), int(Tune::Guards), int(Tune::Rear), int(Tune::Flaps), int(Tune::Nuts)}},
    };
    return list;
}
UIManager::Side sideOf(int place) {
    switch (place) {
        case int(Tune::Hood):
        case int(Tune::Grille): case int(Tune::Letters): case int(Tune::Bull): case int(Tune::Lip): case int(Tune::Visor): case int(Tune::Sign): case int(Tune::Mirrors):
        case int(Tune::RoofLamps): case int(Tune::Beacon): case int(Tune::Marker): case int(Tune::Trumpets): case int(Tune::RoofBox): case int(Tune::Antenna):
        case int(Tune::Kit):
        case int(Tune::NoseSound):
        case int(Tune::Horn):
        case int(Tune::Bumper):
        case int(Tune::Splitter):
        case int(Tune::Swap):
        case int(Tune::Charger):
        case int(Tune::Cooler): return UIManager::Side::Front;
        case int(Tune::Nuts):
        case int(Tune::Wheels):
        case int(Tune::RimColour):
        case int(Tune::Calipers):
        case int(Tune::Brakes):
        case int(Tune::Tyres): return UIManager::Side::Wheel;
        case int(Tune::Tanks): case int(Tune::SideRail): case int(Tune::Stripes): case int(Tune::Stacks):
        case int(Tune::Tint):
        case int(Tune::Frame):
        case int(Tune::DoorSound):
        case int(Tune::Neon):
        case int(Tune::Fenders):
        case int(Tune::Skirts):
        case int(Tune::Height): return UIManager::Side::Flank;
        case int(Tune::Deck): case int(Tune::Guards): case int(Tune::Rear): case int(Tune::Flaps):
        case int(Tune::Spoiler):
        case int(Tune::BootSound):
        case int(Tune::Diffuser):
        case int(Tune::Tips):
        case int(Tune::Exhaust): return UIManager::Side::Rear;
        case int(Tune::Ambient):
        case kLeather: return UIManager::Side::Cabin;
        default: return UIManager::Side::Free;
    }
}
Colour swatchOf(Tune t, int option) { // colours of rims, calipers and lamps; alpha 0: none
    static const uint32_t rims[] = {0x3A3D41, 0x0C0D0F, 0xC9CDD2, 0xC79A3E, 0x9A6B42, 0xF2F2F0, 0xDDE2E6, 0xE85A95, 0x86DE22}, calipers[] = {0x1F5FB4, 0xC0201C, 0xE4BE1E, 0x141416, 0xC79A3E}, lights[] = {0x2E7DFF, 0xF4F6FF, 0xFF2A22, 0xFF8A1E, 0x2BD862, 0xA03CFF},
                          frames[] = {0xA9ADB2, 0x121315, 0, 0xEFEFEC, 0xC99A3C, 0xE85A95, 0x86DE22};
    auto pick = [&](const uint32_t* list, size_t n) { return size_t(option) < n ? Colour::hex(list[size_t(option)]) : Colour{0, 0, 0, 0}; };
    if (t == Tune::RimColour) return pick(rims, std::size(rims));
    if (t == Tune::Calipers) return pick(calipers, std::size(calipers));
    if (t == Tune::Ambient) return pick(lights, std::size(lights));
    if (t == Tune::Frame && option != 2) return pick(frames, std::size(frames));
    return {0, 0, 0, 0};
}
std::string upper(const std::string& s) { // Greek capitals without accents, for headings
    static const std::pair<const char*, const char*> letters[] = {{"ά", "Α"}, {"έ", "Ε"}, {"ή", "Η"}, {"ί", "Ι"}, {"ό", "Ο"}, {"ύ", "Υ"}, {"ώ", "Ω"}, {"ϊ", "Ι"}, {"ΐ", "Ι"}, {"ϋ", "Υ"}, {"α", "Α"}, {"β", "Β"}, {"γ", "Γ"}, {"δ", "Δ"}, {"ε", "Ε"},
                                                                  {"ζ", "Ζ"}, {"η", "Η"}, {"θ", "Θ"}, {"ι", "Ι"}, {"κ", "Κ"}, {"λ", "Λ"}, {"μ", "Μ"}, {"ν", "Ν"}, {"ξ", "Ξ"}, {"ο", "Ο"}, {"π", "Π"}, {"ρ", "Ρ"}, {"σ", "Σ"}, {"ς", "Σ"}, {"τ", "Τ"},
                                                                  {"υ", "Υ"}, {"φ", "Φ"}, {"χ", "Χ"}, {"ψ", "Ψ"}, {"ω", "Ω"}, {"Ά", "Α"}, {"Έ", "Ε"}, {"Ή", "Η"}, {"Ί", "Ι"}, {"Ό", "Ο"}, {"Ύ", "Υ"}, {"Ώ", "Ω"}};
    std::string r;
    for (size_t i = 0; i < s.size();) {
        const size_t n = uint8_t(s[i]) < 0x80 ? 1 : (uint8_t(s[i]) < 0xE0 ? 2 : 3);
        std::string one = s.substr(i, n);
        if (n == 1) one[0] = char(std::toupper(uint8_t(one[0])));
        else
            for (auto& [small, large] : letters)
                if (one == small) one = large;
        r += one, i += n;
    }
    return r;
}
} // namespace

void UIManager::pictures(AssetManager& assets) {
    Ini f;
    if (!f.load(files::data("ui/tune_cards.ini"))) return log::warn("data/ui/tune_cards.ini is missing: the workshop has no pictures");
    m_cards = assets.texture("tune_cards");
    m_cardColumns = std::max(1, f.integer("cards", "columns", 8)), m_cardRows = std::max(1, f.integer("cards", "rows", m_cardColumns));
    for (const std::string& name : f.names("cells")) m_cardOf[name] = f.integer("cells", name, 0);
}

bool UIManager::cardPicture(const std::string& name, float x, float y, float w, float h, Colour c) {
    auto it = m_cardOf.find(name);
    if (it == m_cardOf.end() || !m_cards || !m_cards->srv) return false;
    const float n = float(m_cardColumns), rows = float(m_cardRows), u = float(it->second % m_cardColumns), v = float(it->second / m_cardColumns), half = 0.6f / 256;
    // the cell is square: the part of it that fits the place
    const float cut = clamp((1 - h / std::max(w, 1.0f)) * 0.5f, 0, 0.45f), side = clamp((1 - w / std::max(h, 1.0f)) * 0.5f, 0, 0.45f);
    m_draw.image(m_cards->srv, x, y, w, h, c, {(u + half + side) / n, (v + half + cut) / rows}, {(u + 1 - half - side) / n, (v + 1 - half - cut) / rows});
    return true;
}

void UIManager::tunePage(UiContext& c, float dt) {
    GarageSystem& g = c.garage;
    const float s = m_s;
    if (m_own < 0) m_own = g.activeIndex(); // from the main page: the car that is driven
    m_own = std::clamp(m_own, 0, int(g.cars().size()) - 1);
    OwnedCar& q = g.cars()[size_t(m_own)];
    const CarOffer& o = g.catalogue().get(q.id);
    if (m_tryCar != m_own) m_tryCar = m_own, m_tryPaint = q.paint, m_tryLeather = q.leather, m_try = q.tuning, m_group = -1, m_place = kNoPlace;
    const bool detailed = CarCatalogue::detailed(q.id);
    auto fits = [&](int place) { return place == kPaint || (place == kLeather ? detailed : tuneFits(Tune(place), o.data, q.id)); };
    auto placeName = [&](int place) { return place == kPaint ? tr("Χρώμα", "Paint") : (place == kLeather ? tr("Δέρμα", "Leather") : tr(tunePlace(Tune(place)).greek, tunePlace(Tune(place)).english)); };
    std::vector<Colour> paints, leathers;
    std::vector<std::string> paintNames, leatherNames;
    if (detailed) {
        for (const CarPaint& p : carPaints(q.id)) paints.push_back(Colour::linear(p.colour)), paintNames.push_back(p.name);
        for (const CarLeather& p : carLeathers(q.id)) leathers.push_back(Colour::linear(p.colour)), leatherNames.push_back(p.name);
    } else {
        for (const StreetPaint& p : streetPaints()) paints.push_back(Colour::linear(p.colour)), paintNames.push_back(tr(p.greek, p.english));
    }
    m_tryPaint = std::clamp(m_tryPaint, 0, int(paints.size()) - 1);

    // ------------------------------------------------ frame of the picture
    const float bottom = m_h - 74 * s, high = 300 * s, top = bottom - high, left = 56 * s, right = m_w - 56 * s;
    const float cardW = 186 * s, gapX = 14 * s, basketW = 316 * s, basketX = right - basketW;
    const Colour dark = Colour::hex(0x070A0F, 0.93f * m_open), clear = Colour::hex(0x070A0F, 0);
    m_draw.fill(0, top - 330 * s, m_w, 330 * s, clear, clear, dark.fade(0.72f), dark.fade(0.72f));
    m_draw.fill(0, top, m_w, m_h - top, dark.fade(0.72f), dark.fade(0.72f), dark, dark);
    m_draw.fill(0, 0, m_w, 190 * s, dark.fade(0.62f), dark.fade(0.62f), clear, clear);

    float from = 0, until = m_w; // cards outside of this are cut off
    auto card = [&](float x, float w, const std::string& name, const std::string& text, const std::string& below, const std::string& mark, Colour glowColour, bool chosen, const std::function<void(float, float, float, float)>& picture) {
        float glow;
        bool focus;
        const bool hit = m_menu.tile(x, top, w, high, glow, focus);
        const float up = 8 * s * glow, y = top - up, x0 = std::max(x, from), x1 = std::min(x + w, until);
        m_draw.clip(from, top - 40 * s, until - from, high + 80 * s);
        m_draw.shadow(x, y + 8 * s, w, high, Colour{0, 0, 0, 0.55f * m_open}, 10 * s, 22 * s);
        const Colour base = Colour::hex(0x10151D, 0.93f), lit = mix(base, Colour{glowColour.r, glowColour.g, glowColour.b, 0.95f}, 0.26f + 0.50f * glow);
        m_draw.box(x, y, w, high, lit, mix(lit, base, 0.25f), base, base, 10 * s);
        const float ph = high - 132 * s;
        picture(x + 10 * s, y + 74 * s, w - 20 * s, ph);
        m_draw.clip(x0, y, std::max(x1 - x0, 0.0f), high);
        float letters = 20 * s;
        while (letters > 13 * s && m_draw.width(Font::Strong, letters, name) > w - 26 * s) letters -= 0.5f * s;
        const bool two = letters <= 13 * s && m_draw.width(Font::Strong, letters, name) > w - 26 * s; // long names take two lines
        if (two) m_draw.paragraph(Font::Strong, 14.5f * s, x + 14 * s, y + 11 * s, w - 26 * s, name, kWhite, 1.18f);
        else m_draw.text(Font::Strong, letters, x + 14 * s, y + 16 * s + (20 * s - letters) * 0.4f, name, kWhite);
        m_draw.paragraph(Font::Text, 14 * s, x + 14 * s, y + (two ? 50 : 40) * s, w - 26 * s, text, kSoft, 1.25f);
        m_draw.box(x + 14 * s, y + high - 46 * s, w - 28 * s, 1 * s, Colour{1, 1, 1, 0.12f + 0.2f * glow});
        m_draw.text(Font::Strong, 16 * s, x + 14 * s, y + high - 32 * s, below, mix(kSoft, kWhite, glow));
        if (mark.empty()) { // an arrow
            const float ax = x + w - 24 * s, ay = y + high - 26 * s, k = 5 * s;
            m_draw.line(ax - 16 * s, ay, ax, ay, 1.6f * s, mix(kFaint, kWhite, glow));
            m_draw.line(ax - k, ay - k, ax, ay, 1.6f * s, mix(kFaint, kWhite, glow)), m_draw.line(ax - k, ay + k, ax, ay, 1.6f * s, mix(kFaint, kWhite, glow));
        } else m_draw.text(Font::Strong, 14 * s, x + w - 14 * s, y + high - 31 * s, mark, kAccent, Align::Right);
        m_draw.clip(from, top - 40 * s, until - from, high + 80 * s);
        if (chosen) m_draw.frame(x, y, w, high, kAccent, 10 * s, 2.5f * s);
        else if (glow > 0.02f) m_draw.frame(x, y, w, high, kWhite.fade(0.75f * glow), 10 * s, 1.5f * s);
        m_draw.noClip();
        return std::pair<bool, bool>(hit, focus);
    };
    auto swatch = [&](Colour k) {
        return [this, k, s](float x, float y, float w, float h) { // a glossy ball of this colour
            const float r = std::min(w, h) * 0.40f, cx = x + w / 2, cy = y + h / 2;
            m_draw.shadow(cx - r * 0.9f, cy + r * 0.75f, r * 1.8f, r * 0.35f, Colour{0, 0, 0, 0.6f}, r * 0.17f, 14 * s);
            m_draw.box(cx - r, cy - r, 2 * r, 2 * r, mix(k, kWhite, 0.28f), mix(k, kWhite, 0.10f), mix(k, Colour{0, 0, 0, 1}, 0.25f), mix(k, Colour{0, 0, 0, 1}, 0.55f), r);
            m_draw.box(cx - r * 0.62f, cy - r * 0.78f, r * 0.72f, r * 0.42f, Colour{1, 1, 1, 0.50f}, Colour{1, 1, 1, 0.20f}, Colour{1, 1, 1, 0.12f}, Colour{1, 1, 1, 0.02f}, r * 0.20f);
        };
    };

    auto nothing = [this, s](float x, float y, float w, float h) { // the place stays empty
        const float r = std::min(w, h) * 0.24f, cx = x + w / 2, cy = y + h / 2, k = r * 0.68f;
        m_draw.ring(cx, cy, r, 5 * s, -3.1416f, 3.1416f, kFaint), m_draw.line(cx - k, cy + k, cx + k, cy - k, 5 * s, kFaint);
    };

    // ------------------------------------------------ left: the workshop, repairs, fitment
    const float shopY = top - 214 * s, shopW = 2 * cardW + gapX;
    m_draw.box(left, shopY, shopW, 150 * s, Colour::hex(0x0D1219, 0.92f), Colour::hex(0x1C2430, 0.92f), Colour::hex(0x0B0F15, 0.92f), Colour::hex(0x121821, 0.92f), 10 * s);
    m_draw.clip(left, shopY, shopW, 150 * s);
    cardPicture("mechanic", left, shopY, 150 * s, 150 * s);
    m_draw.fill(left + 96 * s, shopY, 54 * s, 150 * s, Colour::hex(0x131922, 0), Colour::hex(0x131922, 1), Colour::hex(0x10151D, 0), Colour::hex(0x10151D, 1));
    const std::string shop = c.shop == 2 && !c.shopName.empty() ? upper(c.shopName) : (c.shop == 2 ? tr("ΣΥΝΕΡΓΕΙΟ", "WORKSHOP") : tr("ΤΟ ΓΚΑΡΑΖ ΣΟΥ", "YOUR GARAGE"));
    float size = 30 * s;
    while (size > 15 * s && m_draw.width(Font::Title, size, shop) > shopW - 186 * s) size -= 1 * s;
    m_draw.text(Font::Text, 13 * s, left + 166 * s, shopY + 34 * s, tr("ΜΕΤΑΤΡΟΠΕΣ · ΒΑΦΗ · SERVICE", "TUNING · PAINT · SERVICE"), kAccent);
    m_draw.text(Font::Title, size, left + 166 * s, shopY + 60 * s, shop, kWhite);
    m_draw.text(Font::Text, 16 * s, left + 166 * s, shopY + 104 * s, o.title, kSoft);
    m_draw.noClip();
    m_draw.paragraph(Font::Text, 15 * s, left, shopY + 160 * s, shopW, tr("Διάλεξε κομμάτια, δες τα πάνω στο αυτοκίνητο και πλήρωσε στο τέλος.", "Choose parts, see them on the car and pay at the end."), kWhite, 1.3f);

    if (m_tuneAsk >= 0) m_menu.choose(m_tuneAsk), m_tuneAsk = -1; // a page that has just been opened: its first card, or what is mounted
    int wish = m_group; // changed by the cards
    m_side = m_group >= 0 ? (m_place != kNoPlace ? sideOf(m_place) : groups()[size_t(m_group)].side) : Side::Free;
    CarTuning seen = m_try;
    int seenPaint = m_tryPaint, seenLeather = m_tryLeather;
    {
        const bool broken = q.condition < 0.995f || q.damage.any() || q.tyreWear() > 0.08f;
        auto r = card(left, cardW, tr("Service", "Service"), tr("επισκευή, καινούρια λάστιχα", "repairs, new tyres"), broken ? format("%.0f %%", double(q.condition * 100)) : tr("όλα καλά", "all is well"), "", Colour::hex(0x3E6A4C), false,
                      [&](float x, float y, float w, float h) { cardPicture("service", x, y, w, h); });
        if (r.first) {
            if (c.shop == 2) to(Page::Workshop);
            else send(Event::ToWorkshop), message(tr("Πάμε στο κοντινότερο συνεργείο", "To the nearest workshop"), 3);
        }
        const Group& fit = groups()[0];
        r = card(left + cardW + gapX, cardW, tr(fit.greek, fit.english), tr(fit.greekText, fit.englishText), tr("Άνοιξε", "Open"), "", Colour::hex(fit.colour), m_group == 0, [&](float x, float y, float w, float h) { cardPicture(fit.picture, x, y, w, h); });
        if (r.first) wish = 0;
        if (r.second && m_group < 0) m_side = fit.side;
    }

    // ------------------------------------------------ middle: groups, places, options
    const float midX = left + shopW + 44 * s, midW = basketX - 44 * s - midX;
    struct Entry {
        std::string name, text, below, mark;
        Colour colour;
        bool chosen;
        std::function<void(float, float, float, float)> picture;
        std::function<void()> focus, accept;
    };
    std::vector<Entry> list;
    const bool career = g.career();
    auto priceText = [&](double v) { return !career ? tr("δωρεάν", "free") : (v <= 0 ? "0 €" : euro(v)); };
    auto image = [&](const std::string& a, const std::string& b, const std::string& d = "") {
        return [this, a, b, d](float x, float y, float w, float h) { cardPicture(a, x, y, w, h) || cardPicture(b, x, y, w, h) || cardPicture(d, x, y, w, h); };
    };
    std::string path = tr("Μετατροπές", "Tuning");
    if (m_group < 0) {
        for (size_t i = 0; i < groups().size() * 2; i++) { // those of the lorry first, when it is the car
            const size_t k = i % groups().size();
            const Group& u = groups()[k];
            if (!k || std::string_view(u.picture).starts_with("lorry") != (i < groups().size())) continue;
            if (std::none_of(u.places.begin(), u.places.end(), fits)) continue;
            list.push_back({tr(u.greek, u.english), tr(u.greekText, u.englishText), tr("Άνοιξε", "Open"), "", Colour::hex(u.colour), false, image(u.picture, ""), [this, &u] { m_side = u.side; }, [&wish, k] { wish = int(k); }});
        }
    } else if (m_place == kNoPlace) {
        const Group& u = groups()[size_t(m_group)];
        path = tr(u.greek, u.english);
        for (int p : u.places) {
            if (!fits(p)) continue;
            const std::string id = p == kPaint ? "paint" : (p == kLeather ? "leather" : tunePlace(Tune(p)).id);
            std::string now = p == kPaint ? paintNames[size_t(m_tryPaint)] : (p == kLeather ? leatherNames[size_t(std::clamp(m_tryLeather, 0, int(leatherNames.size()) - 1))] : tr(tunePlace(Tune(p)).options[size_t(m_try[Tune(p)])].greek, tunePlace(Tune(p)).options[size_t(m_try[Tune(p)])].english));
            const bool changed = p == kPaint ? m_tryPaint != q.paint : (p == kLeather ? m_tryLeather != q.leather : m_try[Tune(p)] != q.tuning[Tune(p)]);
            auto picture = p == kPaint ? std::function<void(float, float, float, float)>(swatch(paints[size_t(m_tryPaint)]))
                                       : (p == kLeather ? std::function<void(float, float, float, float)>(swatch(leathers[size_t(std::clamp(m_tryLeather, 0, int(leathers.size()) - 1))])) : image(id + "_" + std::to_string(m_try[Tune(p)]), id, u.picture));
            list.push_back({placeName(p), now, tr("Διάλεξε", "Choose"), "", Colour::hex(u.colour), changed, picture, [this, p] { m_side = sideOf(p); }, [this, p] { m_place = p; }});
        }
    } else {
        const Group& u = groups()[size_t(m_group)];
        path = tr(u.greek, u.english) + std::string("  /  ") + placeName(m_place);
        const int p = m_place;
        if (p == kPaint || p == kLeather) {
            const auto& colours = p == kPaint ? paints : leathers;
            const auto& names = p == kPaint ? paintNames : leatherNames;
            int &tried = p == kPaint ? m_tryPaint : m_tryLeather, &shown = p == kPaint ? seenPaint : seenLeather;
            const int mounted = p == kPaint ? q.paint : q.leather;
            for (size_t k = 0; k < colours.size(); k++)
                list.push_back({names[k], int(k) == mounted ? tr("όπως είναι τώρα", "as it is now") : priceText(p == kPaint ? GarageSystem::kPaintPrice : GarageSystem::kLeatherPrice), int(k) == tried ? tr("Διαλεγμένο", "Chosen") : tr("Βάλ' το", "Take it"), int(k) == tried ? "OK" : "", colours[k],
                                int(k) == tried, swatch(colours[k]), [&shown, k] { shown = int(k); }, [&tried, k] { tried = int(k); }});
        } else {
            const Tune t = Tune(p);
            const TunePlace& w = tunePlace(t);
            for (size_t k = 0; k < w.options.size(); k++) {
                if (!tuneFits(t, int(k), o.data, q.id)) continue;
                CarTuning one = q.tuning;
                one[t] = int(k);
                const Colour own = t == Tune::Frame && k == 2 ? paints[size_t(m_tryPaint)] : swatchOf(t, int(k));
                const std::string id = w.id;
                list.push_back({tr(w.options[k].greek, w.options[k].english), int(k) == q.tuning[t] ? tr("πάνω στο αυτοκίνητο", "on the car now") : priceText(tunePrice(q.tuning, one, o.data)), int(k) == m_try[t] ? tr("Διαλεγμένο", "Chosen") : tr("Βάλ' το", "Take it"),
                                int(k) == m_try[t] ? "OK" : "", own.a > 0 ? own : Colour::hex(u.colour), int(k) == m_try[t], own.a > 0 ? std::function<void(float, float, float, float)>(swatch(own)) : (k == 0 && !m_cardOf.count(id + "_0") && std::string(w.options[0].english) == "none" ? std::function<void(float, float, float, float)>(nothing) : image(id + "_" + std::to_string(k), id, u.picture)),
                                [&seen, t, k] { seen[t] = int(k); }, [this, t, k] { m_try[t] = int(k); }});
            }
            if (t == Tune::Ecu && m_try[t])
                list.push_back({tr("Γράψε το χάρτη", "Write the map"), m_try.ecu == EcuMap() ? tr("τώρα: εργοστασίου", "now: factory") : tr("τώρα: δικός σου", "now: your own"), tr("Άνοιξε", "Open"), "", Colour::hex(u.colour), false, image("ecu_map", "ecu"), [] {}, [this] { to(Page::Ecu); }});
        }
    }
    // the row of cards, moved so that the chosen one is seen
    const int count = int(list.size()), fitting = std::max(1, int((midW + gapX) / (cardW + gapX)));
    const int focused = std::clamp(m_menu.focus() - 2, 0, std::max(count - 1, 0));
    const float whole = float(count) * (cardW + gapX) - gapX, wanted = whole <= midW ? 0 : clamp(float(focused) * (cardW + gapX) - midW * 0.5f + cardW * 0.5f, 0.0f, whole - midW);
    m_tuneShift = m_tuneFresh ? wanted : damp(m_tuneShift, wanted, 0.07f, dt);
    m_tuneFresh = false;
    const float startX = whole <= midW ? midX + (midW - whole) * 0.5f : midX - m_tuneShift;
    const float lineY = top - 34 * s;
    const float pw = m_draw.text(Font::Strong, 18 * s, midX + (m_group >= 0 ? 22 * s : 0), lineY - 7 * s, path, kWhite) + (m_group >= 0 ? 22 * s : 0);
    if (m_group >= 0) {
        const float ax = midX + 4 * s, ay = lineY;
        m_draw.line(ax + 6 * s, ay - 7 * s, ax, ay, 2 * s, kAccent), m_draw.line(ax + 6 * s, ay + 7 * s, ax, ay, 2 * s, kAccent);
    }
    const std::string much = count > fitting ? format("%d / %d", focused + 1, count) : "";
    const float mw = much.empty() ? 0 : m_draw.width(Font::Text, 16 * s, much) + 16 * s;
    m_draw.box(midX + pw + 18 * s, lineY - 0.5f * s, std::max(midW - pw - 18 * s - mw, 0.0f), 1 * s, Colour{1, 1, 1, 0.28f});
    if (!much.empty()) m_draw.text(Font::Text, 16 * s, midX + midW, lineY - 6 * s, much, kSoft, Align::Right);
    std::function<void()> accepted;
    from = midX - 6 * s, until = midX + midW + 6 * s;
    for (int k = 0; k < count; k++) {
        const float x = startX + float(k) * (cardW + gapX);
        const Entry& e = list[size_t(k)];
        if (x + cardW < midX - 2 * s || x > midX + midW + 2 * s) { // only its place in the order
            float glow;
            bool focus;
            m_menu.tile(-10000, top, cardW, high, glow, focus);
            if (focus) e.focus();
            continue;
        }
        const auto r = card(x, cardW, e.name, e.text, e.below, e.mark, e.colour, e.chosen, e.picture);
        if (r.second) e.focus();
        if (r.first) accepted = e.accept;
    }

    from = 0, until = m_w;

    // ------------------------------------------------ right: the basket
    struct Item {
        std::string picture, other, place, name;
        double price;
        Colour colour;
        std::function<void()> remove;
    };
    std::vector<Item> basket;
    if (m_tryPaint != q.paint) basket.push_back({"", "", tr("Βαφή", "Paint"), paintNames[size_t(m_tryPaint)], GarageSystem::kPaintPrice, paints[size_t(m_tryPaint)], [&] { m_tryPaint = q.paint; }});
    if (m_tryLeather != q.leather) basket.push_back({"", "", tr("Δέρμα", "Leather"), leatherNames[size_t(m_tryLeather)], GarageSystem::kLeatherPrice, leathers[size_t(m_tryLeather)], [&] { m_tryLeather = q.leather; }});
    for (int k = 0; k < kTunes; k++) {
        const Tune t = Tune(k);
        if (m_try[t] == q.tuning[t]) continue;
        CarTuning one = q.tuning;
        one[t] = m_try[t];
        const TunePlace& w = tunePlace(t);
        basket.push_back({std::string(w.id) + "_" + std::to_string(m_try[t]), w.id, tr(w.greek, w.english), tr(w.options[size_t(m_try[t])].greek, w.options[size_t(m_try[t])].english), tunePrice(q.tuning, one, o.data), swatchOf(t, m_try[t]), [this, &q, t] { m_try[t] = q.tuning[t]; }});
    }
    const bool ecuOnly = basket.empty() && !(m_try.ecu == q.tuning.ecu) && m_try[Tune::Ecu];
    if (ecuOnly) basket.push_back({"ecu_map", "ecu", tr("Εγκέφαλος (ECU)", "Control unit"), tr("νέο πρόγραμμα", "new programme"), 0, {0, 0, 0, 0}, [&] { m_try.ecu = q.tuning.ecu; }});
    double sum = 0;
    for (const Item& i : basket) sum += i.price;
    if (!career) sum = 0;
    const float rowH = 58 * s, payY = bottom - 122 * s;
    const int rows = std::max(1, int((payY - 12 * s - (top - 250 * s)) / (rowH + 6 * s))), shownRows = std::min(int(basket.size()), rows);
    const float listY = payY - 12 * s - float(std::max(shownRows, 1)) * (rowH + 6 * s);
    m_draw.text(Font::Strong, 18 * s, basketX, listY - 26 * s, tr("Καλάθι", "Basket"), kWhite);
    m_draw.text(Font::Text, 16 * s, right, listY - 24 * s, format("%zu ", basket.size()) + (basket.size() == 1 ? tr("κομμάτι", "part") : tr("κομμάτια", "parts")), kSoft, Align::Right);
    if (basket.empty()) {
        m_draw.box(basketX, listY, basketW, rowH, Colour::hex(0x10151D, 0.78f), 8 * s);
        m_draw.text(Font::Text, 16 * s, basketX + basketW / 2, listY + 23 * s, tr("Άδειο. Διάλεξε ένα κομμάτι.", "Empty. Choose a part."), kSoft, Align::Centre);
    }
    std::function<void()> removed;
    for (int k = 0; k < shownRows; k++) {
        const Item& i = basket[basket.size() - size_t(shownRows - k)];
        const float y = listY + float(k) * (rowH + 6 * s);
        float glow;
        bool focus;
        const bool hit = m_menu.tile(basketX, y, basketW, rowH, glow, focus);
        m_draw.box(basketX, y, basketW, rowH, mix(Colour::hex(0x10151D, 0.90f), Colour::hex(0x46181A, 0.95f), glow), 8 * s);
        if (i.colour.a > 0) m_draw.disc(basketX + 30 * s, y + rowH / 2, 15 * s, i.colour), m_draw.ring(basketX + 30 * s, y + rowH / 2, 15 * s, 1.5f * s, 0, 6.2832f, kFaint);
        else if (!cardPicture(i.picture, basketX + 6 * s, y + 6 * s, 46 * s, rowH - 12 * s)) cardPicture(i.other, basketX + 6 * s, y + 6 * s, 46 * s, rowH - 12 * s);
        m_draw.clip(basketX, y, basketW - 118 * s, rowH);
        m_draw.text(Font::Text, 13 * s, basketX + 62 * s, y + 13 * s, i.place, kSoft);
        m_draw.text(Font::Strong, 16 * s, basketX + 62 * s, y + 32 * s, i.name, kWhite);
        m_draw.noClip();
        m_draw.text(Font::Strong, 15 * s, right - 48 * s, y + 24 * s, priceText(i.price), kWhite, Align::Right);
        const float cx = right - 24 * s, cy = y + rowH / 2, d = 5 * s;
        const Colour x = mix(kFaint, kWhite, glow);
        m_draw.frame(cx - 12 * s, cy - 12 * s, 24 * s, 24 * s, x.fade(0.7f), 5 * s, 1.2f * s);
        m_draw.line(cx - d, cy - d, cx + d, cy + d, 1.8f * s, x), m_draw.line(cx - d, cy + d, cx + d, cy - d, 1.8f * s, x);
        if (hit) removed = i.remove;
    }

    // ------------------------------------------------ payment
    m_draw.box(basketX, payY, basketW, 1 * s, Colour{1, 1, 1, 0.22f});
    m_draw.text(Font::Strong, 18 * s, basketX, payY + 16 * s, career ? tr("Πληρωμή", "Payment") : tr("Σύνολο", "Total"), kWhite);
    m_draw.digits(Font::Head, 28 * s, right, payY + 12 * s, career ? euro(sum) : tr("δωρεάν", "free"), career && !basket.empty() && !g.can(sum) ? kAmber : kWhite, Align::Right);
    const std::string what = basket.empty() ? "" : (career ? (g.owed() > 0 ? tr("χρωστάς στην κάρτα ", "you owe the card ") + euro(g.owed()) : tr("κάρτα: 3 δόσεις   ·   μετρητά: -3 %", "card: 3 instalments   ·   cash: -3 %")) : "");
    m_draw.text(Font::Text, 14 * s, basketX, payY + 44 * s, what, kSoft);
    auto fit = [&] {
        q.paint = m_tryPaint, q.leather = m_tryLeather, q.tuning = m_try;
        send(Event::Traded);
        message(tr("Έτοιμο! ", "Done! ") + o.title, 3);
        m_group = -1, m_place = kNoPlace, m_tuneFresh = true;
    };
    auto payButton = [&](float x, float w, const std::string& name, const std::string& value, bool able) {
        float glow;
        bool focus;
        const bool hit = m_menu.tile(x, bottom - 54 * s, w, 54 * s, glow, focus);
        const Colour k = able ? mix(kAccent, kWhite, 0.18f * glow) : Colour::hex(0x2A313C, 0.9f);
        m_draw.box(x, bottom - 54 * s, w, 54 * s, k, mix(k, Colour{0, 0, 0, 1}, 0.10f), mix(k, Colour{0, 0, 0, 1}, 0.18f), mix(k, Colour{0, 0, 0, 1}, 0.25f), 8 * s);
        if (glow > 0.02f) m_draw.frame(x, bottom - 54 * s, w, 54 * s, kWhite.fade(glow), 8 * s, 1.6f * s);
        m_draw.text(Font::Strong, 17 * s, x + w / 2, bottom - (value.empty() ? 33 : 42) * s, name, able ? kWhite : kFaint, Align::Centre);
        if (!value.empty()) m_draw.text(Font::Text, 14 * s, x + w / 2, bottom - 21 * s, value, able ? kWhite.fade(0.85f) : kFaint, Align::Centre);
        return hit;
    };
    const bool some = !basket.empty();
    const std::string label = tr("Μετατροπή: ", "Customising: ") + o.title;
    if (career) {
        const float half = (basketW - 10 * s) / 2;
        const double now = std::ceil(sum / 3), cash = std::floor(sum * 0.97);
        if (payButton(basketX, half, tr("ΚΑΡΤΑ", "CARD"), some ? tr("τώρα ", "now ") + euro(now) : "", some && g.canCard(sum)) && some) {
            if (g.payCard(sum, label)) fit();
            else message(g.owed() + sum > GarageSystem::kCardLimit ? tr("Η κάρτα έχει όριο ", "The card has a limit of ") + euro(GarageSystem::kCardLimit) : tr("Δεν φτάνουν τα χρήματα ούτε για την πρώτη δόση", "Not enough money for the first instalment"));
        }
        if (payButton(basketX + half + 10 * s, half, tr("ΜΕΤΡΗΤΑ", "CASH"), some ? euro(cash) : "", some && g.can(cash)) && some) {
            if (g.can(cash)) {
                if (cash > 0) g.pay(cash, label);
                fit();
            } else message(tr("Δεν φτάνουν τα χρήματα", "Not enough money"));
        }
    } else if (payButton(basketX, basketW, tr("ΒΑΛ' ΤΑ ΣΤΟ ΑΥΤΟΚΙΝΗΤΟ", "FIT THEM TO THE CAR"), "", some) && some) fit();

    // what the parts change, above the basket
    const CarTuning mine = m_try;
    m_try = seen;
    if (m_group == 2 && !o.electric) curves(o, q.tuning, seen);
    else if (m_group != 5) tuneBars(o, q.tuning, listY - 60 * s);
    m_try = mine;
    m_leather = m_side == Side::Cabin;
    if (q.id == CarCatalogue::kSmart && (m_place == int(Tune::Swap) || m_place == int(Tune::Charger) || m_place == int(Tune::Cooler))) m_side = Side::Rear; // its engine is in the back
    look = {q.id, seenPaint, seenLeather, seen, q.damage};

    if (removed) removed();
    const int groupBefore = m_group, placeBefore = m_place;
    auto cardOf = [&](Tune t, int option) { // which card it is: options that do not fit this car have none
        int n = 0;
        for (int k = 0; k < option; k++) n += tuneFits(t, k, o.data, q.id);
        return n;
    };
    if (accepted) accepted();
    if (wish != m_group) m_group = wish, m_place = kNoPlace;
    if (m_group != groupBefore || m_place != placeBefore) {
        m_tuneFresh = true;
        m_tuneAsk = m_group < 0 ? -1 : 2 + (m_place == kNoPlace ? 0 : (m_place == kPaint ? m_tryPaint : (m_place == kLeather ? m_tryLeather : cardOf(Tune(m_place), m_try[Tune(m_place)]))));
    }
}

CarOpen UIManager::lookOpen() const {
    CarOpen o;
    if (m_page != Page::Tune) return o;
    if (m_place == int(Tune::BootSound)) o.trunk = 1;
    if (m_place == int(Tune::DoorSound) && look.tuning[Tune::DoorSound] == 1) o.door[0] = 1; // these are only inside
    if (m_place == int(Tune::Swap) || m_place == int(Tune::Charger) || m_place == int(Tune::Cooler)) o.hood = 1;
    return o;
}

bool UIManager::tuneBack() { // one step back inside of this page; false: leave it
    if (m_place != kNoPlace) return m_place = kNoPlace, m_tuneFresh = true, true;
    if (m_group >= 0) return m_group = -1, m_tuneFresh = true, true;
    return false;
}

void UIManager::tuneBars(const CarOffer& o, const CarTuning& now, float low) { // before and after, as bars
    const float s = m_s, w = 316 * s, x = m_w - 56 * s - w, rowH = 38 * s;
    const CarData a = tuned(o.data, now), b = tuned(o.data, m_try), f = o.data;
    auto grip = [](const CarData& d) { return (d.axle[0].tyre.gripY + d.axle[1].tyre.gripY) * 0.5f; };
    auto brake = [](const CarData& d) { return d.axle[0].brake + d.axle[1].brake; };
    auto force = [](const CarData& d) { return -(d.axle[0].lift + d.axle[1].lift) * 0.5f * 1.2f * sqr(200 / 3.6f) / 9.81f; };
    struct Row {
        std::string name, value;
        float now, then;
    };
    const float ps = 1 / 735.5f;
    const Row rows[] = {
        {tr("Ισχύς", "Power"), format("%.0f PS", double(b.engine.power * ps)), a.engine.power * ps / 800, b.engine.power * ps / 800},
        {tr("Ροπή", "Torque"), format("%.0f Nm", double(b.engine.torque)), a.engine.torque / 1000, b.engine.torque / 1000},
        {tr("Πρόσφυση", "Grip"), format("%.0f %%", double(100 * grip(b) / grip(f))), grip(a) / grip(f) / 1.35f, grip(b) / grip(f) / 1.35f},
        {tr("Φρένα", "Brakes"), format("%.0f %%", double(100 * brake(b) / brake(f))), brake(a) / brake(f) / 1.6f, brake(b) / brake(f) / 1.6f},
        {tr("Πίεση αέρα στα 200", "Downforce at 200"), format("%.0f kg", double(force(b) + 0.0f)), std::max(force(a), 0.0f) / 160, std::max(force(b), 0.0f) / 160},
    };
    const float h = rowH * float(std::size(rows)) + 24 * s, y = low - h;
    if (y < 120 * s) return;
    m_draw.box(x, y, w, h, Colour::hex(0x0D1219, 0.80f), 10 * s);
    float line = y + 14 * s;
    for (const Row& r : rows) {
        const bool more = r.then > r.now + 0.003f, less = r.then < r.now - 0.003f;
        m_draw.text(Font::Text, 14 * s, x + 14 * s, line, r.name, kSoft);
        m_draw.text(Font::Strong, 14 * s, x + w - 14 * s, line, r.value, more ? kGreen : (less ? kAmber : kWhite), Align::Right);
        const float bx = x + 14 * s, bw = w - 28 * s, by = line + 18 * s;
        m_draw.box(bx, by, bw, 4 * s, Colour{1, 1, 1, 0.12f}, 2 * s);
        const float p = saturate(r.now) * bw, n = saturate(r.then) * bw;
        m_draw.box(bx, by, std::max(std::min(p, n), 2 * s), 4 * s, kWhite.fade(0.85f), 2 * s);
        if (more) m_draw.box(bx + p, by, n - p, 4 * s, kGreen, 2 * s);
        if (less) m_draw.box(bx + n, by, p - n, 4 * s, kAmber.fade(0.8f), 2 * s);
        line += rowH;
    }
}

} // namespace gcs

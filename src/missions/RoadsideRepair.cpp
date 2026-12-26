#include "missions/RoadsideRepair.h"
#include <algorithm>
#include <cstddef>

namespace gcs {

const std::vector<RepairStep>& RoadsideRepair::steps(Kind k) {
    static const std::vector<RepairStep> none = {{"", "", RepairPlace::Hood, 1, "stand"}};
    static const std::vector<RepairStep> tyre = {
        {"Πάρε ρεζέρβα και γρύλο από το πορτμπαγκάζ", "Take the spare wheel and the jack from the boot", RepairPlace::Trunk, 2.5f, "bend", true},
        {"Χαλάρωσε τα πέντε μπουλόνια", "Loosen the five bolts", RepairPlace::Wheel, 4.0f, "crouch"},
        {"Σήκωσε το αυτοκίνητο με τον γρύλο", "Lift the car with the jack", RepairPlace::Wheel, 4.0f, "crouch"},
        {"Βγάλε τη χαλασμένη ρόδα", "Take the broken wheel off", RepairPlace::Wheel, 2.5f, "crouch"},
        {"Βάλε τη ρεζέρβα", "Put the spare wheel on", RepairPlace::Wheel, 3.0f, "crouch"},
        {"Κατέβασε το αυτοκίνητο και σφίξε τα μπουλόνια", "Lower the car and tighten the bolts", RepairPlace::Wheel, 4.5f, "crouch"},
        {"Βάλε τα εργαλεία πίσω στο πορτμπαγκάζ", "Put the tools back into the boot", RepairPlace::Trunk, 2.0f, "bend", true}};
    static const std::vector<RepairStep> engine = {
        {"Πάρε τα εργαλεία από το πορτμπαγκάζ", "Take the tools from the boot", RepairPlace::Trunk, 2.0f, "bend", true},
        {"Βρες τη βλάβη στον κινητήρα", "Find the fault in the engine", RepairPlace::Hood, 4.0f, "bend", true},
        {"Στερέωσε τα καλώδια και τους σωλήνες", "Fix the cables and hoses", RepairPlace::Hood, 5.0f, "bend", true},
        {"Πέρασε τον ιμάντα", "Put the belt back on", RepairPlace::Hood, 5.0f, "bend", true}};
    static const std::vector<RepairStep> water = {
        {"Περίμενε να πέσει η πίεση και άνοιξε την τάπα", "Let the pressure go and open the cap", RepairPlace::Hood, 3.5f, "bend", true},
        {"Κλείσε τη διαρροή με ταινία", "Close the leak with tape", RepairPlace::Hood, 4.5f, "bend", true},
        {"Συμπλήρωσε νερό", "Fill up with water", RepairPlace::Hood, 3.5f, "bend", true}};
    static const std::vector<RepairStep> fuel = {
        {"Πάρε το μπιτόνι από το πορτμπαγκάζ", "Take the can from the boot", RepairPlace::Trunk, 2.0f, "bend", true},
        {"Άδειασε το μπιτόνι στο ρεζερβουάρ", "Empty the can into the tank", RepairPlace::Filler, 5.0f, "stand"}};
    switch (k) {
        case Kind::Tyre: return tyre;
        case Kind::Engine: return engine;
        case Kind::Water: return water;
        case Kind::Fuel: return fuel;
        default: return none;
    }
}

double RoadsideRepair::price(Kind k) {
    switch (k) {
        case Kind::Tyre: return 45;
        case Kind::Engine: return 60;
        case Kind::Water: return 8;
        case Kind::Fuel: return 12;
        default: return 0;
    }
}

void RoadsideRepair::begin(Kind k, int wheel) {
    m_kind = k;
    m_step = 0;
    m_time = 0;
    m_wheel = wheel;
}

bool RoadsideRepair::work(float dt) {
    if (!active()) return false;
    m_time += dt;
    if (m_time < step().seconds) return false;
    m_time = 0;
    if (m_step + 1 < count()) {
        m_step++;
        return false;
    }
    return true;
}

float RoadsideRepair::lifted() const {
    if (m_kind != Kind::Tyre) return 0;
    if (m_step == 2) return std::min(progress(), 1.0f);
    if (m_step == 3 || m_step == 4) return 1;
    if (m_step == 5) return std::max(1 - progress() * 2, 0.0f);
    return 0;
}

} // namespace gcs

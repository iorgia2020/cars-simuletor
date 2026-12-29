#include "activities/DriverLog.h"
#include "core/Files.h"
#include "core/Log.h"
#include "garage/GarageSystem.h"
#include "ui/Language.h"

namespace gcs {

namespace {
const StatInfo kInfo[kStats] = {
    {"kilometres", "Χιλιόμετρα", "Kilometres", "km", false},
    {"night_km", "Χιλιόμετρα τη νύχτα", "Kilometres at night", "km", false},
    {"dirt_km", "Χιλιόμετρα σε χώμα", "Kilometres on dirt", "km", false},
    {"rain_km", "Χιλιόμετρα στη βροχή", "Kilometres in the rain", "km", false},
    {"top_speed", "Μεγαλύτερη ταχύτητα", "Top speed", "km/h", true},
    {"hours", "Ώρες στο τιμόνι", "Hours at the wheel", "h", false},
    {"drift_points", "Πόντοι ντριφτ", "Drift points", "", false},
    {"best_drift", "Καλύτερο ντριφτ", "Best drift", "", true},
    {"best_chain", "Καλύτερο κόμπο", "Best combo", "", true},
    {"near_misses", "Ξυστά περάσματα", "Near misses", "", false},
    {"jumps", "Άλματα", "Jumps", "", false},
    {"best_jump", "Μεγαλύτερο άλμα", "Longest jump", "m", true},
    {"overtakes", "Προσπεράσεις", "Overtakes", "", false},
    {"jobs", "Δουλειές", "Jobs", "", false},
    {"parcels", "Δέματα", "Parcels", "", false},
    {"passengers", "Επιβάτες", "Passengers", "", false},
    {"food", "Γύροι με φαγητό", "Food rounds", "", false},
    {"urgent", "Επείγουσες διαδρομές", "Emergency runs", "", false},
    {"fragile", "Εύθραυστα φορτία", "Fragile loads", "", false},
    {"taxi", "Βάρδιες ταξί", "Taxi shifts", "", false},
    {"races", "Αγώνες", "Races", "", false},
    {"wins", "Νίκες", "Wins", "", false},
    {"golds", "Χρυσά μετάλλια", "Gold medals", "", false},
    {"cups", "Κύπελλα", "Cups", "", false},
    {"legends", "Θρύλοι που νίκησες", "Legends beaten", "", false},
    {"sights", "Αξιοθέατα", "Sights", "", false},
    {"towns", "Πόλεις και χωριά", "Towns and villages", "", false},
    {"islands", "Νησιά", "Islands", "", false},
    {"coins", "Χρυσές δραχμές", "Golden drachmas", "", false},
    {"barns", "Ξεχασμένα αυτοκίνητα", "Forgotten cars", "", false},
    {"traps", "Κάμερες ταχύτητας", "Speed cameras", "", false},
    {"trap_stars", "Αστέρια σε κάμερες", "Stars at speed cameras", "", false},
    {"zone_stars", "Αστέρια σε ζώνες ταχύτητας", "Stars in speed zones", "", false},
    {"drift_stars", "Αστέρια σε ζώνες ντριφτ", "Stars in drift zones", "", false},
    {"full_stars", "Μέρη με 3 αστέρια", "Places with 3 stars", "", false},
    {"escapes", "Φορές που ξέφυγες", "Escapes", "", false},
    {"caught", "Φορές που σε έπιασαν", "Times caught", "", false},
    {"photos", "Φωτογραφίες αξιοθέατων", "Photos of sights", "", false},
    {"earned", "Χρήματα που κέρδισες", "Money earned", "€", true},
    {"cars", "Αυτοκίνητα", "Cars", "", true},
    {"tuned", "Μετατροπές σε ένα αυτοκίνητο", "Tuned parts on one car", "", true},
    {"businesses", "Επιχειρήσεις", "Businesses", "", true},
    {"income", "Έσοδα από επιχειρήσεις", "Income from businesses", "€", false},
    {"days", "Μέρες που έπαιξες", "Days played", "", false},
    {"dailies", "Προκλήσεις ημέρας", "Daily challenges", "", false},
    {"weeklies", "Προκλήσεις εβδομάδας", "Weekly challenges", "", false},
    {"repairs", "Επισκευές με τα χέρια σου", "Repairs by hand", "", false},
    {"refuels", "Γεμίσματα", "Refuels", "", false},
    {"vips", "Επίσημοι πελάτες", "Important customers", "", false},
    {"cash_runs", "Χρηματαποστολές", "Money transports", "", false},
    {"films", "Γυρίσματα ταινιών", "Film shoots", "", false},
    {"hauls", "Μεταφορές σε άλλη πόλη", "Loads to another town", "", false},
    {"bets", "Στοιχήματα που κέρδισες", "Bets won", "", false},
    {"flipped", "Κέρδος από μεταχειρισμένα", "Profit from used cars", "€", true},
};
std::string number(double v) {
    std::string s = euro(std::floor(v + 1e-6));
    return s.substr(0, s.rfind(' ')); // the same groups of digits
}
} // namespace

const StatInfo& statInfo(Stat s) { return kInfo[size_t(s)]; }
std::string statText(Stat s, double v) {
    const StatInfo& i = statInfo(s);
    std::string t = s == Stat::Hours && v < 100 ? format("%.1f", v) : number(v);
    if (!Language::now && s == Stat::Hours) std::replace(t.begin(), t.end(), '.', ',');
    return *i.unit ? t + " " + (std::string(i.unit) == "h" ? tr("ώρες", "h") : std::string(i.unit)) : t;
}
std::string Goal::text() const { return tr(greek, english); }
std::string Achievement::title() const { return tr(greek, english); }

const std::vector<Chapter>& chapters() {
    using S = Stat;
    static const std::vector<Chapter> list = {
        {"Τα πρώτα χιλιόμετρα", "The first kilometres",
         {{S::Kilometres, 5, "Οδήγησε 5 km", "Drive 5 km"}, {S::Jobs, 1, "Τελείωσε μια δουλειά", "Finish a job"}, {S::Coins, 3, "Μάζεψε 3 χρυσές δραχμές", "Collect 3 golden drachmas"},
          {S::Traps, 1, "Πέρνα από κάμερα ταχύτητας", "Pass a speed camera"}},
         600, 300, nullptr},
        {"Μαθαίνεις την πόλη", "Getting to know the town",
         {{S::Kilometres, 30, "Οδήγησε 30 km", "Drive 30 km"}, {S::Jobs, 4, "Τελείωσε 4 δουλειές", "Finish 4 jobs"}, {S::Sights, 2, "Ανακάλυψε 2 αξιοθέατα", "Discover 2 sights"},
          {S::NearMisses, 5, "Κάνε 5 ξυστά περάσματα", "Make 5 near misses"}, {S::Races, 1, "Τρέξε σε έναν αγώνα", "Drive a race"}},
         1500, 600, nullptr},
        {"Στα γρήγορα", "Up to speed",
         {{S::TopSpeed, 170, "Πιάσε 170 km/h", "Reach 170 km/h"}, {S::TrapStars, 6, "Πάρε 6 αστέρια σε κάμερες", "Earn 6 stars at speed cameras"}, {S::BestDrift, 1500, "Ντριφτ 1.500 πόντων", "A drift of 1,500 points"},
          {S::Wins, 1, "Κέρδισε έναν αγώνα", "Win a race"}, {S::Cars, 2, "Απόκτησε δεύτερο αυτοκίνητο", "Own a second car"}},
         3000, 1000, nullptr},
        {"Ο ταξιδευτής", "The traveller",
         {{S::Kilometres, 150, "Οδήγησε 150 km", "Drive 150 km"}, {S::Towns, 15, "Πέρνα από 15 πόλεις και χωριά", "Visit 15 towns and villages"}, {S::Sights, 8, "Ανακάλυψε 8 αξιοθέατα", "Discover 8 sights"},
          {S::Barns, 1, "Βρες ένα ξεχασμένο αυτοκίνητο", "Find a forgotten car"}, {S::Photos, 3, "Φωτογράφισε 3 αξιοθέατα", "Photograph 3 sights"}},
         5000, 1500, nullptr},
        {"Με το δικό σου μεροκάματο", "Your own business",
         {{S::Businesses, 1, "Άνοιξε μια επιχείρηση", "Open a business"}, {S::Jobs, 20, "Τελείωσε 20 δουλειές", "Finish 20 jobs"}, {S::TaxiShifts, 1, "Κάνε μια βάρδια ταξί", "Drive a taxi shift"},
          {S::Urgent, 2, "Πρόλαβε 2 επείγοντα", "Be in time for 2 emergencies"}, {S::Tuned, 5, "Βάλε 5 μετατροπές σε ένα αυτοκίνητο", "Fit 5 tuned parts to one car"}},
         8000, 2000, nullptr},
        {"Όνομα στους δρόμους", "A name in the streets",
         {{S::Legends, 2, "Νίκησε 2 θρύλους", "Beat 2 legends"}, {S::Escapes, 3, "Ξέφυγε 3 φορές από την αστυνομία", "Escape from the police 3 times"}, {S::BestChain, 15000, "Κόμπο 15.000 πόντων", "A combo of 15,000 points"},
          {S::DriftStars, 6, "Πάρε 6 αστέρια σε ζώνες ντριφτ", "Earn 6 stars in drift zones"}, {S::Cups, 1, "Κέρδισε ένα κύπελλο", "Win a cup"}},
         15000, 3000, nullptr},
        {"Όλη η Ελλάδα", "All of Greece",
         {{S::Kilometres, 600, "Οδήγησε 600 km", "Drive 600 km"}, {S::Sights, 25, "Ανακάλυψε 25 αξιοθέατα", "Discover 25 sights"}, {S::Islands, 4, "Οδήγησε σε 4 νησιά", "Drive on 4 islands"},
          {S::Coins, 100, "Μάζεψε 100 χρυσές δραχμές", "Collect 100 golden drachmas"}, {S::Barns, 4, "Βρες 4 ξεχασμένα αυτοκίνητα", "Find 4 forgotten cars"}},
         25000, 4000, nullptr},
        {"Θρύλος", "Legend",
         {{S::Legends, 8, "Νίκησε και τους 8 θρύλους", "Beat all 8 legends"}, {S::Wins, 25, "Κέρδισε 25 αγώνες", "Win 25 races"}, {S::FullStars, 20, "3 αστέρια σε 20 μέρη", "3 stars at 20 places"},
          {S::TopSpeed, 280, "Πιάσε 280 km/h", "Reach 280 km/h"}, {S::Cars, 8, "Απόκτησε 8 αυτοκίνητα", "Own 8 cars"}},
         30000, 6000, "nissan_skyline_gtr_r34_1999"},
    };
    return list;
}

const std::vector<Achievement>& achievements() {
    using S = Stat;
    static const std::vector<Achievement> list = {
        {"km1", S::Kilometres, 10, "Ζέσταμα", "Warming up", 100, 100},
        {"km2", S::Kilometres, 100, "Εκατοντάρης", "The first hundred", 250, 400},
        {"km3", S::Kilometres, 500, "Αθήνα – Θεσσαλονίκη", "Athens to Thessaloniki", 500, 1500},
        {"km4", S::Kilometres, 2000, "Όλα τα χιλιόμετρα δικά σου", "All the kilometres are yours", 1200, 5000},
        {"night1", S::NightKm, 50, "Νυχτοπούλι", "Night owl", 250, 500},
        {"dirt1", S::DirtKm, 25, "Με τη σκόνη", "Dust eater", 250, 500},
        {"rain1", S::RainKm, 25, "Βρέχει, και λοιπόν;", "It rains, so what?", 250, 500},
        {"speed1", S::TopSpeed, 150, "150 km/h", "150 km/h", 100, 150},
        {"speed2", S::TopSpeed, 200, "200 km/h", "200 km/h", 250, 400},
        {"speed3", S::TopSpeed, 250, "250 km/h", "250 km/h", 500, 1000},
        {"speed4", S::TopSpeed, 300, "300 km/h", "300 km/h", 1000, 3000},
        {"drift1", S::BestDrift, 1000, "Πλαγιομέτωπος", "Sideways", 150, 200},
        {"drift2", S::BestDrift, 5000, "Καίγονται τα λάστιχα", "Burning rubber", 400, 800},
        {"drift3", S::BestDrift, 15000, "Βασιλιάς του ντριφτ", "Drift king", 900, 2500},
        {"drift4", S::DriftPoints, 250000, "Μια ζωή με το πλάι", "A life on the side", 900, 2500},
        {"chain1", S::BestChain, 5000, "Κόμπο", "Combo", 200, 300},
        {"chain2", S::BestChain, 25000, "Μεγάλο κόμπο", "Large combo", 500, 1200},
        {"chain3", S::BestChain, 80000, "Ασταμάτητος", "Unstoppable", 1200, 4000},
        {"miss1", S::NearMisses, 25, "Στο χιλιοστό", "By a hair", 200, 300},
        {"miss2", S::NearMisses, 250, "Νεύρα από ατσάλι", "Nerves of steel", 700, 2000},
        {"jump1", S::BestJump, 12, "Πέταξε το αμάξι", "The car can fly", 200, 300},
        {"jump2", S::BestJump, 35, "Χωρίς φτερά", "Without wings", 600, 1500},
        {"over1", S::Overtakes, 100, "Αριστερή λωρίδα", "Left lane", 300, 600},
        {"job1", S::Jobs, 10, "Καλός δουλευτής", "Good worker", 250, 400},
        {"job2", S::Jobs, 50, "Σαν το μυρμήγκι", "Busy as an ant", 700, 2000},
        {"job3", S::Jobs, 150, "Όλοι σε ξέρουν", "Everybody knows you", 1500, 6000},
        {"taxi1", S::TaxiShifts, 5, "Ταρίφας", "Cabbie", 400, 900},
        {"food1", S::FoodRounds, 10, "Έρχεται ζεστό", "It comes hot", 400, 900},
        {"urgent1", S::Urgent, 10, "Σώζεις ζωές", "Life saver", 600, 1500},
        {"fragile1", S::Fragile, 10, "Χέρι χειρουργού", "Hands of a surgeon", 500, 1200},
        {"win1", S::Wins, 5, "Μαθαίνουν το όνομά σου", "They learn your name", 300, 600},
        {"win2", S::Wins, 25, "Πρωταθλητής", "Champion", 900, 3000},
        {"gold1", S::Golds, 10, "Δέκα χρυσά", "Ten times gold", 500, 1200},
        {"cup1", S::Cups, 5, "Ράφι με κύπελλα", "A shelf of cups", 800, 2500},
        {"legend1", S::Legends, 1, "Έπεσε ο πρώτος", "The first one falls", 300, 800},
        {"legend2", S::Legends, 8, "Κανείς πια μπροστά σου", "Nobody ahead of you", 2000, 8000},
        {"sight1", S::Sights, 5, "Τουρίστας", "Tourist", 200, 300},
        {"sight2", S::Sights, 20, "Ξεναγός", "Guide", 700, 2000},
        {"sight3", S::Sights, 40, "Ιστορικός", "Historian", 1500, 6000},
        {"photo1", S::Photos, 10, "Φωτογράφος", "Photographer", 400, 900},
        {"town1", S::Towns, 25, "Σε κάθε πλατεία", "Every village square", 300, 600},
        {"town2", S::Towns, 150, "Οδικός χάρτης", "Road atlas", 1200, 4000},
        {"island1", S::Islands, 3, "Νησιώτης", "Islander", 400, 900},
        {"island2", S::Islands, 8, "Καπετάνιος", "Captain", 1200, 4000},
        {"coin1", S::Coins, 25, "Κουμπαράς", "Piggy bank", 200, 300},
        {"coin2", S::Coins, 150, "Θησαυρός", "Treasure", 700, 2000},
        {"coin3", S::Coins, 500, "Ο Κροίσος", "Croesus", 1800, 8000},
        {"barn1", S::Barns, 1, "Κάτω από τη σκόνη", "Under the dust", 300, 500},
        {"barn2", S::Barns, 6, "Συλλέκτης", "Collector", 1200, 4000},
        {"trap1", S::Traps, 10, "Χαμογέλα!", "Smile!", 250, 400},
        {"stars1", S::FullStars, 5, "Αστέρι", "Star", 400, 900},
        {"stars2", S::FullStars, 40, "Γαλαξίας", "Galaxy", 1500, 6000},
        {"escape1", S::Escapes, 1, "Ούτε που σε είδαν", "They never saw you", 250, 400},
        {"escape2", S::Escapes, 15, "Φάντασμα", "Ghost", 1000, 3000},
        {"money1", S::Earned, 25000, "Καλό κομπόδεμα", "A nice nest egg", 300, 500},
        {"money2", S::Earned, 250000, "Τετράγωνο στο κέντρο", "A block in the centre", 1500, 5000},
        {"car1", S::Cars, 3, "Δεν χωράνε στην αυλή", "The yard is full", 300, 500},
        {"car2", S::Cars, 10, "Σαλόνι αυτοκινήτου", "Motor show", 1200, 4000},
        {"tune1", S::Tuned, 8, "Του κουτιού; Ποτέ!", "Stock? Never!", 400, 900},
        {"shop1", S::Businesses, 3, "Επιχειρηματίας", "Entrepreneur", 700, 2000},
        {"income1", S::Income, 20000, "Δουλεύουν άλλοι για σένα", "Others work for you", 900, 3000},
        {"day1", S::Days, 7, "Μια εβδομάδα παρέα", "A week together", 500, 1500},
        {"day2", S::Days, 30, "Ένας μήνας παρέα", "A month together", 1500, 6000},
        {"vip1", S::Vips, 5, "Οδηγός των αστέρων", "Driver of the stars", 500, 2000},
        {"cash1", S::CashRuns, 5, "Ούτε σεντ δεν χάθηκε", "Not a cent was lost", 600, 2500},
        {"film1", S::Films, 3, "Κασκαντέρ", "Stunt driver", 500, 2000},
        {"film2", S::Films, 15, "Το Χόλιγουντ παίρνει τηλέφωνο", "Hollywood is calling", 1500, 8000},
        {"haul1", S::Hauls, 3, "Νταλίκα δεν χρειάζεται", "Who needs a lorry", 600, 2500},
        {"haul2", S::Hauls, 20, "Όλη η Ελλάδα ένας δρόμος", "All of Greece is one road", 2000, 15000},
        {"bet1", S::Bets, 3, "Όλα ή τίποτα", "All or nothing", 500, 2000},
        {"flip1", S::Flipped, 5000, "Έμπορος", "Trader", 500, 2000},
        {"flip2", S::Flipped, 100000, "Βασιλιάς της μάντρας", "King of the car lot", 2000, 15000},
        {"money3", S::Earned, 1000000, "Εκατομμυριούχος", "Millionaire", 3000, 25000},
        {"money4", S::Earned, 10000000, "Ο πλουσιότερος στην πόλη", "The richest in town", 6000, 100000},
        {"shop2", S::Businesses, 8, "Μεγιστάνας", "Tycoon", 2500, 20000},
        {"repair1", S::Repairs, 5, "Λαδωμένα χέρια", "Greasy hands", 300, 600},
    };
    return list;
}

const std::array<Business, kBusinesses>& businesses() {
    static const std::array<Business, kBusinesses> list = {{
        {"canteen", "Καντίνα", "Snack van", "Βρώμικα και σουβλάκια έξω από το γήπεδο.", "Hot dogs and souvlaki outside the stadium.", 2500, 2, 650},
        {"wash", "Πλυντήριο αυτοκινήτων", "Car wash", "Δύο θέσεις, σκούπα και κερί.", "Two bays, vacuum and wax.", 7000, 5, 1500},
        {"parking", "Πάρκινγκ στο κέντρο", "Car park in the centre", "Τριάντα θέσεις, πάντα γεμάτες.", "Thirty places, always full.", 16000, 9, 3000},
        {"taxi", "Εταιρεία ταξί", "Taxi company", "Τρία κίτρινα που δεν σταματάνε.", "Three yellow cars that never stop.", 32000, 13, 5300},
        {"fuel", "Βενζινάδικο", "Petrol station", "Τέσσερις αντλίες στην εθνική.", "Four pumps on the motorway.", 60000, 18, 9000},
        {"tuning", "Βελτιωτήριο", "Tuning shop", "Εκεί στέλνουν όλοι τα αμάξια τους.", "Where everybody sends their cars.", 110000, 24, 15000},
        {"track", "Πίστα αγώνων", "Race track", "Μέρες πίστας κάθε Σαββατοκύριακο.", "Track days every weekend.", 220000, 32, 27000},
        {"kiosk", "Περίπτερο", "Kiosk", "Νερά, τσίχλες και εφημερίδες, ανοιχτό όλη νύχτα.", "Water, gum and newspapers, open all night.", 1400, 1, 380},
        {"courier", "Εταιρεία κούριερ", "Courier company", "Πέντε μηχανάκια που ξέρουν κάθε στενό.", "Five scooters that know every alley.", 4500, 4, 1050},
        {"bakery", "Φούρνος", "Bakery", "Κουλούρια από τις πέντε το πρωί.", "Sesame rings from five in the morning.", 11000, 7, 2200},
        {"rental", "Ενοικιάσεις στη Σαντορίνη", "Car rental on Santorini", "Κάμπριο για ζευγάρια που κυνηγάνε το ηλιοβασίλεμα.", "Convertibles for couples who chase the sunset.", 380000, 36, 44000},
        {"beach", "Μπιτς μπαρ στη Μύκονο", "Beach bar on Mykonos", "Μουσική από το μεσημέρι, ουρά από το απόγευμα.", "Music from noon, a queue from the afternoon.", 650000, 42, 72000},
        {"hotel", "Ξενοδοχείο στην Κέρκυρα", "Hotel on Corfu", "Εκατό δωμάτια με θέα στη θάλασσα.", "A hundred rooms with a view of the sea.", 1200000, 48, 128000},
        {"marina", "Μαρίνα στον Φλοίσβο", "Marina at Flisvos", "Κάθε κότερο πληρώνει τη θέση του.", "Every yacht pays for its berth.", 2200000, 55, 225000},
        {"ferries", "Ακτοπλοϊκή εταιρεία", "Ferry company", "Από τον Πειραιά για όλο το Αιγαίο.", "From Piraeus to all of the Aegean.", 4000000, 62, 420000},
        {"team", "Ομάδα αγώνων", "Racing team", "Το δικό σου όνομα πάνω στα αμάξια.", "Your own name on the cars.", 8000000, 70, 850000},
    }};
    return list;
}

int dayNumber(int date) {
    int y = date / 10000, m = date / 100 % 100, d = date % 100; // the calendar of today, Fliegel and van Flandern
    const int a = (14 - m) / 12;
    y += 4800 - a, m += 12 * a - 3;
    return d + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

std::string DriverLog::rank(int level) {
    static const char* const names[][2] = {{"Νέος οδηγός", "New driver"}, {"Οδηγός πόλης", "City driver"}, {"Ταξιδευτής", "Traveller"}, {"Γρήγορο χέρι", "Quick hand"}, {"Μερακλής", "Enthusiast"},
                                           {"Μάστορας", "Master"}, {"Άσος του δρόμου", "Road ace"}, {"Πρωταθλητής", "Champion"}, {"Ημίθεος", "Demigod"}, {"Θρύλος της Ελλάδας", "Legend of Greece"}};
    const auto& n = names[std::clamp(level / 5, 0, 9)];
    return tr(n[0], n[1]);
}

void DriverLog::begin() { *this = DriverLog(); }

void DriverLog::add(Stat s, double amount) {
    if (!(amount > 0) || amount > 1e9) return;
    m_value[size_t(s)] += amount;
}

void DriverLog::experience(double xp, const std::string& what) {
    if (!(xp > 0) || xp > 1e7) return;
    m_xp += xp, m_all += xp;
    if (!what.empty()) news.push_back({News::Kind::Xp, what, "", 0, xp, ""});
}

int DriverLog::achieved() const {
    int n = 0;
    for (const bool b : m_achieved) n += b;
    return n;
}

void DriverLog::settle(GarageSystem& garage) {
    reach(Stat::Earned, garage.career() ? garage.earned() : 0);
    m_free = !garage.career();
    if (garage.mode() != GarageSystem::Mode::None) {
        if (!m_free) reach(Stat::Cars, double(garage.cars().size())), reach(Stat::Flipped, garage.flipped());
        int most = 0;
        for (const OwnedCar& c : garage.cars()) {
            int n = 0;
            for (int k = 0; k < kTunes; k++) n += c.tuning[Tune(k)] != 0;
            most = std::max(most, n);
        }
        reach(Stat::Tuned, most);
    }
    // Chapters
    const auto& all = chapters();
    if (m_chapter < int(all.size())) {
        const Chapter& c = all[size_t(m_chapter)];
        m_goalTold.resize(c.goals.size());
        bool complete = true;
        for (size_t i = 0; i < c.goals.size(); i++) {
            const bool good = done(c.goals[i]) >= c.goals[i].target - 1e-6;
            if (good && !m_goalTold[i]) m_goalTold[i] = true, news.push_back({News::Kind::Goal, c.goals[i].text(), tr(c.greek, c.english), 0, 0, ""});
            complete &= good;
        }
        if (complete) {
            garage.earn(c.money, tr("Κεφάλαιο: ", "Chapter: ") + tr(c.greek, c.english));
            const bool car = c.car && garage.career() && !garage.owns(c.car);
            if (car) presents.push_back(c.car);
            news.push_back({News::Kind::Chapter, tr(c.greek, c.english), m_chapter + 1 < int(all.size()) ? tr("Επόμενο: ", "Next: ") + tr(all[size_t(m_chapter) + 1].greek, all[size_t(m_chapter) + 1].english) : tr("Τα έκανες όλα!", "You have done it all!"), double(c.money), double(c.xp), car ? c.car : ""});
            experience(c.xp);
            m_chapter++;
            m_goalTold.clear();
        }
    }
    // Achievements
    const auto& list = achievements();
    m_achieved.resize(list.size());
    for (size_t i = 0; i < list.size(); i++) {
        if (m_achieved[i] || value(list[i].stat) < list[i].target - 1e-6) continue;
        m_achieved[i] = true;
        garage.earn(list[i].money, tr("Επίτευγμα: ", "Achievement: ") + list[i].title());
        news.push_back({News::Kind::Achievement, list[i].title(), std::string(tr(statInfo(list[i].stat).greek, statInfo(list[i].stat).english)) + ": " + statText(list[i].stat, list[i].target), double(list[i].money), double(list[i].xp), ""});
        experience(list[i].xp);
    }
    // The week
    for (WeekGoal& g : m_week) {
        if (g.paid || done(g) < g.target - 1e-6) continue;
        g.paid = true;
        add(Stat::Weeklies);
        garage.earn(g.money, tr("Πρόκληση εβδομάδας", "Weekly challenge"));
        news.push_back({News::Kind::Week, tr("Πρόκληση εβδομάδας", "Weekly challenge"), std::string(tr(statInfo(g.stat).greek, statInfo(g.stat).english)) + ": " + statText(g.stat, g.target), double(g.money), double(g.xp), ""});
        experience(g.xp);
    }
    // Levels
    while (m_level < kMostLevel && m_xp >= need(m_level)) {
        m_xp -= need(m_level);
        m_level++;
        const int money = m_level % 10 == 0 ? 500 * m_level : (m_level % 5 == 0 ? 200 * m_level : 100 + 25 * m_level);
        garage.earn(money, tr("Επίπεδο ", "Level ") + std::to_string(m_level));
        news.push_back({News::Kind::Level, tr("Επίπεδο ", "Level ") + std::to_string(m_level), rank(m_level), double(money), 0, ""});
    }
    if (m_level >= kMostLevel) m_xp = std::min(m_xp, need(kMostLevel));
}

void DriverLog::newWeek(int week) {
    m_weekOf = week;
    m_week.clear();
    struct Pattern {
        Stat stat;
        double target;
        int money, xp;
    };
    static const Pattern all[] = {{Stat::Kilometres, 120, 1800, 700}, {Stat::Jobs, 12, 2200, 800}, {Stat::Wins, 5, 2500, 900}, {Stat::Coins, 25, 1800, 700}, {Stat::NearMisses, 60, 1600, 700},
                                  {Stat::DriftPoints, 40000, 2000, 800}, {Stat::Towns, 10, 1800, 700}, {Stat::TrapStars, 8, 2000, 800}, {Stat::NightKm, 40, 1800, 700}, {Stat::Escapes, 3, 2000, 800}, {Stat::Overtakes, 80, 1600, 700}};
    Random r{uint32_t(week) * 2654435761u + 13};
    std::vector<int> left;
    for (int i = 0; i < int(std::size(all)); i++) left.push_back(i);
    for (int i = 0; i < 3; i++) {
        const size_t k = r.next() % left.size();
        const Pattern& p = all[left[k]];
        left.erase(left.begin() + ptrdiff_t(k));
        m_week.push_back({p.stat, p.target, value(p.stat), p.money, p.xp, false});
    }
}

void DriverLog::day(int date, GarageSystem& garage) {
    if (garage.mode() == GarageSystem::Mode::None) return;
    const int now = dayNumber(date), week = now / 7;
    if (week != m_weekOf || m_week.size() != 3) newWeek(week);
    if (date == m_date) return;
    const int before = m_date ? dayNumber(m_date) : 0;
    if (now < before) return; // the clock of the computer was put back
    m_streak = m_date && now == before + 1 ? m_streak + 1 : 1;
    m_date = date;
    add(Stat::Days);
    const int step = std::min(m_streak, 7), money = 100 * step, xp = 50 * step;
    garage.earn(money, tr("Δώρο ημέρας", "Present of the day"));
    news.push_back({News::Kind::Day, tr("Δώρο ημέρας", "Present of the day"), m_streak > 1 ? std::to_string(m_streak) + tr(" μέρες στη σειρά", " days in a row") : tr("Έλα και αύριο για μεγαλύτερο", "Come back tomorrow for a larger one"), double(money), double(xp), ""});
    experience(xp);
}

double DriverLog::price(int b) const { return businesses()[size_t(b)].price * (m_business[size_t(b)] == 0 ? 1.0 : (m_business[size_t(b)] == 1 ? 0.9 : 1.4)); }
double DriverLog::perHour(int b, int size) const { return size <= 0 ? 0 : businesses()[size_t(b)].perHour * (size == 1 ? 1.0 : (size == 2 ? 1.8 : 2.8)); }
double DriverLog::perHour() const {
    double sum = 0;
    for (int b = 0; b < kBusinesses; b++) sum += perHour(b, m_business[size_t(b)]);
    return sum;
}
bool DriverLog::open(int b, GarageSystem& garage) {
    if (b < 0 || b >= kBusinesses || m_business[size_t(b)] >= kBusinessLevels) return false;
    const Business& q = businesses()[size_t(b)];
    if (m_level < q.level || !garage.can(price(b))) return false;
    garage.pay(price(b), tr(q.greek, q.english));
    m_business[size_t(b)]++;
    int n = 0;
    for (const int k : m_business) n += k > 0;
    reach(Stat::Businesses, n);
    return true;
}
void DriverLog::beat(int legend) {
    if (legend < 0 || legend >= 32 || beaten(legend)) return;
    m_beaten |= 1u << legend;
    add(Stat::Legends);
}
void DriverLog::work(double seconds) {
    if (seconds > 0 && seconds < 5) m_till = std::max(m_till, std::min(m_till + perHour() * seconds / 3600, most()));
}
double DriverLog::empty(GarageSystem& garage) {
    const double money = std::floor(m_till);
    if (money < 1) return 0;
    garage.earn(money, tr("Έσοδα από τις επιχειρήσεις", "Income from your businesses"));
    add(Stat::Income, money);
    m_till -= money;
    return money;
}

void DriverLog::load(const Ini& f) {
    begin();
    auto real = [&](const std::string& s, const std::string& n) {
        const double v = f.has(s, n) ? std::strtod(f.text(s, n).c_str(), nullptr) : 0;
        return std::isfinite(v) ? std::clamp(v, 0.0, 1e9) : 0;
    };
    for (int i = 0; i < kStats; i++) m_value[size_t(i)] = real("log", kInfo[i].id);
    m_level = std::clamp(f.integer("driver", "level", 1), 1, kMostLevel);
    m_xp = real("driver", "xp"), m_all = real("driver", "all"), m_till = real("driver", "till");
    m_chapter = std::clamp(f.integer("driver", "chapter", 0), 0, int(chapters().size()));
    m_date = f.integer("driver", "date", 0), m_streak = std::max(f.integer("driver", "streak", 0), 0), m_weekOf = f.integer("driver", "week", 0), m_beaten = uint32_t(f.integer("driver", "legends", 0));
    const auto& list = achievements();
    m_achieved.assign(list.size(), false);
    for (size_t i = 0; i < list.size(); i++) m_achieved[i] = f.flag("achievements", list[i].id, false);
    for (int i = 0; i < kBusinesses; i++) m_business[size_t(i)] = std::clamp(f.integer("businesses", businesses()[size_t(i)].id, 0), 0, kBusinessLevels);
    for (int i = 0; i < 3 && f.has("week", "stat" + std::to_string(i)); i++) {
        const std::string n = std::to_string(i), id = f.text("week", "stat" + n);
        WeekGoal g;
        bool known = false;
        for (int k = 0; k < kStats; k++)
            if (id == kInfo[k].id) g.stat = Stat(k), known = true;
        if (!known) continue;
        g.target = std::max(real("week", "target" + n), 1.0), g.from = real("week", "from" + n);
        g.money = f.integer("week", "money" + n, 0), g.xp = f.integer("week", "xp" + n, 0), g.paid = f.flag("week", "paid" + n, false);
        m_week.push_back(g);
    }
    if (m_chapter < int(chapters().size())) { // goals that were reached before are no news
        const Chapter& c = chapters()[size_t(m_chapter)];
        for (const Goal& g : c.goals) m_goalTold.push_back(value(g.stat) >= g.target - 1e-6);
    }
}

void DriverLog::save(Ini& f) const {
    for (int i = 0; i < kStats; i++)
        if (m_value[size_t(i)] > 0) f.set("log", kInfo[i].id, format("%.3f", m_value[size_t(i)]));
    f.set("driver", "level", m_level);
    f.set("driver", "xp", format("%.1f", m_xp)), f.set("driver", "all", format("%.1f", m_all)), f.set("driver", "till", format("%.2f", m_till));
    f.set("driver", "chapter", m_chapter), f.set("driver", "date", m_date), f.set("driver", "streak", m_streak), f.set("driver", "week", m_weekOf), f.set("driver", "legends", int(m_beaten));
    for (size_t i = 0; i < m_achieved.size(); i++)
        if (m_achieved[i]) f.set("achievements", achievements()[i].id, true);
    for (int i = 0; i < kBusinesses; i++)
        if (m_business[size_t(i)]) f.set("businesses", businesses()[size_t(i)].id, m_business[size_t(i)]);
    for (size_t i = 0; i < m_week.size(); i++) {
        const std::string n = std::to_string(i);
        const WeekGoal& g = m_week[i];
        f.set("week", "stat" + n, std::string(statInfo(g.stat).id));
        f.set("week", "target" + n, format("%.1f", g.target)), f.set("week", "from" + n, format("%.3f", g.from));
        f.set("week", "money" + n, g.money), f.set("week", "xp" + n, g.xp), f.set("week", "paid" + n, g.paid);
    }
}

} // namespace gcs

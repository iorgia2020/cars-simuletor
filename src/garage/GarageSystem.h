// The player's cars and money: buying, selling, paint, fuel, repairs, the daily challenges
#pragma once
#include "core/Ini.h"
#include "garage/CarCatalogue.h"
#include "garage/CarTuning.h"
#include "vehicle/CarDamage.h"
#include <deque>
#include <optional>

namespace gcs {

struct OwnedCar {
    std::string id;
    int paint = 0, leather = 0;
    double kilometres = 0, bought = 0; // on the clock; when it was bought
    double paid = 0;                   // for a used one
    float fuel = 1, condition = 1;     // share of the tank; 1 like new .. 0 wreck
    CarTuning tuning;
    CarDamage damage; // what can be seen of it
    std::array<float, 4> tyres{}; // wear, see TyreState
    float tyreWear() const { return std::max({tyres[0], tyres[1], tyres[2], tyres[3]}); }
};

struct CarLook { // a car to be seen
    std::string id;
    int paint = 0, leather = 0;
    CarTuning tuning;
    CarDamage damage;
    bool operator==(const CarLook&) const = default;
};

struct UsedCar { // an advertisement: cheap, but tired. Repaired it is worth more
    std::string id;
    int paint = 0;
    float condition = 1;
    double kilometres = 0, price = 0, repair = 0, worth = 0; // worth: what a dealer pays for it after the repair
    bool sold = false;
};

struct Booking {
    std::string text;
    double amount;
};

struct TestDrive { // of a car that is not (yet) the player's
    std::string id;
    int paint = 0;
    bool on = false, ready = true; // ready: stands, the next start to 100 km/h counts
    float left = 300, metres = 0, top = 0, clock = 0, best = 0; // s, m, km/h, s, s (0: never reached 100 km/h)
    double fee = 0; // paid for damage
};

enum class Challenge { Drive, Jobs, Clean, Race, Night, Dirt };
struct DailyChallenge {
    Challenge kind = Challenge::Drive;
    float goal = 1, done = 0;
    int reward = 0;
    bool paid = false;
    std::string text() const;
};

class GarageSystem {
public:
    enum class Mode { None, Career, Free }; // None: not chosen yet
    static constexpr double kStart = 3500;

    void init(const CarCatalogue& cars) { m_cars = &cars; }
    void begin(Mode mode);
    Mode mode() const { return m_mode; }
    bool career() const { return m_mode == Mode::Career; }
    const CarCatalogue& catalogue() const { return *m_cars; }

    double money() const { return m_money; }
    bool can(double price) const { return !career() || m_money >= price; }
    void pay(double price, const std::string& what);  // nothing in the free mode
    void earn(double amount, const std::string& what);
    // With the card a third is paid at once; the rest goes off by itself with the next earnings
    static constexpr double kCardLimit = 15000;
    double owed() const { return m_owed; }
    bool canCard(double price) const { return !career() || (m_money >= std::ceil(price / 3) && m_owed + price - std::ceil(price / 3) <= kCardLimit); }
    bool payCard(double price, const std::string& what); // false: the limit is reached or there is not even a third
    void settle();                                       // pays what is owed, as far as the money is enough
    const std::deque<Booking>& bookings() const { return m_bookings; } // the newest first
    double earned() const { return m_earned; }
    double spent() const { return m_spent; }

    std::vector<OwnedCar>& cars() { return m_owned; }
    OwnedCar& active() { return m_trial ? *m_trial : m_owned[size_t(m_active)]; } // the one that is driven
    const OwnedCar& active() const { return m_trial ? *m_trial : m_owned[size_t(m_active)]; }
    // Test drive: a car of the dealer is driven. It is never among cars() and never saved
    static constexpr double kExcess = 500;
    void lend(const std::string& id, int paint);
    double giveBack(const std::string& title); // what was paid for its damage
    bool trying() const { return m_trial.has_value(); }
    int activeIndex() const { return m_active; }
    void use(int index) { m_active = std::clamp(index, 0, int(m_owned.size()) - 1); }
    bool owns(const std::string& id) const;
    bool buy(const std::string& id, int paint); // becomes the active car; false: not enough money
    bool gift(const std::string& id, int paint, float condition); // stands in the garage from now on; false: there is no such car
    double value(const OwnedCar& c) const;      // what the dealer pays
    bool sell(int index);                       // never the last one

    // Used cars: six of them, new ones every day and after every 25 km
    const std::vector<UsedCar>& used() const { return m_used; }
    void advertise();         // makes the list, when there is none
    bool buyUsed(int number); // it stands in the garage from now on
    float nextUsed() const { return std::max(25 - m_usedKm, 0.0f); } // km until there are new ones
    double flipped() const { return m_flipped; }                      // earned with cars that were bought used

    float worth() const; // better cars are paid better, 0.8 .. 2

    double fuelPrice(const OwnedCar& c) const;                  // of one litre or kWh
    double fillPrice(const OwnedCar& c, bool delivered) const;  // to a full tank
    bool fill(bool delivered);                                  // as much as the money is enough for
    double repairPrice(const OwnedCar& c) const;
    double tyrePrice(const OwnedCar& c) const; // of new ones, for every worn axle; 0: all of them are still good
    bool changeTyres();
    bool repair();
    static constexpr double kPaintPrice = 650, kLeatherPrice = 2400, kDelivery = 25;
    float hit(float speed); // m/s: damages the active car, returns how much

    // Every frame while driving
    void drive(float metres, bool clean, bool night, bool dirt);
    void finishedJob(bool race);
    void newDay(int date);                      // yyyymmdd: new challenges
    const std::vector<DailyChallenge>& challenges() const { return m_challenges; }
    float cleanKilometres() const { return m_clean; }
    std::vector<EcuPreset>& presets() { return m_presets; } // programmes of the control unit that the player has saved
    std::vector<std::string> news;              // to be shown to the player

    void load(const Ini& f);
    void save(Ini& f) const;

private:
    void progress(Challenge kind, float amount);

    void book(const std::string& text, double amount);
    const CarCatalogue* m_cars = nullptr;
    Mode m_mode = Mode::None;
    double m_money = 0, m_earned = 0, m_spent = 0, m_owed = 0;
    std::vector<OwnedCar> m_owned;
    std::vector<UsedCar> m_used;
    uint32_t m_usedSeed = 1;
    float m_usedKm = 0;
    int m_usedDate = 0;
    double m_flipped = 0;
    std::vector<EcuPreset> m_presets;
    std::optional<OwnedCar> m_trial;
    int m_active = 0, m_date = 0;
    std::deque<Booking> m_bookings;
    std::vector<DailyChallenge> m_challenges;
    float m_clean = 0; // km without a hit and not too fast, since the last bonus
};

std::string euro(double amount); // 12.500 €
std::string kilometres(double v); // 12.500 km

} // namespace gcs

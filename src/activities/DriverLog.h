// What the player has done so far, and what comes of it: experience and levels, chapters with goals, achievements, challenges of the week,
// a present for every day, small businesses that earn money while one drives
#pragma once
#include "core/Ini.h"
#include "core/Math.h"
#include <array>
#include <string>
#include <vector>

namespace gcs {

class GarageSystem;

enum class Stat {
    Kilometres, NightKm, DirtKm, RainKm, TopSpeed, Hours,
    DriftPoints, BestDrift, BestChain, NearMisses, Jumps, BestJump, Overtakes,
    Jobs, Parcels, Passengers, FoodRounds, Urgent, Fragile, TaxiShifts,
    Races, Wins, Golds, Cups, Legends,
    Sights, Towns, Islands, Coins, Barns,
    Traps, TrapStars, ZoneStars, DriftStars, FullStars,
    Escapes, Caught, Photos, Earned, Cars, Tuned, Businesses, Income, Days, Dailies, Weeklies, Repairs, Refuels,
    Vips, CashRuns, Films, Hauls, Bets, Flipped,
    Count
};
constexpr int kStats = int(Stat::Count);
struct StatInfo {
    const char *id, *greek, *english, *unit;
    bool best; // the largest value counts, not the sum
};
const StatInfo& statInfo(Stat s);
std::string statText(Stat s, double value); // with its unit

struct Goal {
    Stat stat;
    double target;
    const char *greek, *english;
    std::string text() const;
};
struct Chapter {
    const char *greek, *english;
    std::vector<Goal> goals;
    int money, xp;
    const char* car; // a present, or null
};
const std::vector<Chapter>& chapters();

struct Achievement {
    const char* id;
    Stat stat;
    double target;
    const char *greek, *english;
    int xp, money;
    std::string title() const;
};
const std::vector<Achievement>& achievements();

struct Business {
    const char *id, *greek, *english, *text, *textEnglish;
    int price, level;  // level of the driver that is needed
    double perHour;    // euro in an hour of play
};
constexpr int kBusinesses = 16, kBusinessLevels = 3;
const std::array<Business, kBusinesses>& businesses();

struct WeekGoal {
    Stat stat = Stat::Kilometres;
    double target = 1, from = 0; // from: the value when the week began
    int money = 0, xp = 0;
    bool paid = false;
};

class DriverLog {
public:
    void begin(); // a new player
    void load(const Ini& f);
    void save(Ini& f) const;

    // Something was done. Everything that follows from it (levels, achievements ...) is found by settle()
    void add(Stat s, double amount = 1);
    void reach(Stat s, double value) { if (value > m_value[size_t(s)]) m_value[size_t(s)] = value; } // the best so far
    double value(Stat s) const { return m_value[size_t(s)]; }
    void experience(double xp, const std::string& what = ""); // what: shown to the player
    void settle(GarageSystem& garage); // every frame
    void day(int date, GarageSystem& garage); // yyyymmdd, as often as wanted

    int level() const { return m_level; }
    static constexpr int kMostLevel = 100;
    static double need(int level) { return 400 + 150 * double(level - 1); } // from this level to the next one
    double xp() const { return m_xp; } // since the level began
    double allXp() const { return m_all; }
    static std::string rank(int level);
    std::string rank() const { return rank(m_level); }

    int chapter() const { return m_chapter; } // the open one; as many as there are: all done
    double done(const Goal& g) const { return m_free && g.stat == Stat::Cars ? g.target : std::min(value(g.stat), g.target); } // without money all cars are there already
    bool has(size_t achievement) const { return achievement < m_achieved.size() && m_achieved[achievement]; }
    int achieved() const;
    const std::vector<WeekGoal>& week() const { return m_week; }
    double done(const WeekGoal& g) const { return clamp(float((statInfo(g.stat).best ? value(g.stat) : value(g.stat) - g.from) / g.target), 0, 1) * g.target; }
    int streak() const { return m_streak; } // days in a row

    bool beaten(int legend) const { return legend >= 0 && legend < 32 && (m_beaten >> legend & 1); }
    void beat(int legend);
    int owns(int business) const { return m_business[size_t(business)]; } // 0 no, 1 .. 3 its size
    double price(int business) const;       // of it or of its next size
    double perHour(int business, int size) const;
    double perHour() const;
    double till() const { return m_till; }  // money that waits
    double most() const { return perHour() * 3; } // more does not fit
    bool open(int business, GarageSystem& garage); // buys it or makes it larger
    void work(double seconds);              // of driving
    double empty(GarageSystem& garage);     // takes the money out

    struct News { // for the player
        enum class Kind { Xp, Level, Achievement, Chapter, Goal, Week, Day } kind;
        std::string title, text;
        double money = 0, xp = 0;
        std::string car;
    };
    std::vector<News> news;
    std::vector<std::string> presents; // cars that the player gets now
private:
    void newWeek(int week);
    std::array<double, kStats> m_value{};
    double m_xp = 0, m_all = 0, m_till = 0;
    int m_level = 1, m_chapter = 0, m_date = 0, m_weekOf = 0, m_streak = 0;
    uint32_t m_beaten = 0;
    bool m_free = false;
    std::vector<bool> m_achieved, m_goalTold;
    std::vector<WeekGoal> m_week;
    std::array<int, kBusinesses> m_business{};
};

int dayNumber(int date); // yyyymmdd: days since a fixed one, for "in a row"

} // namespace gcs

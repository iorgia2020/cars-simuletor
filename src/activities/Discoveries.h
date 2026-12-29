// What there is to find on the real map: sights, towns, islands, golden drachmas on the roads, forgotten cars; and places where one can show
// something: speed cameras, stretches for speed, bends for drifting. The places come from the roads themselves, so they are always the same
#pragma once
#include "core/Ini.h"
#include "core/Jobs.h"
#include "core/Math.h"
#include "world/MapFile.h"
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace gcs {

class DriverLog;
class GarageSystem;
class WorldManager;

struct Sight {
    const char *greek, *english;
    double x, z;
    float reach;
    const char *text, *textEnglish;
};
struct Island {
    const char *greek, *english;
    double x, z;
    float reach;
};
struct BarnFind {
    const char *greek, *english;
    double x, z; // about here
    const char* car;
    int paint;
    float condition;
    const char *text, *textEnglish;
};
struct Legend {
    const char *greek, *english, *town, *townEnglish;
    double x, z;
    const char* car;
    int level, money;
    float skill, tuned; // how good; its 0-100 km/h against that of a car from the factory
    const char *text, *textEnglish;
};
const std::vector<Sight>& sights();
const char* legendVoice(int legend); // of tools/build_voices.py
const std::vector<Island>& islands();
const std::vector<BarnFind>& barnFinds();
const std::vector<Legend>& legends();

enum class SpotKind { Coin, Trap, Speed, Drift, Barn };
struct Spot {
    SpotKind kind;
    uint32_t id;
    double x, z;
    float length = 0;              // of the stretch, m
    int limit = 50;                // km/h
    std::vector<int32_t> edges;    // roads of the stretch, number + 1, negative: backwards
};

class Discoveries {
public:
    void init(Jobs& jobs, const MapFile& map); // looks for the places in the background
    bool ready() const { return m_ready; }
    void begin(); // a new player
    void load(const Ini& f);
    void save(Ini& f) const;

    struct Now {
        DVec3 place;       // of the player
        Vec3 velocity;
        bool drives = true;
        bool fair = true;  // no race and no hunt: what happens now counts
    };
    void update(const Now& now, WorldManager& world, DriverLog& log, GarageSystem& garage, float dt);
    void jumped() { m_run = Run(), m_wait = 0; } // the player was put to another place

    struct Event { // for the player
        enum class Kind { Sight, Town, Island, Coin, Trap, Zone, Lost, Barn } kind;
        std::string title, text;
        int stars = 0;
        double money = 0, xp = 0;
        DVec3 place;
        int number = -1; // of the forgotten car
    };
    std::vector<Event> events;
    float over = 0; // km/h above the limit at the camera that was passed in this frame, for the police

    // Things that are near, for the picture and the maps
    struct Near {
        const Spot* spot = nullptr;
        DVec3 place;              // on the road; coins: where they hang
        Vec3 along{0, 0, -1};
        float half = 4;           // half of the width of the road
        std::vector<DVec3> line;  // of a stretch, every point on the road
        std::vector<float> way;   // m from its beginning
        std::string street;
        bool placed = false, asked = false;
        std::shared_ptr<struct LineSearch> search;
    };
    const std::vector<Near>& near() const { return m_near; }
    bool found(uint32_t id) const { return m_found.count(id) > 0; }
    struct Record {
        int stars = 0;
        float best = 0; // km/h or points
    };
    Record record(uint32_t id) const {
        const auto i = m_records.find(id);
        return i == m_records.end() ? Record() : i->second;
    }
    static void goals(const Spot& s, float (&out)[3]); // km/h or points for 1, 2, 3 stars

    struct Run { // the stretch that is driven now
        uint32_t id = 0;
        bool backwards = false;
        float time = 0, way = 0, length = 0, score = 0;
        double driftBefore = 0;
        SpotKind kind = SpotKind::Speed;
        const Spot* spot = nullptr;
    };
    const Run& run() const { return m_run; }

    bool sightSeen(size_t i) const { return m_found.count(sightId(i)) > 0; }
    bool sightPhoto(size_t i) const { return m_found.count(sightId(i) ^ 0x5A5A) > 0; }
    int photo(DVec3 camera, Vec3 forward, DriverLog& log, GarageSystem& garage); // a photo is taken: number of the sight on it, or -1
    bool barnFound(size_t i) const { return m_found.count(barnId(i)) > 0; }
    bool barnPlace(size_t i, DVec3& at, float& heading) const; // only when it is near
    void takeBarn(size_t i, DriverLog& log, GarageSystem& garage);
    const Spot* barnSpot(size_t i) const { return i < m_barns.size() && m_barns[i].id ? &m_barns[i] : nullptr; }
    // The nearest place of a kind that has something left to do
    const Spot* nearest(SpotKind kind, DVec3 from) const;
    std::vector<const Spot*> around(SpotKind kind, DVec3 from, size_t most) const; // the nearest first
    size_t count(SpotKind kind) const;
    const std::vector<Spot>& spots() const { return m_spots; }

private:
    static uint32_t sightId(size_t i) { return 0x51000000u + uint32_t(i); }
    static uint32_t barnId(size_t i) { return 0xBA000000u + uint32_t(i); }
    void look(const Now& now, DriverLog& log, GarageSystem& garage);
    void settle(Near& n, WorldManager& world);
    void stretch(const Now& now, DriverLog& log, GarageSystem& garage, float dt);
    void stars(const Spot& s, float value, DriverLog& log, GarageSystem& garage, DVec3 place, const std::string& street);
    struct Search {
        std::mutex mutex;
        bool ready = false;
        std::vector<Spot> spots, barns;
    };
    Jobs* m_jobs = nullptr;
    const MapFile* m_map = nullptr;
    std::shared_ptr<Search> m_search;
    bool m_ready = false;
    std::vector<Spot> m_spots, m_barns;
    std::unordered_multimap<int64_t, uint32_t> m_grid;
    std::vector<Near> m_near;
    std::set<uint32_t> m_found;
    std::map<uint32_t, Record> m_records;
    Run m_run;
    float m_wait = 0, m_lookWait = 0, m_calm = 0;
    DVec3 m_before;
    bool m_haveBefore = false;
    size_t m_turn = 0;
    struct BarnPlace {
        bool placed = false;
        DVec3 at;
        float heading = 0;
    };
    std::vector<BarnPlace> m_barnPlaces;
};

} // namespace gcs

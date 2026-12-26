// Work and races on the real roads: parcels, passengers, time trials. The offers are made from the streets around the car
#pragma once
#include "garage/GarageSystem.h"
#include "navigation/NavigationSystem.h"
#include "vehicle/VehiclePhysics.h"

namespace gcs {

enum class JobKind { Parcel, Passenger, Race };

struct Job {
    JobKind kind = JobKind::Parcel;
    std::string cargo, from, to;             // what is carried; names of the streets
    double x = 0, z = 0;                     // where it begins
    std::shared_ptr<const Route> route;      // from there to the end
    float approach = 0;                      // m from the car when the offer was made
    int pay = 0;                             // parcels and passengers; races: gold
    float gold = 0, silver = 0, bronze = 0;  // s
    int rivals = 0;                          // races: 0 against the clock, otherwise the number of other drivers
    float express = 0;                       // s, parcels: faster than this gives more
};

class MissionSystem {
public:
    enum class Phase { None, Approach, Loading, Under, Countdown, Race };

    void init(Jobs& jobs, const MapFile& map) { m_jobs = &jobs, m_map = &map; }
    // offers
    void look(DVec3 car, float worth); // makes new offers in the background. worth: factor of the pay for a better car
    bool looking() const { return m_search != nullptr; }
    const std::vector<Job>& offers() const { return m_offers; }
    void collect(); // every frame: takes finished offers

    void accept(size_t offer, NavigationSystem& navigation);
    void cancel(NavigationSystem& navigation);
    bool active() const { return m_phase != Phase::None; }
    Phase phase() const { return m_phase; }
    const Job& job() const { return m_job; }
    void hit(float damage);
    void update(DVec3 car, float speed, Vec3 felt, float dt, NavigationSystem& navigation, GarageSystem& garage); // while driving

    int position = 1, starters = 1; // in a race against others: told by Game
    bool closedRoad() const { return m_job.rivals > 0 && (m_phase == Phase::Countdown || m_phase == Phase::Race); }
    bool place = false;       // the car has to stand at the start line now: Game does it
    float time() const { return m_time; }
    float countdown() const { return m_wait; }
    float comfort() const { return m_comfort; } // 0..1 of the passenger
    float state() const { return m_state; }     // 0..1 of the parcel
    std::string headline() const;               // for the driver
    std::string task() const;

    struct Result {
        bool fresh = false;
        std::string title, text;
        double money = 0;
        int medal = 0; // 1 gold, 2 silver, 3 bronze
    } result;

private:
    struct Search {
        std::mutex mutex;
        bool ready = false;
        std::vector<Job> jobs;
    };
    void finish(NavigationSystem& navigation, GarageSystem& garage);
    Jobs* m_jobs = nullptr;
    const MapFile* m_map = nullptr;
    std::shared_ptr<Search> m_search;
    std::vector<Job> m_offers;
    Job m_job;
    Phase m_phase = Phase::None;
    float m_time = 0, m_wait = 0, m_comfort = 1, m_state = 1, m_away = 0;
    DVec3 m_line;
    uint32_t m_seed = 1;
};

std::string clockText(float seconds); // 1:23.4
std::string wayText(float metres);    // 350 m, 4,2 km

} // namespace gcs

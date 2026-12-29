// Work and races on the real roads: parcels, passengers, time trials. The offers are made from the streets around the car
#pragma once
#include "garage/GarageSystem.h"
#include "navigation/NavigationSystem.h"
#include "vehicle/VehiclePhysics.h"

namespace gcs {

enum class JobKind { Parcel, Passenger, Race, Food, Urgent, Fragile, Taxi, Cup, Legend, Story, // Story: a race of the story, see app/GameStory.cpp
                     Vip, Cash, Film, Haul };                                                     // a rich customer, bags of money, a car chase for the cinema, a load for another town
inline bool isRace(JobKind k) { return k == JobKind::Race || k == JobKind::Cup || k == JobKind::Legend || k == JobKind::Story; }

struct JobStage { // what follows after the first way
    std::shared_ptr<const Route> route;
    std::string to;
    bool pickup = false; // somebody gets in at its end
};

struct Job {
    JobKind kind = JobKind::Parcel;
    std::string cargo, from, to;             // what is carried; names of the streets
    double x = 0, z = 0;                     // where it begins
    std::shared_ptr<const Route> route;      // from there to the end
    float approach = 0;                      // m from the car when the offer was made
    int pay = 0;                             // parcels and passengers; races: gold
    float gold = 0, silver = 0, bronze = 0;  // s
    int rivals = 0;                          // races: 0 against the clock, otherwise the number of other drivers
    float express = 0;                       // s, parcels: faster than this gives more; Food and Urgent: the time there is
    std::vector<JobStage> more;              // rounds, shifts, cups
    int stake = 0;                           // races: money that is put on oneself; the winner gets it three times
    float points = 0;                        // Film: points for the driving that the director wants
    int legend = -1;                         // race against this one, see activities/Discoveries.h
    uint32_t seed = 0;                       // cups: the same drivers in every race
    float length() const {
        float l = route ? route->length : 0;
        for (const JobStage& s : more) l += s.route->length;
        return l;
    }
};

class MissionSystem {
public:
    enum class Phase { None, Approach, Loading, Under, Countdown, Race, Break }; // Break: between two races of a cup

    void init(Jobs& jobs, const MapFile& map) { m_jobs = &jobs, m_map = &map; }
    // offers
    void look(DVec3 car, float worth); // makes new offers in the background. worth: factor of the pay for a better car
    bool looking() const { return m_search != nullptr; }
    const std::vector<Job>& offers() const { return m_offers; }
    void challenge(int legend, DVec3 car, float share); // looks for a road for this race in the background; it begins by itself when there is one
    // share: of the money, less when it was won before
    bool challenging() const { return m_calls >= 0; }
    void collect(); // every frame: takes finished offers

    void accept(size_t offer, NavigationSystem& navigation);
    void start(Job job, NavigationSystem& navigation); // a race whose road is known: the car is put to its start at once
    void cancel(NavigationSystem& navigation);
    bool active() const { return m_phase != Phase::None; }
    Phase phase() const { return m_phase; }
    const Job& job() const { return m_job; }
    void hit(float damage);
    void update(DVec3 car, float speed, Vec3 felt, float dt, NavigationSystem& navigation, GarageSystem& garage); // while driving

    int position = 1, starters = 1; // in a race against others: told by Game
    std::vector<std::string> order; // names of all drivers in this race, the first one leads; empty: the player
    bool closedRoad() const { return m_job.rivals > 0 && (m_phase == Phase::Countdown || m_phase == Phase::Race || m_phase == Phase::Break); }
    const std::shared_ptr<const Route>& way() const { return m_stage ? m_job.more[size_t(m_stage) - 1].route : m_job.route; } // of this stage
    const std::string& to() const { return m_stage ? m_job.more[size_t(m_stage) - 1].to : m_job.to; }
    bool clocked() const { return active() && (isRace(m_job.kind) || m_job.kind == JobKind::Urgent || m_job.kind == JobKind::Food); } // every metre must be driven
    int stage() const { return m_stage; }
    int stages() const { return int(m_job.more.size()) + 1; }
    bool people() const { return m_job.kind == JobKind::Passenger || m_job.kind == JobKind::Taxi || m_job.kind == JobKind::Vip; } // somebody is on board and wants a calm ride
    float timeLeft() const { return m_job.express - m_time; } // Food, Urgent, Vip, Cash, Haul
    float style = 0;                                          // points for the driving so far, told by Game
    float shown() const { return std::max(style - m_styleFrom, 0.0f); } // Film: points since the camera runs
    int run() const { return m_run; }                         // good jobs in a row
    float bonus() const { return 0.05f * float(std::min(m_run, 10)); } // for them, share of the pay
    struct Score {
        std::string name; // empty: the player
        int points = 0;
    };
    const std::vector<Score>& scores() const { return m_scores; } // of the cup, the best first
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
        JobKind kind = JobKind::Parcel;
        bool good = false, win = false, last = true; // last: nothing follows, the job is over
        int legend = -1;
        float metres = 0;
    } result;

private:
    struct Search {
        std::mutex mutex;
        bool ready = false;
        std::vector<Job> jobs;
    };
    void finish(NavigationSystem& navigation, GarageSystem& garage);
    void raceOver(NavigationSystem& navigation, GarageSystem& garage);
    void aim(NavigationSystem& navigation) const; // to the end of this stage
    Jobs* m_jobs = nullptr;
    const MapFile* m_map = nullptr;
    std::shared_ptr<Search> m_search;
    std::vector<Job> m_offers;
    Job m_job;
    Phase m_phase = Phase::None;
    float m_time = 0, m_wait = 0, m_comfort = 1, m_state = 1, m_away = 0;
    float m_styleFrom = 0;
    int m_stage = 0, m_calls = -1, m_run = 0;
    std::vector<Score> m_scores;
    double m_stopX = 0, m_stopZ = 0; // where the next ones are picked up
    DVec3 m_line;
    uint32_t m_seed = 1;
};

std::string clockText(float seconds); // 1:23.4
std::string wayText(float metres);    // 350 m, 4,2 km

} // namespace gcs

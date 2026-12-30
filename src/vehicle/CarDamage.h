// What hits do to a car: dents in the metal, parts that crack, hang or come off, bent wheels
#pragma once
#include "core/Ini.h"
#include "core/Math.h"
#include <array>
#include <string>
#include <vector>

namespace gcs {

struct Dent {
    Vec3 place, push; // in the car, metres; push: how far the metal was moved
    float radius = 0.3f;
};

// Parts of the BMW M4 that move or come off, the numbers of tools/build_tuning.py
enum class CarPiece { Body, FrontBumper, RearBumper, Hood, Trunk, MirrorLeft, MirrorRight, DoorLeft, DoorRight, RearDoorLeft, RearDoorRight, Count };
constexpr int kPieces = int(CarPiece::Count);

class CarDamage {
public:
    static constexpr size_t kMost = 12;
    enum Glass { Windscreen, BackWindow, SideLeft, SideRight, GlassCount };
    struct State { // follows from the dents
        std::array<int, kPieces> piece{};     // 0 whole, 1 hangs, 2 gone
        std::array<int, GlassCount> glass{};  // 0 whole, 1 cracked, 2 gone
        std::array<bool, 4> lamp{};           // broken: front left, front right, rear left, rear right
        std::array<float, 4> wheel{};         // bent, 0..1: front left, front right, rear left, rear right
        float hood = 0, trunk = 0;            // open, radians
        float leanFront = 0, leanRear = 0;    // the side on which a loose bumper hangs: 1 left, -1 right
        float engine = 0, radiator = 0;       // broken, 0..1
    };

    struct Body { float front = -2.28f, rear = 2.38f, half = 0.93f, height = 1.39f; }; // ends of the car behind the middle between the axles
    // place: of the hit in the car; across: how far it reaches to both sides; way: into the car; speed: m/s against the obstacle
    void hit(Vec3 place, Vec3 across, Vec3 way, float speed, const Body& body);
    void repair() { *this = CarDamage(); }
    // Beside the road: a spare wheel, tape and wire. Better, not new; the dents stay
    void mendWheel(int wheel);
    void mendEngine();
    void mendRadiator();
    bool any() const { return !m_dents.empty(); }
    const std::vector<Dent>& dents() const { return m_dents; }
    const State& state() const { return m_state; }

    void load(const Ini& f, const std::string& section);
    void save(Ini& f, const std::string& section) const;
    bool operator==(const CarDamage& o) const { return m_number == o.m_number && m_dents.size() == o.m_dents.size(); }

private:
    float near(Vec3 p, float reach) const; // m of damage around a point
    void add(Vec3 place, Vec3 way, float depth);
    void judge();
    Body m_body;
    std::vector<Dent> m_dents;
    State m_state;
    std::array<float, 6> m_mended{}; // what was mended: four wheels, engine, radiator
    unsigned m_number = 0; // of changes
};

} // namespace gcs

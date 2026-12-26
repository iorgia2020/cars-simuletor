// Parts and upgrades of a car: what can be mounted, what it costs and what it does to the driving
#pragma once
#include "vehicle/VehiclePhysics.h"
#include <array>
#include <string>
#include <vector>

namespace gcs {

enum class Tune { Engine, Exhaust, Tyres, Brakes, Height, Wheels, RimColour, Calipers, Finish, Tint, Splitter, Skirts, Spoiler, Diffuser, Tips, Ambient, Swap, Charger, Cooler, Ecu, Gearbox, Bumper, Hood, Fenders, Count };
constexpr int kTunes = int(Tune::Count);

struct EcuMap { // programme of the engine's control unit that the player has written
    int boost = 0;    // percent
    int timing = 0;   // degrees earlier
    int limit = 0;    // rpm
    int mixture = 0;  // percent of petrol
    int response = 0; // of the pedal, -2 .. 2
    int pops = 0;     // 0..3
    int launch = 0;   // rpm at the start, 0: none
    bool open = false; // no speed limiter
    bool operator==(const EcuMap&) const = default;
    float strain() const; // 0 harmless .. 1 much too hot
    std::string save() const;
    void load(const std::string& text); // unknown or wrong values stay as they are
};
struct EcuPreset {
    std::string name;
    EcuMap map;
};

struct CarTuning { // the number of the chosen option of every place, 0: as from the factory
    std::array<int, kTunes> choice{};
    EcuMap ecu; // used with Tune::Ecu
    int operator[](Tune t) const { return choice[size_t(t)]; }
    int& operator[](Tune t) { return choice[size_t(t)]; }
    bool operator==(const CarTuning&) const = default;
};

struct TuneOption {
    const char *greek, *english;
    double price; // with the work
};
struct TunePlace {
    const char *id, *greek, *english; // id: in the saved game
    bool look;                        // changes only the looks, for the BMW M4, whose model has these parts
    std::vector<TuneOption> options;
};
const TunePlace& tunePlace(Tune t);
bool tuneFits(Tune t, const CarData& data, const std::string& car); // can be mounted on this car
double tunePrice(const CarTuning& from, const CarTuning& to, const CarData& data); // of all changes; parts that come off cost nothing
double tuneWorth(const CarTuning& t, const CarData& data);
CarData tuned(CarData data, const CarTuning& t);
float steadyTorque(const EngineData& e, float rpm); // Nm at full throttle when the boost is there
Vec2 tunedWider(const CarTuning& t); // m, how much the wings stand out: front, rear
float tunedLower(const CarTuning& t); // m, how much the body is lower

} // namespace gcs

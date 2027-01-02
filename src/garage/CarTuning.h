// Parts and upgrades of a car: what can be mounted, what it costs and what it does to the driving
#pragma once
#include "vehicle/VehiclePhysics.h"
#include <array>
#include <string>
#include <vector>

namespace gcs {

enum class Tune { Engine, Exhaust, Tyres, Brakes, Height, Wheels, RimColour, Calipers, Finish, Tint, Splitter, Skirts, Spoiler, Diffuser, Tips, Ambient, Swap, Charger, Cooler, Ecu, Gearbox, Bumper, Hood, Fenders,
                  Kit, DoorSound, BootSound, NoseSound, RoofSound, Neon, Horn, Frame,
                  // of the lorry (tools/build_scania_parts.py); models: id_option
                  Grille, Letters, Bull, Lip, RoofLamps, Beacon, Marker, Visor, RoofBox, Trumpets, Antenna, Stacks, Deck, Rear, Flaps, Guards, Tanks, SideRail, Mirrors, Stripes, Sign, Nuts, Count };
constexpr int kTunes = int(Tune::Count), kLorryTunes = int(Tune::Grille); // from here on: only for the lorry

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
    bool look;                        // costs the same for every car
    std::vector<TuneOption> options;
};
const TunePlace& tunePlace(Tune t);
bool tuneFits(Tune t, int option, const CarData& data, const std::string& car); // can be mounted on this car
bool tuneFits(Tune t, const CarData& data, const std::string& car);             // any of the options of this place
double tunePrice(const CarTuning& from, const CarTuning& to, const CarData& data); // of all changes; parts that come off cost nothing
double tuneWorth(const CarTuning& t, const CarData& data);
CarData tuned(CarData data, const CarTuning& t);
float steadyTorque(const EngineData& e, float rpm); // Nm at full throttle when the boost is there
Vec2 tunedWider(const CarTuning& t); // m, how much the wings stand out: front, rear
float tunedLower(const CarTuning& t); // m, how much the body is lower

// The loudspeakers of the car: how loud the music is in the cabin and in the street, and how deep it goes
struct CarSpeakers {
    float inside = 1, outside = 0.10f, deep = 95, punch = 0; // deep: Hz where the bass ends; punch: how much more bass, 0..1
    bool horns = false;
};
CarSpeakers speakersOf(const CarTuning& t);
// Colour of the light tubes and of the rings around the loudspeakers, linear light, 0..1. beat: how strong the bass is now
Vec3 neonColour(const CarTuning& t, float seconds, float beat);

} // namespace gcs

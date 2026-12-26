// The cars that can be bought: data/cars/cars.ini, made by tools/build_carspecs.py
#pragma once
#include "vehicle/VehiclePhysics.h"
#include <string>
#include <vector>

namespace gcs {

struct CarOffer {
    std::string id, title, drive;           // drive: RWD, FWD, AWD
    std::string category[2], text[2];       // Greek, English
    std::string model;                      // its name in data/props/traffic.bin; empty: the BMW M4 with its own model
    int year = 2020, price = 0, power = 0, torque = 0, mass = 0, cylinders = 4;
    float t100 = 0, top = 0, tank = 50;     // s, km/h, litres or kWh
    bool electric = false;
    CarData data;
    double usedKilometres() const { return price > 60000 ? 9000 : double(2026 - year) * 11500 + 1200; } // on its clock when it is sold
};

struct StreetPaint {
    const char *greek, *english;
    Vec3 colour; // linear light
};
const std::vector<StreetPaint>& streetPaints(); // of all cars but the M4, which has the paints of BMW

class CarCatalogue {
public:
    void load(); // ends the program when files are missing
    const std::vector<CarOffer>& all() const { return m_all; } // cheap ones first
    const CarOffer& get(const std::string& id) const;          // unknown: the first one
    bool has(const std::string& id) const;
    static constexpr const char *kM4 = "bmw_m4_competition_2022", *kM3 = "bmw_m3_e46_2003"; // have a detailed model with a cabin that works
    static bool detailed(const std::string& id) { return id == kM4 || id == kM3; }

private:
    std::vector<CarOffer> m_all;
};

} // namespace gcs

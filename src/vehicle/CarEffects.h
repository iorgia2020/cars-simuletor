// What the wheels and the exhaust throw into the air: spray, tyre smoke, dust, steam, black traces on the road
#pragma once
#include "render/ParticleSystem.h"
#include "vehicle/VehicleSystem.h"
#include <vector>

namespace gcs {

class CarEffects {
public:
    // pipes: ends of the exhaust in the car; pops: how much petrol gets that far, 0 .. 3 (control unit, sport plus)
    void update(const VehicleSystem& car, const WeatherView& weather, float temperature, const std::vector<Vec3>& pipes, float pops, ParticleSystem& out, float dt);
    float flash() const { return m_flash; } // light of the flames now, 0..1
    int bangs() const { return m_bangs; }   // flames so far, and how strong the last one was
    float bang() const { return m_bang; }
    void broken(const VehicleSystem& car, const CarDamage::State& damage, float front, float height, ParticleSystem& out, float dt); // steam of the radiator
    void splinters(DVec3 place, Vec3 velocity, Vec3 away, int glass, int plastic, ParticleSystem& out);
    void reset();

private:
    void flames(const VehicleSystem& car, const std::vector<Vec3>& pipes, float pops, ParticleSystem& out, float dt);
    int due(float& rest, float perSecond, float dt);
    float m_mist[4] = {}, m_smoke[4] = {}, m_dust[4] = {}, m_steam = 0, m_leak = 0, m_heat[4] = {}, m_cold = 1, m_fire = 0, m_flash = 0, m_bang = 0;
    int m_bangs = 0;
    Random m_random{77};
};

} // namespace gcs

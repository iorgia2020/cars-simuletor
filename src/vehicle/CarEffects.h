// What the wheels and the exhaust throw into the air: spray, tyre smoke, dust, steam, black traces on the road
#pragma once
#include "render/ParticleSystem.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

class CarEffects {
public:
    void update(const VehicleSystem& car, const WeatherView& weather, float temperature, ParticleSystem& out, float dt);
    void reset();

private:
    int due(float& rest, float perSecond, float dt);
    float m_mist[4] = {}, m_smoke[4] = {}, m_dust[4] = {}, m_steam = 0, m_heat[4] = {}, m_cold = 1;
    Random m_random{77};
};

} // namespace gcs

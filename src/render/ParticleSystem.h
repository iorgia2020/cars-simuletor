// Rain, spray behind the wheels, tyre smoke, dust, steam and the black traces of the tyres.
// Drops of rain need no memory: the shader calculates their places. Everything else lives here for some seconds.
#pragma once
#include "render/GraphicsPipeline.h"
#include "render/Renderer.h"

namespace gcs {

struct Particle {
    DVec3 position;
    Vec3 velocity;        // m/s
    float size = 0.1f;    // radius, m
    float growth = 1;     // m/s, gets slower
    float life = 1;       // s
    float alpha = 0.2f;
    Vec3 colour{0.8f, 0.8f, 0.8f}; // share of the light that comes back
    float drag = 2;       // how fast the wind takes it, 1/s
    float lift = 0;       // m/s2: warm smoke goes up, drops fall
    float age = 0, turn = 0, seed = 0;
    float glow = 0;       // light of its own, thousand cd/m2: flames
};

class ParticleSystem {
public:
    void init(Device& device, GraphicsPipeline& pipelines);
    void destroy();
    void add(const Particle& p);
    // A piece of a tyre trace: the wheel was here and slid. track: number of the wheel, strength 0 ends the trace
    void trace(int track, DVec3 place, Vec3 side, float width, float strength);
    void clear();
    void update(float dt, const WeatherView& weather);
    // cameraMotion in m/s; roof: 1 when no rain falls here, for example in a tunnel
    void drawTraces(DVec3 origin);
    void draw(DVec3 origin, DVec3 camera, Vec3 cameraMotion, const WeatherView& weather, float roof, bool insideCar);
    int count() const { return int(m_list.size()); }

private:
    static constexpr int kMost = 1600, kTraces = 3000, kWheels = 4;
    struct Drawn { // must match shaders/particles.hlsl
        Vec3 place;
        float size;
        Vec3 stretch;
        float alpha;
        float colour[3];
        float turn, seed, glow, spare[2];
    };
    struct Trace {
        DVec3 left[2], right[2];
        float strength[2] = {};
    };
    struct TracePoint {
        Vec3 place;
        float strength;
    };
    struct Push { // must match shaders/particles.hlsl
        Vec3 motion;
        float rain = 0;
        Vec3 fall;
        float inside = 0;
        uint32_t buffer = 0, layer = 0;
        float box = 0, spare = 0;
    };

    Device* m_device = nullptr;
    GraphicsPipeline* m_pipelines = nullptr;
    std::vector<Particle> m_list;
    std::vector<Trace> m_traces;
    size_t m_nextTrace = 0;
    struct {
        bool open = false;
        DVec3 left, right, place;
        float strength = 0;
    } m_wheel[kWheels];
    std::vector<std::pair<float, uint32_t>> m_order;
    std::vector<Drawn> m_drawn;
    std::vector<TracePoint> m_points;
    Buffer m_buffer, m_traceBuffer;
    int m_puffPipe = 0, m_rainPipe = 0, m_splashPipe = 0, m_tracePipe = 0;
};

} // namespace gcs

#include "app/PhysicsTest.h"
#include "garage/CarTuning.h"
#include "core/Files.h"
#include "core/Log.h"
#include "vehicle/VehiclePhysics.h"
#include "vehicle/VehicleSystem.h"
#include <chrono>
#include <cstdlib>
#include <functional>

namespace gcs {

namespace {
class TestGround final : public GroundSurface {
public:
    float slope = 0;        // rises to the north (forwards)
    float kerbZ = -1e9f, kerbHeight = 0.13f; // north of this line the ground is higher
    float kerbX = 1e9f;     // the same to the east
    float humpZ = 1e9f, humpHeight = 0.05f, humpLength = 6; // a wave in the road
    Ground ground = Ground::Asphalt;
    GroundPoint at(int, double x, double z, double) const override {
        GroundPoint p;
        p.height = -z * double(slope) + (z < double(kerbZ) ? double(kerbHeight) : 0) + (x > double(kerbX) ? double(kerbHeight) : 0);
        const double hump = (z - double(humpZ)) / double(humpLength); // south to north
        if (hump < 0 && hump > -1) p.height += double(humpHeight) * (0.5 - 0.5 * std::cos(hump * 6.283185307));
        p.ground = ground;
        return p;
    }
};

struct Check {
    std::string name;
    double value, low, high;
    std::string unit;
};

class Bench {
public:
    explicit Bench(const std::string& name = "bmw_m4_competition_2022", const CarTuning& tuning = {}) {
        Ini f;
        if (!f.load(files::data("cars/" + name + "/car.ini"))) fatal("car.ini is missing: " + name);
        m_data.read(f);
        m_data = tuned(m_data, tuning);
        car.init(m_data, m_world, ground);
    }
    void fresh(float speed = 0, bool drive = true) {
        car.controls = CarControls();
        car.controls.programme = 2;
        Vec3 up = normalize(Vec3{0, 1, ground.slope});
        car.engine().reset(true);
        car.gearbox().reset();
        car.place({0, 0, 0}, axisAngle({1, 0, 0}, std::atan(ground.slope)), speed);
        car.warm(40); // as the data sheets are measured
        car.air = Air();
        for (int i = 0; i < 4; i++) car.setWear(i, 0);
        if (drive) car.gearbox().select(Selector::Drive, 0);
        time = 0;
        (void)up;
        if (speed == 0) {
            car.controls.brake = 0.5f;
            run(1.5f);
            car.controls.brake = 0;
            time = 0;
        }
    }
    void run(float seconds, const std::function<bool()>& f = {}) {
        for (int i = 0, n = int(seconds / VehiclePhysics::kStep + 0.5f); i < n; i++) {
            if (f && !f()) return;
            car.step();
            time += double(VehiclePhysics::kStep);
        }
    }
    void check(const std::string& name, double v, double low, double high, const std::string& unit) { checks.push_back({name, v, low, high, unit}); }
    float kmh() const { return car.speed() * 3.6f; }

    TestGround ground;
    VehiclePhysics car;
    double time = 0;
    std::vector<Check> checks;

private:
    PhysicsWorld m_world;
    CarData m_data;
};
} // namespace

int testPhysics() {
    auto begin = std::chrono::steady_clock::now();
    Bench b;
    VehiclePhysics& c = b.car;
    const float toRpm = 30 / kPi;
    double simulated = 0;

    { // resting on the springs
        b.fresh();
        b.run(3);
        float load = 0, travel = 0;
        for (int i = 0; i < 4; i++) load += c.wheel(i).load, travel = std::max(travel, std::fabs(c.wheel(i).travel));
        b.check("weight on the wheels", load / 9.81f, 1795, 1805, "kg");
        b.check("springs at rest", travel * 1000, 0, 6, "mm");
        b.check("idle speed", c.engine().rpm(), 640, 760, "rpm");
        simulated += b.time;
    }
    { // engine on the test bench: torque at constant speed
        Engine e;
        e.init(c.data().engine);
        double best = 0, bestRpm = 0, from = 0, to = 0, low = 0;
        std::string curve;
        for (int rpm = 1000; rpm <= 7100; rpm += 250) {
            e.reset(true);
            e.speed = float(rpm) / toRpm;
            for (int i = 0; i < 1500; i++) e.control(1, 1e9f, 1, 0, 0, 1 / 240.0f);
            double t = double(e.torque()), p = t * double(e.speed) / 735.5;
            if (p > best) best = p, bestRpm = rpm;
            if (t > 795 && from == 0) from = rpm;
            if (t > 795) to = rpm;
            if (rpm == 1500) low = t;
            curve += format(" %d:%.0fNm/%.2fbar/%.0fg", rpm, t, double(e.boost()), double(e.airFlow() * 1000));
        }
        log::info("engine%s", curve.c_str());
        // 640 PS and 812 Nm: faster than the real one, as the player wants it
        b.check("engine power", best, 630, 650, "PS");
        b.check("largest torque from", from, 2250, 3000, "rpm");
        b.check("largest torque to", to, 5250, 5750, "rpm");
        b.check("torque at 1500 rpm", low, 220, 420, "Nm");
        (void)bestRpm;
        for (int rpm : {2000, 3000, 5000}) { // foot down after rolling without load: how long do the turbochargers need?
            e.reset(true);
            e.speed = float(rpm) / toRpm;
            for (int i = 0; i < 1200; i++) e.control(0.05f, 1e9f, 1, 0, 0, 1 / 240.0f);
            float end = 0, t = 0;
            Engine copy = e;
            for (int i = 0; i < 1500; i++) copy.control(1, 1e9f, 1, 0, 0, 1 / 240.0f);
            end = copy.torque();
            while (e.torque() < end * 0.9f && t < 5) e.control(1, 1e9f, 1, 0, 0, 1 / 240.0f), t += 1 / 240.0f;
            b.check(format("turbo delay at %d rpm", rpm), double(t), rpm == 2000 ? 0.7 : (rpm == 3000 ? 0.3 : 0.10), rpm == 2000 ? 2.2 : (rpm == 3000 ? 1.0 : 0.45), "s");
        }
    }
    { // full acceleration with launch control
        b.fresh();
        c.controls.brake = 1;
        c.controls.throttle = 1;
        b.run(1.6f);
        float launch = c.engine().rpm();
        c.controls.brake = 0;
        double start = b.time, t100 = 0, t200 = 0, t400 = 0, v400 = 0;
        DVec3 from = c.position();
        std::string shifts;
        int gear = 1;
        float slip = 0;
        b.run(45, [&] {
            if (c.gearbox().gear() != gear) {
                shifts += format(" %d>%d@%.1fs/%.0f", gear, c.gearbox().gear(), b.time - start, double(b.kmh()));
                gear = c.gearbox().gear();
            }
            slip = std::max(slip, c.wheel(2).use);
            if (getenv("TRACE") && b.time - start < 5 && int(b.time * 240 + 0.5) % 24 == 0)
                log::info("t %.2f v %.1f a %.2f gear %d rpm %.0f torque %.0f boost %.2f use %.2f %.2f load %.0f force %.0f grip %.0f clutch %.0f shift %d", b.time - start, double(b.kmh()), double(-c.acceleration().z), c.gearbox().gear(),
                          double(c.engine().rpm()), double(c.engine().torque()), double(c.engine().boost()), double(c.wheel(2).use), double(c.wheel(3).use), double(c.wheel(2).load), double(c.wheel(2).forceX), double(c.wheel(2).grip), double(c.gearbox().clutch()), c.gearbox().shifting());
            double d = double(length(c.position() - from));
            if (!t100 && b.kmh() >= 100) t100 = b.time - start;
            if (!t200 && b.kmh() >= 200) t200 = b.time - start;
            if (!t400 && d >= 400) t400 = b.time - start, v400 = double(b.kmh());
            return !(t200 && t400);
        });
        log::info("launch at %.0f rpm, gears%s, largest slip %.1f", double(launch), shifts.c_str(), double(slip));
        b.check("0-100 km/h", t100, 3.7, 4.2, "s");
        b.check("0-200 km/h", t200, 9.2, 10.6, "s");
        b.check("400 m", t400, 10.9, 11.8, "s");
        b.check("speed after 400 m", v400, 208, 226, "km/h");
        simulated += b.time;
    }
    { // overtaking in fourth gear like the car magazines measure it
        b.fresh(80 / 3.6f);
        c.controls.manual = true;
        b.run(0.6f, [&] {
            c.controls.throttle = clamp((80 - b.kmh()) * 0.2f + 0.05f, 0, 1);
            if (c.gearbox().gear() < 4 && !c.gearbox().shifting()) c.controls.shiftUp = true;
            return true;
        });
        b.run(3, [&] {
            c.controls.throttle = clamp((80 - b.kmh()) * 0.2f + 0.05f, 0, 1);
            if (c.gearbox().gear() < 4 && !c.gearbox().shifting()) c.controls.shiftUp = true;
            return true;
        });
        double start = b.time;
        c.controls.throttle = 1;
        b.run(12, [&] { return b.kmh() < 120; });
        b.check("80-120 km/h in 4th gear", b.time - start, 2.2, 3.3, "s");
        simulated += b.time;
    }
    for (float from : {100.0f, 200.0f}) { // full braking
        b.fresh(from / 3.6f);
        b.run(1.0f, [&] {
            c.controls.throttle = clamp((from - b.kmh()) * 0.3f + 0.1f, 0, 1);
            return true;
        });
        c.controls.throttle = 0;
        c.controls.brake = 1;
        DVec3 p = c.position();
        float v0 = c.speed(), drift = 0, heat = 0;
        b.run(12, [&] {
            drift = std::max(drift, std::fabs(c.sideSpeed()));
            heat = std::max(heat, c.wheel(0).discHeat);
            return c.speed() > 0.05f;
        });
        double d = double(length(c.position() - p)) * sqr(from / 3.6f / v0);
        b.check(format("%.0f-0 km/h", double(from)), d, from == 100 ? 33.0 : 128, from == 100 ? 36.8 : 148, "m");
        log::info("braking from %.0f: front discs %.0f C, sideways %.2f m/s", double(from), double(heat - 273), double(drift));
        simulated += b.time;
    }
    { // top speed, limited and free
        b.fresh(200 / 3.6f);
        c.controls.throttle = 1;
        b.run(40);
        b.check("top speed", double(b.kmh()), 350, 385, "km/h");
        simulated += b.time;
    }
    { // slowly tightening bend at 100 km/h without electronics: grip, roll, balance
        b.fresh(100 / 3.6f);
        c.controls.stability = Stability::Off;
        float most = 0, roll4 = 0, steer3 = 0, steer6 = 0, front = 0, rear = 0;
        b.run(26, [&] {
            c.controls.throttle = clamp((100 - b.kmh()) * 0.25f + 0.12f, 0, 1);
            c.controls.steering = radians(float(b.time) * 7);
            float g = c.acceleration().x / 9.81f;
            if (g > most && std::fabs(std::atan2(c.sideSpeed(), c.speed())) < 0.12f) most = g, front = c.wheel(0).use, rear = c.wheel(2).use;
            Vec3 x = rotate(c.rotation(), {1, 0, 0});
            if (roll4 == 0 && g > 0.4f) roll4 = degrees(std::asin(x.y)) / 0.4f;
            if (steer3 == 0 && g > 0.3f) steer3 = c.controls.steering;
            if (steer6 == 0 && g > 0.6f) steer6 = c.controls.steering;
            return b.kmh() > 40 && std::fabs(std::atan2(c.sideSpeed(), c.speed())) < 0.5f;
        });
        b.check("grip in a bend", double(most), 0.97, 1.08, "g");
        b.check("roll angle per g", double(std::fabs(roll4)), 1.9, 3.4, "degrees");
        // extra steering for more sideways acceleration (neutral car: only what the radius needs)
        float need = 0.3f * 9.81f / sqr(100 / 3.6f) * c.data().wheelbase * c.data().steeringRatio;
        b.check("understeer", double(degrees(steer6 - steer3 - need) / c.data().steeringRatio / 0.3f), 0.2, 3.5, "degrees/g");
        log::info("bend: %.2f g with slip front %.2f rear %.2f", double(most), double(front), double(rear));
        simulated += b.time;
    }
    // Full gas and the key for the right held down: what is left of the speed after 3 s of the bend, and how tight it is
    for (const char* name : {"bmw_m4_competition_2022", "bmw_m3_e46_2003", "mitsubishi_lancer_evo_ix_2006", "nissan_skyline_gtr_r34_1999", "nissan_micra_2014", "mini_cooper_s_2021"})
        for (float from : {60.0f, 100.0f, 150.0f}) {
            Bench q(name);
            VehiclePhysics& k = q.car;
            q.fresh(from / 3.6f);
            SteeringLimit limit;
            float wheel = 0, use = 0, side = 0, drift = 0, cut = 0;
            const auto way = [&](float to, float dt) { return approach(wheel, damp(wheel, to, 0.055f, dt), 9.0f / (1 + std::fabs(k.speed()) * 0.012f) * dt); };
            q.run(4, [&] {
                k.controls.throttle = 1;
                k.controls.stability = Stability::Full;
                const float most = limit.most(k, VehiclePhysics::kStep);
                wheel = way(q.time < 1 ? 0 : most, VehiclePhysics::kStep);
                k.controls.steering = wheel;
                if (q.time < 1) return k.speed() * 3.6f < from + 3 ? true : (k.controls.throttle = 0.2f, true);
                if (q.time > 2) use += std::max(k.wheel(0).use, k.wheel(1).use) / 2 * VehiclePhysics::kStep, side += k.acceleration().x / 9.81f / 2 * VehiclePhysics::kStep, cut += k.extraBrakes() / 2 * VehiclePhysics::kStep;
                drift = std::max(drift, std::fabs(std::atan2(k.sideSpeed(), std::max(k.speed(), 1.0f))));
                return true;
            });
            if (from == 100) b.check(std::string("bend with keys, speed after 3 s: ") + name, double(q.kmh()), name[0] == 'n' && name[7] == 'm' ? 92 : 104, 135, "km/h");
            log::info("bend with keys: %s %.0f km/h -> %.0f, %.2f g, front tyres %.2f, drift %.1f degrees, brakes %.0f Nm", name, double(from), double(q.kmh()), double(side), double(use), double(degrees(drift)), double(cut));
        }
    { // sudden steering at 100 km/h with DSC: must stay stable
        b.fresh(100 / 3.6f);
        float yaw = 0, drift = 0;
        b.run(6, [&] {
            float t = float(b.time);
            c.controls.throttle = 0.15f;
            c.controls.steering = t < 1 ? 0 : (t < 1.7f ? 1.6f : (t < 2.4f ? -1.6f : 0));
            yaw = std::max(yaw, std::fabs(c.yawRate()));
            drift = std::max(drift, std::fabs(std::atan2(c.sideSpeed(), std::max(c.speed(), 1.0f))));
            return true;
        });
        b.check("evasive action: drift angle", double(degrees(drift)), 0, 9, "degrees");
        b.check("evasive action: turning afterwards", double(degrees(std::fabs(c.yawRate()))), 0, 2, "degrees/s");
        simulated += b.time;
    }
    { // power slide: second gear, full throttle in a bend, electronics off: the rear must come round
        b.fresh(50 / 3.6f);
        c.controls.stability = Stability::Off;
        float drift = 0;
        b.run(5, [&] {
            c.controls.steering = 1.5f;
            c.controls.throttle = b.time < 1.2 ? 0.2f : 1.0f;
            drift = std::max(drift, std::fabs(std::atan2(c.sideSpeed(), std::max(c.speed(), 1.0f))));
            return drift < 1;
        });
        b.check("power slide without DSC", double(degrees(drift)), 20, 180, "degrees");
        b.fresh(50 / 3.6f);
        drift = 0;
        b.run(5, [&] {
            c.controls.steering = 1.5f;
            c.controls.throttle = b.time < 1.2 ? 0.2f : 1.0f;
            drift = std::max(drift, std::fabs(std::atan2(c.sideSpeed(), std::max(c.speed(), 1.0f))));
            return drift < 1;
        });
        b.check("the same with DSC", double(degrees(drift)), 0, 12, "degrees");
        simulated += b.time * 2;
    }
    { // a wave in the road: afterwards the body is quiet again soon and does not go on swinging
        b.fresh(22.2f);
        b.ground.humpZ = -20;
        float later = 0, last = 0;
        int turns = 0;
        b.run(4, [&] {
            c.controls.throttle = clamp((80 - b.kmh()) * 0.25f + 0.10f, 0, 1);
            const float up = c.velocity().y;
            if (b.time > 1.45) { // the rear wheels are over it since 0.15 s
                if (std::fabs(up) > 0.02f && up * last < 0) turns++;
                if (std::fabs(up) > 0.02f) last = up;
                if (b.time > 2.1) later = std::max(later, std::fabs(up));
            }
            return true;
        });
        b.ground.humpZ = 1e9f;
        b.check("swings after a wave in the road", turns, 0, 1, "");
        b.check("up and down 0.8 s after the wave", later * 1000, 0, 20, "mm/s");
        simulated += b.time;
    }
    { // standing on a hill: brake, then parking lock
        b.ground.slope = 0.15f;
        b.fresh();
        c.controls.brake = 0.4f;
        b.run(1);
        DVec3 p = c.position();
        b.run(8);
        b.check("creeping on a 15 % hill with brakes", double(length(c.position() - p)) * 1000, 0, 2, "mm");
        c.gearbox().select(Selector::Park, 0);
        c.controls.brake = 0;
        b.run(1);
        p = c.position();
        b.run(8);
        b.check("creeping on a 15 % hill in P", double(length(c.position() - p)) * 1000, 0, 4, "mm");
        b.ground.slope = 0;
        simulated += b.time;
    }
    { // creeping in D with the foot off all pedals
        b.fresh();
        b.run(8);
        b.check("creeping in D", double(b.kmh()), 3, 11, "km/h");
        simulated += b.time;
    }
    { // over a kerb with 40 km/h
        b.fresh(40 / 3.6f);
        b.ground.kerbZ = -14;
        float jump = 0, tilt = 0;
        b.run(4, [&] {
            jump = std::max(jump, std::fabs(c.velocity().y));
            tilt = std::max(tilt, std::fabs(degrees(std::asin(rotate(c.rotation(), {0, 0, 1}).y))));
            return true;
        });
        b.check("kerb at 40 km/h: jump", double(jump), 0.1, 2.2, "m/s");
        b.check("kerb at 40 km/h: speed after", double(b.kmh()), 20, 41, "km/h");
        b.check("kerb at 40 km/h: height after", double(c.position().y), 0.12, 0.14, "m");
        b.ground.kerbZ = -1e9f;
        simulated += b.time;
    }
    { // wet road
        b.ground.wetness = 1;
        b.fresh(100 / 3.6f);
        b.run(0.5f);
        c.controls.brake = 1;
        DVec3 p = c.position();
        float v0 = c.speed();
        b.run(12, [&] { return c.speed() > 0.05f; });
        b.check("100-0 km/h on a wet road", double(length(c.position() - p)) * sqr(100 / 3.6f / v0), 42, 54, "m");
        b.ground.wetness = 0;
        simulated += b.time;
    }
    for (Selector gear : {Selector::Park, Selector::Drive}) { // the starter: from a standing engine to its idle speed
        b.fresh(0, gear == Selector::Drive);
        c.engine().reset(false);
        c.controls.brake = 0.6f;
        c.engine().start();
        b.run(3);
        b.check(gear == Selector::Park ? "engine started in P, after 3 s" : "engine started in D, after 3 s", c.engine().rpm(), 600, 1100, "rpm");
        simulated += b.time;
    }
    { // rolling out in neutral
        b.fresh(100 / 3.6f);
        c.gearbox().select(Selector::Neutral, 0);
        b.run(60, [&] { return b.kmh() > 80; });
        b.check("rolling from 100 to 80 km/h", b.time, 17, 27, "s");
        simulated += b.time;
    }

    { // tyres: warm up on the motorway, get hot in a slide, cold ones hold less, heavy smoke wears them down
        b.fresh(120 / 3.6f);
        c.warm(20);
        const float cold = c.wheel(0).tyre.grip(), low = c.wheel(0).tyre.pressure();
        b.run(900, [&] {
            c.controls.throttle = clamp((120 - b.kmh()) * 0.2f + 0.10f, 0, 1);
            return true;
        });
        const TyreState& t = c.wheel(0).tyre;
        b.check("tyre after 15 minutes at 120 km/h", double(t.core), 34, 60, "degrees");
        b.check("its pressure rises", double(t.pressure() - low), 0.12, 0.50, "bar");
        b.check("grip of a cold tyre", double(cold), 0.93, 0.98, "");
        b.check("wear of 1000 km on the motorway", double(t.wear) / (900 * 120 / 3.6 / 1000) * 1000, 0.002, 0.06, "");
        simulated += b.time;
        b.fresh();
        c.controls.stability = Stability::Off;
        c.controls.steering = 5, c.controls.throttle = 1, c.controls.manual = true; // round and round with spinning rear wheels, first gear
        b.run(12, [&] {
            if (int(b.time * 240 + 0.5) % 480 == 0) log::info("spinning: %.0f km/h, wheels %.0f and %.0f km/h, %.0f kW, tread %.0f, core %.0f, clutch %.0f, %.0f rpm", double(b.kmh()), double(c.wheel(0).spin * 1.2f), double(c.wheel(2).spin * 1.25f), double(c.wheel(2).rubbed / 1000), double(c.wheel(2).tyre.tread), double(c.wheel(2).tyre.core), double(c.gearbox().clutch()), double(c.engine().rpm()));
            return true;
        });
        b.check("spinning wheels: rear tread", double(c.wheel(2).tyre.tread), 110, 330, "degrees");
        b.check("spinning wheels: rear hotter than front", double(c.wheel(2).tyre.tread - c.wheel(1).tyre.tread), 30, 280, "degrees");
        b.check("spinning wheels: wear in 12 s", double(c.wheel(2).tyre.wear), 0.005, 0.15, "");
        simulated += b.time;
    }
    { // worn tyres on a wet road
        double way[2];
        for (int k = 0; k < 2; k++) {
            b.ground.wetness = 1;
            b.fresh(100 / 3.6f);
            for (int i = 0; i < 4; i++) c.setWear(i, float(k));
            b.run(0.3f);
            c.controls.brake = 1;
            DVec3 p = c.position();
            float v0 = c.speed();
            b.run(12, [&] { return c.speed() > 0.05f; });
            way[k] = double(length(c.position() - p)) * sqr(100 / 3.6f / v0);
            simulated += b.time;
        }
        b.ground.wetness = 0;
        b.check("longer way to stop with worn tyres, wet", way[1] / way[0], 1.10, 1.50, "times");
    }
    { // a gust of 15 m/s from the left at 130 km/h with the steering wheel held still, then the slipstream and the weight of the fuel
        b.fresh(130 / 3.6f);
        b.run(1, [&] { return c.controls.throttle = 0.25f, true; });
        const DVec3 p = c.position();
        c.air.wind = {15, 0, 0};
        b.run(1);
        b.check("side wind 54 km/h: pushed aside in 1 s", double(c.position().x - p.x), 0.10, 1.6, "m");
        b.check("side wind: force", double(c.airForces().side), 600, 1900, "N");
        c.air.wind = {};
        c.air.shelter = 0;
        b.run(0.1f);
        const float open = c.airForces().drag;
        c.air.shelter = 0.3f;
        b.run(0.1f);
        b.check("drag in the slipstream", double(c.airForces().drag / open), 0.65, 0.75, "times");
        b.fresh();
        c.setLoad(-40);
        b.run(4);
        float load = 0;
        for (int i = 0; i < 4; i++) load += c.wheel(i).load;
        b.check("empty tank: weight on the wheels", load / 9.81f, 1755, 1765, "kg");
        c.setLoad(0);
        simulated += b.time * 2;
    }

    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    b.check("computing time per second of driving", seconds / simulated * 1000, 0, 60, "ms");
    int failed = 0;
    std::string json = "[\n";
    for (const Check& k : b.checks) {
        bool good = k.value >= k.low && k.value <= k.high;
        failed += !good;
        log::info("%s %-42s %9.2f %-9s (%g .. %g)", good ? "ok  " : "BAD ", k.name.c_str(), k.value, k.unit.c_str(), k.low, k.high);
        json += format("  {\"name\": \"%s\", \"value\": %.4f, \"low\": %g, \"high\": %g, \"unit\": \"%s\", \"ok\": %s},\n", k.name.c_str(), k.value, k.low, k.high, k.unit.c_str(), good ? "true" : "false");
    }
    json.resize(json.size() - 2);
    json += "\n]\n";
    files::writeSafely(files::saveFolder() + "physics.json", json.data(), json.size());
    log::info("%d checks, %d failed", int(b.checks.size()), failed);
    return failed;
}

int testCars(int part) { // 1: as from the factory and with parts, 2: other engines, chargers, gearboxes
    Ini list;
    if (!list.load(files::data("cars/cars.ini"))) return log::error("data/cars/cars.ini is missing"), 1;
    std::vector<std::string> names;
    std::string all = list.text("cars", "list") + " ", one;
    for (char ch : all) {
        if (ch != ' ') one += ch;
        else if (!one.empty()) names.push_back(one), one.clear();
    }
    int failed = 0;
    std::string json = "[\n";
    double t100Before = 0, stopBefore = 0;
    for (size_t k = 0; k < names.size() * 2 && part == 1; k++) { // as from the factory, then with the strongest parts
        const std::string& name = names[k / 2];
        const bool parts = k & 1;
        CarTuning tuning;
        for (Tune t : {Tune::Engine, Tune::Exhaust, Tune::Tyres, Tune::Brakes, Tune::Height, Tune::Splitter, Tune::Spoiler, Tune::Diffuser, Tune::Skirts, Tune::Kit})
            for (int option = 1; parts && option < int(tunePlace(t).options.size()); option++)
                if (tuneFits(t, option, CarData(), name)) tuning[t] = option; // the last one that fits
        Bench b(name, tuning);
        VehiclePhysics& c = b.car;
        bool electric = c.data().engine.electric;
        // Starts by itself from a standing engine
        b.fresh(0, true);
        c.engine().reset(false);
        c.controls.brake = 0.6f;
        c.engine().start();
        b.run(3);
        bool starts = c.engine().running() && (electric || std::fabs(c.engine().rpm() - c.data().engine.idle) < 250);
        float idle = c.engine().rpm(), still = std::fabs(c.speed());
        // Full acceleration, then top speed
        b.fresh();
        c.controls.throttle = 1;
        if (c.data().launch) {
            c.controls.brake = 1;
            b.run(1.6f);
            c.controls.brake = 0;
            b.time = 0;
        }
        double t100 = 0;
        float side = 0, most = 0;
        int gear = 0;
        b.run(90, [&] {
            if (!t100 && b.kmh() >= 100) t100 = b.time;
            most = std::max(most, b.kmh());
            gear = std::max(gear, c.gearbox().gear());
            side = std::max(side, std::fabs(c.sideSpeed()));
            return true;
        });
        // Braking from 100
        b.fresh(100 / 3.6f);
        b.run(0.5f);
        c.controls.brake = 1;
        DVec3 p = c.position();
        float v0 = c.speed();
        b.run(12, [&] { return c.speed() > 0.05f; });
        double stop = double(length(c.position() - p)) * sqr(100 / 3.6f / v0);
        // Bend at 70 km/h: grip, and it does not fall over
        b.fresh(70 / 3.6f);
        float g = 0, lean = 0;
        b.run(16, [&] {
            c.controls.throttle = clamp((70 - b.kmh()) * 0.25f + 0.10f, 0, 1);
            c.controls.steering = radians(float(b.time) * 14);
            g = std::max(g, c.acceleration().x / 9.81f);
            lean = std::max(lean, std::fabs(std::asin(rotate(c.rotation(), {1, 0, 0}).y)));
            return b.kmh() > 25;
        });
        // Backwards
        b.fresh(0, false);
        c.gearbox().select(Selector::Reverse, 0);
        c.controls.throttle = 0.5f;
        b.run(4);
        float back = -b.kmh();
        double want = double(list.number(name, "t100")), top = double(list.number(name, "top"));
        bool good = starts && still < 0.3f && t100 > want * 0.93 && t100 < want * 1.08 && double(most) > top * 0.975 && double(most) < top * 1.02 && stop > 32 && stop < 56 && g > 0.62f && g < 1.15f && lean < 0.30f && back > 5 && side < 0.5f;
        if (parts) good = starts && still < 0.3f && t100 < t100Before * 0.99 && double(most) >= top * 0.975 && stop < stopBefore && g > 0.75f && g < 1.40f && lean < 0.30f && back > 5 && side < 0.8f;
        t100Before = t100, stopBefore = stop;
        failed += !good;
        log::info("%s %-28s 0-100 %5.2f s (%g)  top %5.1f (%g)  100-0 %4.1f m  bend %.2f g  lean %.1f  back %4.1f  idle %.0f  gears %d  use %.3f", good ? "ok  " : "BAD ", (parts ? "  with all parts" : name.c_str()), t100, want, double(most), top, stop, double(g), double(degrees(lean)),
                  double(back), double(idle), gear, double(c.engine().fuelUsed));
        json += format("  {\"car\": \"%s\", \"parts\": %d, \"t100\": %.3f, \"top\": %.2f, \"stop\": %.2f, \"g\": %.3f, \"good\": %s},\n", name.c_str(), int(parts), t100, double(most), stop, double(g), good ? "true" : "false");
    }
    // Other engines, forced induction, own programmes, gearboxes: every one alone on two cars, then a mixture on every petrol car
    auto drive = [&](const std::string& name, const CarTuning& t, const std::string& what, float before) {
        Bench b(name, t);
        VehiclePhysics& c = b.car;
        const EngineData& e = c.data().engine;
        b.fresh(0, true);
        c.engine().reset(false);
        c.controls.brake = 0.6f;
        c.engine().start();
        b.run(4);
        const float idle = c.engine().rpm();
        const bool starts = c.engine().running() && std::fabs(idle - e.idle) < 280;
        b.fresh();
        c.controls.throttle = 1;
        double t100 = 0;
        float ps = 0, nm = 0, boost = 0, most = 0;
        b.run(45, [&] {
            if (!t100 && b.kmh() >= 100) t100 = b.time;
            if (!c.gearbox().shifting()) nm = std::max(nm, c.engine().torque()), ps = std::max(ps, c.engine().torque() * c.engine().speed / 735.5f);
            boost = std::max(boost, c.engine().boost());
            most = std::max(most, b.kmh());
            return true;
        });
        float sheetNm = 0, sheetPs = 0;
        for (float n = 1000; n <= e.limit; n += 50) sheetNm = std::max(sheetNm, steadyTorque(e, n)), sheetPs = std::max(sheetPs, steadyTorque(e, n) * n * kPi / 30 / 735.5f);
        const bool good = starts && t100 > 1.5 && (before <= 0 || t100 < double(before) * 1.02) && ps > sheetPs * 0.90f && ps < sheetPs * 1.04f && nm < sheetNm * 1.06f && nm > sheetNm * 0.80f; // front tyres that spin never let a large engine pull at low speed
        failed += !good;
        log::info("%s %-22s %-24s idle %.0f  %3.0f PS (%.0f)  %3.0f Nm (%.0f)  boost %.2f  0-100 %.2f s  top %.0f  mass %.0f", good ? "ok  " : "BAD ", name.c_str(), what.c_str(), double(idle), double(ps), double(sheetPs), double(nm), double(sheetNm), double(boost), t100, double(most), double(c.data().mass));
        return float(t100);
    };
    if (part == 1) {
        json.resize(json.size() - 2);
        json += "\n]\n";
        files::writeSafely(files::saveFolder() + "cars.json", json.data(), json.size());
        log::info("%d cars, each with and without parts, %d failed", int(names.size()), failed);
        return failed;
    }
    for (const char* name : {"bmw_m3_e46_2003", "mini_cooper_s_2021"}) {
        const float base = drive(name, {}, "factory", 0);
        for (Tune t : {Tune::Swap, Tune::Charger, Tune::Cooler, Tune::Gearbox})
            for (int k = 1; k < int(tunePlace(t).options.size()); k++) {
                CarTuning q;
                q[t] = k;
                drive(name, q, std::string(tunePlace(t).id) + " " + std::to_string(k), t == Tune::Swap ? 0 : base * (t == Tune::Gearbox ? 1.05f : 1.0f));
            }
        CarTuning q;
        q[Tune::Ecu] = 1;
        q.ecu.boost = 20, q.ecu.timing = 3, q.ecu.limit = 400, q.ecu.mixture = 2;
        drive(name, q, "ecu +20 % +3 deg", base);
        q.ecu = EcuMap();
        q.ecu.boost = -20, q.ecu.timing = -4, q.ecu.mixture = -8;
        drive(name, q, "ecu economy", 0);
    }
    int turn = 0;
    for (const std::string& name : names) {
        CarTuning q;
        q[Tune::Swap] = turn % 6, q[Tune::Charger] = (turn / 2) % 4, q[Tune::Cooler] = turn % 3, q[Tune::Gearbox] = turn % 4, q[Tune::Ecu] = 1, q[Tune::Tyres] = 2;
        q.ecu.boost = 14, q.ecu.timing = 2, q.ecu.limit = 300;
        turn++;
        if (Bench(name).car.data().engine.electric) continue;
        drive(name, q, format("mixture %d%d%d%d", q[Tune::Swap], q[Tune::Charger], q[Tune::Cooler], q[Tune::Gearbox]), 0);
    }
    log::info("other engines, chargers, gearboxes and programmes: %d failed", failed);
    return failed;
}

} // namespace gcs

#include "audio/CarMusic.h"
#include "audio/OtherSound.h"
#include "audio/TalkSound.h"
#include "people/Talk.h"

namespace gcs {

// The sound of other cars: a car speeds up and passes; it must have every gear, stay within the range of an engine and be heard only while it is there
int testSound() {
    std::string error;
    EngineSound engine;
    OtherSound::Clips clips;
    if (!engine.load(files::data("sounds/"), error) || !clips.load(files::data("sounds/"), error)) return log::error("%s", error.c_str()), 1;
    int failed = 0, checks = 0;
    auto check = [&](const char* name, bool good, double value) {
        failed += !good, checks++;
        log::info("%s %-44s %.4g", good ? "ok  " : "BAD ", name, value);
    };
    for (bool hard : {false, true}) {
        OtherSound sound;
        sound.init(engine, clips, 0);
        AudioScene s;
        s.drives = true;
        AudioScene::Other o;
        o.number = 5, o.hard = hard, o.top = 55;
        float block[kSoundBlock], least = 1e9f, most = 0, peak = 0;
        double nearLoud = 0, farLoud = 0;
        int gear = 0, changes = 0, last = 1;
        bool finite = true;
        const float end = hard ? 50.0f : 30.0f;
        for (int k = 0; k < 2500; k++) { // 25 s
            const float t = float(k) * 0.01f;
            o.speed = std::min(t * (hard ? 3.5f : 1.8f), end);
            o.place = {3, 0, -40 + t * 4};
            o.closing = t < 10 ? o.speed : -o.speed;
            sound.render(block, kSoundBlock, s, o);
            double sum = 0;
            for (float v : block) sum += double(v) * double(v), peak = std::max(peak, std::fabs(v)), finite &= v == v;
            (t < 2 ? farLoud : nearLoud) += sum;
            if (k > 20) least = std::min(least, sound.rpm()), most = std::max(most, sound.rpm());
            gear = std::max(gear, sound.gear());
            changes += sound.gear() != last, last = sound.gear();
        }
        check(hard ? "race: highest gear" : "street: highest gear", gear >= 5, gear);
        check("gear changes, no hunting", changes >= 4 && changes <= 7, changes);
        check("lowest engine speed", least > 650, double(least));
        check("highest engine speed", most < 6700 && most > (hard ? 5800 : 2300), double(most));
        check("no nonsense, loudest sample", finite && peak > 0.02f && peak < 1.5f, double(peak));
        check("louder when it drives fast", nearLoud / 23 > farLoud / 2 * 1.5, nearLoud / 23 / std::max(farLoud / 2, 1e-9));
        o.number = 0;
        for (int k = 0; k < 10; k++) sound.render(block, kSoundBlock, s, o);
        float rest = 0;
        for (float v : block) rest = std::max(rest, std::fabs(v));
        check("silent when it is gone", rest == 0, double(rest));
    }
    // The voices of different engines: as loud as the recording, without distortion, and really different
    struct Kind { const char* name; EngineVoice v; };
    std::vector<Kind> kinds(15);
    kinds[0] = {"M4, recording", {}};
    kinds[1] = {"small, 4 cylinders", {4, 1.2f, 6600, 0, false, 0, 0, 0, false, 0, 11}};
    kinds[2] = {"2.0 turbo", {4, 2.0f, 6800, 0, false, 0, 1.4f, 0, false, 0, 57}};
    kinds[3] = {"diesel, 6 cylinders", {6, 4.2f, 4800, 0, true, 0, 0, 0, false, 0, 31}};
    kinds[4] = {"V8", {8, 5.0f, 7300, 0, false, 0, 0, 0, false, 0, 977}};
    kinds[5] = {"six with supercharger", {6, 3.2f, 8000, 0.7f, false, 0.58f, 0, 0, false, 0, 5}};
    kinds[6] = {"six with a large turbo, open valve", {6, 3.2f, 8000, 0.7f, false, 0, 0.82f, 1, true, 3, 5}};
    kinds[7] = {"Smart, 3 cylinders with turbo", {3, 0.7f, 6200, 0, false, 0, 1.98f, 0, false, 0, 91}};
    kinds[8] = {"Skyline, six with two turbos", {6, 2.57f, 8200, 0.30f, false, 0, 1.46f, 0, false, 0, 7850, 1}};
    kinds[9] = {"motorcycle engine", {4, 1.34f, 10800, 0, false, 0, 0, 0, false, 0, 5862, 0.7f}};
    kinds[10] = {"M4", {6, 2.99f, 7200, 1, false, 0, 1.7f}};
    kinds[11] = {"E46 M3", {6, 3.25f, 8000, 0.7f, false, 0, 0}};
    kinds[12] = {"Skyline GT-R", {6, 2.57f, 8200, 0.3f, false, 0, 1.46f}};
    kinds[13] = {"Evo IX", {4, 2.0f, 7600, 0, false, 0, 1.5f}};
    kinds[14] = {"Supra", {6, 3.0f, 7000, 0.35f, false, 0, 1.4f}};
    const char* famous[5] = {"bmw_m4_competition_2022", "bmw_m3_e46_2003", "nissan_skyline_gtr_r34_1999", "mitsubishi_lancer_evo_ix_2006", "toyota_supra_a80_1997"};
    for (int k = 0; k < 5; k++) ownVoice(kinds[size_t(10 + k)].v, famous[k]);
    std::vector<std::array<double, 10>> prints;
    double loudness = 0;
    for (const Kind& k : kinds) {
        EngineSound e = engine;
        e.reset();
        e.voice = k.v;
        std::vector<float> all;
        float peak = 0, last = 0;
        bool finite = true;
        for (int i = 0; i < 48000 * 6; i += 48) { // 1000 to 6000 rpm under load, then the throttle closes
            const float t = float(i) / 48000, load = t < 4.5f ? 0.95f : 0, real = (t < 4.5f ? 1000 + t * 1100 : 5950 - (t - 4.5f) * 2200) * (k.v.limit > 9000 ? k.v.limit / 6600 : 1.0f);
            EngineState a, b;
            b.rpm = real * float(k.v.cylinders) / 6, b.load = b.pedal = load, b.running = true;
            b.turbo = k.v.turbo > 0 ? load : 0, b.boost = k.v.turbo * load, b.air = 0.2f * load;
            a = b, a.rpm = last ? last : b.rpm, last = b.rpm;
            if (i == 48 * 4501) e.blowOff(k.v.turbo);
            float exhaust[48] = {}, bay[48] = {}, crack[48] = {};
            e.render(a, b, 1, exhaust, bay, 48, nullptr, crack); // the pops have their own checks
            for (int s = 0; s < 48; s++) all.push_back(exhaust[s] + bay[s]), peak = std::max(peak, std::fabs(all.back())), finite &= all.back() == all.back();
        }
        std::array<double, 10> print{}; // energy in ten bands: a picture of the sound
        double sum = 0;
        for (int band = 0; band < 10; band++) {
            Filter f;
            f.set(45 * std::pow(1.95f, float(band)), 1.4f);
            for (float v : all) print[size_t(band)] += sqr(double(f.pass(v)));
        }
        for (float v : all) sum += double(v) * double(v);
        const double db = 10 * std::log10(sum / double(all.size()));
        if (prints.empty()) loudness = db;
        double total = 0, nearest = 1e9;
        for (double& q : print) total += q;
        for (double& q : print) q = 10 * std::log10(q / total + 1e-6);
        for (const auto& p : prints) {
            double d = 0;
            for (int band = 0; band < 10; band++) d += sqr(p[size_t(band)] - print[size_t(band)]);
            nearest = std::min(nearest, std::sqrt(d / 10));
        }
        check((std::string(k.name) + ": loudness against the recording, dB").c_str(), finite && std::fabs(db - loudness) < (k.v.cylinders < 4 ? 8.5 : 6.5) && peak < 1.6f, db - loudness);
        if (!prints.empty()) check((std::string(k.name) + ": difference to the others, dB").c_str(), nearest > 1.0, nearest);
        prints.push_back(print);
        log::info("       bands: %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f", print[0], print[1], print[2], print[3], print[4], print[5], print[6], print[7], print[8], print[9]);
        if (const char* folder = std::getenv("GCS_VOICES")) { // to listen to them
            std::vector<int16_t> pcm;
            for (float v : all) pcm.push_back(int16_t(clamp(v * 1.4f, -1, 1) * 32767));
            files::writeSafely(std::string(folder) + "/voice" + std::to_string(prints.size()) + ".raw", pcm.data(), pcm.size() * 2);
        }
    }
    // Pops and bangs: the throttle closes, the pressure of the turbochargers falls slowly as when driving
    {
        struct Case { const char* name; EngineVoice v; int programme; bool much; };
        const EngineVoice skyline{6, 2.57f, 8200, 0.30f, false, 0, 1.46f, 0, false, 2, 7850, 1};
        EngineVoice calm = kinds[2].v, diesel = kinds[3].v;
        for (const Case& c : {Case{"Skyline, comfort", skyline, 0, true}, Case{"Skyline, sport plus", skyline, 2, true}, Case{"2.0 turbo, sport plus", calm, 2, true}, Case{"2.0 turbo, comfort", calm, 0, false}, Case{"diesel, sport plus", diesel, 2, false}}) {
            EngineSound e = engine;
            e.reset();
            e.voice = c.v;
            const int before = EngineSound::popped;
            double rest = 0, pops = 0;
            std::vector<int16_t> pcm; // to listen to them
            float last = 3000, loudest = 0;
            for (int i = 0; i < 48000 * 5; i += 48) {
                const float t = float(i) / 48000, late = t - 2.5f, top = c.v.limit * 0.8f;
                EngineState a, b;
                b.rpm = late < 0 ? lerp(3000, top, t / 2.5f) : top * std::exp(-late / 3.5f);
                b.pedal = late < 0 ? 1.0f : std::max(1 - late / 0.12f, 0.0f), b.load = late < 0 ? 0.95f : 0.95f * std::exp(-late / 0.18f);
                b.running = true, b.turbo = b.load, b.boost = c.v.turbo * b.load, b.air = 0.2f * b.load;
                a = b, a.rpm = last, last = b.rpm;
                if (c.programme == 0 && c.much && (i == 48000 * 3 || i == 48000 * 7 / 2)) e.bang(0.8f); // two flames
                float exhaust[48] = {}, bay[48] = {}, crack[48] = {};
                e.render(a, b, c.programme, exhaust, bay, 48, nullptr, crack);
                if (std::getenv("GCS_VOICES"))
                    for (int s = 0; s < 48; s++) pcm.push_back(int16_t(clamp((exhaust[s] + bay[s] * 0.4f + crack[s]) * 0.8f, -1, 1) * 32767));
                if (late > 0.2f && late < 1.7f)
                    for (int s = 0; s < 48; s++) rest += sqr(double(exhaust[s])), pops += sqr(double(crack[s])), loudest = std::max(loudest, std::fabs(crack[s]));
            }
            const int count = EngineSound::popped - before;
            if (const char* folder = std::getenv("GCS_VOICES")) files::writeSafely(std::string(folder) + "/pops " + c.name + ".raw", pcm.data(), pcm.size() * 2);
            const double over = 10 * std::log10((pops + 1e-9) / (rest + 1e-9));
            log::info("       %s: %d pops, %.1f dB against the engine, loudest sample %.2f", c.name, count, over, double(loudest));
            check((std::string("pops: ") + c.name).c_str(), c.much ? count >= 5 && loudest < 1.5f && (!c.v.pops || over > 6) : count == 0, count);
        }
    }
    // The songs: loud enough, without distortion, the loudspeakers move with the drum; more loudspeakers are heard further
    {
        MusicBox box;
        float left[kSoundBlock], right[kSoundBlock];
        for (int song = 0; song < kSongs; song++) {
            box.play(song);
            double sum = 0;
            float peak = 0, least = 1, most = 0;
            bool finite = true;
            for (int k = 0; k < 2400; k++) {
                box.render(left, right, kSoundBlock);
                for (int i = 0; i < kSoundBlock; i++) sum += sqr(double(left[i])) + sqr(double(right[i])), peak = std::max({peak, std::fabs(left[i]), std::fabs(right[i])}), finite &= left[i] == left[i] && right[i] == right[i];
                if (k > 600) least = std::min(least, box.bass()), most = std::max(most, box.bass());
            }
            const double rms = std::sqrt(sum / 2400 / kSoundBlock / 2);
            check((std::string("song: ") + songName(song).english).c_str(), finite && rms > 0.14 && rms < 0.34 && peak < 1.35f && least < 0.15f && most > 0.85f, rms);
        }
        auto heard = [](const CarTuning& t, bool inside, float open) {
            CarMusic music;
            AudioScene s;
            s.inside = inside;
            s.music.on = true;
            const CarSpeakers q = speakersOf(t);
            s.music.inside = q.inside, s.music.outside = q.outside, s.music.deep = q.deep, s.music.punch = q.punch, s.music.open = open;
            double sum = 0;
            for (int k = 0; k < 900; k++) {
                SoundBuses b{};
                music.render(b, kSoundBlock, s);
                for (int i = 0; k > 100 && i < kSoundBlock; i++) sum += inside ? sqr(double(b.cabin[0][i])) : sqr(double(b.front[i] + b.rear[i]));
            }
            return 10 * std::log10(sum / 799 / kSoundBlock + 1e-12);
        };
        CarTuning loud;
        loud[Tune::DoorSound] = 2, loud[Tune::BootSound] = 2, loud[Tune::NoseSound] = 1, loud[Tune::RoofSound] = 2;
        const double factory = heard({}, false, 0), open = heard({}, false, 1), all = heard(loud, false, 0), cabin = heard({}, true, 0), full = heard(loud, true, 0);
        check("music in the cabin, dB", cabin > -32 && cabin < -8, cabin);
        check("in the street with closed doors: quieter by, dB", cabin - factory > 6 && cabin - factory < 30, cabin - factory);
        check("open doors: louder by, dB", open - factory > 4, open - factory);
        check("loudspeakers in body and roof: louder by, dB", all - factory > 9, all - factory);
        check("in the cabin with a woofer: more by, dB", full - cabin > 1, full - cabin);
    }
    { // People who speak
        VoiceBank bank;
        const TalkLine& l = talkLines()[0];
        const bool there = bank.load(files::data("voices/greek.bin"));
        const SpeechPtr speech = there ? bank.get(l.who, l.greek) : nullptr;
        check("voice: a line is there, s", speech && speech->seconds() > 0.5f, speech ? double(speech->seconds()) : 0);
        if (speech) {
            auto heard = [&](AudioScene::Talk::Way way, bool dull, float& seconds) { // dB where it belongs; how long it is heard
                TalkSound t;
                AudioScene::Talk q;
                q.speech = speech, q.number = 1, q.way = way, q.dull = dull;
                double sum = 0;
                seconds = 0;
                for (int k = 0; k < int(speech->seconds() * 100) + 150; k++) {
                    q.hold = k >= 40 && k < 90; // the game is paused for half a second
                    float mono[kSoundBlock] = {}, both[2][kSoundBlock] = {};
                    t.render(mono, both, kSoundBlock, q, 1);
                    double block = 0, wrong = 0;
                    for (int i = 0; i < kSoundBlock; i++) {
                        const bool world = way == AudioScene::Talk::World;
                        block += sqr(double(world ? mono[i] : both[0][i])), wrong += sqr(double(world ? both[0][i] : mono[i]));
                    }
                    if (wrong > 0 || (k > 46 && k < 90 && block > 1e-4) || !std::isfinite(block)) sum += 1e9;
                    sum += block;
                    if (block > 1e-3) seconds = float(k) / 100;
                }
                return 10 * std::log10(sum / double(speech->x.size()) + 1e-12);
            };
            float a = 0, b = 0, c = 0;
            const double world = heard(AudioScene::Talk::World, false, a), phone = heard(AudioScene::Talk::Phone, false, b), behind = heard(AudioScene::Talk::World, true, c);
            check("voice in the world, dB", world > -26 && world < -12, world);
            check("voice on the telephone, dB", phone > -28 && phone < -10, phone);
            check("voice behind the windows: quieter by, dB", world - behind > 2 && world - behind < 20, world - behind);
            check("after a pause the whole line is heard, s", a > speech->seconds() + 0.25f && a < speech->seconds() + 0.65f, double(a));
        }
    }
    log::info("sound: %d checks, %d failed", checks, failed);
    return failed;
}

} // namespace gcs

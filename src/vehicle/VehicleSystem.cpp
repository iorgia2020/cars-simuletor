#include "vehicle/VehicleSystem.h"
#include "core/Files.h"
#include "core/Log.h"

namespace gcs {

float SteeringLimit::most(const VehiclePhysics& car, float dt) {
    const CarData& d = car.data();
    const float v = car.speed();
    // A good driver keeps the front tyres just below the point where they slide: there they hold best and cost the least speed
    const float use = std::max(car.wheel(0).use, car.wheel(1).use), error = 1.12f - use;
    ease = v > 6 ? clamp(ease + dt * (error > 0 ? std::min(error, 0.4f) * 2.0f : std::max(error, -0.8f) * 7.0f), 0.30f, 1) : approach(ease, 1, dt);
    const float useful = (d.wheelbase * 9.81f * 1.0f / std::max(v * v, 1.0f) + 0.105f) * ease;
    return std::min(d.steeringLock, useful * d.steeringRatio);
}

void VehicleSystem::init(WorldManager& map) {
    m_map = &map;
    m_world = std::make_unique<PhysicsWorld>();
    m_ground.init(map, *m_world);
    Ini f;
    if (!f.load(files::data("cars/bmw_m4_competition_2022/car.ini"))) fatal("data/cars/bmw_m4_competition_2022/car.ini is missing. Unpack the whole folder of the game again.");
    CarData d;
    d.read(f);
    m_physics.init(d, *m_world, m_ground);
}

void VehicleSystem::setCar(const CarData& data, int cylinders) {
    m_physics.init(data, *m_world, m_ground);
    m_physics.warm(m_physics.air.temperature); // it has been standing
    m_cylinders = cylinders;
    m_fuelUsed = m_physics.engine().fuelUsed;
    if (!m_ready) return;
    Vec3 f = rotate(m_pose.rotation, {0, 0, -1});
    reset(m_pose.position, std::atan2(f.x, -f.z));
    m_physics.engine().reset(false);
    heard.clear();
}

void VehicleSystem::destroy() {
    if (m_world) m_ground.clear();
    m_world.reset();
}

void VehicleSystem::reset(DVec3 position, float heading) {
    m_ground.update(position);
    Quat q = axisAngle({0, 1, 0}, -heading);
    // Lay the car on the ground: heights under the four wheels
    const CarData& d = m_physics.data();
    Vec3 forward = rotate(q, {0, 0, -1}), right = rotate(q, {1, 0, 0});
    auto ground = [&](float a, float b) {
        DVec3 p = position + right * a + forward * b;
        GroundPoint g = m_ground.at(0, p.x, p.z, 1e9);
        p.y = g.height > -1e8 ? g.height : m_map->surface(p.x, p.z).height;
        if (!std::isfinite(p.y)) p.y = m_map->roads().nearest(p.x, p.z, 60).height; // the ground is open: a tunnel or a bridge
        return p;
    };
    float w = d.axle[0].track * 0.5f, l = d.wheelbase * 0.5f;
    DVec3 fl = ground(-w, l), fr = ground(w, l), rl = ground(-w, -l), rr = ground(w, -l);
    Vec3 up = normalize(cross((rl - fl) + (rr - fr), (fr - fl) + (rr - rl)));
    if (up.y < 0) up = -up;
    Vec3 axis = cross(Vec3{0, 1, 0}, up);
    float s = length(axis);
    if (s > 1e-5f) q = normalize(axisAngle(axis, std::asin(clamp(s, 0, 1))) * q);
    position.y = (fl.y + fr.y + rl.y + rr.y) * 0.25;

    bool running = m_physics.engine().running() || !m_ready;
    m_physics.engine().reset(running);
    m_physics.gearbox().reset();
    m_physics.place(position, q);
    m_physics.controls = CarControls();
    m_steering = m_throttle = m_brake = m_still = 0;
    m_rest = 0;
    m_hold = true;
    hoist = m_hoisted = 0;
    m_old = m_new = m_pose = capture();
    m_ready = true;
}

void VehicleSystem::roll(float speed) {
    if (!m_ready || speed < 3) return;
    m_physics.engine().reset(true);
    m_physics.place(m_new.position, m_new.rotation, speed);
    const CarData& d = m_physics.data();
    Gearbox& box = m_physics.gearbox();
    const float wheel = speed / d.axle[1].tyre.radius;
    for (int g = box.gears(); g > 1; g--) // the gear in which it would drive now
        if (const float turns = wheel * std::fabs(box.ratio(g)); turns * 30 / kPi > std::max(d.engine.idle * 2.4f, 1700.0f)) {
            box.engage(g);
            m_physics.engine().speed = turns;
            break;
        }
    m_hold = false;
    m_old = m_new = m_pose = capture();
}

CarPose VehicleSystem::capture() const {
    CarPose p;
    p.position = m_physics.position();
    p.rotation = m_physics.rotation();
    const CarData& d = m_physics.data();
    for (int i = 0; i < 4; i++) {
        const WheelState& w = m_physics.wheel(i);
        CarPose::Wheel& o = p.wheel[i];
        o.centre = {(i & 1 ? 0.5f : -0.5f) * d.axle[i / 2].track, m_physics.wheelHeight(i), (i / 2 ? 0.5f : -0.5f) * d.wheelbase};
        o.steer = w.steer;
        o.camber = -w.camber;
        o.spin = w.turned;
        o.speed = w.spin;
        o.discHeat = smoothstep(780, 1250, w.discHeat);
    }
    p.steering = m_physics.controls.steering;
    return p;
}

CarStep VehicleSystem::listen() {
    CarStep s;
    Engine& e = m_physics.engine();
    s.rpm = e.rpm() * float(m_cylinders) / 6; // the recordings are of a straight six: the same number of explosions per second
    s.load = e.load();
    s.pedal = m_throttle;
    s.turbo = e.turboSpeed();
    s.boost = e.boost();
    s.air = e.airFlow();
    s.cold = e.cold;
    s.blowOff = e.takeBlowOff();
    s.running = e.running() && m_cylinders > 0; // electric cars are silent
    s.cranking = e.cranking() && m_cylinders > 0;
    s.shifting = m_physics.gearbox().shifting();
    s.speed = m_physics.speed();
    for (int i = 0; i < 4; i++) {
        const WheelState& w = m_physics.wheel(i);
        s.wheel[i] = {w.load, w.slide, w.use, w.contact.water, uint8_t(w.contact.ground), w.contact.touches};
    }
    return s;
}

bool VehicleSystem::select(Selector s) {
    if (m_physics.gearbox().selector() == Selector::Park && s != Selector::Park && m_physics.controls.brake < 0.05f && std::fabs(m_physics.speed()) < 0.5f) m_hold = true; // the brake holds until the driver goes
    return m_physics.gearbox().select(s, m_physics.speed());
}

void VehicleSystem::startEngine() {
    Engine& e = m_physics.engine();
    if (!e.running() && !e.cranking() && fuel > 0 && !m_boiled) e.start();
}

void VehicleSystem::toggleEngine() {
    Engine& e = m_physics.engine();
    if (e.running() || e.cranking()) {
        e.stop();
        if (std::fabs(m_physics.speed()) < 1) m_physics.gearbox().select(Selector::Park, m_physics.speed());
    } else {
        startEngine();
    }
}

void VehicleSystem::indicator(int side) {
    m_indicator = m_indicator == side ? 0 : side;
    m_blink = 0;
    m_turnedBack = 0;
}

void VehicleSystem::setDamage(const CarDamage& d) {
    for (size_t i = 0; i < 4; i++) m_physics.bent[i] = d.state().wheel[i];
    m_engineBroken = d.state().engine;
    m_leak = d.state().radiator;
}

Collision VehicleSystem::takeCollision() {
    Collision c = m_hit;
    m_hit = Collision();
    return c;
}

void VehicleSystem::drive(const DriverInput& in, const DrivingSettings& settings, float dt) {
    const CarData& d = m_physics.data();
    CarControls& c = m_physics.controls;
    Gearbox& box = m_physics.gearbox();
    float v = m_physics.speed(), fast = std::fabs(v);
    float throttle = in.throttle, brake = in.brake;

    // The selector follows the pedals: brake at standstill goes to R, the pedals change places there
    if (settings.keySelector) {
        bool back = box.selector() == Selector::Reverse;
        float forwards = in.throttle, backwards = in.brake;
        if (back) std::swap(throttle, brake);
        m_still = fast < 0.4f ? m_still + dt : 0;
        if (forwards > 0.05f && box.selector() != Selector::Drive && v > -1.2f) box.select(Selector::Drive, std::max(v, -1.0f));
        else if (backwards > 0.4f && !back && m_still > 0.35f && forwards < 0.05f) box.select(Selector::Reverse, v);
        if (forwards > 0.05f || backwards > 0.4f) startEngine();
    }

    // Keys know only on and off: move the pedals like a foot
    if (in.digital) {
        m_throttle = approach(m_throttle, throttle, dt * (throttle > m_throttle ? 3.6f : 9.0f));
        m_brake = approach(m_brake, brake, dt * (brake > m_brake ? 4.5f : 10.0f));
    } else {
        m_throttle = throttle;
        m_brake = brake;
    }
    // The car stays where it stopped until the driver goes (Auto Hold)
    if (fast < 0.25f && m_brake > 0.15f && m_throttle < 0.02f) m_hold = true;
    if (m_throttle > 0.03f || fast > 1.5f) m_hold = false;

    // Steering wheel
    float wanted;
    if (in.wheel) {
        wanted = clamp(in.steer * in.wheelRange, -d.steeringLock, d.steeringLock);
        m_steering = wanted;
    } else {
        // Not more than the front tyres can use at this speed
        const float most = m_most.most(m_physics, dt);
        float value = in.digital ? in.steer : in.steer * (0.35f + 0.65f * std::fabs(in.steer));
        wanted = value * most;
        if (settings.steeringHelp && v > 5) { // steer into a slide
            float drift = std::atan2(m_physics.sideSpeed(), v), over = std::max(std::fabs(drift) - 0.035f, 0.0f) * sign(drift);
            wanted += over * 0.85f * d.steeringRatio * smoothstep(5, 10, v);
        }
        wanted = clamp(wanted, -d.steeringLock, d.steeringLock);
        float speed = (in.digital ? 9.0f : 14.0f) / (1 + fast * 0.012f); // rad/s of the steering wheel
        bool returning = std::fabs(wanted) < std::fabs(m_steering) || wanted * m_steering < 0;
        float step = speed * (returning ? 1.35f : 1.0f) * dt;
        float smoothed = damp(m_steering, wanted, in.digital ? 0.055f : 0.03f, dt);
        m_steering = approach(m_steering, smoothed, step);
    }

    const float broken = 1 - condition;
    c.steering = m_steering;
    c.throttle = m_throttle * (1 - 0.70f * std::max(smoothstep(0.15f, 1.0f, broken), m_engineBroken));
    c.brake = m_hold ? std::max(m_brake, 0.35f) : m_brake;
    c.handBrake = in.handBrake;
    c.manual = !settings.automatic;
    c.programme = settings.programme;
    c.stability = settings.stability;
    c.abs = settings.abs;
    if (m_up) c.shiftUp = true;
    if (m_down) c.shiftDown = true;
    m_up = m_down = false;
}

void VehicleSystem::updateLamps(float dt) {
    CarLamps& l = m_lampsNow;
    bool on = m_physics.engine().running() || m_lights > 1;
    bool low = m_lights == 3 || (m_lights == 0 && m_physics.engine().running() && m_dark > 0.12f);
    auto fade = [&](float& v, float target, float half) { v = damp(v, target, half, dt); }; // LEDs of this car fade a little
    fade(l.low, low ? 1.0f : 0.0f, 0.04f);
    fade(l.high, (low && m_high) || m_flash ? 1.0f : 0.0f, 0.03f);
    fade(l.day, on && m_lights != 1 ? (low ? 0.45f : 1.0f) : 0.0f, 0.05f);
    fade(l.rear, low || m_lights == 2 ? 1.0f : 0.0f, 0.05f);
    bool braking = m_physics.controls.brake > 0.04f && (m_physics.gearbox().selector() != Selector::Park);
    fade(l.brake, braking ? 1.0f : 0.0f, 0.018f);
    fade(l.reverse, m_physics.gearbox().selector() == Selector::Reverse && m_physics.engine().running() ? 1.0f : 0.0f, 0.03f);
    // Indicators, 90 times a minute; they end by themselves when the steering wheel turns back
    if (m_indicator) {
        m_blink = std::fmod(m_blink + dt, 0.667f);
        if (m_indicator != 2) {
            float turned = m_steering * float(m_indicator);
            m_turnedBack = std::max(m_turnedBack, turned);
            if (m_turnedBack > 1.6f && turned < m_turnedBack - 1.3f) m_indicator = 0;
        }
    }
    bool lit = m_blink < 0.36f;
    auto side = [&](int s) { return m_indicator == s || m_indicator == 2 ? (lit ? 1.0f : -1.0f) : 0.0f; };
    l.left = side(-1);
    l.right = side(1);
    bool power = m_physics.engine().running();
    fade(l.cabin, power ? saturate((m_dark - 0.10f) * 2.5f) : 0.0f, 0.3f);
    fade(l.screens, power ? lerp(2.0f, 0.8f, saturate(m_dark * 1.2f)) : 0.0f, 0.25f);
}

void VehicleSystem::update(const DriverInput& input, const DrivingSettings& settings, float dt) {
    if (!m_ready) return;
    bool ground = m_ground.update(m_physics.position(), walker);
    if (hoist > 0 || m_hoisted > 0) {
        if (m_physics.engine().running()) m_physics.engine().reset(false);
        DVec3 at = m_physics.position();
        at.y += double(hoist - m_hoisted);
        m_physics.place(at, m_physics.rotation());
        m_hoisted = hoist;
        if (hoist > 0) {
            for (m_rest += dt; m_rest >= VehiclePhysics::kStep; m_rest -= VehiclePhysics::kStep) m_physics.place(at, m_physics.rotation()), m_world->step(VehiclePhysics::kStep);
            m_physics.place(at, m_physics.rotation());
            m_old = m_new = m_pose = capture();
            for (CarPose::Wheel& w : m_pose.wheel) w.centre.y -= std::min(hoist * 0.5f, 0.07f); // they hang down
            updateLamps(dt);
            return;
        }
        m_hold = true;
    }
    m_physics.setLoad(m_physics.data().engine.electric ? 0 : (fuel - 0.9f) * tank() * m_physics.data().density); // the data sheets weigh a car with nine tenths of its petrol
    m_rest += dt;
    int steps = 0;
    const float h = VehiclePhysics::kStep;
    if (!ground) m_rest = std::min(m_rest, h); // never drive into a part of the map that is not there yet
    while (m_rest >= h) {
        m_rest -= h;
        if (++steps > 60) { // the computer is far too slow: slow motion instead of a standstill
            m_rest = 0;
            break;
        }
        if (!ground) break;
        m_old = m_new;
        drive(input, settings, h);
        m_physics.step();
        if (const DVec3 p = m_physics.position(); !std::isfinite(p.x + p.y + p.z) || !std::isfinite(dot(m_physics.velocity(), m_physics.velocity()))) { // back to the last place that was one
            const Vec3 f = rotate(m_old.rotation, {0, 0, -1});
            log::warn("physics: the car was nowhere, last at %.1f %.1f %.1f", m_old.position.x, m_old.position.y, m_old.position.z);
            reset(m_old.position, std::atan2(f.x, -f.z));
            m_rest = 0;
            break;
        }
        const Collision& hit = m_world->collision();
        if (hit.speed > m_hit.speed) m_hit = hit;
        else m_hit.slide = std::max(m_hit.slide, hit.slide);
        m_new = capture();
        if (trace) {
            Trace t{};
            const Trace* last = trace->empty() ? nullptr : &trace->back();
            t.time = (last ? last->time : 0) + h;
            t.speed = m_physics.speed();
            t.way = (last ? last->way : 0) + t.speed * h;
            t.height = float(m_new.position.y);
            t.pitch = std::asin(clamp(rotate(m_new.rotation, {0, 0, -1}).y, -1, 1));
            t.roll = std::asin(clamp(rotate(m_new.rotation, {1, 0, 0}).y, -1, 1));
            t.up = dot(m_physics.velocity(), {0, 1, 0});
            for (int i = 0; i < 4; i++) t.travel[i] = m_physics.wheel(i).travel, t.ground[i] = float(m_physics.wheel(i).contact.point.y), t.load[i] = m_physics.wheel(i).load;
            trace->push_back(t);
        }
        if (heard.size() < 480) heard.push_back(listen());
        double way = double(std::fabs(m_physics.speed()) * h) * 0.001;
        odometer += way;
        trip += float(way);
    }
    float used = m_physics.engine().fuelUsed;
    fuel = std::max(fuel - std::max(used - m_fuelUsed, 0.0f) / (m_physics.data().density * tank()), 0.0f);
    m_fuelUsed = used;
    if (const Engine& e = m_physics.engine(); m_cylinders > 0) {
        const float work = e.running() ? 0.25f + 0.75f * saturate(e.rpm() / 6000) * (0.3f + 0.7f * e.load()) : 0.0f, wind = saturate(std::fabs(m_physics.speed()) / 25);
        const float strain = e.data().strain * std::max(work - 0.45f, 0.0f) * 1.45f * (1.15f - 0.3f * wind); // a programme that asks for too much
        const float goal = e.running() ? 0.5f + strain + m_leak * (0.45f + 1.1f * work - 0.25f * wind) : 0.0f;
        m_physics.engine().cold = e.running() && std::fabs(m_physics.speed()) < 14 ? saturate(1 - heat / 0.22f) : 0;
        heat = approach(heat, goal, dt * (e.running() ? (heat < 0.5f ? 1 / 180.0f : 1 / 55.0f) : 1 / 120.0f));
        if (heat >= 1 && e.running()) m_physics.engine().stop(), m_boiled = true;
        if (heat < 0.72f) m_boiled = false;
    }
    if (fuel <= 0 && (m_physics.engine().running() || m_physics.engine().cranking())) m_physics.engine().stop();
    // Between the last two steps, so the picture is smooth at every frame rate
    float t = saturate(m_rest / h);
    m_pose = m_new;
    m_pose.position = m_old.position + (m_new.position - m_old.position) * t;
    m_pose.rotation = nlerp(m_old.rotation, m_new.rotation, t);
    for (int i = 0; i < 4; i++) {
        CarPose::Wheel &a = m_old.wheel[i], &b = m_new.wheel[i], &o = m_pose.wheel[i];
        o.centre = lerp(a.centre, b.centre, t);
        o.steer = lerp(a.steer, b.steer, t);
        o.spin = a.spin + wrapAngle(b.spin - a.spin) * t;
    }
    m_pose.steering = lerp(m_old.steering, m_new.steering, t);
    updateLamps(dt);
}

} // namespace gcs

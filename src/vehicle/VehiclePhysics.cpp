#include "vehicle/VehiclePhysics.h"

namespace gcs {

namespace {
constexpr float kGravity = 9.81f, kAir = 1.20f;
} // namespace

void CarData::read(const Ini& f) {
    name = f.text("car", "name");
    mass = f.need("car", "kerb_mass") + f.need("car", "driver");
    frontShare = f.need("car", "front_share");
    gravityHeight = f.need("car", "gravity_height");
    wheelbase = f.need("car", "wheelbase");
    std::vector<float> i = f.needAll("car", "inertia", 3);
    inertia = {i[0], i[1], i[2]};
    dragArea = f.need("body", "drag_area");
    topSpeed = f.need("body", "top_speed") / 3.6f;

    auto pair = [&](const char* section, const char* name, float CarData::Axle::* where, float scale = 1) {
        std::vector<float> v = f.needAll(section, name, 2);
        for (int a = 0; a < 2; a++) axle[a].*where = v[size_t(a)] * scale;
    };
    auto tyre = [&](const char* section, const char* name, float TyreData::* where) {
        std::vector<float> v = f.needAll(section, name, 1);
        for (int a = 0; a < 2; a++) axle[a].tyre.*where = v[v.size() > 1 ? size_t(a) : 0];
    };
    pair("car", "track", &Axle::track);
    pair("body", "lift_area", &Axle::lift);
    pair("wheels", "unsprung", &Axle::unsprung);
    pair("wheels", "inertia", &Axle::inertia);
    tyre("wheels", "radius", &TyreData::radius);
    tyre("wheels", "width", &TyreData::width);
    tyre("wheels", "rim", &TyreData::rim);
    tyre("tyres", "spring", &TyreData::spring);
    tyre("tyres", "damping", &TyreData::damping);
    tyre("tyres", "load", &TyreData::load);
    tyre("tyres", "grip_x", &TyreData::gripX);
    tyre("tyres", "grip_y", &TyreData::gripY);
    tyre("tyres", "load_sensitivity", &TyreData::loadSensitivity);
    tyre("tyres", "stiffness_x", &TyreData::stiffnessX);
    tyre("tyres", "stiffness_y", &TyreData::stiffnessY);
    tyre("tyres", "shape_x", &TyreData::shapeX);
    tyre("tyres", "shape_y", &TyreData::shapeY);
    tyre("tyres", "curve_x", &TyreData::curveX);
    tyre("tyres", "curve_y", &TyreData::curveY);
    tyre("tyres", "camber_grip", &TyreData::camberGrip);
    tyre("tyres", "trail", &TyreData::trail);
    tyre("tyres", "rolling", &TyreData::rolling);
    std::vector<float> relaxation = f.needAll("tyres", "relaxation", 2);
    for (Axle& a : axle) a.tyre.relaxationX = relaxation[0], a.tyre.relaxationY = relaxation[1];

    const float deg = kPi / 180;
    pair("suspension", "spring", &Axle::spring);
    pair("suspension", "bar", &Axle::bar);
    pair("suspension", "bump", &Axle::bump);
    pair("suspension", "rebound", &Axle::rebound);
    pair("suspension", "travel_in", &Axle::travelIn);
    pair("suspension", "travel_out", &Axle::travelOut);
    pair("suspension", "roll_centre", &Axle::rollCentre);
    pair("suspension", "camber", &Axle::camber, deg);
    pair("suspension", "camber_gain", &Axle::camberGain, deg);
    pair("suspension", "toe", &Axle::toe, deg);
    knee = f.need("suspension", "knee");
    open = f.need("suspension", "open");
    bumpStop = f.need("suspension", "bump_stop");
    antiDive = f.need("suspension", "anti_dive");
    antiLift = f.need("suspension", "anti_lift");
    antiSquat = f.need("suspension", "anti_squat");
    steeringRatio = f.need("steering", "ratio");
    steeringLock = f.need("steering", "lock") * deg;
    ackermann = f.need("steering", "ackermann");
    steeringTrail = f.need("steering", "trail");
    pair("brakes", "torque", &Axle::brake);
    pair("brakes", "disc_mass", &Axle::discMass);
    pair("brakes", "disc_radius", &Axle::discRadius);
    handBrake = f.need("brakes", "hand_brake");
    lockMax = f.need("differential", "lock_max");
    lockPreload = f.need("differential", "preload");
    drive[0] = clamp(f.number("differential", "front", 0), 0, 1);
    driveMost = clamp(f.number("differential", "front_most", 0), 0, 0.9f);
    drive[1] = 1 - drive[0];
    launch = f.flag("gearbox", "launch", true);
    engine.read(f);
    gearbox.read(f);
    tank = f.number("car", "tank", tank);
    density = engine.electric ? 1 : 0.745f;
    if (f.has("body", "size")) { // width, height, front end, rear end
        std::vector<float> s = f.needAll("body", "size", 4);
        half = {s[0] * 0.5f, s[1], 0};
        front = s[2];
        rear = s[3];
    }
}

void VehiclePhysics::init(const CarData& data, PhysicsWorld& world, GroundSurface& ground) {
    m_d = data;
    m_driveLeast = m_d.drive[0];
    m_world = &world;
    m_ground = &ground;
    m_engine.init(m_d.engine);
    m_gearbox.init(m_d.gearbox);
    m_mass = m_d.mass;
    m_sprungMass = m_d.mass - 2 * (m_d.axle[0].unsprung + m_d.axle[1].unsprung);
    for (int a = 0; a < 2; a++) {
        const CarData::Axle& x = m_d.axle[a];
        float load = m_d.mass * kGravity * (a ? 1 - m_d.frontShare : m_d.frontShare) * 0.5f;
        m_rest[a] = load - x.unsprung * kGravity;
        m_hub[a] = x.tyre.radius - load / x.tyre.spring + m_d.lower;
    }
    // Shape for collisions: bumper to bumper, and the cabin above it. Points around the centre of mass.
    float h = m_d.gravityHeight, z = m_d.gravityZ();
    std::vector<Vec3> lower, upper;
    auto fit = [&](Vec3 p, float side) { // the numbers below are those of the M4
        return Vec3{p.x * side * m_d.half.x / 0.93f, (p.y - 0.16f) * (m_d.half.y - 0.16f) / 1.20f + 0.16f - h, (p.z < 0 ? p.z * m_d.front / -2.28f : p.z * m_d.rear / 2.38f) - z};
    };
    for (float x : {-1.0f, 1.0f}) {
        for (Vec3 p : {Vec3{0.86f, 0.16f, -1.95f}, {0.55f, 0.17f, -2.28f}, {0.90f, 0.45f, -1.70f}, {0.62f, 0.60f, -2.26f}, {0.88f, 0.72f, -1.45f}, {0.92f, 0.16f, 1.55f},
                       {0.93f, 0.55f, 1.70f}, {0.70f, 0.24f, 2.30f}, {0.72f, 0.62f, 2.38f}, {0.80f, 0.95f, 1.95f}, {0.90f, 0.85f, 0.2f}, {0.91f, 0.16f, 0.0f}})
            lower.push_back(fit(p, x));
        for (Vec3 p : {Vec3{0.82f, 0.85f, -0.95f}, {0.55f, 1.34f, -0.10f}, {0.56f, 1.36f, 0.45f}, {0.60f, 1.20f, 1.20f}, {0.78f, 0.90f, 1.85f}}) upper.push_back(fit(p, x));
    }
    world.createCar({lower, upper}, m_sprungMass, m_d.inertia);
}

void VehiclePhysics::setLoad(float kilograms) {
    const float mass = m_d.mass + kilograms;
    if (std::fabs(mass - m_mass) < 0.05f) return;
    m_sprungMass += mass - m_mass;
    m_mass = mass;
    m_world->setCarMass(m_sprungMass);
}
void VehiclePhysics::warm(float degrees) {
    for (WheelState& w : m_wheel) w.tyre.tread = w.tyre.core = degrees;
}

DVec3 VehiclePhysics::position() const { return m_body.position - rotate(m_body.rotation, {0, m_d.gravityHeight, m_d.gravityZ()}); }
float VehiclePhysics::wheelHeight(int i) const { return m_hub[i / 2] + m_wheel[i].travel; }
int VehiclePhysics::wheelsOnGround() const {
    int n = 0;
    for (const WheelState& w : m_wheel) n += w.load > 1;
    return n;
}

void VehiclePhysics::place(DVec3 position, Quat rotation, float speed) {
    m_body.rotation = normalize(rotation);
    m_body.position = position + rotate(m_body.rotation, {0, m_d.gravityHeight - m_d.lower, m_d.gravityZ()});
    m_body.velocity = rotate(m_body.rotation, {0, 0, -speed});
    m_body.spin = {};
    m_world->placeCar(m_body.position, m_body.rotation, m_body.velocity, {});
    for (int i = 0; i < 4; i++) {
        const CarData::Axle& a = m_d.axle[i / 2];
        float heat = m_wheel[i].discHeat;
        const TyreState tyre = m_wheel[i].tyre;
        m_wheel[i] = WheelState();
        m_wheel[i].discHeat = heat;
        m_wheel[i].tyre = tyre;
        m_wheel[i].spin = speed / (a.tyre.radius * 0.985f);
        m_tyre[i].reset();
        m_lastDepth[i] = a.tyre.radius - (m_hub[i / 2] - m_d.lower);
        m_trim[i] = 0.97f;
        m_brakeLimit[i] = 1e9f;
        m_extraBrake[i] = 0;
    }
    m_speed = speed;
    m_side = m_yaw = 0;
    m_allowed = m_limiter = 1;
    m_traction = 0.95f;
    m_torqueLimit = m_startLimit = 1e9f;
    m_launch = false;
    m_acceleration = {};
    if (speed > 3) {
        m_gearbox.select(Selector::Drive, 0);
        m_engine.speed = clamp(m_wheel[2].spin * m_gearbox.ratio(), 80, m_d.engine.limit * kPi / 30);
    }
}

float VehiclePhysics::suspension(int w, float& bar) {
    const CarData::Axle& a = m_d.axle[w / 2];
    WheelState& s = m_wheel[w];
    float t = s.travel, v = s.travelSpeed;
    float f = m_rest[w / 2] + a.spring * t;
    float in = t - m_d.bumpStop;
    if (in > 0) f += a.spring * (in * 0.9f + in * in * 38); // rubber stop, gets hard quickly
    if (t > a.travelIn) f += 900000 * (t - a.travelIn);
    if (t < -a.travelOut) f += 260000 * (t + a.travelOut);
    float c = v > 0 ? a.bump : a.rebound, k = std::fabs(v);
    float d = k < m_d.knee ? c * k : c * (m_d.knee + (k - m_d.knee) * m_d.open);
    s.spring = f, s.damper = v > 0 ? d : -d;
    f += s.damper;
    s.bar = bar = a.bar * (t - m_wheel[w ^ 1].travel);
    return f + bar;
}

// ABS, traction and stability control: they see what the sensors of the car see and move brakes and throttle
void VehiclePhysics::electronics(float dt) {
    m_absTime = std::max(m_absTime - dt, 0.0f);
    m_stabilityTime = std::max(m_stabilityTime - dt, 0.0f);
    float v = std::fabs(m_speed);
    for (int i = 0; i < 4; i++) {
        WheelState& w = m_wheel[i];
        // ABS: never more torque than the tyre can bring to the road, corrected by the slip that is measured
        bool pressed = controls.brake > 0.02f || m_extraBrake[i] > 0;
        m_brakeLimit[i] = 1e9f;
        w.absWorks = false;
        if (controls.abs && pressed && v > 1.2f && w.load > 100) {
            float braked = w.slipX < 0 ? w.use : 0, error = 0.98f - braked;
            m_trim[i] = clamp(m_trim[i] + dt * error * (error > 0 ? 2.5f : 5.0f), 0.35f, 1.12f);
            float along = std::sqrt(std::max(sqr(w.grip) - sqr(w.forceY), sqr(w.grip * 0.25f)));
            m_brakeLimit[i] = std::max(m_trim[i] * along * m_d.axle[i / 2].tyre.radius * (1 - clamp((braked - 1.05f) * 0.9f, 0, 0.95f)), 40.0f);
            w.absWorks = controls.brake * m_d.axle[i / 2].brake > m_brakeLimit[i] && controls.brake > 0.1f;
            if (w.absWorks) m_absTime = 0.12f;
        } else {
            m_trim[i] = approach(m_trim[i], 0.97f, dt);
        }
        m_extraBrake[i] = approach(m_extraBrake[i], 0, dt * 9000);
    }

    Stability mode = controls.stability;
    m_torqueLimit = 1e9f;
    float ratio = m_gearbox.ratio(), direction = ratio < 0 ? -1.0f : 1.0f;
    // Both pedals at standstill in D: launch control, until the driver lifts
    if (controls.throttle > 0.9f && controls.brake > 0.3f && v < 1 && mode != Stability::Off && m_d.launch) m_launch = true;
    if (controls.throttle < 0.7f || m_speed > 45) m_launch = false;
    if (mode != Stability::Off && ratio != 0 && controls.throttle > 0.02f) {
        // Traction: the engine gives what the rear tyres can take
        auto driven = [&](int i) { return m_wheel[i].slipX * direction > 0 ? m_wheel[i].use : 0.0f; };
        float use = 0;
        for (int a = 0; a < 4; a += 2)
            if (m_d.drive[a / 2] > 0) use = std::max(use, std::max(std::min(driven(a), driven(a + 1)) + 0.25f * std::fabs(driven(a) - driven(a + 1)), 0.5f * std::max(driven(a), driven(a + 1))));
        float target = m_launch ? 1.0f : (mode == Stability::Full ? 0.90f : 1.65f), top = mode == Stability::Full || m_launch ? 1.10f : 1.45f;
        float error = target - use;
        m_traction = clamp(m_traction + dt * (error > 0 ? std::min(error, 0.5f) * 2.0f : std::max(error, -3.0f) * 1.6f), 0.3f, top);
        float radius = m_d.axle[m_d.drive[1] > 0 ? 1 : 0].tyre.radius, grip = 1e9f;
        for (int a = 0; a < 4; a += 2) { // the axle with the least grip for its share decides
            if (m_d.drive[a / 2] <= 0) continue;
            float both = 0;
            for (int i = a; i < a + 2; i++) both += std::sqrt(std::max(sqr(m_wheel[i].grip) - sqr(m_wheel[i].forceY) * (mode == Stability::Full ? 1.0f : 0.4f), sqr(m_wheel[i].grip * (mode == Stability::Full ? 0.32f : 0.2f))));
            grip = std::min(grip, both / m_d.drive[a / 2]);
        }
        float wheels = m_traction * grip * radius * (1 - clamp((use - target - 0.10f) * 0.5f, 0, 0.8f));
        float pump = 0, turbine = 0, gain = 1, r = std::fabs(ratio), input = m_gearbox.data().efficiency * r;
        if (m_gearbox.converterWorks()) m_gearbox.converter(m_engine.speed, shaft() * ratio, pump, turbine);
        if (pump > 20 && m_gearbox.clutch() < 100) gain = turbine / pump;
        float forward = std::max(-m_acceleration.z * direction, 0.0f);
        m_torqueLimit = std::max(wheels / (input * gain) + m_d.engine.inertia * r * forward / radius, 15.0f);
        m_startLimit = 1e9f;
        if (m_launch && m_gearbox.converterWorks() && m_gearbox.clutch() < 300) {
            // Launch: the engine keeps its speed, a clutch in the gearbox lets through what the tyres can take
            m_startLimit = controls.brake > 0.3f ? 900 : wheels / input;
            float used = std::min(turbine, m_startLimit) / gain;
            m_torqueLimit = clamp(used + ((m_d.engine.launch > 0 ? m_d.engine.launch * kPi / 30 : 300) - m_engine.speed) * 6, 0, m_d.engine.torque);
        } else if (controls.brake > 0.3f && v < 1) m_torqueLimit = std::min(220.0f, m_d.engine.torque * 0.6f); // held by the brakes
        else if (use > target + 0.05f && controls.throttle > 0.1f) m_stabilityTime = 0.15f;
        // What the converter gives too much at the start goes into the brakes, also one wheel that spins alone
        float excess = std::min(turbine, m_startLimit) * input - wheels;
        for (int i = 0; i < 4; i++) {
            if (m_d.drive[i / 2] <= 0) continue;
            if (excess > 0 && driven(i) > target && v < 20) m_extraBrake[i] = std::max(m_extraBrake[i], std::min(excess * 0.5f * m_d.drive[i / 2], 2200.0f));
            float more = m_wheel[i].slide - m_wheel[i ^ 1].slide;
            if (more > 1.0f && driven(i) > 1.6f && v < 25) m_extraBrake[i] = std::max(m_extraBrake[i], std::min(more * 260, 1300.0f));
        }
    } else {
        m_traction = approach(m_traction, 0.95f, dt);
        m_startLimit = 1e9f;
    }
    m_allowed = std::min(m_allowed + dt * 2.5f, 1.0f);

    // Yaw: compare the turning of the car with what the steering asks for
    if (mode != Stability::Off && m_speed > 5 && wheelsOnGround() >= 3) {
        float steer = (m_wheel[0].steer + m_wheel[1].steer) * 0.5f, characteristic = 27;
        float grip = 0;
        for (const WheelState& w : m_wheel) grip += properties(w.contact.ground).grip * (1 - properties(w.contact.ground).wet * m_ground->wetness) * 0.25f;
        float wish = m_speed * steer / (m_d.wheelbase * (1 + sqr(m_speed / characteristic))), possible = 1.02f * kGravity * grip / m_speed;
        wish = clamp(wish, -possible, possible);
        float way = std::fabs(m_yaw) > 0.05f ? sign(m_yaw) : sign(wish), more = (m_yaw - wish) * way;
        float drift = std::atan2(m_side, m_speed), allowance = mode == Stability::Full ? 0.085f : 0.26f, angle = mode == Stability::Full ? 0.112f : 0.27f;
        float tooMuch = std::max(more - allowance, 0.0f) + (drift * way < 0 && std::fabs(drift) > angle ? (std::fabs(drift) - angle) * 1.6f : 0.0f);
        if (tooMuch > 0) { // the rear comes round: brake the outer front wheel, less throttle
            int outer = way > 0 ? 0 : 1;
            m_extraBrake[outer] = std::max(m_extraBrake[outer], std::min(tooMuch * 15000, 3200.0f));
            m_extraBrake[outer + 2] = std::max(m_extraBrake[outer + 2], std::min(tooMuch * 3000, 700.0f));
            m_allowed = std::min(m_allowed, std::max(1 - tooMuch * 7, 0.0f));
            m_stabilityTime = 0.2f;
        } else if (mode == Stability::Full && -more > 0.14f && std::fabs(wish) > 0.12f) { // the front slides out: brake the inner rear wheel
            int inner = wish > 0 ? 3 : 2;
            m_extraBrake[inner] = std::max(m_extraBrake[inner], std::min((-more - 0.14f) * 4000, 700.0f));
            if (m_wheel[0].use > 1.1f || m_wheel[1].use > 1.1f) m_allowed = std::min(m_allowed, std::max(1 - (-more - 0.14f) * 1.5f, 0.6f));
            m_stabilityTime = 0.2f;
        }
    }
    // Top speed limited by the control unit
    float over = m_speed - m_d.topSpeed;
    m_limiter = damp(m_limiter, saturate(0.5f - over * 1.4f), 0.10f, dt);
}

void VehiclePhysics::part(float h, bool first, Forces& sum) {
    const Quat q = m_body.rotation;
    const Vec3 X = rotate(q, {1, 0, 0}), Y = rotate(q, {0, 1, 0}), Z = rotate(q, {0, 0, 1});
    const float cg = m_d.gravityHeight, cz = m_d.gravityZ();
    Vec3 F{}, T{};
    float wheelLift[4], alongForce[4], radius[4], resist[4];
    m_feel = 0;

    float middle = controls.steering / m_d.steeringRatio;
    for (int i = 0; i < 4; i++) {
        int k = i / 2;
        const CarData::Axle& a = m_d.axle[k];
        WheelState& w = m_wheel[i];
        float side = i & 1 ? 1.0f : -1.0f;
        // Steering with a share of the geometry in which all wheels turn around one point
        float steer = -side * a.toe;
        if (k == 0) {
            float s = std::fabs(middle);
            if (s > 1e-4f) {
                float turn = m_d.wheelbase / std::tan(s), inner = std::atan(m_d.wheelbase / std::max(turn - a.track * 0.5f, 0.5f)), outer = std::atan(m_d.wheelbase / (turn + a.track * 0.5f));
                bool isInner = side * middle > 0;
                steer += sign(middle) * lerp(s, isInner ? inner : outer, m_d.ackermann);
            }
        }
        steer += side * bent[i] * (i == 1 || i == 2 ? 0.045f : 0.075f); // a bent link: the wheel points somewhere else
        w.steer = steer;
        w.camber = -side * (a.camber + a.camberGain * w.travel) * 1.0f; // negative camber leans inwards
        w.camber += side * bent[i] * 0.15f;
        w.camber += k == 0 ? -steer * 0.10f : 0.0f;                     // caster leans the front wheels into the bend

        Vec3 mount{side * a.track * 0.5f, m_hub[k] + w.travel - cg, (k ? 0.5f : -0.5f) * m_d.wheelbase - cz};
        Vec3 arm = X * mount.x + Y * mount.y + Z * mount.z;
        float cs = std::cos(steer), sn = std::sin(steer), cc = std::cos(w.camber), sc = std::sin(w.camber);
        Vec3 forward = X * sn - Z * cs, right = (X * cs + Z * sn) * cc - Y * sc;
        DVec3 centre = m_body.position + arm;
        if (first) m_ground->prepare(i, centre, a.tyre.radius);
        w.contact = touch(*m_ground, i, centre, forward, a.tyre.radius, a.tyre.width);
        const WheelContact& c = w.contact;
        const GroundProperties& g = properties(c.ground);

        // Load: the tyre is a spring with a hard stop when the rim comes down on it
        float depth = std::max(c.depth, 0.0f), rate = clamp((depth - m_lastDepth[i]) / h, -4, 4), load = 0;
        m_lastDepth[i] = depth;
        if (depth > 0) {
            float stop = (a.tyre.radius - a.tyre.rim) * 0.62f;
            load = clamp(a.tyre.spring * w.tyre.stiffness() * depth + a.tyre.damping * rate + std::max(depth - stop, 0.0f) * 1.2e6f, 0, 70000);
        }
        w.load = load;

        Vec3 n = c.normal, ahead = normalize(cross(n, right)), across = cross(ahead, n), armGround = arm - n * (a.tyre.radius - depth);
        Vec3 v = m_body.velocity + cross(m_body.spin, armGround) + Y * w.travelSpeed;
        radius[i] = a.tyre.radius - depth * 0.35f;
        float vx = dot(v, ahead), vy = dot(v, across), tread = w.spin * radius[i];
        float wet = std::max(m_ground->wetness, saturate(c.water * 300)), grip = g.grip * (1 - std::min(g.wet * wet * w.tyre.wetLoss(), 0.75f)) * (1 - 0.25f * bent[i]) * w.tyre.grip();
        if (c.water > 0.0015f) grip *= 1 - 0.75f * smoothstep(17 * w.tyre.swims(), 32 * w.tyre.swims(), std::fabs(vx)) * saturate((c.water - 0.0015f) * 250); // swims on the water
        TyreForces t = m_tyre[i].update(a.tyre, vx, vy, tread, load, grip, -std::asin(clamp(dot(right, n), -1, 1)), h);
        w.forceX = t.x;
        w.forceY = t.y;
        w.slipX = t.slipX;
        w.slipY = t.slipY;
        w.use = t.use;
        w.grip = t.grip;
        w.slide = load > 1 ? std::sqrt(sqr(vx - tread) + vy * vy) * smoothstep(0.75f, 1.25f, t.use) : 0;
        const float share = 1.0f / float(kParts);
        if (first) w.rubbed = w.bent = 0;
        w.rubbed += (std::fabs(t.x * (vx - tread)) + std::fabs(t.y * vy)) * share;
        w.bent += load * a.tyre.rolling * std::fabs(tread) * share;
        if (k == 0) m_feel += t.aligning + t.y * m_d.steeringTrail * cs;

        Vec3 total = n * load + ahead * t.x + across * t.y;
        float up = dot(total, Y);
        Vec3 plane = total - Y * up;
        float sideways = dot(plane, X), forwards = -dot(plane, Z);
        // The links of the suspension carry a part of these forces past the springs
        float link = -side * sideways * (2 * a.rollCentre / a.track);
        if (k == 0) link -= m_d.antiDive * forwards;
        else link += forwards * (forwards > 0 ? m_d.antiSquat : m_d.antiLift);
        float bar, spring = suspension(i, bar);
        wheelLift[i] = (up - spring - link) / a.unsprung - kGravity * Y.y;
        Vec3 lift = Y * (spring + link);
        F += plane * (m_sprungMass / m_mass) + lift;
        T += cross(armGround, plane) + cross(arm, lift) + n * t.aligning;
        alongForce[i] = t.x;
        float quick = std::fabs(vx) / 60;
        resist[i] = load * (a.tyre.rolling * (1 + 0.6f * quick * quick) + g.rolling + 0.05f * bent[i] + c.water * 2.5f * std::min(std::fabs(vx) * 0.1f, 2.0f)) * radius[i];
    }

    // Air: what counts is the movement against the wind. From the side a car is a poor wing: it is pushed away, and because the
    // force attacks in front of the middle, the nose turns away from the wind
    const Vec3 vel = m_body.velocity - air.wind;
    const float speed = length(vel), along = -dot(vel, Z), aside = dot(vel, X), density = kAir * 293.15f / (273.15f + air.temperature);
    const float slant = speed > 0.5f ? std::fabs(aside) / speed : 0, press = 0.5f * density * speed, free = 1 - air.shelter;
    const float dragArea = m_d.dragArea * (1 + 2.0f * slant * slant) * free;
    F -= vel * (press * dragArea);
    if (speed > 1) {
        const float area = m_d.half.x * 2 * m_d.half.y * 0.84f, push = -press * area * 2.1f * aside * std::fabs(along) / speed * free;
        const Vec3 sideways = X * push;
        F += sideways;
        T += cross(Z * (-0.17f * m_d.wheelbase - cz) + Y * 0.06f, sideways);
        m_air.side = push;
    } else {
        m_air.side = 0;
    }
    float flow = 0.5f * density * sqr(along) * free;
    m_air.drag = press * dragArea * speed, m_air.front = flow * m_d.axle[0].lift, m_air.rear = flow * m_d.axle[1].lift;
    m_air.angle = speed > 0.5f ? std::atan2(aside, along) : 0, m_air.speed = speed;
    for (int k = 0; k < 2; k++) {
        Vec3 lift = Y * (flow * m_d.axle[k].lift);
        F += lift;
        T += cross(Z * ((k ? 0.5f : -0.5f) * m_d.wheelbase - cz), lift);
    }

    // Drive train
    float ratio = m_gearbox.ratio(), eta = m_d.gearbox.efficiency, engineInertia = m_d.engine.inertia + 0.035f;
    float wheelInertia[2], easy = 0; // easy: how much the shaft gains for one Nm
    for (int a = 0; a < 2; a++) {
        wheelInertia[a] = m_d.axle[a].inertia + 0.5f * m_d.drive[a] * m_d.gearbox.inertia * ratio * ratio;
        easy += 0.5f * sqr(m_d.drive[a]) / wheelInertia[a];
    }
    float spin[4];
    for (int i = 0; i < 4; i++) spin[i] = m_wheel[i].spin - h * alongForce[i] * radius[i] / wheelInertia[i / 2];
    float engine = m_engine.speed, engineBefore = engine, drive = 0;
    engine += h * m_engine.torque() / engineInertia;
    if (ratio != 0) {
        float input = ratio * shaft(), pump = 0, turbine = 0;
        if (m_gearbox.converterWorks()) m_gearbox.converter(m_engine.speed, input, pump, turbine);
        if (turbine > m_startLimit) pump *= m_startLimit / turbine, turbine = m_startLimit;
        engine -= h * pump / engineInertia;
        float free = ratio * shaft(spin) + h * turbine * ratio * ratio * eta * easy;
        // Torque that would bring both sides of the clutch to the same speed within this step, limited by what the clutch holds
        float hold = m_gearbox.clutch(), lock = (engine - free) / (h * (1 / engineInertia + ratio * ratio * eta * easy));
        lock = clamp(lock, -hold, hold);
        engine -= h * lock / engineInertia;
        float torque = turbine + lock;
        drive = torque * ratio * (torque > 0 ? eta : 1 / eta);
    }
    m_engine.speed = std::max(engine, 0.0f);
    for (int a = 0; a < 2; a++) {
        if (m_d.drive[a] <= 0) continue;
        float &left = spin[a * 2], &right = spin[a * 2 + 1], pull = drive * m_d.drive[a], share = h * pull * 0.5f / wheelInertia[a];
        left += share;
        right += share;
        // Differential with a clutch between the two wheels
        float needed = (left - right) * wheelInertia[a] / (2 * h), closed = m_d.lockPreload + 0.30f * std::fabs(pull) * smoothstep(3, 12, std::fabs(m_speed));
        if (pull > 0) closed += m_d.lockMax * smoothstep(0.6f, 3.5f, std::fabs(left - right) * 0.33f);
        needed = clamp(needed, -std::min(closed, m_d.lockMax), std::min(closed, m_d.lockMax));
        left -= h * needed / wheelInertia[a];
        right += h * needed / wheelInertia[a];
    }

    // Brakes and rolling resistance can stop a wheel but not turn it backwards
    for (int i = 0; i < 4; i++) {
        WheelState& w = m_wheel[i];
        const CarData::Axle& a = m_d.axle[i / 2];
        float fade = 1 - 0.35f * smoothstep(850, 1150, w.discHeat);
        float brake = std::min(controls.brake * a.brake * fade + (controls.brake > 0.02f ? m_extraBrake[i] * 0.5f : m_extraBrake[i]), m_brakeLimit[i]);
        if (i >= 2) {
            brake += controls.handBrake * m_d.handBrake;
            if (m_gearbox.selector() == Selector::Park && std::fabs(m_speed) < 2) brake += 4000;
        }
        w.brakeTorque = brake;
        float inertia = wheelInertia[i / 2], most = h * (brake + resist[i]) / inertia;
        float after = std::fabs(spin[i]) > most ? spin[i] - sign(spin[i]) * most : 0;
        T += X * (a.inertia * (after - w.spin) / h);
        w.spin = after;
        w.turned = std::fmod(w.turned + after * h, 2 * kPi);
        // Heat of the disc
        float power = brake * std::fabs(after), warm = w.discHeat - 293;
        float cool = warm * (9 + 2.3f * std::fabs(m_speed)) * 0.42f + 5.67e-8f * 0.55f * 0.32f * (sqr(sqr(w.discHeat)) - sqr(sqr(293.0f)));
        w.discHeat += (power * 0.92f - cool) * h / (a.discMass * (440 + 0.32f * w.discHeat));
    }
    T -= Z * (engineInertia * (m_engine.speed - engineBefore) / h); // a longitudinal engine rocks the car when it revs up

    // Move the car ahead for the next part of the step; Jolt does the same for the whole step
    m_body.velocity += (F / m_sprungMass + Vec3{0, -kGravity, 0}) * h;
    Vec3 local{dot(T, X) / m_d.inertia.x, dot(T, Y) / m_d.inertia.y, dot(T, Z) / m_d.inertia.z};
    float lifted[4];
    auto point = [&](int i) { // speed of the car body above the wheel, along the springs
        const CarData::Axle& a = m_d.axle[i / 2];
        Vec3 arm = X * ((i & 1 ? 0.5f : -0.5f) * a.track) + Z * ((i / 2 ? 0.5f : -0.5f) * m_d.wheelbase - cz);
        return dot(m_body.velocity + cross(m_body.spin, arm), Y);
    };
    m_body.velocity -= (F / m_sprungMass + Vec3{0, -kGravity, 0}) * h;
    for (int i = 0; i < 4; i++) lifted[i] = point(i) + m_wheel[i].travelSpeed + wheelLift[i] * h;
    m_body.velocity += (F / m_sprungMass + Vec3{0, -kGravity, 0}) * h;
    m_body.spin += (X * local.x + Y * local.y + Z * local.z) * h;
    m_body.position = m_body.position + m_body.velocity * h;
    float angle = length(m_body.spin) * h;
    if (angle > 1e-9f) m_body.rotation = normalize(axisAngle(m_body.spin, angle) * m_body.rotation);
    for (int i = 0; i < 4; i++) {
        WheelState& w = m_wheel[i];
        const CarData::Axle& a = m_d.axle[i / 2];
        w.travelSpeed = lifted[i] - point(i);
        w.travel += w.travelSpeed * h;
        if (w.travel < -a.travelOut - 0.03f) w.travel = -a.travelOut - 0.03f, w.travelSpeed = std::max(w.travelSpeed, 0.0f);
        if (w.travel > a.travelIn + 0.03f) w.travel = a.travelIn + 0.03f, w.travelSpeed = std::min(w.travelSpeed, 0.0f);
    }
    sum.force += F;
    sum.torque += T;
}

// A clutch sends a part of the torque to the front axle when the rear wheels turn faster than the front ones, like the ATTESA E-TS of
// Nissan: closed for a hard start, more open in a fast bend, so that the car turns like one with rear-wheel drive
void VehiclePhysics::shareDrive(float dt) {
    if (m_d.driveMost <= 0) return;
    const float faster = (m_wheel[2].spin + m_wheel[3].spin - m_wheel[0].spin - m_wheel[1].spin) * 0.5f * m_d.axle[1].tyre.radius, v = std::fabs(m_speed);
    const float bend = smoothstep(0.30f, 0.95f, std::fabs(m_acceleration.x) / kGravity);
    float want = lerp(m_driveLeast, m_d.driveMost, smoothstep(0.10f, 1.6f + 0.02f * v, faster) * (1 - 0.35f * bend));
    want = std::max(want, m_d.driveMost * 0.86f * smoothstep(0.35f, 0.9f, controls.throttle) * smoothstep(11, 3, v) * (1 - 0.6f * bend));
    m_d.drive[0] = damp(m_d.drive[0], want, 0.05f, dt);
    m_d.drive[1] = 1 - m_d.drive[0];
}

void VehiclePhysics::step() {
    const float dt = kStep, h = dt / kParts;
    controls.steering = clamp(controls.steering, -m_d.steeringLock, m_d.steeringLock);
    shareDrive(dt);
    electronics(dt);

    GearboxInput g;
    g.pedal = controls.throttle;
    g.brake = controls.brake;
    g.engineSpeed = m_engine.speed;
    g.engineTorque = m_engine.demand();
    g.engineInertia = m_d.engine.inertia + 0.035f;
    g.engineIdle = m_d.engine.idle * kPi / 30;
    g.engineLimit = m_d.engine.limit * kPi / 30;
    g.outputSpeed = shaft();
    g.sideways = m_acceleration.x;
    const int d = m_d.drive[1] > 0 ? 2 : 0; // a driven axle
    g.slipping = m_wheel[d].slipX > 0 && m_wheel[d + 1].slipX > 0 && std::max(m_wheel[d].use, m_wheel[d + 1].use) > 1.5f;
    g.up = controls.shiftUp;
    g.down = controls.shiftDown;
    g.manual = controls.manual;
    g.programme = controls.programme;
    m_gearbox.control(g, dt);
    controls.shiftUp = controls.shiftDown = false;
    m_engine.control(controls.throttle, m_torqueLimit, std::min(m_allowed, m_limiter), m_gearbox.shiftCut(), m_gearbox.blip(), dt);

    Vec3 before = m_body.velocity;
    Forces sum;
    for (int i = 0; i < kParts; i++) part(h, i == 0, sum);
    for (WheelState& w : m_wheel) w.tyre.update(w.rubbed, w.bent, std::fabs(m_speed), w.load, air.temperature, air.road, std::max(m_ground->wetness, saturate(w.contact.water * 300)), dt);
    m_world->push(sum.force / float(kParts), sum.torque / float(kParts));
    m_world->step(dt);
    m_body = m_world->car();

    Vec3 X = rotate(m_body.rotation, {1, 0, 0}), Y = rotate(m_body.rotation, {0, 1, 0}), Z = rotate(m_body.rotation, {0, 0, 1});
    m_speed = -dot(m_body.velocity, Z);
    m_side = dot(m_body.velocity, X);
    m_yaw = -dot(m_body.spin, Y);
    Vec3 a = (m_body.velocity - before) / dt;
    m_acceleration = lerp(m_acceleration, {dot(a, X), dot(a, Y), dot(a, Z)}, 0.12f);
    // The steering wheel is pulled back by the front tyres; the servo takes most of it
    float torque = -m_feel / m_d.steeringRatio * 0.42f;
    m_steeringTorque = lerp(m_steeringTorque, clamp(torque, -14, 14), 0.35f);
}

} // namespace gcs

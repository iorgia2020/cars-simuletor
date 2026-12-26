#include "people/OnFoot.h"
#include "people/Bystander.h"

namespace gcs {

namespace {
constexpr float kLeaveTime = 2.3f;
float ease(float t) { return t * t * (3 - 2 * t); }
void intoCar(Pose& p, Quat turn, Vec3 base) { // a pose in the space of a person who stands at base
    p.root = base + rotate(turn, p.root);
    p.turn[0] = turn * p.turn[0];
}
Vec3 facing(float heading) { return {std::sin(heading), 0, -std::cos(heading)}; }
Quat upright(float heading) { return axisAngle({0, 1, 0}, -heading); }
float headingOf(Quat q) {
    const Vec3 f = rotate(q, {0, 0, -1});
    return std::atan2(f.x, -f.z);
}
} // namespace

void OnFoot::init(const PeopleData& data) {
    m_data = &data;
    m_head = data.bone("Bip01 Head");
    m_idle = data.move("idle"), m_look = data.move("look"), m_walk = data.move("walk"), m_run = data.move("run"), m_sit = data.move("sit"), m_stand = data.move("stand_up");
    m_crouchIn = data.move("crouch_in"), m_crouch = data.move("crouch_work"), m_crouchOut = data.move("crouch_out"), m_mid = data.move("work"), m_table = data.move("work_table"), m_talking = data.move("talk");
}

Vec3 OnFoot::inCar(const VehicleSystem& car) const { return rotate(conjugate(car.pose().rotation), m_feet - car.pose().position); }

// ------------------------------------------------------------ in the car
void OnFoot::driving(const VehicleSystem& car, const CarPlaces& c, Pose& p) const {
    m_data->sample(m_sit, m_time * 0.6f, p);
    p.root = {};
    Placed q;
    m_data->place(m_person, p, q);
    const Quat head = q.turn[m_head];
    p.turn[0] = axisAngle({1, 0, 0}, 0.36f) * p.turn[0]; // leans on the back of the seat
    m_data->turnTo(m_person, p, m_head, head, 0.9f);
    m_data->place(m_person, p, q);
    const Vec3 eye = q.at[m_head] + rotate(q.turn[m_head], {0.111f, 0.07f, 0});
    p.root = c.eye - eye + Vec3{0, -0.01f, 0.02f};
    // Feet: the right one between brake and accelerator, the left one rests
    const float brake = saturate(car.brakePedal() * 3), gas = car.throttlePedal();
    const Vec3 right = c.eye + Vec3{lerp(0.115f, 0.03f, brake), -0.695f - 0.02f * gas, -0.660f - 0.045f * std::max(gas, brake)}, left = c.eye + Vec3{-0.175f, -0.690f, -0.655f};
    m_data->reach(m_person, p, Limb::RightLeg, right, {0.10f, 1, -0.45f}, 1);
    m_data->reach(m_person, p, Limb::LeftLeg, left, {-0.16f, 1, -0.45f}, 1);
    // Hands on the steering wheel at a quarter to three; they turn with it as far as arms can
    const Vec3 a = normalize(c.axis), r{1, 0, 0}, u = normalize(cross(a, r));
    const float s = clamp(car.pose().steering, -1.75f, 1.75f), cs = std::cos(s), sn = std::sin(s);
    const Vec3 across = r * cs - u * sn, up = r * sn + u * cs; // the wheel's own directions
    for (int k = 0; k < 2; k++) {
        const float side = k ? 1.0f : -1.0f;
        const Vec3 out = normalize(across * (side * 0.97f) + up * 0.24f), along = normalize(cross(a, out)) * side; // along: up the rim
        const Vec3 rim = c.steering + out * c.radius, wrist = rim + a * 0.080f + out * 0.030f - along * 0.012f;
        const Limb arm = k ? Limb::RightArm : Limb::LeftArm;
        m_data->reach(m_person, p, arm, wrist, Vec3{side * 0.65f, -1, 0.25f}, 1);
        const Vec3 x = normalize(a * -0.94f - out * 0.10f + along * 0.12f), y = normalize(out * -1.0f - x * dot(out * -1.0f, x));
        m_data->turnTo(m_person, p, m_data->bone(k ? "Bip01 R Hand" : "Bip01 L Hand"), fromAxes(x, y, cross(x, y)), 1);
        m_data->curl(p, !k, 0.98f);
    }
}

void OnFoot::between(const VehicleSystem& car, const CarPlaces& c, float t, Pose& p) const {
    driving(car, c, p);
    if (t <= 0) return;
    const float side = float(m_side), size = m_data->person(m_person).size;
    const Quat turn = axisAngle({0, 1, 0}, -side * radians(82));
    const Vec3 sill{side * (c.half - 0.19f), 0, c.eye.z + 0.02f}, stand = spot(c, m_side) + Vec3{0, m_ground, 0};
    if (t < 0.5f) { // turns on the seat, the feet go out
        Pose q;
        m_data->sample(m_sit, m_time * 0.6f, q);
        q.root = {0, 0.53f, 0};
        intoCar(q, turn, sill);
        const float k = ease(t * 2);
        const Vec3 from = p.root;
        PeopleData::blend(p, q, k, m_data->bones());
        p.root = lerp(from, q.root, k) + Vec3{0, 0.05f * std::sin(k * kPi), 0};
        return;
    }
    // Stands up beside the car
    const float k = ease((t - 0.5f) * 2);
    Pose q, idle;
    m_data->sample(m_stand, k * m_data->move(m_stand).seconds * 0.96f, q);
    m_data->sample(m_idle, m_time, idle);
    const float low = 0.53f, high = idle.root.y * size, rise = clamp((q.root.y - 0.59f) / 0.31f, 0, 1);
    PeopleData::blend(q, idle, smoothstep(0.65f, 1.0f, k), m_data->bones());
    q.root = {0, 0, 0};
    intoCar(q, turn, lerp(sill, stand, smoothstep(0.1f, 0.95f, k)) + Vec3{0, lerp(low, high, rise), 0});
    p = q;
}

bool OnFoot::leave(VehicleSystem& car, const CarPlaces& c, int side) {
    if (m_stage != Stage::Seated) return true;
    const CarPose& pose = car.pose();
    auto free = [&](int s) { // is there room beside the door
        const Vec3 to = spot(c, s) + Vec3{float(s) * 0.35f, 0.9f, 0};
        const DVec3 from = pose.position + rotate(pose.rotation, {0, 0.9f, to.z});
        if (car.world().ray(from, rotate(pose.rotation, {to.x, 0, 0})).hit) return false;
        const GroundHit down = car.world().ray(pose.position + rotate(pose.rotation, spot(c, s) + Vec3{0, 0.9f, 0}), {0, -2.2f, 0});
        return down.hit;
    };
    if (side == 0) side = free(-1) ? -1 : (free(1) ? 1 : 0);
    if (side == 0 || !free(side)) return false;
    m_side = side;
    const GroundHit down = car.world().ray(pose.position + rotate(pose.rotation, spot(c, side) + Vec3{0, 0.9f, 0}), {0, -2.2f, 0});
    m_ground = clamp(0.9f - down.distance, -0.5f, 0.4f);
    m_stage = Stage::Leaving;
    m_t = 0;
    m_closeDoor = false;
    want.door[side > 0] = 1;
    m_yaw = headingOf(pose.rotation) + float(side) * 0.6f;
    m_pitch = -0.16f;
    m_fade = 0;
    return true;
}

void OnFoot::enter(VehicleSystem& car, const CarPlaces& c) {
    if (m_stage != Stage::Walking) return;
    m_side = inCar(car).x < 0 ? -1 : 1;
    m_stage = Stage::Entering;
    m_t = 1.35f; // first to the place beside the door
    m_start = m_feet, m_startHeading = m_heading;
    want.door[m_side > 0] = 1;
    m_closeDoor = false;
    const DVec3 at = car.pose().position + rotate(car.pose().rotation, spot(c, m_side) + Vec3{0, 0.9f, 0});
    const GroundHit down = car.world().ray(at, {0, -2.2f, 0});
    m_ground = down.hit ? clamp(0.9f - down.distance, -0.5f, 0.4f) : 0;
}

void OnFoot::reset(VehicleSystem& car) {
    m_stage = Stage::Seated;
    m_t = 0;
    want = m_open = CarOpen();
    car.physicsWorld().removeWalker();
    car.walker = nullptr;
}

void OnFoot::put(VehicleSystem& car, DVec3 feet, float heading) {
    m_stage = Stage::Walking;
    m_feet = feet;
    m_heading = m_yaw = heading;
    m_speed = 0;
    car.physicsWorld().placeWalker(feet + Vec3{0, 0.05f, 0});
    car.walker = &m_feet;
}

void OnFoot::work(const std::string& how, DVec3 feet, float heading) {
    if (m_stage != Stage::Walking) return;
    m_stage = Stage::Working;
    m_how = how;
    m_start = m_feet, m_startHeading = m_heading;
    m_feet = {feet.x, m_feet.y, feet.z};
    m_heading = heading;
    m_workTime = 0;
    m_workIntro = how == "crouch" ? 0.35f + m_data->move(m_crouchIn).seconds / 2.2f : 0.7f;
    m_workEnd = false;
    m_outro = 0;
    m_speed = 0;
}

void OnFoot::rest() {
    if (m_stage != Stage::Working || m_workEnd) return;
    m_workEnd = true;
    m_outro = 0;
    fade();
}

// ------------------------------------------------------------ every frame
void OnFoot::update(VehicleSystem& car, const CarPlaces& c, const WalkInput& in, float dt) {
    m_time += dt;
    for (int k = 0; k < 2; k++) m_open.door[k] = approach(m_open.door[k], want.door[k], dt * (want.door[k] > m_open.door[k] ? 1.7f : 2.1f));
    m_open.hood = approach(m_open.hood, want.hood, dt * 0.9f);
    m_open.trunk = approach(m_open.trunk, want.trunk, dt * 0.9f);
    if (m_closeDoor && (m_closeWait -= dt) < 0) want.door[m_side > 0] = 0, m_closeDoor = false;
    m_fade = std::max(m_fade - dt / 0.28f, 0.0f);
    m_yaw = wrapAngle(m_yaw + in.look.x);
    m_pitch = clamp(m_pitch - in.look.y, -1.1f, 0.55f);
    m_far = clamp(m_far - in.zoom * 0.35f, 1.6f, 7.0f);
    const CarPose& pose = car.pose();

    if (m_stage == Stage::Seated) {
        driving(car, c, m_pose);
        m_feet = pose.position;
        return;
    }
    if (m_stage == Stage::Leaving || m_stage == Stage::Entering) {
        const bool out = m_stage == Stage::Leaving;
        const bool doorOpen = m_open.door[m_side > 0] > 0.62f;
        if (out && doorOpen) m_t += dt / kLeaveTime;
        if (!out && (m_t > 1 || doorOpen)) m_t -= m_t > 1 ? dt / 0.55f * 0.35f : dt / kLeaveTime;
        const Vec3 at = spot(c, m_side) + Vec3{0, m_ground, 0};
        const DVec3 beside = pose.position + rotate(pose.rotation, at);
        const float outward = headingOf(pose.rotation) + float(m_side) * radians(82);
        if (!out && m_t > 1) { // the last steps to the door
            const float k = ease(saturate((1.35f - m_t) / 0.35f));
            m_feet = m_start + (beside - m_start) * k;
            m_heading = wrapAngle(m_startHeading + wrapAngle(outward - m_startHeading) * k);
            Pose w;
            m_data->sample(m_idle, m_time, m_pose);
            m_data->sample(m_walk, k * 0.55f, w);
            PeopleData::blend(m_pose, w, std::min(length(beside - m_start) * 2, 1.0f) * std::sin(k * kPi), m_data->bones());
            m_pose.root = m_pose.root * m_data->person(m_person).size;
            return;
        }
        between(car, c, saturate(m_t), m_pose);
        m_feet = beside;
        m_heading = outward;
        if (out && m_t >= 1) {
            m_stage = Stage::Walking;
            m_speed = 0;
            car.physicsWorld().placeWalker(m_feet + Vec3{0, 0.04f, 0});
            car.walker = &m_feet;
            m_closeDoor = true, m_closeWait = 0.35f;
            // from the space of the car into that of the person
            const Quat q = conjugate(upright(m_heading)) * pose.rotation;
            m_pose.root = rotate(q, m_pose.root - at);
            m_pose.turn[0] = q * m_pose.turn[0];
            fade();
        } else if (!out && m_t <= 0) {
            m_stage = Stage::Seated;
            want.door[m_side > 0] = 0;
            car.physicsWorld().removeWalker();
            car.walker = nullptr;
        }
        return;
    }

    const float size = m_data->person(m_person).size;
    if (m_stage == Stage::Working) {
        const float before = m_workTime;
        m_workTime += dt;
        const float k = ease(saturate(m_workTime / 0.35f));
        const float heading = m_heading;
        if (m_workEnd) {
            const float end = m_how == "crouch" ? m_data->move(m_crouchOut).seconds / 2.2f : 0.35f;
            m_outro += dt;
            m_data->sample(m_how == "crouch" ? m_crouchOut : m_idle, m_how == "crouch" ? m_outro * 2.2f : m_time, m_pose);
            m_pose.root.x = m_pose.root.z = 0;
            if (m_outro > end) {
                m_stage = Stage::Walking;
                car.physicsWorld().placeWalker(m_feet + Vec3{0, 0.04f, 0});
            }
        } else if (m_how == "crouch") {
            const float down = m_data->move(m_crouchIn).seconds / 2.2f;
            if (m_workTime < 0.35f) m_data->sample(m_idle, m_time, m_pose);
            else if (m_workTime < 0.35f + down) m_data->sample(m_crouchIn, (m_workTime - 0.35f) * 2.2f, m_pose);
            else {
                if (before < 0.35f + down) fade();
                m_data->sample(m_crouch, m_workTime, m_pose);
            }
        } else {
            if (before == 0) fade();
            m_data->sample(m_how == "table" ? m_table : (m_how == "talk" ? m_talking : (m_how == "pump" ? m_idle : m_mid)), m_workTime, m_pose);
            if (m_how == "bend") { // over the engine
                const float lean = 0.42f * ease(saturate(m_workTime / 0.6f));
                m_pose.turn[m_data->bone("Bip01 Spine")] = m_pose.turn[m_data->bone("Bip01 Spine")] * axisAngle({0, 0, 1}, lean * 0.5f);
                m_pose.turn[m_data->bone("Bip01 Spine1")] = m_pose.turn[m_data->bone("Bip01 Spine1")] * axisAngle({0, 0, 1}, lean * 0.5f);
            }
        }
        m_pose.root = m_pose.root * size;
        // During the first moment the person comes to the place
        if (k < 1) {
            const Vec3 off = rotate(conjugate(upright(heading)), m_start - m_feet) * (1 - k);
            m_pose.root += off;
            const Quat back = axisAngle({0, 1, 0}, -wrapAngle(m_startHeading - heading) * (1 - k));
            m_pose.turn[0] = back * m_pose.turn[0];
        }
    } else { // walking
        const float amount = std::min(length(in.move), 1.0f);
        const float wanted = amount < 0.08f ? 0.0f : (in.run ? 4.3f : 1.55f) * (in.run ? 1 : lerp(0.55f, 1.0f, amount));
        m_speed = approach(m_speed, wanted, dt * (wanted > m_speed ? 6.5f : 9.0f));
        if (amount >= 0.08f) {
            const float to = m_yaw + std::atan2(in.move.x, in.move.y);
            const float left = wrapAngle(to - m_heading);
            m_heading = wrapAngle(m_heading + left * (1 - std::exp2(-dt / 0.075f)));
            if (std::fabs(left) > 1.2f) m_speed *= std::exp2(-dt / 0.10f);
        }
        const DVec3 before = m_feet;
        if (car.ground().there(m_feet)) { // never into a part of the map that is not there yet
            const PhysicsWorld::Walk w = car.physicsWorld().walk(facing(m_heading) * m_speed, std::min(dt, 0.05f));
            m_feet = w.feet;
        }
        const float real = std::min(float(std::hypot(m_feet.x - before.x, m_feet.z - before.z)) / std::max(dt, 1e-4f), m_speed);
        const float shown = lerp(real, m_speed, 0.15f);
        // Steps: the same moment of the step in both movements, as fast as the feet need it
        const PeopleData::Move &walk = m_data->move(m_walk), &run = m_data->move(m_run);
        const float runs = smoothstep(1.9f, 3.0f, shown), stride = lerp(walk.speed * walk.seconds, run.speed * run.seconds * 1.12f, runs) * size;
        const float phase = m_phase;
        m_phase += shown * dt / std::max(stride, 0.3f);
        if (std::floor(phase * 2) != std::floor(m_phase * 2) && shown > 0.4f) steps++;
        m_phase -= std::floor(m_phase);
        Pose w, r;
        // When it stands for a while it looks around
        m_lookWait = shown > 0.1f ? 7 : m_lookWait - dt;
        if (m_lookWait < 0 && m_lookTime < 0) m_lookTime = 0;
        if (m_lookTime >= 0) {
            m_lookTime += dt;
            if (m_lookTime > m_data->move(m_look).seconds || shown > 0.1f) {
                m_lookTime = -1, m_lookWait = 9;
                fade();
            }
        }
        if (m_talk) m_data->sample(m_talking, m_time, m_pose);
        else {
            m_data->sample(m_idle, m_time, m_pose);
            if (m_lookTime >= 0) {
                m_data->sample(m_look, m_lookTime, w);
                PeopleData::blend(m_pose, w, smoothstep(0, 0.4f, m_lookTime), m_data->bones());
            }
        }
        m_data->sample(m_walk, m_phase * walk.seconds, w);
        m_data->sample(m_run, m_phase * run.seconds, r);
        PeopleData::blend(w, r, runs, m_data->bones());
        PeopleData::blend(m_pose, w, smoothstep(0.05f, 0.9f, shown), m_data->bones());
        m_pose.root = m_pose.root * size;
    }
    if (m_carries) holdWithRight(*m_data, m_person, m_pose, m_feet, m_heading, m_reaches && m_stage == Stage::Working ? &m_hand : nullptr);
    if (m_fade > 0) {
        const float k = ease(m_fade);
        const Vec3 root = lerp(m_pose.root, m_from.root, k);
        PeopleData::blend(m_pose, m_from, k, m_data->bones());
        m_pose.root = root;
    }
}

bool OnFoot::view(PersonView& v, const VehicleSystem& car) const {
    v.model = m_person;
    v.pose = m_pose;
    const bool inside = m_stage == Stage::Seated || m_stage == Stage::Leaving || (m_stage == Stage::Entering && m_t <= 1);
    if (inside) v.position = car.pose().position, v.rotation = car.pose().rotation;
    else v.position = m_feet, v.rotation = upright(m_heading);
    const float in = m_stage == Stage::Seated ? 1.0f : (inside ? 1 - smoothstep(0.25f, 0.7f, m_t) : 0.0f);
    v.light = lerp(1.0f, 0.32f, in);
    v.headless = false;
    return true;
}

void OnFoot::camera(Camera& out, const VehicleSystem& car, const WorldManager& map, bool cut, float dt) {
    // The place that is looked at: the head of the person
    Vec3 up{0, m_stage == Stage::Working && m_how == "crouch" ? 0.95f : 1.52f, 0};
    DVec3 body = m_feet;
    if (m_stage == Stage::Leaving || (m_stage == Stage::Entering && m_t <= 1)) {
        const Vec3 p = rotate(car.pose().rotation, m_pose.root);
        body = car.pose().position + p + Vec3{0, 0.62f, 0};
        up = {};
    }
    const DVec3 want_ = body + up;
    if (cut) m_eye = want_;
    const float t = 1 - std::exp2(-dt / 0.055f);
    m_eye = m_eye + (want_ - m_eye) * t;
    const Vec3 f{std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), -std::cos(m_yaw) * std::cos(m_pitch)}, r{std::cos(m_yaw), 0, std::sin(m_yaw)};
    const DVec3 target = m_eye + r * 0.34f;
    const GroundHit aside = car.world().ray(m_eye, r * 0.6f);
    const DVec3 from = aside.hit ? m_eye + r * std::max(aside.distance - 0.3f, 0.0f) : target;
    const GroundHit wall = car.world().ray(from, f * -(m_far + 0.3f));
    float room = wall.hit ? std::max(wall.distance - 0.28f, 0.45f) : m_far;
    m_distance = cut || room < m_distance ? room : damp(m_distance, room, 0.15f, dt);
    DVec3 eye = from - f * m_distance;
    const double low = map.surface(eye.x, eye.z).height + 0.22;
    if (eye.y < low && low - eye.y < 2.5) eye.y = low;
    out.position = eye;
    out.forward = normalize((from + f * 5.0f) - eye);
    out.up = {0, 1, 0};
    out.fovY = radians(52);
    out.zNear = 0.08f;
}

} // namespace gcs

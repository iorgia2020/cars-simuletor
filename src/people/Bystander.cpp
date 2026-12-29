#include "people/Bystander.h"

namespace gcs {

namespace {
Quat upright(float heading) { return axisAngle({0, 1, 0}, -heading); }
float towards(DVec3 from, DVec3 to) { return float(std::atan2(to.x - from.x, -(to.z - from.z))); }
} // namespace

void HeadTurn::update(const PeopleData& data, int person, Pose& pose, DVec3 feet, Quat rotation, const DVec3* eyes, LivingFace& face, bool speaks, Speech::Mouth m, float mood, float dt, DVec3* mouth) {
    Placed p;
    data.place(person, pose, p);
    const int head = data.bone("Bip01 Head"), neck = data.bone("Bip01 Neck");
    float yaw = 0, pitch = 0;
    bool sees = false;
    if (eyes) {
        const Vec3 d = rotate(conjugate(rotation), *eyes - feet) - (p.at[head] + Vec3{0, 0.09f, 0});
        const float far = length(d);
        if (far > 0.25f && far < 30) {
            yaw = std::atan2(d.x, -d.z), pitch = std::asin(clamp(d.y / far, -1, 1));
            sees = std::fabs(yaw) < 1.9f; // nobody turns the head to the back
        }
    }
    if (!sees) yaw = pitch = 0;
    const float toYaw = sees ? clamp(yaw * 0.86f, -1.05f, 1.05f) : 0.0f, toPitch = sees ? clamp(pitch * 0.75f, -0.45f, 0.40f) : 0.0f;
    m_yaw = damp(m_yaw, toYaw, 0.13f, dt), m_pitch = damp(m_pitch, toPitch, 0.15f, dt);
    face.update(dt, speaks, m.open, m.wide, sees ? Vec2{yaw - m_yaw, pitch - m_pitch} : Vec2{0, 0}, mood);
    // The neck does a part of it
    const float y = m_yaw + face.turn(), x = m_pitch - face.nod();
    for (const int b : {neck, head}) {
        const float share = b == neck ? 0.4f : 0.6f;
        data.place(person, pose, p);
        const Quat turn = axisAngle({0, 1, 0}, -y * share) * axisAngle({1, 0, 0}, x * share) * axisAngle({0, 0, 1}, face.tilt() * share);
        data.turnTo(person, pose, b, turn * p.turn[b], 1);
    }
    if (mouth) {
        data.place(person, pose, p);
        *mouth = feet + rotate(rotation, p.at[head] + Vec3{std::sin(y), 0.02f, -std::cos(y)} * 0.09f);
    }
}

void Bystander::place(const PeopleData& data, const std::string& person, DVec3 feet, float heading, const std::string& habit) {
    *this = Bystander();
    m_data = &data;
    m_person = data.person(person);
    m_habit = m_move = data.move(habit), m_talk = data.move("talk"), m_walk = data.move(habit == "idle_f" ? "walk_f" : "walk"), m_run = data.move(habit == "idle_f" ? "run_f" : "run"), m_stand = data.move(habit == "idle_f" ? "idle_f" : "idle");
    m_face = LivingFace(hash32(uint32_t(int(feet.x * 13) * 7919 + int(feet.z * 13)) + uint32_t(m_person) * 31u));
    m_mouth = feet + Vec3{0, 1.6f, 0};
    m_feet = feet;
    m_heading = m_goal = m_home = heading;
    m_time = float(std::fmod(std::fabs(feet.x * 3.7 + feet.z * 1.3), 7.0)); // not all of them move at the same moment
}

void Bystander::change(int move) {
    if (move == m_move) return;
    m_from = m_pose, m_fade = 1;
    m_move = move;
    m_time = 0;
}

void Bystander::go(std::deque<DVec3> way, float heading, const std::string& then) {
    if (!m_data) return; // nobody is there: has arrived already
    m_way = std::move(way);
    m_goal = m_home = heading;
    m_habit = m_data->move(then);
    m_turned = false, m_free = false;
}

void Bystander::act(const std::string& move) {
    if (m_data) m_habit = m_data->move(move);
}

void Bystander::update(float dt, const std::function<double(DVec3)>& ground) {
    if (!m_data) return;
    m_time += dt;
    float goal = m_home;
    int move = m_habit;
    if (!m_way.empty()) {
        const DVec3 to = m_way.front();
        const float left = float(std::hypot(to.x - m_feet.x, to.z - m_feet.z));
        goal = towards(m_feet, to);
        move = m_pace > 2.6f ? m_run : m_walk;
        const float turn = std::fabs(wrapAngle(goal - m_heading));
        m_speed = approach(m_speed, turn > 1.0f && m_pace < 2.6f ? 0.2f : m_pace, dt * (m_pace > 2.6f ? 14 : 4));
        const float step = std::min(m_speed * dt, left);
        if (left < 0.12f) m_way.pop_front();
        else m_feet.x += double(std::sin(goal) * step), m_feet.z += double(-std::cos(goal) * step);
        m_feet.y = ground(m_feet);
        if (m_way.empty()) {
            m_speed = 0;
            if (m_free) m_home = goal; // stays as it came
        }
    } else if (m_faces) {
        goal = towards(m_feet, m_to);
        move = m_stand; // listens
    }
    if (speaks() && m_way.empty()) {
        move = m_talk;
    }
    m_goal = goal;
    m_heading = wrapAngle(m_heading + wrapAngle(m_goal - m_heading) * (1 - std::exp2(-dt / 0.12f)));
    m_turned = m_way.empty() && std::fabs(wrapAngle(m_goal - m_heading)) < 0.08f;
    change(move);
    m_fade = std::max(m_fade - dt / 0.35f, 0.0f);
    const float size = m_data->person(m_person).size;
    const bool walks = m_move == m_walk || m_move == m_run;
    if (walks) {
        const float before = m_gone;
        m_gone += m_speed * dt / 0.72f;
        if (std::floor(before) != std::floor(m_gone)) m_steps++;
    }
    if (walks) m_time += dt * (m_speed / std::max(m_data->move(m_move).speed * size, 0.5f) - 1);
    m_data->sample(m_move, m_time, m_pose);
    m_pose.root = m_pose.root * size;
    if (m_carries) holdWithRight(*m_data, m_person, m_pose, m_feet, m_heading, m_reaches && m_way.empty() ? &m_hand : nullptr);
    if (m_fade > 0) {
        const float k = m_fade * m_fade * (3 - 2 * m_fade);
        const Vec3 root = lerp(m_pose.root, m_from.root, k);
        PeopleData::blend(m_pose, m_from, k, m_data->bones());
        m_pose.root = root;
    }
    const bool talks = speaks();
    if (m_speech) m_spoken += dt;
    m_head.update(*m_data, m_person, m_pose, m_feet, upright(m_heading), m_watches ? &m_watch : (m_faces ? &m_to : nullptr), m_face, talks, talks ? m_speech->at(m_spoken) : Speech::Mouth{}, m_mood, dt, &m_mouth);
    if (m_speech && !talks) m_speech = nullptr;
}

PersonView Bystander::view() const {
    PersonView v;
    v.model = m_person;
    v.position = m_feet;
    v.rotation = upright(m_heading);
    v.pose = m_pose;
    v.tint = m_tint;
    v.face = m_face.face();
    return v;
}

void holdWithRight(const PeopleData& data, int person, Pose& pose, DVec3 feet, float heading, const DVec3* target) {
    Vec3 to{0.27f, 1.02f, -0.30f};
    if (target) {
        const Vec3 d = rotate(conjugate(upright(heading)), *target - feet);
        const float far = length(Vec3{d.x - 0.2f, d.y - 1.4f, d.z});
        if (far < 1.6f) to = d;
    }
    data.reach(person, pose, Limb::RightArm, to, {0.6f, -1, 0.5f}, 1);
    data.curl(pose, false, 0.95f);
}

Grip rightHand(const PeopleData& data, const PersonView& v) {
    Placed p;
    data.place(v.model, v.pose, p);
    const int hand = data.bone("Bip01 R Hand"), arm = data.bone("Bip01 R Forearm");
    const Vec3 along = normalize(p.at[hand] - p.at[arm]);
    Grip g;
    g.place = v.position + rotate(v.rotation, p.at[hand] + along * 0.075f);
    // It points forward and a little down, whatever the arm does
    const Vec3 way = normalize(Vec3{0, -0.35f, -1} + along * 0.35f), side = normalize(cross(way, Vec3{0, 1, 0}));
    g.rotation = v.rotation * fromAxes(side, cross(side, way), way * -1.0f);
    return g;
}

} // namespace gcs

// Somebody who works at a place: stands there, talks to the player, walks along points, works
#pragma once
#include "people/People.h"
#include <deque>
#include <functional>

namespace gcs {

class Bystander {
public:
    void place(const PeopleData& data, const std::string& person, DVec3 feet, float heading, const std::string& habit);
    bool there() const { return m_data != nullptr; }
    void clear() { m_data = nullptr, m_way.clear(); }

    void go(std::deque<DVec3> way, float heading, const std::string& then); // along the points, then turns and does this
    bool arrived() const { return !m_data || (m_way.empty() && m_turned); }
    void act(const std::string& move); // now, at this place
    void face(const DVec3* somebody) { m_to = somebody ? *somebody : DVec3{}, m_faces = somebody != nullptr; } // turns to the player and talks
    void carry(bool on, const DVec3* target = nullptr) { m_carries = on, m_reaches = target != nullptr, m_hand = target ? *target : DVec3{}; }

    void update(float dt, const std::function<double(DVec3)>& ground);
    PersonView view() const;
    void dress(Vec3 tint) { m_tint = tint; }
    void look(float heading) { m_home = heading; }
    DVec3 feet() const { return m_feet; }
    float heading() const { return m_heading; }

private:
    void change(int move);
    const PeopleData* m_data = nullptr;
    int m_person = 0, m_move = 0, m_habit = 0, m_talk = 0, m_walk = 0;
    float m_time = 0, m_heading = 0, m_goal = 0, m_home = 0, m_fade = 0, m_speed = 0;
    DVec3 m_feet, m_to, m_hand;
    std::deque<DVec3> m_way;
    bool m_faces = false, m_turned = true, m_carries = false, m_reaches = false;
    Pose m_pose, m_from;
    Vec3 m_tint{1, 1, 1};
};

// The right hand holds something: at the target, or before the body
void holdWithRight(const PeopleData& data, int person, Pose& pose, DVec3 feet, float heading, const DVec3* target);
struct Grip {
    DVec3 place;
    Quat rotation; // of a tool in the hand: it points along -z
};
Grip rightHand(const PeopleData& data, const PersonView& v);

} // namespace gcs

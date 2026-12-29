// Somebody who works at a place: stands there, talks to the player, walks along points, works
#pragma once
#include "audio/VoiceBank.h"
#include "people/People.h"
#include <deque>
#include <functional>

namespace gcs {

class HeadTurn { // The head goes towards what a person looks at, and moves a little while speaking; the eyes do the rest
public:
    // eyes: the place to look at, nullptr: straight ahead. Changes the pose; mouth: its place in the world
    void update(const PeopleData& data, int person, Pose& pose, DVec3 feet, Quat rotation, const DVec3* eyes, LivingFace& face, bool speaks, Speech::Mouth m, float mood, float dt, DVec3* mouth);

private:
    float m_yaw = 0, m_pitch = 0;
};

class Bystander {
public:
    void place(const PeopleData& data, const std::string& person, DVec3 feet, float heading, const std::string& habit);
    bool there() const { return m_data != nullptr; }
    void clear() { m_data = nullptr, m_way.clear(); }

    void go(std::deque<DVec3> way, float heading, const std::string& then); // along the points, then turns and does this
    bool arrived() const { return !m_data || (m_way.empty() && m_turned); }
    void lead(DVec3 next) { m_way.push_back(next), m_turned = false, m_free = true; } // one more point at the end of the way
    size_t ways() const { return m_way.size(); }
    DVec3 last() const { return m_way.empty() ? m_feet : m_way.back(); }
    void pace(float speed); // m/s; faster than 2.6 runs. Everybody has an own way of walking that fits it
    void shove(DVec3 feet) { m_feet = feet; }
    int person() const { return m_person; }
    void act(const std::string& move); // now, at this place
    void face(const DVec3* somebody) { m_to = somebody ? *somebody : DVec3{}, m_faces = somebody != nullptr; } // turns to the player and talks
    void carry(bool on, const DVec3* target = nullptr) { m_carries = on, m_reaches = target != nullptr, m_hand = target ? *target : DVec3{}; }

    void speak(const SpeechPtr& s) { m_speech = s, m_spoken = -0.05f; } // the sound needs a moment
    bool speaks() const { return m_speech && m_spoken < m_speech->seconds(); }
    void watch(const DVec3* eyes) { m_watch = eyes ? *eyes : DVec3{}, m_watches = eyes != nullptr; } // looks there with head and eyes
    void phone(bool on) { m_phones = on; }   // a telephone at the ear, also while walking
    void listens(bool on) { m_listens = on; }
    void gesture(const std::string& move);   // once, then as before: "laugh", "nod", "wave", "shrug" ... women have their own
    void feel(float mood) { m_mood = mood; } // -1 angry .. 1 glad
    DVec3 mouth() const { return m_mouth; }
    int steps() const { return m_steps; }    // that touched the ground

    void update(float dt, const std::function<double(DVec3)>& ground);
    PersonView view() const;
    void dress(Vec3 tint) { m_tint = tint; }
    void look(float heading) { m_home = heading; }
    DVec3 feet() const { return m_feet; }
    float heading() const { return m_heading; }

private:
    void change(int move);
    void manner(uint32_t dice);
    const PeopleData* m_data = nullptr;
    int m_person = 0, m_move = 0, m_habit = 0, m_talk = 0, m_walk = 0;
    float m_time = 0, m_heading = 0, m_goal = 0, m_home = 0, m_fade = 0, m_speed = 0;
    DVec3 m_feet, m_to, m_hand;
    std::deque<DVec3> m_way;
    bool m_faces = false, m_turned = true, m_carries = false, m_reaches = false, m_free = false;
    Pose m_pose, m_from;
    Vec3 m_tint{1, 1, 1};
    LivingFace m_face;
    HeadTurn m_head;
    SpeechPtr m_speech;
    float m_pace = 1.25f, m_spoken = 0, m_mood = 0.12f, m_gone = 0;
    DVec3 m_watch, m_mouth;
    bool m_watches = false;
    int m_steps = 0, m_stand = 0, m_run = 0, m_listen = 0, m_angry = 0, m_once = -1;
    float m_bored = 9;
    bool m_woman = false, m_phones = false, m_listens = false, m_plain = false;
    uint32_t m_dice = 0;
};

// The right hand holds something: at the target, or before the body
void holdWithRight(const PeopleData& data, int person, Pose& pose, DVec3 feet, float heading, const DVec3* target);
struct Grip {
    DVec3 place;
    Quat rotation; // of a tool in the hand: it points along -z
};
Grip rightHand(const PeopleData& data, const PersonView& v);

} // namespace gcs

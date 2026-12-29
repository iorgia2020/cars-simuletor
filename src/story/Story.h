// The story "Nights of Asphalt": its people, chapters and missions, what they say, and how far the player has come. No picture, no sound: see app/GameStory.cpp
#pragma once
#include "core/Ini.h"
#include "core/Math.h"
#include <string>
#include <vector>

namespace gcs {

enum class Who { Nobody, You, Stelios, Dina, Aris, Vlachou, Nikitas, Tasos, Leonidas, Rea, Count }; // Nobody: the voice that tells it
struct Person_ {
    const char *greek, *english, *role, *roleEnglish;
    const char* model; // of data/people
    Vec3 tint;         // of the clothes
    uint32_t colour;   // of the name
};
const Person_& storyPerson(Who w);
const char* storyVoice(Who w); // of tools/build_voices.py

struct StoryLine {
    Who who;
    const char *greek, *english;
};
struct StoryActor { // stands in front of the car: metres to the right of it and ahead of its front, degrees to the right from looking back at the car
    Who who;
    float right = 0, ahead = 3, turn = 0;
};
struct StoryCar { // stands there too
    const char* car;
    int paint = 0;
    float right = 3, ahead = 6, turn = 0; // from the middle of the player's car; turn 0: as the player's
};
struct StoryScene {
    std::vector<StoryLine> lines;
    std::vector<StoryActor> actors;
    std::vector<StoryCar> cars;
    int seen = -1; // with this line the picture shows the first of the cars
};
struct StoryChoice {
    const char *greek = nullptr, *english = nullptr; // the question
    const char *first = "", *firstEnglish = "", *second = "", *secondEnglish = "";
    int flag = 0; // set when the first one is chosen
};
struct StoryRadio { // said while driving
    float at; // share of the way, or of the time where there is no way
    StoryLine line;
};

enum class StoryKind { Drive, Race, Duel, Tail, Catch, Escape, Skill };
struct StoryMission {
    const char *id, *greek, *english;     // title
    const char *goal, *goalEnglish;       // what is to be done
    StoryKind kind;
    double x, z, toX, toZ;                // where it begins and ends; toX 0: at the workshop of Stelios
    float hour;
    int weather;                          // see Weather
    int money, xp;
    int rivals = 0;                       // of a race
    Who rival = Who::Nobody;              // of a duel, or who is followed
    const char* rivalCar = "";
    float skill = 0.5f, pace = 1;         // of the rival; 0-100 km/h against the player's car
    float limit = 0;                      // Drive: share of the time of a calm driver, 0 none; Skill: s; Tail, Catch: m/s of the other car
    int heat = 0;                         // of the police
    int points = 0;                       // Skill
    const char* loan = nullptr;           // the player drives this car
    StoryScene before, after;
    std::vector<StoryRadio> radio;
    StoryChoice choice;                   // after it
};
struct StoryChapter {
    const char *greek, *english;
    int first; // its first mission
};
const std::vector<StoryMission>& storyMissions();
const std::vector<StoryChapter>& storyChapters();
int storyChapterOf(int mission);
// The end depends on what was chosen
enum StoryFlag { kTrustsPolice = 1, kJustice = 2, kSpared = 4 };
const StoryScene& storyEnding(int flags);
std::vector<StoryLine> storyLines(); // everything that is said in it, every line once

class StoryProgress {
public:
    void begin() { *this = StoryProgress(); }
    void load(const Ini& f);
    void save(Ini& f) const;
    int next() const { return m_next; } // the first mission that is open; as many as there are: the story is told
    bool told() const { return m_next >= int(storyMissions().size()); }
    void done(int mission) { if (mission == m_next) m_next++; }
    int flags() const { return m_flags; }
    void set(int flag, bool on) { m_flags = on ? m_flags | flag : m_flags & ~flag; }
    int fails = 0; // of the open mission in a row: the others become a little slower
    bool ended = false; // the last scene was seen

private:
    int m_next = 0, m_flags = 0;
};

} // namespace gcs

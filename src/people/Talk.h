// What the people of the game say, besides the story: at the workshop, at the dealer's, at the pump, in a taxi, over the loudspeaker of the police
#pragma once
#include "core/Math.h"
#include <string>
#include <vector>

namespace gcs {

enum class Moment {
    Morning, Welcome, Evening, // the player comes near
    Idle,                      // stands there for a while
    NoCar, Repair, Parts, Done, // workshop
    Offer, Bought,             // dealer: beside a car, a car was bought
    Fill, Filled,              // petrol
    Bye,
    GetIn, Fast, Bang, Arrived, // a passenger
    Halt, More, Caught, Lost,  // police
    Challenge, Beaten, Winner, // a rival: before a race, has lost, has won
    Crashed, Calm, Waiting,    // another driver: was hit, afterwards, stands behind the player
    Hello, Scared, Admires, Chat, Answer, // somebody on the pavement: the player walks past, a car comes too close, a beautiful car, two who talk
    Phone,                     // at the telephone
    Count
};
struct TalkLine {
    const char* who; // the voice: see tools/build_voices.py
    Moment moment;
    const char *greek, *english;
};
const std::vector<TalkLine>& talkLines();

class TalkPicker { // never the same line twice in a row
public:
    const TalkLine* pick(const std::string& who, Moment m); // nullptr: this voice has nothing to say then

private:
    Random m_random{20477};
    std::vector<int> m_said; // of every line: when it was last used
    int m_count = 0;
};

} // namespace gcs

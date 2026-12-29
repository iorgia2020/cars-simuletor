// Sound through OpenAL. A thread of its own mixes the car, the surroundings and the menu; OpenAL puts the engine, the exhaust
// and the tyres to their places around the listener (two loudspeakers, headphones or surround) and adds the echo of tunnels.
#pragma once
#include "audio/CarMusic.h"
#include "audio/CarSound.h"
#include "audio/OtherSound.h"
#include "audio/TalkSound.h"
#include "audio/WorldSound.h"
#include <atomic>
#include <mutex>
#include <thread>

struct ALCdevice;
struct ALCcontext;

namespace gcs {

enum class Cue { Move, Accept, Back, Coin, Level }; // sounds of the menu

class AudioEngine {
public:
    ~AudioEngine() { stop(); }
    // False when files are missing. Without a loudspeaker the game goes on and listens for one that is plugged in.
    // film: nothing is played, film() returns the sound of a video
    bool start(const std::string& folder, bool film, std::string& error);
    void stop();
    bool running() const { return m_ready; }
    bool heard() const { return m_connected; } // a loudspeaker is there
    std::string device() const;

    void steps(std::vector<CarStep>& list); // of the physics since the last picture; the list is empty afterwards
    void update(const AudioScene& scene);   // once per picture
    void cue(Cue c);
    void hit(float speed, float slide, bool rear); // collision, m/s
    void thunder(float distance);
    void moved(); // the car was put to another place
    void film(double seconds, std::vector<int16_t>& out); // adds two channels

    float beat() const { return m_beat; } // bass of the music in the car now, 0..1
    void bands(float (&b)[8]) const { for (int i = 0; i < 8; i++) b[i] = m_band[i]; } // from low to high, 0..1

    struct Load { float share = 0; int interruptions = 0; }; // share of the time that the mixing takes
    Load load() const { return {m_share, m_interruptions}; }

private:
    static constexpr int kPlaces = 6 + AudioScene::kOthers + AudioScene::kTalkers, kStreams = kPlaces + 3, kMostQueued = 5; // front, rear, four wheels, other cars, voices, cabin, surroundings, menu
    struct Event {
        enum Kind { Play, Hit, Scrape, Thunder, Moved } kind;
        float value = 0;
        int number = 0;
    };
    struct Functions;
    bool open(std::string& error); // device, sources, buffers
    void close();
    void push(const Event& e);
    void run();
    void mix();
    void queue(unsigned slot);
    void places();
    bool refill(); // false: nothing to do
    void echo();
    void watchDevice(float seconds);

    ALCdevice* m_device = nullptr;
    ALCcontext* m_context = nullptr;
    unsigned m_source[kStreams] = {}, m_buffer[kStreams][kMostQueued] = {};
    unsigned m_effect = 0, m_slot = 0;
    Functions* m_functions = nullptr;
    int m_queued = 4, m_nextSlot = 0, m_room = -1;
    float m_echo = 0;
    bool m_floats = false, m_ready = false, m_filming = false;
    double m_due = 0, m_checked = 0;

    std::thread m_thread;
    std::atomic<bool> m_stop{false}, m_connected{false}, m_changed{false};
    std::atomic<float> m_share{0}, m_beat{0}, m_band[8] = {};
    std::atomic<int> m_interruptions{0};

    mutable std::mutex m_mutex; // of the three below
    std::vector<CarStep> m_newSteps;
    std::vector<Event> m_newEvents;
    AudioScene m_newScene;
    std::string m_name;

    AudioScene m_scene;
    std::vector<CarStep> m_steps;
    std::vector<Event> m_events;
    SoundBuses m_buses{};
    CarSound m_car;
    CarMusic m_music;
    WorldSound m_world;
    OtherSound::Clips m_otherClips;
    OtherSound m_other[AudioScene::kOthers];
    TalkSound m_talk[AudioScene::kTalkers];
    float m_listen = 0; // somebody speaks: the rest is quieter, 0 .. 1
    Clip m_cue[5];
    Voice m_cueVoice[3];
    int m_nextCue = 0;
    float m_volume = 0;
};

} // namespace gcs

// What the sound knows about the picture: once per frame from the game
#pragma once
#include "audio/VoiceBank.h"
#include "core/Math.h"

namespace gcs {

struct SoundVolumes {
    float master = 1, engine = 1, car = 1, world = 1, menu = 1, music = 1, voice = 1;
};

struct EngineVoice { // what makes one engine sound different from another one
    int cylinders = 6;
    float litres = 3, limit = 7200;
    float recorded = 1;  // how much of the recording stays as it is
    bool diesel = false;
    float super = 0, turbo = 1.7f, big = 0; // bar of a supercharger, of the turbochargers; big: one large turbocharger
    bool openValve = false; // the blow-off valve lets the air out into the open
    int pops = 0;        // how much petrol gets into the exhaust: 0 .. 3
    uint32_t seed = 0;
    float howl = 0;      // hoarse and bright: the six of the Skyline, the engine of a motorcycle
    // The exhaust as a calculated pipe: explosions run through it, are thrown back at its end and grow steep on their way
    float raw = 0;       // how much of it is heard, 0 .. 1
    float pipe = 4;      // m from the engine to the end
    float rasp = 0;      // metallic: how steep the waves become
    float grit = 0;      // rushing gas in every explosion
    float beat = 0;      // manifold with pipes of different length: the explosions arrive unevenly
    float metal = 0, metalHz = 1500; // ringing of thin pipes
    float whistle = 0;   // dB more of the turbochargers
    bool antiLag = false; // petrol burns in the turbocharger while the throttle is closed: it keeps banging
};

struct AudioScene {
    bool drives = false;   // the car moves; otherwise its sounds fade out
    bool preview = false;  // the page with the volumes is open: the car stays audible
    bool inside = false;   // the listener sits in the car
    float quiet = 1;       // of the surroundings, for example while the game is paused
    // The listener in the world and places of the car, relative to the listener
    Vec3 forward{0, 0, -1}, up{0, 1, 0};
    Vec3 front, rear, wheel[4];
    // Car
    int programme = 1;
    EngineVoice voice;
    int bangs = 0;   // flames of the exhaust: a number that grows with every one
    float bang = 0;  // how strong the last one was, 0..1
    int exhaust = 0; // 0 as from the factory, 1 sports, 2 titanium
    bool horn = false, indicator = false, indicatorLit = false;
    int hornKind = 0; // 1: air horn of a lorry, 2: plays a tune
    struct Music {
        bool on = false;
        int song = 0;
        float level = 1, inside = 1, outside = 0.1f, deep = 95, punch = 0; // see CarSpeakers
        float open = 0; // doors, boot: how far they stand open, 0..1
        bool score = false; // music of a scene: it comes from nowhere, straight to both ears
    } music;
    // Surroundings
    float rain = 0, wetness = 0, wind = 2, gust = 0.5f;
    float sun = 1;            // height of the sun, -1..1
    float temperature = 20;
    Vec4 season{0, 1, 0, 0};  // spring, summer, autumn, winter
    float hour = 12;
    float sea = 1e4f;         // distance of the sea, m
    float trees = 0.3f, town = 0;
    float tunnel = 0;
    // What the player and others do on foot: numbers that grow with every event
    int steps = 0, opened = 0, shut = 0;
    bool running = false, softGround = false, hall = false, pump = false, tools = false;
    float lift = 0; // the car lift moves, 0..1
    // Other cars close by; each keeps its entry as long as it is heard
    static constexpr int kOthers = 4;
    struct Other {
        uint32_t number = 0;     // of the car, 0: none
        Vec3 place;              // relative to the listener
        float speed = 0, closing = 0; // m/s; how fast it comes nearer
        float top = 50;          // m/s
        int cylinders = 4;       // 0: electric
        bool hard = false, horn = false, siren = false; // hard: in a race
    } other[kOthers];
    // People who speak; a new number begins a new sentence
    static constexpr int kTalkers = 3;
    struct Talk {
        enum Way { World, Phone, Near } way = World; // Near: the one who tells, or the player
        SpeechPtr speech;
        uint32_t number = 0;
        Vec3 place;        // of the mouth, relative to the listener
        float level = 1;
        bool hold = false; // the game is paused
        bool dull = false; // behind the windows of the car
    } talk[kTalkers];
    int theirSteps = 0;    // of somebody else on foot: a number that grows
    Vec3 theirPlace;       // relative to the listener
    SoundVolumes volume;
};

constexpr int kSoundBlock = 480; // samples that are made at once, 10 ms

struct SoundBuses { // what goes to the loudspeakers: places in the world and three pairs
    float front[kSoundBlock], rear[kSoundBlock], wheel[4][kSoundBlock], other[AudioScene::kOthers][kSoundBlock], talk[AudioScene::kTalkers][kSoundBlock];
    float cabin[2][kSoundBlock], world[2][kSoundBlock], menu[2][kSoundBlock];
};

} // namespace gcs

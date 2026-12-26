// Command line. Players never need it; it exists for automated tests, pictures and videos.
#pragma once
#include <string>
#include <vector>

namespace gcs {

struct Options {
    int width = 0, height = 0;   // --size 1280x720 (a window of exactly this size)
    bool debug = false;          // --debug       DirectX debug layer and console
    bool quiet = false;          // --quiet       no message boxes, no sound device needed
    int adapter = -1;            // --adapter 1
    bool test = false;           // --test        checks of the driving physics without a window
    std::string testPart;        // --part        only one of: economy sound physics cars parts
    std::string saveFolder;      // --save <folder>
    std::string map;             // --map <file>  another map than data/map/greece.map
    bool play = false;           // --play        a script that starts like a player: loading picture, main menu
    std::string loadingShot;     // --loading <file.png>  the loading picture
    std::string shot;            // --shot <file.png>   picture after --frames frames, then quit
    std::string film;            // --film <folder>     every frame as a picture
    std::string sound;           // --sound <file.wav>  the sound of the film; together with --step
    int frames = 0;              // --frames 60
    int skip = 0;                // --skip 30     frames before the film starts
    float step = 0;              // --step 0.0333 fixed length of a frame in seconds
    std::vector<std::string> script; // --script <file> or --do "command;command": see app/Script.h

    static Options parse();
};

} // namespace gcs

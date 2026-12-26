// One room with up to 32 players: passes on where everybody is, keeps the clock, the chat and the race. Runs inside of the game of
// the player who opens the room, or alone (server/main.cpp)
#pragma once
#include "online/Protocol.h"
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace gcs::online {

struct ServerOptions {
    std::string name = "Greece Car Simulator";
    uint16_t port = 0; // 0: the first free one of the usual ones
    int players = 16;
    World world;
    bool listed = true;      // answers players who look for rooms
    bool openWorld = false;  // everybody may change time and weather, not only the owner
};

class Server {
public:
    ~Server() { stop(); }
    bool start(const ServerOptions& o); // false: no free port
    void stop();                        // says goodbye to everybody
    void run(int waitMs);               // receives and sends; call it again and again
    void runAlone();                    // on a thread of its own, until stop()
    uint16_t port() const { return m_socket.port(); }
    int players() const { return m_count; }
    uint64_t ownerKey() const { return m_ownerKey; } // the client that shows this key when it joins owns the room
    std::function<void(const std::string&)> say; // reports, for the program without a window

private:
    struct Player {
        bool there = false, hasState = false;
        Address address;
        uint64_t key = 0;
        std::string name;
        std::vector<uint8_t> look;
        uint8_t lookNumber = 0, order = 0;
        CarState state;
        uint32_t sequence = 0, heard = 0, joined = 0, clock = 0, clockAt = 0;
        uint16_t roster = 0, race = 0; // what this player has already
        uint32_t chat = 0;
        uint32_t sentRoster = 0, sentChat = 0, sentRace = 0;
        float ping = 0;
        int tokens = 60; // packets this player may still send
        uint32_t tokenAt = 0;
        int chats = 0; // lately, against floods
        uint32_t chatAt = 0;
    };
    struct Line {
        uint32_t number;
        uint8_t from;
        std::string name, text;
    };
    void receive(const Address& from, const uint8_t* data, int size, uint32_t now);
    void state(Player& p, uint8_t id, Reader& r, uint32_t now);
    void order(uint8_t id, Order o, Reader& r, uint32_t now);
    void send(uint32_t now);
    void remove(uint8_t id, Refusal why);
    void announce(const std::string& text) { chat(0xFF, "", text); }
    void chat(uint8_t from, const std::string& name, const std::string& text);
    void raceStep(uint32_t now);
    void raceChanged() { m_race.revision = uint16_t(m_race.revision % 60000 + 1); }
    uint64_t token(const Address& a, uint32_t when) const;
    uint64_t random();

    ServerOptions m_options;
    UdpSocket m_socket;
    Player m_player[kMostPlayers];
    std::deque<Line> m_lines;
    uint32_t m_lineNumber = 0;
    uint16_t m_roster = 1;
    Race m_race;
    World m_world;
    uint32_t m_worldAt = 0, m_sentAt = 0;
    uint64_t m_secret[2] = {}, m_ownerKey = 0;
    std::atomic<int> m_count{0};
    std::atomic<bool> m_quit{false};
    std::thread m_thread;
};

} // namespace gcs::online

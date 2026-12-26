// The player's side of a room, and the search for rooms. Everything returns at once; update() is called in every frame
#pragma once
#include "online/Protocol.h"
#include <deque>
#include <future>
#include <mutex>
#include <thread>

namespace gcs::online {

struct Remote { // another player
    uint8_t id = 0;
    bool owner = false;
    std::string name;
    std::vector<uint8_t> look;
    uint32_t lookChanges = 0; // counts up
    bool seen = false;        // its place is known and not old
    CarState now;             // smooth, for the picture; about a tenth of a second behind
    float age = 1e9f;         // s since the last news
};

class Client {
public:
    enum class Phase { Off, Looking, Joining, Online, Failed };
    ~Client() { leave(); }
    void join(const std::string& address, const std::string& name, const std::vector<uint8_t>& look, uint64_t ownerKey = 0); // 1.2.3.4, 1.2.3.4:5, a name, or the code of a room
    void leave();
    Phase phase() const { return m_phase; }
    bool online() const { return m_phase == Phase::Online; }
    Refusal why() const { return m_why; } // Failed; None: no answer

    void update(const CarState& own); // time is filled in here
    void setLook(const std::vector<uint8_t>& look);

    int id() const { return m_id; }
    const std::string& room() const { return m_room; }
    int most() const { return m_most; }
    float ping() const { return m_ping; }
    const std::vector<Remote>& others() const { return m_others; }
    const Remote* find(uint8_t id) const;
    std::string nameOf(uint8_t id) const; // also the own one
    bool owner() const { return m_owner; }
    const std::string& name() const { return m_name; }
    const Address& server() const { return m_server; }

    World world;                    // as the room has it
    bool haveWorld() const { return m_haveWorld; }
    void setWorld(const World& w);  // the owner

    struct Line {
        uint32_t number;
        uint8_t from; // 0xFF: the room itself, "+ name" came, "- name" left
        std::string name, text;
    };
    std::vector<Line> news; // chat since the last look: the caller empties it
    void say(const std::string& text);

    const Race& race() const { return m_race; }
    bool inRace() const; // the own car takes part and is still driving
    float untilRace() const; // s until the phase ends; Run: s since the start, negative numbers never
    void offerRace(double x0, double z0, double x1, double z1, const std::string& title);
    void joinRace() { order(Order::RaceJoin, {}); }
    void quitRace() { order(Order::RaceQuit, {}); }
    void finishRace() { order(Order::RaceFinish, {}); }
    void endRace() { order(Order::RaceEnd, {}); }
    void kick(uint8_t id) { order(Order::Kick, {id}); }

    int lose = 0; // tests: percent of the packets that are thrown away

private:
    struct Track {
        std::deque<CarState> states; // by the clock of that player
        double shift = 0;            // own clock - its clock, smallest that was seen
        bool haveShift = false;
        float jitter = 0;
        uint32_t heard = 0;
    };
    void receive(const uint8_t* data, int size, uint32_t now);
    void place(Remote& r, Track& t, uint32_t now) const;
    void order(Order o, std::vector<uint8_t> data);
    void fail(Refusal why);
    bool put(const std::vector<uint8_t>& data);
    uint32_t serverNow() const { return milliseconds() + m_ahead; }

    Phase m_phase = Phase::Off;
    Refusal m_why = Refusal::None;
    UdpSocket m_socket;
    Address m_server;
    std::future<Address> m_lookUp;
    std::string m_name, m_room;
    std::vector<uint8_t> m_look;
    uint8_t m_lookNumber = 1, m_lookKnown = 0;
    uint64_t m_key = 0, m_ownerKey = 0;
    uint32_t m_nonce = 0, m_begun = 0, m_sentAt = 0, m_heard = 0, m_sequence = 0, m_echo = 0, m_ahead = 0, m_snapshot = 0, m_aheadAt = 0;
    int m_id = -1, m_most = 0;
    bool m_owner = false, m_haveWorld = false;
    float m_ping = 0;
    uint16_t m_roster = 0, m_rosterComing = 0, m_raceKnown = 0;
    std::vector<std::vector<Remote>> m_parts; // of the list of players
    std::vector<Remote> m_others;
    Track m_track[kMostPlayers];
    uint32_t m_line = 0;
    Race m_race;
    struct Wish {
        uint8_t number;
        Order what;
        std::vector<uint8_t> data;
    };
    std::deque<Wish> m_wishes; // until the server has confirmed them, one after the other
    uint8_t m_wishNumber = 0;
};

// Rooms: those in the same network answer to a call, others are asked one by one
class Browser {
public:
    struct Room {
        Address address;
        std::string name;
        int players = 0, most = 0;
        float ping = 0;
        bool near = false, right = true; // right: the same version of the game
        uint32_t heard = 0;
    };
    void open(const std::vector<std::string>& more); // names or addresses of rooms in the internet
    void ask(const std::vector<std::string>& more);
    void close();
    bool isOpen() const { return m_socket.isOpen(); }
    void update();
    const std::vector<Room>& rooms() const { return m_rooms; }

private:
    UdpSocket m_socket;
    std::vector<Address> m_near, m_far;
    std::vector<std::future<Address>> m_names;
    std::vector<Room> m_rooms;
    uint32_t m_nonce = 0, m_askedAt = 0, m_begun = 0;
    struct Asked {
        uint32_t nonce, at;
    };
    std::deque<Asked> m_asked;
};

} // namespace gcs::online

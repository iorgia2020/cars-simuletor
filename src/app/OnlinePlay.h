// Playing with other people: the room, the search for rooms, the chat. The menu reads and calls it directly; what the
// other cars look like in the world is in GameOnline.cpp
#pragma once
#include "garage/GarageSystem.h"
#include "online/Client.h"
#include "online/Doorway.h"
#include "online/Server.h"
#include <set>

namespace gcs {

struct OnlineSettings {
    std::string name, address; // of the player; what was typed in last
    bool chat = true;
};

std::vector<uint8_t> packLook(const CarLook& look);
bool unpackLook(const std::vector<uint8_t>& data, const CarCatalogue& cars, CarLook& look); // false: a car that this version does not know

class OnlinePlay {
public:
    ~OnlinePlay() { leave(); }
    using Phase = online::Client::Phase;
    void host(const std::string& name, const std::vector<uint8_t>& look, const online::World& world, bool internet);
    void join(const std::string& address, const std::string& name, const std::vector<uint8_t>& look);
    void leave();
    void update(const online::CarState& own, float dt);

    bool on() const { return client.online(); }
    bool busy() const { return client.phase() == Phase::Looking || client.phase() == Phase::Joining; }
    bool hosting() const { return m_hosting; }
    std::string code() const;   // of the own room for friends
    std::string doorText() const; // can they come from the internet?
    std::string trouble;        // why the last room was left; empty: nothing to tell

    // Rooms
    void look(bool on); // while the page is open
    online::Browser browser;

    struct ChatLine {
        std::string name, text;
        bool room = false; // said by the room itself
        float age = 0;
    };
    std::deque<ChatLine> chat; // the newest last
    std::set<std::string> muted;
    void note(const std::string& text) { chat.push_back({"", text, true, 0}); }

    // Filled by Game for the picture
    struct Tag {
        uint8_t id = 0;
        std::string name, car;
        DVec3 place;
        Vec3 colour{1, 1, 1};
        float far = 0, heading = 0;
        bool away = false, racing = false;
    };
    std::vector<Tag> tags;
    struct Order {
        std::string name;
        float gap = 0; // m before the own car
        bool own = false, done = false;
        uint32_t time = 0;
    };
    std::vector<Order> order;     // in the race
    float raceWay = 0;            // m of the race on offer, 0: not known yet
    bool racePossible = true;     // the map of this player has these roads

    // Asked for in the menu, done by Game
    int goTo = -1, wayTo = -1;
    enum class Wish { None, ToTarget, Near } race = Wish::None;

    online::Client client;

private:
    online::Server m_server;
    online::Doorway m_door;
    bool m_hosting = false, m_internet = false, m_looking = false;
    float m_open = 0; // s since the door was opened
    std::future<std::vector<std::string>> m_list;
    bool m_asked = false;
};

} // namespace gcs

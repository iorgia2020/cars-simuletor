#include "online/Server.h"
#include <algorithm>
#include <random>

namespace gcs::online {

namespace {
constexpr uint32_t kSilence = 25000; // ms without a word: this player is gone (loading a far place may take long)
constexpr uint32_t kEvery = 45;      // ms between two pictures of the room
uint64_t mix(uint64_t x) {
    x ^= x >> 30, x *= 0xBF58476D1CE4E5B9ull, x ^= x >> 27, x *= 0x94D049BB133111EBull;
    return x ^ x >> 31;
}
constexpr uint64_t kVeil = 0x5A3C96E1D2B4F78ull; // 60 bits: rooms of one network do not look alike
const char kLetters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // without I O 0 1
} // namespace

std::string codeOf(const Address& a) {
    uint64_t v = uint64_t(a.ip) << 16 | a.port;
    v = v << 12 | (mix(v ^ 0x47435331) & 0xFFF); // 60 bits: 12 letters
    v ^= kVeil;
    std::string s;
    for (int i = 11; i >= 0; i--) {
        s += kLetters[v >> (i * 5) & 31];
        if (i == 8 || i == 4) s += '-';
    }
    return s;
}
bool fromCode(const std::string& text, Address& a) {
    uint64_t v = 0;
    int n = 0;
    for (char c : text) {
        if (c == '-' || c == ' ') continue;
        if (c >= 'a' && c <= 'z') c = char(c - 32);
        const char* p = c ? std::strchr(kLetters, c) : nullptr;
        if (!p || ++n > 12) return false;
        v = v << 5 | uint64_t(p - kLetters);
    }
    if (n != 12) return false;
    v ^= kVeil;
    const uint64_t plain = v >> 12;
    if ((mix(plain ^ 0x47435331) & 0xFFF) != (v & 0xFFF)) return false;
    a = {uint32_t(plain >> 16), uint16_t(plain)};
    return bool(a);
}

uint64_t Server::random() {
    static thread_local std::random_device d;
    return uint64_t(d()) << 32 ^ d();
}
uint64_t Server::token(const Address& a, uint32_t when) const { return mix(mix(m_secret[0] ^ (uint64_t(a.ip) << 16 | a.port)) ^ m_secret[1] ^ when / 8000); }

bool Server::start(const ServerOptions& o) {
    stop();
    m_options = o;
    m_options.players = std::clamp(o.players, 2, kMostPlayers);
    m_options.name = clean(o.name, kNameBytes);
    bool open = false;
    for (int i = 0; i < kPorts && !open; i++) {
        open = m_socket.open(o.port ? o.port : uint16_t(kPort + i));
        if (o.port) break;
    }
    if (!open) return false;
    for (uint64_t& s : m_secret) s = random();
    m_ownerKey = random() | 1;
    for (Player& p : m_player) p = Player();
    m_lines.clear();
    m_race = Race();
    m_world = o.world;
    m_worldAt = milliseconds();
    m_quit = false;
    m_count = 0;
    return true;
}

void Server::stop() {
    m_quit = true;
    if (m_thread.joinable()) m_thread.join();
    if (!m_socket.isOpen()) return;
    for (int i = 0; i < kMostPlayers; i++)
        if (m_player[i].there) remove(uint8_t(i), Refusal::Closed);
    m_socket.close();
}

void Server::runAlone() {
    m_thread = std::thread([this] {
        while (!m_quit) run(5);
    });
}

void Server::run(int waitMs) {
    m_socket.wait(waitMs);
    uint8_t data[kPacket + 64];
    Address from;
    const uint32_t now = milliseconds();
    for (int i = 0; i < 2000; i++) {
        const int n = m_socket.receive(data, sizeof data, from);
        if (n <= 0) break;
        receive(from, data, n, now);
    }
    if (const uint32_t passed = now - m_worldAt; passed >= 100) {
        m_worldAt = now;
        m_world.hour = std::fmod(m_world.hour + float(passed) / 1000 * m_world.speed / 3600, 24.0f);
    }
    for (int i = 0; i < kMostPlayers; i++) {
        Player& p = m_player[i];
        if (!p.there) continue;
        if (now - p.heard > kSilence) {
            announce("- " + p.name);
            remove(uint8_t(i), Refusal::None);
        }
    }
    raceStep(now);
    if (now - m_sentAt >= kEvery) m_sentAt = now, send(now);
}

void Server::receive(const Address& from, const uint8_t* data, int size, uint32_t now) {
    Reader r(data, size_t(size));
    if (r.u32() != kMagic) return;
    const Type type = Type(r.u8());
    if (type == Type::Query) {
        if (size < 64 || !m_options.listed) return; // the answer is never longer than the question: nobody can use the room against others
        Writer w(Type::Info);
        w.u32(r.u32()), w.u16(kVersion), w.u8(uint8_t(m_count.load())), w.u8(uint8_t(m_options.players)), w.text(m_options.name);
        m_socket.send(from, w.data);
        return;
    }
    if (type == Type::Hello) {
        if (size < 64) return;
        const uint16_t version = r.u16();
        const uint32_t nonce = r.u32();
        if (version != kVersion) {
            Writer w(Type::Refused);
            w.u32(nonce), w.u8(uint8_t(version < kVersion ? Refusal::OldGame : Refusal::OldServer));
            m_socket.send(from, w.data);
            return;
        }
        Writer w(Type::Challenge);
        w.u32(nonce), w.u64(token(from, now));
        m_socket.send(from, w.data);
        return;
    }
    if (type == Type::Join) {
        const uint32_t nonce = r.u32();
        const uint64_t shown = r.u64(), owner = r.u64();
        const std::string name = clean(r.text(kNameBytes), kNameBytes);
        const std::vector<uint8_t> look = r.bytes(kLookBytes);
        if (!r.good() || (shown != token(from, now) && shown != token(from, now - 8000))) return;
        auto refuse = [&](Refusal why) {
            Writer w(Type::Refused);
            w.u32(nonce), w.u8(uint8_t(why));
            m_socket.send(from, w.data);
        };
        if (name.empty()) return refuse(Refusal::Name);
        int place = -1;
        for (int i = 0; i < kMostPlayers && place < 0; i++)
            if (m_player[i].there && m_player[i].address == from) place = i; // the answer was lost, or the game was started again
        const bool known = place >= 0;
        for (int i = 0; i < m_options.players && place < 0; i++)
            if (!m_player[i].there) place = i;
        if (place < 0) return refuse(Refusal::Full);
        Player& p = m_player[place];
        if (!known) {
            p = Player();
            p.there = true;
            p.address = from;
            p.key = owner == m_ownerKey ? m_ownerKey : random() | 1;
            // The same name twice: with a number
            p.name = name;
            for (int n = 2; n < 40; n++) {
                bool taken = false;
                for (int i = 0; i < kMostPlayers; i++) taken |= i != place && m_player[i].there && m_player[i].name == p.name;
                if (!taken) break;
                p.name = clean(name, kNameBytes - 4) + " " + std::to_string(n);
            }
            p.look = look;
            p.joined = p.heard = p.tokenAt = p.chatAt = now;
            p.chat = m_lineNumber; // only what is said from now on
            m_count++;
            m_roster++;
            announce("+ " + p.name);
            if (say) say(from.text() + " joined as " + std::to_string(place));
        }
        Writer w(Type::Welcome);
        w.u32(nonce), w.u64(p.key), w.u8(uint8_t(place)), w.u32(now), w.text(m_options.name), w.u8(uint8_t(m_options.players)), w.u32(p.chat);
        m_socket.send(from, w.data);
        return;
    }
    if (type != Type::State && type != Type::Leave) return;
    const uint64_t key = r.u64();
    for (int i = 0; i < kMostPlayers; i++) {
        Player& p = m_player[i];
        if (!p.there || p.key != key) continue;
        if (!(p.address == from)) { // the router of this player has changed the port
            if (type == Type::Leave) return;
            p.address = from;
        }
        if (const uint32_t passed = now - p.tokenAt; passed >= 50) p.tokens = std::min(p.tokens + int(passed / 10), 120), p.tokenAt = now;
        if (p.tokens <= 0) return;
        p.tokens--;
        if (type == Type::Leave) {
            announce("- " + p.name);
            remove(uint8_t(i), Refusal::None);
        } else {
            state(p, uint8_t(i), r, now);
        }
        return;
    }
    Writer w(Type::Bye); // this room does not know the player any more
    w.u8(uint8_t(Refusal::Closed));
    m_socket.send(from, w.data);
}

void Server::state(Player& p, uint8_t id, Reader& r, uint32_t now) {
    const uint32_t sequence = r.u32(), echo = r.u32();
    const uint16_t roster = r.u16();
    const uint32_t chat = r.u32();
    const uint16_t race = r.u16();
    CarState s;
    const uint8_t parts = r.u8(); // 1: a car, 2: name and look, 4: an order
    if (!r.good()) return;
    p.heard = now;
    if (int32_t(sequence - p.sequence) <= 0 && p.sequence) return; // older than what is known
    p.sequence = sequence;
    p.roster = roster, p.race = race;
    if (int32_t(chat - p.chat) > 0 && int32_t(m_lineNumber - chat) >= 0) p.chat = chat;
    if (echo && now - echo < 5000) p.ping = p.ping == 0 ? float(now - echo) : p.ping * 0.9f + float(now - echo) * 0.1f;
    if (parts & 1) {
        if (!s.read(r)) return;
        p.state = s, p.hasState = true;
        p.clock = s.time, p.clockAt = now;
    }
    if (parts & 2) {
        const uint8_t number = r.u8();
        const std::string name = clean(r.text(kNameBytes), kNameBytes);
        std::vector<uint8_t> look = r.bytes(kLookBytes);
        if (!r.good()) return;
        if (number != p.lookNumber) {
            p.lookNumber = number;
            p.look = std::move(look);
            (void)name; // the name stays: it is that of this visit
            m_roster++;
        }
    }
    if (parts & 4) {
        const uint8_t number = r.u8();
        const Order what = Order(r.u8());
        if (!r.good() || number == p.order) return;
        p.order = number;
        order(id, what, r, now);
    }
}

void Server::chat(uint8_t from, const std::string& name, const std::string& text) {
    m_lines.push_back({++m_lineNumber, from, name, text});
    if (m_lines.size() > 60) m_lines.pop_front();
}

void Server::order(uint8_t id, Order o, Reader& r, uint32_t now) {
    Player& p = m_player[id];
    const bool owner = p.key == m_ownerKey;
    switch (o) {
        case Order::Chat: {
            const std::string text = clean(r.text(kChatBytes), kChatBytes);
            p.chats = std::max(p.chats - int((now - p.chatAt) / 1500), 0);
            p.chatAt = now;
            if (!r.good() || text.empty() || p.chats > 6) return;
            p.chats++;
            chat(id, p.name, text);
            break;
        }
        case Order::World: {
            World w;
            w.read(r);
            if (!r.good() || !(owner || m_options.openWorld)) return;
            m_world = w;
            break;
        }
        case Order::RaceOffer: {
            Race q;
            q.startX = r.place(), q.startZ = r.place(), q.endX = r.place(), q.endZ = r.place(), q.title = clean(r.text(kTitleBytes), kTitleBytes);
            const double way = std::hypot(q.endX - q.startX, q.endZ - q.startZ);
            if (!r.good() || m_race.phase == Race::Gather || m_race.phase == Race::Countdown || m_race.phase == Race::Run || way < 300 || way > 60000) return;
            q.revision = m_race.revision;
            q.phase = Race::Gather;
            q.owner = id;
            q.at = now + 25000;
            q.drivers.push_back({id, 0, false, p.name});
            m_race = q;
            raceChanged();
            break;
        }
        case Order::RaceJoin:
            if (m_race.phase != Race::Gather) return;
            for (const Race::Driver& d : m_race.drivers)
                if (d.id == id) return;
            m_race.drivers.push_back({id, 0, false, p.name});
            raceChanged();
            break;
        case Order::RaceQuit:
            for (size_t i = 0; i < m_race.drivers.size(); i++) {
                Race::Driver& d = m_race.drivers[i];
                if (d.id != id || d.out || d.time) continue;
                if (m_race.phase == Race::Gather) m_race.drivers.erase(m_race.drivers.begin() + long(i));
                else d.out = true;
                raceChanged();
                break;
            }
            break;
        case Order::RaceFinish: {
            if (m_race.phase != Race::Run) return;
            const uint32_t time = now - m_race.at;
            const double left = std::hypot(p.state.x - m_race.endX, p.state.z - m_race.endZ), way = std::hypot(m_race.endX - m_race.startX, m_race.endZ - m_race.startZ);
            if (left > 150 || double(time) / 1000 < way / 130) return; // not there, or faster than any car
            for (Race::Driver& d : m_race.drivers)
                if (d.id == id && !d.time && !d.out) d.time = std::max(time - uint32_t(std::min(p.ping * 0.5f, 400.0f)), 1u), raceChanged();
            break;
        }
        case Order::RaceEnd:
            if ((owner || id == m_race.owner) && m_race.phase != Race::None) m_race.phase = Race::None, raceChanged();
            break;
        case Order::Kick: {
            const uint8_t who = r.u8();
            if (!r.good() || !owner || who >= kMostPlayers || who == id || !m_player[who].there) return;
            announce("- " + m_player[who].name);
            remove(who, Refusal::Kicked);
            break;
        }
    }
}

void Server::raceStep(uint32_t now) {
    if (m_race.phase == Race::None) return;
    int driving = 0;
    uint32_t first = 0;
    for (const Race::Driver& d : m_race.drivers) {
        driving += !d.time && !d.out;
        if (d.time && (!first || d.time < first)) first = d.time;
    }
    switch (m_race.phase) {
        case Race::Gather:
            if (m_race.drivers.empty()) m_race.phase = Race::None, raceChanged();
            else if (int32_t(now - m_race.at) >= 0 || int(m_race.drivers.size()) == m_count) { // everybody is in, or the time is over
                if (int32_t(m_race.at - now) > 22000 && m_count > 1) break;
                m_race.phase = Race::Countdown, m_race.at = now + 14000, raceChanged();                   // time to load the start
            }
            break;
        case Race::Countdown:
            if (int32_t(now - m_race.at) >= 0) m_race.phase = Race::Run, raceChanged(); // at: when it began
            break;
        case Race::Run: {
            const uint32_t time = now - m_race.at;
            if (driving && time < 30 * 60000 && !(first && time > first + std::max(60000u, first / 2))) break;
            std::stable_sort(m_race.drivers.begin(), m_race.drivers.end(), [](const Race::Driver& a, const Race::Driver& b) { return (a.time ? a.time : ~0u) < (b.time ? b.time : ~0u); });
            m_race.phase = Race::Results, m_race.at = now + 20000, raceChanged();
            break;
        }
        case Race::Results:
            if (int32_t(now - m_race.at) >= 0) m_race.phase = Race::None, raceChanged();
            break;
        default: break;
    }
}

void Server::remove(uint8_t id, Refusal why) {
    Player& p = m_player[id];
    if (!p.there) return;
    if (why != Refusal::None) {
        Writer w(Type::Bye);
        w.u8(uint8_t(why));
        for (int i = 0; i < 3; i++) m_socket.send(p.address, w.data);
    }
    for (size_t i = 0; i < m_race.drivers.size(); i++) {
        Race::Driver& d = m_race.drivers[i];
        if (d.id != id) continue;
        if (m_race.phase == Race::Gather) m_race.drivers.erase(m_race.drivers.begin() + long(i));
        else if (!d.time) d.out = true;
        raceChanged();
        break;
    }
    for (Race::Driver& d : m_race.drivers)
        if (d.id == id) d.id = 0xFF; // the next player with this number is somebody else
    if (say) say(p.address.text() + " left");
    p = Player();
    m_count--;
    m_roster++;
}

void Server::send(uint32_t now) {
    for (int i = 0; i < kMostPlayers; i++) {
        Player& p = m_player[i];
        if (!p.there) continue;
        // The nearest cars often, those far away less often
        std::vector<std::pair<double, int>> list;
        for (int k = 0; k < kMostPlayers; k++) {
            const Player& q = m_player[k];
            if (k == i || !q.there || !q.hasState) continue;
            const double far = p.hasState ? std::hypot(q.state.x - p.state.x, q.state.z - p.state.z) : 0;
            if (far > 1500 && (now / kEvery + uint32_t(k)) % 10) continue;
            list.push_back({far, k});
        }
        std::sort(list.begin(), list.end());
        size_t at = 0;
        do {
            Writer w(Type::Snapshot);
            w.u32(now), w.u32(p.sequence), w.u8(p.lookNumber), w.u8(p.order), w.u16(m_roster), w.u32(m_lineNumber), w.u16(m_race.revision), w.u16(uint16_t(std::min(p.ping, 9999.0f)));
            m_world.write(w);
            const size_t n = std::min<size_t>(list.size() - at, 20);
            w.u8(uint8_t(n));
            for (size_t k = 0; k < n; k++, at++) w.u8(uint8_t(list[at].second)), m_player[list[at].second].state.write(w);
            m_socket.send(p.address, w.data);
        } while (at < list.size());

        if (p.roster != m_roster && now - p.sentRoster > 250) {
            p.sentRoster = now;
            std::vector<int> all;
            for (int k = 0; k < kMostPlayers; k++)
                if (m_player[k].there) all.push_back(k);
            const size_t each = 5, parts = (all.size() + each - 1) / each;
            for (size_t k = 0; k < parts; k++) {
                Writer w(Type::Roster);
                const size_t from = k * each, to = std::min(from + each, all.size());
                w.u16(m_roster), w.u8(uint8_t(k)), w.u8(uint8_t(parts)), w.u8(uint8_t(to - from));
                for (size_t q = from; q < to; q++) {
                    const Player& o = m_player[all[q]];
                    w.u8(uint8_t(all[q])), w.u8(o.key == m_ownerKey ? 1 : 0), w.text(o.name), w.bytes(o.look);
                }
                m_socket.send(p.address, w.data);
            }
        }
        if (p.chat != m_lineNumber && now - p.sentChat > 150) {
            p.sentChat = now;
            std::vector<const Line*> lines;
            size_t bytes = 0;
            for (const Line& l : m_lines)
                if (int32_t(l.number - p.chat) > 0 && (bytes += l.name.size() + l.text.size() + 8) < 1000) lines.push_back(&l);
                else if (bytes >= 1000) break;
            Writer w(Type::Chat);
            w.u8(uint8_t(lines.size()));
            for (const Line* l : lines) w.u32(l->number), w.u8(l->from), w.text(l->name), w.text(l->text);
            m_socket.send(p.address, w.data);
        }
        if (p.race != m_race.revision && now - p.sentRace > 150) {
            p.sentRace = now;
            Writer w(Type::Race);
            w.u16(m_race.revision), w.u8(m_race.phase), w.u8(m_race.owner), w.text(m_race.title), w.place(m_race.startX), w.place(m_race.startZ), w.place(m_race.endX), w.place(m_race.endZ), w.u32(m_race.at);
            w.u8(uint8_t(m_race.drivers.size()));
            for (const Race::Driver& d : m_race.drivers) w.u8(d.id), w.u32(d.time), w.u8(d.out), w.text(clean(d.name, 24));
            m_socket.send(p.address, w.data);
        }
    }
}

} // namespace gcs::online

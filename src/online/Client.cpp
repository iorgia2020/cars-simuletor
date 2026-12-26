#include "online/Client.h"
#include <algorithm>
#include <random>

namespace gcs::online {

namespace {
uint32_t dice() {
    static std::mt19937 g{std::random_device{}()};
    return g();
}
Address search(std::string name) {
    Address a;
    return lookUp(name, a, kPort) ? a : Address();
}
} // namespace

void Client::join(const std::string& address, const std::string& name, const std::vector<uint8_t>& look, uint64_t ownerKey) {
    leave();
    m_name = clean(name, kNameBytes);
    m_look = look;
    m_lookNumber = 1, m_lookKnown = 0;
    m_ownerKey = ownerKey;
    m_why = Refusal::None;
    m_owner = m_haveWorld = false;
    m_roster = m_rosterComing = m_raceKnown = 0;
    m_line = m_sequence = m_echo = m_snapshot = 0;
    m_ping = 0;
    m_race = Race();
    m_parts.clear(), m_others.clear(), m_wishes.clear(), news.clear();
    m_wishNumber = uint8_t(dice());
    for (Track& t : m_track) t = Track();
    m_nonce = dice();
    m_begun = milliseconds();
    if (!m_socket.open(0)) return fail(Refusal::None);
    Address a;
    if (fromCode(address, a) || parse(address, a, kPort)) {
        m_server = a;
        m_phase = Phase::Joining;
    } else {
        m_lookUp = std::async(std::launch::async, search, address);
        m_phase = Phase::Looking;
    }
    m_sentAt = m_begun - 10000;
}

void Client::leave() {
    if (m_phase == Phase::Online) {
        Writer w(Type::Leave);
        w.u64(m_key);
        for (int i = 0; i < 3; i++) m_socket.send(m_server, w.data);
    }
    m_socket.close();
    m_phase = Phase::Off;
    m_others.clear();
    m_race = Race();
    m_id = -1;
    m_owner = false;
}

void Client::fail(Refusal why) {
    m_socket.close();
    m_phase = Phase::Failed;
    m_why = why;
    m_others.clear();
    m_race = Race();
    m_id = -1;
    m_owner = false;
}

bool Client::put(const std::vector<uint8_t>& data) {
    if (lose && int(dice() % 100) < lose) return true;
    return m_socket.send(m_server, data);
}

const Remote* Client::find(uint8_t id) const {
    for (const Remote& r : m_others)
        if (r.id == id) return &r;
    return nullptr;
}
std::string Client::nameOf(uint8_t id) const {
    if (int(id) == m_id) return m_name;
    const Remote* r = find(id);
    return r ? r->name : "";
}

void Client::setLook(const std::vector<uint8_t>& look) {
    if (look == m_look) return;
    m_look = look;
    if (++m_lookNumber == 0) m_lookNumber = 1;
}

void Client::order(Order o, std::vector<uint8_t> data) {
    if (m_phase != Phase::Online || m_wishes.size() > 20) return;
    m_wishes.push_back({++m_wishNumber, o, std::move(data)});
}
void Client::say(const std::string& text) {
    const std::string t = clean(text, kChatBytes);
    if (t.empty()) return;
    Writer w(Type::State);
    const size_t head = w.data.size();
    w.text(t);
    order(Order::Chat, {w.data.begin() + long(head), w.data.end()});
}
void Client::setWorld(const World& v) {
    Writer w(Type::State);
    const size_t head = w.data.size();
    v.write(w);
    world = v;
    order(Order::World, {w.data.begin() + long(head), w.data.end()});
}
void Client::offerRace(double x0, double z0, double x1, double z1, const std::string& title) {
    Writer w(Type::State);
    const size_t head = w.data.size();
    w.place(x0), w.place(z0), w.place(x1), w.place(z1), w.text(clean(title, kTitleBytes));
    order(Order::RaceOffer, {w.data.begin() + long(head), w.data.end()});
}
bool Client::inRace() const {
    if (m_race.phase == Race::None || m_race.phase == Race::Results) return false;
    for (const Race::Driver& d : m_race.drivers)
        if (int(d.id) == m_id) return !d.time && !d.out;
    return false;
}
float Client::untilRace() const {
    const int32_t left = int32_t(m_race.at - serverNow());
    return m_race.phase == Race::Run ? float(-left) / 1000 : float(left) / 1000;
}

void Client::update(const CarState& own) {
    if (m_phase == Phase::Off || m_phase == Phase::Failed) return;
    const uint32_t now = milliseconds();
    if (m_phase == Phase::Looking) {
        if (m_lookUp.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        m_server = m_lookUp.get();
        if (!m_server) return fail(Refusal::None);
        m_phase = Phase::Joining;
        m_begun = now;
    }
    uint8_t data[kPacket + 64];
    Address from;
    for (int i = 0; i < 500; i++) {
        const int n = m_socket.receive(data, sizeof data, from);
        if (n <= 0) break;
        if (!(from == m_server) || (lose && int(dice() % 100) < lose)) continue;
        receive(data, n, now);
        if (m_phase == Phase::Failed) return;
    }
    if (m_phase == Phase::Joining) {
        if (now - m_begun > 8000) return fail(Refusal::None);
        if (now - m_sentAt < 300) return;
        m_sentAt = now;
        Writer w(Type::Hello);
        w.u16(kVersion), w.u32(m_nonce), w.fill(72);
        put(w.data);
        return;
    }
    if (now - m_heard > 20000) return fail(Refusal::Closed);
    if (now - m_sentAt >= 40) {
        m_sentAt = now;
        const bool look = m_lookKnown != m_lookNumber, wish = !m_wishes.empty();
        Writer w(Type::State);
        w.u64(m_key), w.u32(++m_sequence), w.u32(m_echo), w.u16(m_roster), w.u32(m_line), w.u16(m_raceKnown);
        w.u8(uint8_t(1 | (look ? 2 : 0) | (wish ? 4 : 0)));
        CarState s = own;
        s.time = now;
        s.write(w);
        if (look) w.u8(m_lookNumber), w.text(m_name), w.bytes(m_look);
        if (wish) {
            const Wish& q = m_wishes.front();
            w.u8(q.number), w.u8(uint8_t(q.what));
            w.data.insert(w.data.end(), q.data.begin(), q.data.end());
        }
        put(w.data);
    }
    for (Remote& r : m_others) place(r, m_track[r.id], now);
}

void Client::receive(const uint8_t* data, int size, uint32_t now) {
    Reader r(data, size_t(size));
    if (r.u32() != kMagic) return;
    const Type type = Type(r.u8());
    if (m_phase == Phase::Joining) {
        if (r.u32() != m_nonce) return;
        if (type == Type::Challenge) {
            const uint64_t token = r.u64();
            if (!r.good()) return;
            Writer w(Type::Join);
            w.u32(m_nonce), w.u64(token), w.u64(m_ownerKey), w.text(m_name), w.bytes(m_look);
            put(w.data);
        } else if (type == Type::Refused) {
            fail(Refusal(r.u8()));
        } else if (type == Type::Welcome) {
            m_key = r.u64(), m_id = r.u8();
            m_ahead = r.u32() - now;
            m_aheadAt = now;
            m_room = clean(r.text(kNameBytes), kNameBytes);
            m_most = r.u8();
            m_line = r.u32();
            if (!r.good() || m_id >= kMostPlayers) return fail(Refusal::OldServer);
            m_phase = Phase::Online;
            m_heard = now;
            m_owner = m_ownerKey != 0 && m_key == m_ownerKey;
        }
        return;
    }
    if (m_phase != Phase::Online) return;
    switch (type) {
        case Type::Snapshot: {
            const uint32_t time = r.u32();
            (void)r.u32();
            const uint8_t look = r.u8(), wish = r.u8();
            (void)r.u16(), (void)r.u32(), (void)r.u16();
            const float ping = float(r.u16());
            World w;
            w.read(r);
            const int n = r.u8();
            if (!r.good()) return;
            m_heard = now;
            m_ping = ping;
            m_echo = time;
            m_lookKnown = look;
            while (!m_wishes.empty() && m_wishes.front().number == wish) m_wishes.pop_front();
            if (int32_t(time - m_snapshot) >= 0 || !m_snapshot) {
                m_snapshot = time;
                bool mine = false; // an own change is still on its way
                for (const Wish& q : m_wishes) mine |= q.what == Order::World;
                if (!mine) world = w, m_haveWorld = true;
            }
            // The fastest packet of the last seconds tells how far the clocks are apart
            const uint32_t ahead = time + uint32_t(ping * 0.5f) - now;
            if (int32_t(ahead - m_ahead) > 0 || now - m_aheadAt > 10000) m_ahead = ahead, m_aheadAt = now;
            for (int i = 0; i < n; i++) {
                const uint8_t id = r.u8();
                CarState s;
                if (!s.read(r) || id >= kMostPlayers) return;
                Track& t = m_track[id];
                if (!t.states.empty()) {
                    const int32_t step = int32_t(s.time - t.states.back().time);
                    if (step == 0) continue;
                    if (step < 0 && step > -5000) continue; // came too late
                    if (step < 0 || step > 60000) t = Track();  // the player has started again
                }
                const double shift = double(now) - double(s.time);
                if (!t.haveShift) t.shift = shift, t.haveShift = true;
                t.jitter = t.jitter * 0.95f + float(std::min(std::fabs(shift - t.shift), 300.0)) * 0.05f;
                t.shift = std::min(t.shift + 0.4, shift); // creeps up, so that a slow way is noticed
                t.states.push_back(s);
                if (t.states.size() > 40) t.states.pop_front();
                t.heard = now;
            }
            break;
        }
        case Type::Roster: {
            const uint16_t revision = r.u16();
            const size_t part = r.u8(), parts = r.u8(), n = r.u8();
            if (!r.good() || revision == m_roster || part >= parts || parts > 8) return;
            if (revision != m_rosterComing || m_parts.size() != parts) m_rosterComing = revision, m_parts.assign(parts, {});
            std::vector<Remote> list;
            for (size_t i = 0; i < n; i++) {
                Remote q;
                q.id = r.u8(), q.owner = r.u8() != 0, q.name = clean(r.text(kNameBytes), kNameBytes), q.look = r.bytes(kLookBytes);
                if (!r.good() || q.id >= kMostPlayers) return;
                list.push_back(std::move(q));
            }
            m_parts[part] = std::move(list);
            for (const auto& p : m_parts)
                if (p.empty()) return;
            std::vector<Remote> all;
            for (auto& p : m_parts)
                for (Remote& q : p) {
                    if (int(q.id) == m_id) {
                        m_name = q.name; // perhaps with a number
                        continue;
                    }
                    if (const Remote* old = find(q.id); old && old->name == q.name) {
                        q.now = old->now, q.seen = old->seen, q.age = old->age, q.lookChanges = old->lookChanges + (old->look != q.look);
                    } else {
                        m_track[q.id] = Track();
                    }
                    all.push_back(std::move(q));
                }
            m_others = std::move(all);
            m_roster = revision;
            m_parts.clear();
            break;
        }
        case Type::Chat: {
            const int n = r.u8();
            for (int i = 0; i < n; i++) {
                Line l;
                l.number = r.u32(), l.from = r.u8(), l.name = clean(r.text(kNameBytes), kNameBytes), l.text = clean(r.text(kChatBytes), kChatBytes);
                if (!r.good()) return;
                if (int32_t(l.number - m_line) <= 0) continue;
                m_line = l.number;
                news.push_back(std::move(l));
            }
            break;
        }
        case Type::Race: {
            Race q;
            q.revision = r.u16(), q.phase = Race::Phase(std::min<uint8_t>(r.u8(), Race::Results)), q.owner = r.u8(), q.title = clean(r.text(kTitleBytes), kTitleBytes);
            q.startX = r.place(), q.startZ = r.place(), q.endX = r.place(), q.endZ = r.place(), q.at = r.u32();
            const int n = r.u8();
            for (int i = 0; i < n && i < kMostPlayers; i++) {
                Race::Driver d;
                d.id = r.u8(), d.time = r.u32(), d.out = r.u8() != 0, d.name = clean(r.text(kNameBytes), kNameBytes);
                q.drivers.push_back(std::move(d));
            }
            if (!r.good() || q.revision == m_raceKnown) return;
            m_race = std::move(q);
            m_raceKnown = m_race.revision;
            break;
        }
        case Type::Bye: fail(Refusal(r.u8())); break;
        default: break;
    }
}

void Client::place(Remote& r, Track& t, uint32_t now) const {
    r.age = t.heard ? float(now - t.heard) / 1000 : 1e9f;
    r.seen = !t.states.empty() && r.age < 6;
    if (!r.seen) return;
    const double then = double(now) - t.shift - 70 - double(std::min(t.jitter * 2.5f, 160.0f)); // on the clock of that player, a little in the past
    while (t.states.size() > 2 && double(t.states[1].time) < then) t.states.pop_front();
    const CarState &a = t.states.front(), &b = t.states.size() > 1 ? t.states[1] : a;
    const double span = double(b.time - a.time) / 1000;
    CarState s = b;
    if (span > 0 && span < 1.5 && double(b.time) >= then) { // between two known places, along a round line
        const double h = std::clamp((then - double(a.time)) / 1000 / span, 0.0, 1.0), h2 = h * h, h3 = h2 * h;
        const double p0 = 2 * h3 - 3 * h2 + 1, m0 = (h3 - 2 * h2 + h) * span, p1 = -2 * h3 + 3 * h2, m1 = (h3 - h2) * span;
        const bool jump = std::hypot(b.x - a.x, b.z - a.z) > 40 + 120 * span; // back to the road, to another place
        if (!jump) {
            s.x = a.x * p0 + double(a.velocity[0]) * m0 + b.x * p1 + double(b.velocity[0]) * m1;
            s.y = a.y * p0 + double(a.velocity[1]) * m0 + b.y * p1 + double(b.velocity[1]) * m1;
            s.z = a.z * p0 + double(a.velocity[2]) * m0 + b.z * p1 + double(b.velocity[2]) * m1;
            float d = 0, l = 0;
            for (int i = 0; i < 4; i++) d += a.turn[i] * b.turn[i];
            for (int i = 0; i < 4; i++) s.turn[i] = a.turn[i] * float(1 - h) * (d < 0 ? -1.0f : 1.0f) + b.turn[i] * float(h), l += s.turn[i] * s.turn[i];
            for (float& q : s.turn) q /= std::sqrt(std::max(l, 1e-6f));
            for (int i = 0; i < 3; i++) s.velocity[i] = a.velocity[i] + (b.velocity[i] - a.velocity[i]) * float(h);
            s.steer = a.steer + (b.steer - a.steer) * float(h), s.rpm = a.rpm + (b.rpm - a.rpm) * float(h), s.throttle = a.throttle + (b.throttle - a.throttle) * float(h);
            for (int i = 0; i < 3; i++) s.foot[i] = a.foot[i] + (b.foot[i] - a.foot[i]) * float(h);
        }
    } else { // nothing newer has come: straight on for a quarter of a second
        const CarState& last = double(b.time) < then ? t.states.back() : a;
        s = last;
        const double way = std::clamp((then - double(last.time)) / 1000, 0.0, 0.25);
        s.x += double(last.velocity[0]) * way, s.y += double(last.velocity[1]) * way, s.z += double(last.velocity[2]) * way;
        const float half = last.yaw * float(way) * -0.5f, cs = std::cos(half), sn = std::sin(half); // yaw: positive to the right
        const float x = last.turn[0], y = last.turn[1], z = last.turn[2], w = last.turn[3];
        s.turn[0] = cs * x + sn * z, s.turn[1] = cs * y + sn * w, s.turn[2] = cs * z - sn * x, s.turn[3] = cs * w - sn * y;
    }
    r.now = s;
}

// ---------------------------------------------------------------- rooms
void Browser::open(const std::vector<std::string>& more) {
    if (!m_socket.isOpen() && !m_socket.open(0)) return;
    m_near = broadcasts();
    m_far.clear();
    m_begun = milliseconds();
    m_askedAt = m_begun - 5000;
    ask(more);
}
void Browser::ask(const std::vector<std::string>& more) {
    for (const std::string& s : more)
        if (m_names.size() < 40) m_names.push_back(std::async(std::launch::async, search, s));
}
void Browser::close() {
    m_socket.close();
    m_rooms.clear();
    m_far.clear();
}
void Browser::update() {
    if (!m_socket.isOpen()) return;
    const uint32_t now = milliseconds();
    for (size_t i = 0; i < m_names.size();)
        if (m_names[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const Address a = m_names[i].get();
            if (a && std::find(m_far.begin(), m_far.end(), a) == m_far.end()) m_far.push_back(a), m_askedAt = now - 5000;
            m_names.erase(m_names.begin() + long(i));
        } else {
            i++;
        }
    if (now - m_askedAt > 2000) {
        m_askedAt = now;
        m_nonce = dice();
        m_asked.push_back({m_nonce, now});
        if (m_asked.size() > 4) m_asked.pop_front();
        Writer w(Type::Query);
        w.u32(m_nonce), w.fill(72);
        for (const Address& a : m_near)
            for (uint16_t p = 0; p < kPorts; p++) m_socket.send({a.ip, uint16_t(kPort + p)}, w.data);
        for (const Address& a : m_far) m_socket.send(a, w.data);
    }
    uint8_t data[256];
    Address from;
    for (int i = 0; i < 300; i++) {
        const int n = m_socket.receive(data, sizeof data, from);
        if (n <= 0) break;
        Reader r(data, size_t(n));
        if (r.u32() != kMagic || Type(r.u8()) != Type::Info) continue;
        const uint32_t nonce = r.u32();
        const auto asked = std::find_if(m_asked.begin(), m_asked.end(), [&](const Asked& q) { return q.nonce == nonce; });
        if (asked == m_asked.end()) continue;
        Room q;
        q.address = from, q.heard = now, q.ping = float(now - asked->at);
        q.right = r.u16() == kVersion, q.players = r.u8(), q.most = r.u8(), q.name = clean(r.text(kNameBytes), kNameBytes);
        q.near = std::find(m_far.begin(), m_far.end(), from) == m_far.end();
        if (!r.good() || (q.near && !from.inside() && !from.local())) continue;
        // A room on this computer answers with several addresses: the first one is enough
        bool own = false;
        for (Room& o : m_rooms) {
            if (o.address == from) o.players = q.players, o.name = q.name, o.heard = now, o.ping = o.ping * 0.7f + q.ping * 0.3f, own = true;
            else if (q.near && o.near && o.address.port == from.port && o.name == q.name && (o.address.local() || from.local())) own = true;
        }
        if (!own && m_rooms.size() < 60) m_rooms.push_back(q);
    }
    std::erase_if(m_rooms, [&](const Room& q) { return now - q.heard > 7000; });
}

} // namespace gcs::online

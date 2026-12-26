// What players and server send each other. Nothing is trusted: every reader checks the length, every number its range.
// Lost packets do not matter: places are sent again and again, everything else is repeated until the other side has confirmed it.
#pragma once
#include "online/Socket.h"
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace gcs::online {

constexpr uint32_t kMagic = 0x31534347; // "GCS1"
constexpr uint16_t kVersion = 1, kPort = 47650, kPorts = 4; // a room takes the first free one of these ports
constexpr int kMostPlayers = 32, kPacket = 1200;
constexpr size_t kNameBytes = 32, kChatBytes = 200, kLookBytes = 160, kTitleBytes = 80;

enum class Type : uint8_t { Query = 1, Info, Hello, Challenge, Join, Welcome, Refused, State, Snapshot, Roster, Chat, Race, Leave, Bye };
enum class Refusal : uint8_t { None, Full, OldGame, OldServer, Kicked, Closed, Name };

class Writer {
public:
    std::vector<uint8_t> data;
    explicit Writer(Type t) { u32(kMagic), u8(uint8_t(t)); }
    void u8(uint8_t v) { data.push_back(v); }
    void u16(uint16_t v) { u8(uint8_t(v)), u8(uint8_t(v >> 8)); }
    void u32(uint32_t v) { u16(uint16_t(v)), u16(uint16_t(v >> 16)); }
    void u64(uint64_t v) { u32(uint32_t(v)), u32(uint32_t(v >> 32)); }
    void i16(float v, float unit) { u16(uint16_t(int16_t(std::lround(std::fmax(-32767.0f, std::fmin(32767.0f, v / unit)))))); }
    void place(double v) { u32(uint32_t(int32_t(std::llround(std::fmax(-2.1e6, std::fmin(2.1e6, v)) * 1000)))); } // mm
    void f32(float v) {
        uint32_t q;
        std::memcpy(&q, &v, 4);
        u32(q);
    }
    void bytes(const std::vector<uint8_t>& b) { u8(uint8_t(b.size())), data.insert(data.end(), b.begin(), b.begin() + uint8_t(b.size())); }
    void text(const std::string& s) { u8(uint8_t(s.size())), data.insert(data.end(), s.begin(), s.begin() + uint8_t(s.size())); }
    void fill(size_t size) { if (data.size() < size) data.resize(size); }
};

class Reader {
public:
    Reader(const uint8_t* p, size_t n) : m_p(p), m_end(p + n) {}
    bool good() const { return m_good; }
    size_t left() const { return size_t(m_end - m_p); }
    uint8_t u8() { return take(1) ? m_p[-1] : 0; }
    uint16_t u16() { const uint16_t a = u8(); return uint16_t(a | u8() << 8); }
    uint32_t u32() { const uint32_t a = u16(); return a | uint32_t(u16()) << 16; }
    uint64_t u64() { const uint64_t a = u32(); return a | uint64_t(u32()) << 32; }
    float i16(float unit) { return float(int16_t(u16())) * unit; }
    double place() { return double(int32_t(u32())) / 1000; }
    float f32(float lo, float hi) { // not a number: lo
        const uint32_t q = u32();
        float v;
        std::memcpy(&v, &q, 4);
        return v >= lo ? (v <= hi ? v : hi) : lo;
    }
    std::vector<uint8_t> bytes(size_t most) {
        const size_t n = u8();
        if (n > most || !take(n)) return m_good = false, std::vector<uint8_t>();
        return std::vector<uint8_t>(m_p - n, m_p);
    }
    std::string text(size_t most) {
        const std::vector<uint8_t> b = bytes(most);
        return std::string(b.begin(), b.end());
    }

private:
    bool take(size_t n) {
        if (!m_good || size_t(m_end - m_p) < n) return m_good = false;
        m_p += n;
        return true;
    }
    const uint8_t *m_p, *m_end;
    bool m_good = true;
};

// Text of other people: real letters only, no line breaks, not longer than most bytes
inline std::string clean(const std::string& s, size_t most) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        const size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c < 0xE0 ? 2 : (c >= 0xE0 && c < 0xF0 ? 3 : (c >= 0xF0 && c < 0xF5 ? 4 : 0)));
        bool good = n > 0 && i + n <= s.size() && (n > 1 || (c >= 32 && c != 127));
        for (size_t k = 1; good && k < n; k++) good = (uint8_t(s[i + k]) & 0xC0) == 0x80;
        if (good && n == 2 && c == 0xC2 && uint8_t(s[i + 1]) < 0xA0) good = false;                                           // more control characters
        if (good && n == 3 && c == 0xE2 && (uint8_t(s[i + 1]) == 0x80 || uint8_t(s[i + 1]) == 0x81) && uint8_t(s[i + 2]) >= 0x8B && !(uint8_t(s[i + 1]) == 0x80 && uint8_t(s[i + 2]) >= 0x90 && uint8_t(s[i + 2]) <= 0xA7)) good = false; // invisible ones, changes of the direction
        if (!good) {
            i += n > 1 && i + n <= s.size() ? n : 1;
            continue;
        }
        if (out.size() + n > most) break;
        if (!(c == ' ' && (out.empty() || out.back() == ' '))) out.append(s, i, n);
        i += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

struct CarState { // where a player is; 48 bytes on the way
    enum : uint8_t { Low = 1, High = 2, Tail = 4, Brake = 8, Left = 16, Right = 32, Reverse = 64, Horn = 128 };
    enum : uint8_t { Away = 1, OnFoot = 2, Ghost = 4, Running = 8 }; // Away: in the menu. Ghost: nobody can hit this car now
    uint32_t time = 0; // ms, clock of the player
    double x = 0, y = 0, z = 0;
    float turn[4] = {0, 0, 0, 1}; // quaternion x y z w
    float velocity[3] = {}, yaw = 0;
    float steer = 0, throttle = 0, rpm = 0; // radians of the front wheels; 0..1
    uint8_t lamps = 0, flags = 0;
    float foot[3] = {}, heading = 0; // the person, m from the car

    void write(Writer& w) const {
        w.u32(time), w.place(x), w.place(y), w.place(z);
        for (float q : turn) w.i16(q, 1 / 32000.0f);
        for (float v : velocity) w.i16(v, 0.01f);
        w.i16(yaw, 0.001f), w.i16(steer, 0.0001f), w.u8(uint8_t(std::lround(std::fmax(0.0f, std::fmin(1.0f, throttle)) * 255))), w.i16(rpm, 1), w.u8(lamps), w.u8(flags);
        for (float v : foot) w.i16(v, 0.01f);
        w.i16(heading, 0.0002f);
    }
    bool read(Reader& r) {
        time = r.u32(), x = r.place(), y = r.place(), z = r.place();
        float l = 0;
        for (float& q : turn) q = r.i16(1 / 32000.0f), l += q * q;
        for (float& v : velocity) v = r.i16(0.01f);
        yaw = r.i16(0.001f), steer = r.i16(0.0001f), throttle = float(r.u8()) / 255, rpm = r.i16(1), lamps = r.u8(), flags = r.u8();
        for (float& v : foot) v = r.i16(0.01f);
        heading = r.i16(0.0002f);
        if (!r.good() || l < 0.25f || l > 4) return false;
        for (float& q : turn) q /= std::sqrt(l);
        return true;
    }
};

enum class Order : uint8_t { Chat = 1, World, RaceOffer, RaceJoin, RaceQuit, RaceFinish, RaceEnd, Kick }; // what a player asks the server for

struct World { // the same for everybody in the room
    float hour = 11, speed = 1; // speed: of the clock
    uint16_t day = 172;
    uint8_t weather = 1;
    void write(Writer& w) const { w.f32(hour), w.f32(speed), w.u16(day), w.u8(weather); }
    void read(Reader& r) { hour = r.f32(0, 24), speed = r.f32(0, 60), day = r.u16(), weather = r.u8(); }
};

struct Race {
    enum Phase : uint8_t { None, Gather, Countdown, Run, Results };
    struct Driver {
        uint8_t id = 0;
        uint32_t time = 0; // ms, 0: still driving
        bool out = false;  // gave up or left
        std::string name;
    };
    uint16_t revision = 0;
    Phase phase = None;
    uint8_t owner = 0;
    std::string title;
    double startX = 0, startZ = 0, endX = 0, endZ = 0;
    uint32_t at = 0; // time of the server: when the phase ends; Run: when it began
    std::vector<Driver> drivers; // in the order of the start; Results: in the order of the finish
};

// A room as a word for friends: address and port, with a check against typing errors
std::string codeOf(const Address& a);
bool fromCode(const std::string& text, Address& a);

} // namespace gcs::online

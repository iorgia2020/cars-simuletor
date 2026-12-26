// Checks of the online play without the game: many players, a bad line, wrong packets, chat, a race
#include "online/Client.h"
#include "online/Server.h"
#include <cstdio>
#include <functional>
#include <map>
#include <random>
using namespace gcs::online;

static int checks = 0, failed = 0;
static void check(const char* name, bool good, const std::string& more = "") {
    checks++, failed += !good;
    std::printf("%s %s %s\n", good ? "ok  " : "BAD ", name, more.c_str());
}
static CarState drive(int k, uint32_t now, double shift = 0) { // round and round, everyone on another circle
    CarState s;
    const double t = double(now) / 1000 + shift, r = 60 + k * 15, v = 25, a = t * v / r + k;
    s.x = -23000 + r * std::cos(a), s.z = 45000 + r * std::sin(a), s.y = 100;
    s.velocity[0] = float(-v * std::sin(a)), s.velocity[2] = float(v * std::cos(a));
    const float yaw = float(std::atan2(s.velocity[0], -s.velocity[2]));
    s.turn[0] = s.turn[2] = 0, s.turn[1] = std::sin(-yaw / 2), s.turn[3] = std::cos(-yaw / 2);
    s.yaw = float(v / r);
    s.rpm = 3000 + float(k);
    return s;
}

static bool arrived[8];
int main() {
    { // codes
        bool good = true, typo = true;
        std::mt19937 g(1);
        for (int i = 0; i < 20000; i++) {
            const Address a{uint32_t(g()) | 1, uint16_t(g() | 1)};
            Address b;
            std::string c = codeOf(a);
            good &= c.size() == 14 && fromCode(c, b) && a == b;
        }
        int slipped = 0;
        for (int i = 0; i < 20000; i++) {
            const Address a{uint32_t(g()) | 1, uint16_t(g() | 1)};
            Address b;
            std::string c = codeOf(a);
            size_t at = g() % c.size();
            if (c[at] == '-') continue;
            const char old = c[at];
            c[at] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"[g() % 32];
            if (c[at] != old && fromCode(c, b)) slipped++;
        }
        typo = slipped < 20;
        check("code of a room and back", good, codeOf({0x5B8C1234, 47650}));
        check("typing errors are found", typo, std::to_string(slipped) + " of 20000 slipped through");
        Address a;
        check("addresses", parse("10.0.0.7", a, 5) && a.port == 5 && parse("1.2.3.4:99", a, 5) && a.port == 99 && !parse("1.2.3.4:", a, 5) && !parse("300.1.1.1", a, 5) && !parse("1.2.3.4x", a, 5) && !parse("", a, 5));
        check("names are cleaned", clean("  Νίκος\n\x01 <b>  ", 32) == "Νίκος <b>" && clean("a\xE2\x80\xAE" "b", 32) == "ab" && clean("\xFF\xC3", 32).empty() && clean("ααααα", 5) == "αα");
    }
    Server server;
    ServerOptions o;
    o.port = 47690, o.players = 12, o.name = "Δοκιμή";
    check("room opens", server.start(o));
    server.runAlone();

    constexpr int N = 8;
    Client c[N];
    std::vector<std::vector<uint8_t>> look(N);
    for (int k = 0; k < N; k++) {
        look[size_t(k)].assign(60, uint8_t(k + 1));
        c[k].lose = k ? 15 : 0; // a bad line: every seventh packet is lost in both directions
        c[k].join("127.0.0.1:47690", k < 2 ? "Νίκος" : "P" + std::to_string(k), look[size_t(k)], k == 0 ? server.ownerKey() : 0);
    }
    std::map<int, std::vector<std::string>> heard;
    auto go = [&](double seconds, const std::function<void(uint32_t)>& each = {}) {
        const uint32_t end = milliseconds() + uint32_t(seconds * 1000);
        while (int32_t(end - milliseconds()) > 0) {
            for (int k = 0; k < N; k++) {
                CarState s = drive(k, milliseconds());
                if (arrived[k]) s.x = -22600, s.z = 45000, s.velocity[0] = s.velocity[2] = 0;
                c[k].update(s);
                for (const Client::Line& l : c[k].news) heard[k].push_back((l.from == 0xFF ? "" : l.name + ": ") + l.text);
                c[k].news.clear();
            }
            if (each) each(milliseconds());
            struct timespec t {0, 4000000};
            nanosleep(&t, nullptr);
        }
    };
    go(3);
    bool all = true, looks = true;
    int owners = 0;
    for (int k = 0; k < N; k++) {
        all &= c[k].online() && c[k].others().size() == N - 1;
        for (const Remote& r : c[k].others()) looks &= r.look.size() == 60, owners += r.owner;
    }
    check("everybody is in and sees the others", all && looks && server.players() == N, std::to_string(server.players()));
    check("one owner", c[0].owner() && !c[1].owner() && owners == N - 1);
    check("the same name twice gets a number", c[0].name() != c[1].name() && (c[0].name() == "Νίκος 2" || c[1].name() == "Νίκος 2"), c[0].name() + ", " + c[1].name());

    // How well are the others where they were a moment ago?
    double worst = 0, sum = 0, jump = 0;
    int count = 0;
    std::map<int, CarState> before;
    go(6, [&](uint32_t now) {
        for (const Remote& r : c[3].others()) {
            if (!r.seen) continue;
            int k = -1;
            for (int q = 0; q < N; q++)
                if (c[q].id() == r.id) k = q;
            double best = 1e9;
            for (int back = 0; back < 400; back += 2) {
                const CarState q = drive(k, now - uint32_t(back));
                best = std::min(best, std::hypot(q.x - r.now.x, q.z - r.now.z));
            }
            worst = std::max(worst, best), sum += best, count++;
            if (before.count(r.id)) jump = std::max(jump, std::hypot(r.now.x - before[r.id].x, r.now.z - before[r.id].z));
            before[r.id] = r.now;
        }
    });
    check("cars run on their line", count > 1000 && worst < 0.6 && sum / count < 0.05, "worst " + std::to_string(worst) + " m, mean " + std::to_string(sum / count) + " m, longest step " + std::to_string(jump) + " m");
    check("without jumps", jump < 1.5);

    heard.clear();
    for (int i = 0; i < 5; i++) c[2].say("γεια " + std::to_string(i)), c[4].say("line " + std::to_string(i));
    go(3);
    bool order = true;
    for (int k = 0; k < N; k++) {
        std::vector<std::string> a;
        for (const std::string& s : heard[k])
            if (s.find("γεια") != std::string::npos) a.push_back(s);
        order &= a.size() == 5;
        for (size_t i = 0; order && i < 5; i++) order &= a[i] == "P2: γεια " + std::to_string(i);
        order &= heard[k].size() == 10;
    }
    check("everybody hears everything once and in order", order);

    c[5].setLook(std::vector<uint8_t>(70, 99));
    World w;
    w.hour = 22, w.speed = 0, w.weather = 5, w.day = 20;
    c[0].setWorld(w);
    World no = w;
    no.weather = 7;
    c[3].setWorld(no); // is not allowed to
    go(1.5);
    bool same = true, changed = true;
    for (int k = 0; k < N; k++) {
        same &= c[k].world.weather == 5 && std::fabs(c[k].world.hour - 22) < 0.01f;
        for (const Remote& r : c[k].others())
            if (int(r.id) == c[5].id()) changed &= r.look.size() == 70 && r.lookChanges == 1;
    }
    check("time and weather of the owner for all", same);
    check("another car is seen by all", changed);

    { // garbage
        UdpSocket bad;
        bad.open(0);
        std::mt19937 g(7);
        const Address to{0x7F000001, 47690};
        for (int i = 0; i < 30000; i++) {
            std::vector<uint8_t> b(g() % 300);
            for (uint8_t& q : b) q = uint8_t(g());
            if (b.size() > 5 && i % 4) b[0] = 'G', b[1] = 'C', b[2] = 'S', b[3] = '1', b[4] = uint8_t(g() % 16);
            bad.send(to, b);
            if (i % 200 == 0) go(0.004);
        }
        go(0.5);
        uint8_t d[1500];
        Address f;
        int answers = 0;
        size_t bytes = 0;
        for (int n; (n = bad.receive(d, sizeof d, f)) > 0;) answers++, bytes += size_t(n);
        bool still = server.players() == N;
        for (int k = 0; k < N; k++) still &= c[k].online();
        check("30000 wrong packets do no harm", still, std::to_string(answers) + " answers, " + std::to_string(bytes) + " bytes");
        // Garbage for a player: a false server
        UdpSocket host;
        host.open(47691);
        Client victim;
        victim.join("127.0.0.1:47691", "v", {1, 2, 3});
        for (int i = 0; i < 4000; i++) {
            victim.update({});
            for (int n; (n = host.receive(d, sizeof d, f)) > 0;) {
                Reader r(d, size_t(n));
                (void)r.u32();
                const uint8_t type = r.u8();
                uint32_t nonce = type == 3 ? (r.u16(), r.u32()) : r.u32();
                if (type == 3) { Writer q(Type::Challenge); q.u32(nonce), q.u64(5); host.send(f, q.data); }
                if (type == 5) { Writer q(Type::Welcome); q.u32(nonce), q.u64(5), q.u8(3), q.u32(1000), q.text("x"), q.u8(9), q.u32(1); host.send(f, q.data); }
            }
            if (victim.online())
                for (int j = 0; j < 20; j++) {
                    std::vector<uint8_t> b(5 + g() % 500);
                    for (uint8_t& q : b) q = uint8_t(g());
                    b[0] = 'G', b[1] = 'C', b[2] = 'S', b[3] = '1', b[4] = uint8_t(9 + g() % 4);
                    host.send(f, b);
                }
        }
        check("a false server cannot break the game", true, victim.online() ? "still in" : "left");
    }
    { // rooms are found
        Browser b;
        b.open({"127.0.0.1:47690"});
        const uint32_t t = milliseconds();
        while (milliseconds() - t < 700) b.update(), go(0.01);
        check("the room is found", b.rooms().size() == 1 && b.rooms()[0].name == "Δοκιμή" && b.rooms()[0].players == N && b.rooms()[0].right, std::to_string(b.rooms().size()));
        Server lan;
        ServerOptions l;
        l.name = "Καφέ";
        lan.start(l), lan.runAlone();
        b.ask({});
        const uint32_t t2 = milliseconds();
        while (milliseconds() - t2 < 2600) b.update(), go(0.01);
        int near = 0;
        for (const Browser::Room& r : b.rooms()) near += r.near && r.name == "Καφέ";
        check("a room in the same network is found by itself, once", near == 1, std::to_string(near));
    }
    { // full
        Client more[5];
        for (Client& q : more) q.join("127.0.0.1:47690", "extra", {});
        const uint32_t t = milliseconds();
        while (milliseconds() - t < 1200) {
            for (Client& q : more) q.update({});
            go(0.01);
        }
        int in = 0, full = 0;
        for (Client& q : more) in += q.online(), full += q.phase() == Client::Phase::Failed && q.why() == Refusal::Full;
        check("a full room says so", in == 4 && full == 1, std::to_string(in) + " in");
        c[0].kick(uint8_t(more[0].id() >= 0 ? more[0].id() : 0));
        const uint32_t t2 = milliseconds();
        while (milliseconds() - t2 < 500) {
            for (Client& q : more) q.update({});
            go(0.01);
        }
        int kicked = 0;
        for (Client& q : more) kicked += q.why() == Refusal::Kicked;
        check("the owner can send somebody away", kicked == 1);
    }
    go(0.6);
    check("who leaves is gone", server.players() == N && c[1].others().size() == N - 1, std::to_string(server.players()));

    // A race of four; one gives up
    c[1].offerRace(-23000, 45000, -22600, 45000, "Σούνιο");
    go(0.6);
    check("a race is offered to all", c[6].race().phase == Race::Gather && c[6].race().title == "Σούνιο" && c[6].untilRace() > 15);
    c[2].joinRace(), c[3].joinRace(), c[4].joinRace();
    for (int k : {0, 5, 6, 7}) c[k].joinRace();
    go(4.2);
    check("it begins when all are in", c[6].race().phase == Race::Countdown && c[6].race().drivers.size() == N && c[2].inRace(), std::to_string(c[6].race().drivers.size()));
    c[7].quitRace();
    float left[N];
    for (int k = 0; k < N; k++) left[k] = c[k].untilRace();
    check("all have the same clock", *std::max_element(left, left + N) - *std::min_element(left, left + N) < 0.06f, std::to_string(*std::max_element(left, left + N) - *std::min_element(left, left + N)) + " s apart");
    go(double(left[0]) + 0.3);
    check("start", c[5].race().phase == Race::Run && c[5].untilRace() > 0 && c[5].untilRace() < 1);
    c[2].finishRace();
    go(0.5);
    check("nobody arrives before it is possible", c[2].inRace());
    go(2.8);
    c[1].finishRace(); // is not there
    arrived[4] = true;
    go(0.3);
    c[4].finishRace();
    go(1);
    arrived[2] = true;
    go(0.3);
    c[2].finishRace();
    go(0.8);
    const Race& q = c[6].race();
    uint32_t time[8] = {};
    for (const Race::Driver& d : q.drivers)
        for (int k = 0; k < N; k++)
            if (int(d.id) == c[k].id()) time[k] = d.time;
    check("who is there has finished", q.phase == Race::Run && time[4] > 3000 && time[2] > time[4] + 700 && time[2] < time[4] + 2200 && !time[1], std::to_string(time[4]) + " and " + std::to_string(time[2]) + " ms");
    for (int k : {0, 1, 3, 5, 6}) c[k].quitRace();
    go(1);
    const Race& e = c[3].race();
    check("results in the right order", e.phase == Race::Results && e.drivers.size() == 8 && int(e.drivers[0].id) == c[4].id() && int(e.drivers[1].id) == c[2].id());
    server.stop();
    go(0.3);
    int closed = 0;
    for (int k = 0; k < N; k++) closed += c[k].phase() == Client::Phase::Failed && c[k].why() == Refusal::Closed;
    check("all are told when the room closes", closed == N, std::to_string(closed));
    std::printf("online: %d checks, %d failed\n", checks, failed);
    return failed;
}

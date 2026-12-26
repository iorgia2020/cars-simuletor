// Tests of the picture: people in a room who stand or drive without a game. usage: online_guests <address> <seconds> name,car,paint,x,y,z,heading[,km/h[,foot]] ...
#include "online/Client.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>
using namespace gcs::online;
int main(int n, char** a) {
    struct Guest {
        Client c;
        std::string name, car;
        int paint = 0;
        double x = 0, y = 0, z = 0, heading = 0, speed = 0, foot = 0;
        bool said = false;
    };
    std::vector<std::unique_ptr<Guest>> all;
    for (int i = 3; i < n; i++) {
        auto g = std::make_unique<Guest>();
        std::stringstream s(a[i]);
        std::vector<std::string> f;
        for (std::string t; std::getline(s, t, ',');) f.push_back(t);
        g->name = f[0], g->car = f[1], g->paint = std::atoi(f[2].c_str()), g->x = std::atof(f[3].c_str()), g->y = std::atof(f[4].c_str()), g->z = std::atof(f[5].c_str()), g->heading = std::atof(f[6].c_str()) * 3.14159265 / 180;
        if (f.size() > 7) g->speed = std::atof(f[7].c_str()) / 3.6;
        if (f.size() > 8) g->foot = 1;
        std::vector<uint8_t> look{1, uint8_t(g->car.size())};
        look.insert(look.end(), g->car.begin(), g->car.end());
        look.push_back(uint8_t(g->paint)), look.push_back(0), look.push_back(0);
        g->c.join(a[1], g->name, look);
        all.push_back(std::move(g));
    }
    const uint32_t t0 = milliseconds();
    while (milliseconds() - t0 < uint32_t(std::atof(a[2]) * 1000)) {
        const double t = double(milliseconds() - t0) / 1000;
        for (auto& g : all) {
            CarState s;
            const double way = g->speed * t;
            s.x = g->x + std::sin(g->heading) * way, s.z = g->z - std::cos(g->heading) * way, s.y = g->y;
            s.velocity[0] = float(std::sin(g->heading) * g->speed), s.velocity[2] = float(-std::cos(g->heading) * g->speed);
            s.turn[1] = float(std::sin(-g->heading / 2)), s.turn[3] = float(std::cos(g->heading / 2));
            s.rpm = 900, s.lamps = CarState::Low | CarState::Tail | (g->speed == 0 ? CarState::Brake : 0) | (int(t * 3) % 2 ? CarState::Right : 0), s.flags = CarState::Running;
            if (g->foot) s.flags |= CarState::OnFoot, s.foot[0] = -1.9f, s.foot[2] = 0.3f;
            g->c.update(s);
            if (g->c.online() && !g->said) g->said = true, g->c.say(g->name == "Μαρία" ? "Πάμε βόλτα μέχρι το Σούνιο;" : "Γεια σας!");
            if (g->c.race().phase == Race::Gather && !g->c.inRace()) g->c.joinRace();
        }
        struct timespec q {0, 15000000};
        nanosleep(&q, nullptr);
    }
}

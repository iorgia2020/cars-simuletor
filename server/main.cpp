// A room without a game: for a computer that is always on. Windows: GreeceCarServer.exe, Linux: ./greece-car-server
// Players find it with its address, or by itself when they are in the same network, or when it stands in online/rooms.txt
#include "online/Server.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static volatile std::sig_atomic_t quit = 0;

int main(int n, char** a) {
    using namespace gcs::online;
    ServerOptions o;
    o.players = 32;
    o.world.speed = 10;
    for (int i = 1; i < n; i++) {
        const std::string k = a[i], v = i + 1 < n ? a[i + 1] : "";
        if (k == "--port") o.port = uint16_t(std::atoi(v.c_str())), i++;
        else if (k == "--name") o.name = v, i++;
        else if (k == "--players") o.players = std::atoi(v.c_str()), i++;
        else if (k == "--hour") o.world.hour = float(std::atof(v.c_str())), i++;
        else if (k == "--clock") o.world.speed = float(std::atof(v.c_str())), i++;
        else if (k == "--weather") o.world.weather = uint8_t(std::atoi(v.c_str())), i++;
        else if (k == "--day") o.world.day = uint16_t(std::atoi(v.c_str())), i++;
        else if (k == "--hidden") o.listed = false;
        else {
            std::printf("Greece Car Simulator, server\n\n  --name \"My room\"   shown to the players\n  --port 47650       UDP; open it in the router and the firewall\n  --players 32       2 to 32\n"
                        "  --hour 11          time at the start\n  --clock 10         how much faster the time goes, 0 to 60\n  --day 172          of the year\n  --weather 1        0 clear 1 few clouds 2 cloudy 3 overcast 4 drizzle 5 rain 6 storm 7 fog\n  --hidden           not shown in the list of rooms\n");
            return k == "--help" ? 0 : 1;
        }
    }
    Server s;
    s.say = [](const std::string& t) { std::printf("%s\n", t.c_str()), std::fflush(stdout); };
    if (!s.start(o)) {
        std::fprintf(stderr, "The port is taken or not allowed.\n");
        return 1;
    }
    std::printf("Room \"%s\" is open on UDP port %u for %d players. Ctrl+C closes it.\n", o.name.c_str(), s.port(), o.players);
    for (const Address& q : addresses()) std::printf("  %s\n", Address{q.ip, s.port()}.text().c_str());
    std::fflush(stdout);
    std::signal(SIGINT, [](int) { quit = 1; });
    std::signal(SIGTERM, [](int) { quit = 1; });
    while (!quit) s.run(20);
    s.stop();
    return 0;
}

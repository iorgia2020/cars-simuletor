#include "app/Game.h"
#include "app/PhysicsTest.h"
#include "core/Files.h"
#include "core/Log.h"
#include <windows.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

// Laptops with two graphics cards: use the fast one
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    using namespace gcs;
    Options options = Options::parse();
    files::init(options.saveFolder);
    log::open(options.debug || options.quiet);
    setQuietErrors(options.quiet);
    installCrashHandler();
    log::info("Greece Car Simulator %s", GAME_VERSION);
    if (options.test) {
        const std::string& only = options.testPart; // one part, or all of them
        auto wanted = [&](const char* name) { return only.empty() || only == name; };
        int failed = (wanted("economy") ? testEconomy() + testActivities() : 0) + (wanted("sound") ? testSound() : 0) + (wanted("physics") ? testPhysics() : 0) + (wanted("cars") ? testCars(1) : 0) + (wanted("parts") ? testCars(2) : 0);
        log::close();
        return failed;
    }
    SDL_SetMainReady();
    {
        Game game(options);
        game.run();
    }
    log::info("closed normally");
    log::close();
    return 0;
}

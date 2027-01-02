#include "app/Game.h"
#include "core/Files.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <SDL3/SDL.h>
#include <cstring>
#include <stb_image_write.h>

namespace gcs {

void Game::start() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC)) fatal(std::string("SDL: ") + SDL_GetError());
    bool test = !m_options.script.empty() && !m_options.play;
    m_controls.init();
    bool known = m_save.loadSettings(m_settings, m_controls);
    m_save.loadProgress(m_progress);
    m_catalogue.load();
    m_garage.init(m_catalogue);
    m_garage.load(Ini());
    if (!known && !test) { // first start: the language of Windows
        int n = 0;
        if (SDL_Locale** l = SDL_GetPreferredLocales(&n)) {
            if (n > 0 && l[0]->language && std::string(l[0]->language) != "el") m_settings.language = 1;
            SDL_free(l);
        }
    }
    Language::now = m_settings.language;
    bool window = m_options.width > 0 || test;
    m_window.open(m_options.width, m_options.height, m_settings.screen.fullscreen && !window, false);
    int w, h;
    m_window.size(w, h);
    std::string error;
    if (!m_device.create(m_window.handle(), uint32_t(w), uint32_t(h), {m_options.debug, m_options.adapter}, error)) fatal(error);
    m_jobs.start(std::max(2, int(std::thread::hardware_concurrency()) - 1));
    m_pipelines.init(m_device);
    m_ui.init(m_device, m_pipelines);
    m_pipelines.build(m_jobs, {}); // only what the loading picture needs
    loading(0, tr("Χάρτης της Αττικής", "Map of Attica"));

    m_assets.init(m_device, m_jobs);
    m_ui.pictures(m_assets);
    std::string mapPath = m_options.map.empty() ? files::data("map/greece.map") : m_options.map;
    if (!m_map.open(mapPath, error))
        fatal("Ο χάρτης δεν άνοιξε. Αποσυμπίεσε ξανά όλο τον φάκελο του παιχνιδιού.\nThe map could not be opened. Unpack the whole folder of the game again.\n\n" + error);
    std::erase_if(startPlaces(), [&](const StartPlace& p) { return !m_map.covers(p.x, p.z); });
    if (startPlaces().empty()) fatal("data/map/greece.map has no place to start from. Unpack the whole folder of the game again.");
    if (!test || !m_options.sound.empty()) { // a missing sound is no reason to stop the game, but the player is told
        if (!m_audio.start(files::data("sounds/"), !m_options.sound.empty(), error)) log::error("sound: %s", error.c_str());
    }
    m_world.init(m_device, m_pipelines, m_assets, m_jobs, m_map);
    m_renderer.init(m_device, m_pipelines, m_assets, m_jobs);
    if (!test) {
        if (!known) { // a careful first choice; the player can change it at any time
            m_settings.screen.preset = m_device.videoMemory() > 7000000000ull ? 2 : (m_device.videoMemory() > 3500000000ull ? 1 : 0);
            m_settings.graphics = graphicsPreset(m_settings.screen.preset);
        }
        m_renderer.setSettings(m_settings.graphics);
        m_world.setViewDistance(m_settings.graphics.viewDistance);
        m_world.setPlantDetail(m_settings.graphics.vegetation);
        m_device.setHdr(m_settings.screen.hdr);
    }
    for (int i = 0; i < CarCatalogue::kDetails; i++) m_detailed[i].init(m_device, m_pipelines, m_assets, m_world.geometry(), CarCatalogue::kDetailed[i]);
    m_dials.initDials(m_device, m_pipelines, m_assets, m_world.geometry());
    for (CarRenderer& c : m_detailed) c.reduce();
    m_particles.init(m_device, m_pipelines);
    m_people.load();
    loadVoices();
    crowdCommands();
    m_foot.init(m_people);
    m_peoplePicture.init(m_device, m_pipelines, m_assets, m_world.geometry(), m_people);
    m_vehicle.init(m_world);
    m_traffic.init(m_jobs, m_world);
    m_occupants.init(m_people, m_world.carModels());
    m_walkers.init(m_people);
    m_world.setMoving(&m_moving);
    m_rivals.init(m_world, m_catalogue);
    m_mapView.init(m_device, m_jobs, m_map);
    m_worldMap.init(m_device, m_jobs, m_map);
    m_navigation.init(m_jobs, m_map);
    m_missions.init(m_jobs, m_map);
    m_finds.init(m_jobs, m_map);
    m_police.init(m_world);
    m_screens.init(m_device);
    m_screens.setQuality(m_device.height());
    carNow().setScreens(m_screens.dial(), m_screens.middle());
    m_assets.load([&](float p) { loading(0.05f + 0.35f * p, tr("Επιφάνειες και υλικά", "Surfaces and materials"), true); });
    log::info("textures loaded, %.0f MB", double(m_assets.textureBytes()) / 1e6);
    m_pipelines.build(m_jobs, [&](float p) { loading(0.40f + 0.25f * p, tr("Υπολογισμοί γραφικών", "Graphics programs")); });
    log::info("shaders ready");
    registerCommands();
    m_script.load(m_options.script);

    m_weather.setDay(m_progress.day);
    m_weather.set(test ? Weather::FewClouds : Weather(m_progress.weather), true);
    carNow().setPaint(m_progress.paint, m_progress.leather);
    for (CarRenderer& c : m_detailed) c.setLoose(m_wreck.parts());
    if (!test) {
        OwnedCar& first = m_garage.active(); // the M4 of a player who did not choose yet
        first.paint = m_progress.paint, first.leather = m_progress.leather, first.fuel = m_progress.fuel;
        if (m_progress.saved) first.kilometres = first.bought = m_progress.odometer;
        if (m_progress.mode && !m_save.loadGarage(m_progress.mode, m_garage, m_log, m_finds, m_story)) m_progress.mode = 0;
        showCar(activeLook());
    }
    m_view.view = CameraView(m_settings.view.camera);
    if (!test) enterGame();
}

void Game::enterGame() { // what a player sees after the start
    const StartPlace& first = startPlaces()[0];
    if (m_progress.saved && m_map.covers(m_progress.x, m_progress.z)) {
        loadWorldAround({m_progress.x, 0, m_progress.z}, 0.65f, 1, true);
        if (!placeOnRoad(m_progress.x, m_progress.z, m_progress.heading, true)) go(first.x, first.z, first.heading, true);
    } else {
        loadWorldAround({first.x, 0, first.z}, 0.65f, 1, true);
        placeOnRoad(first.x, first.z, radians(first.heading), true);
    }
    m_device.waitIdle();
    enter(State::Menu);
}

void Game::stop() {
    if (m_state != State::Test) save();
    writeSound();
    m_audio.stop();
    m_device.waitIdle();
    m_jobs.stop();
    m_controls.destroy();
    m_online.leave();
    clearRemotes();
    m_rivals.clear();
    m_traffic.destroy();
    m_vehicle.destroy();
    m_screens.destroy();
    m_mapView.destroy();
    m_worldMap.destroy();
    m_ui.destroy();
    for (CarRenderer& c : m_detailed) c.destroy();
    m_dials.destroy();
    m_particles.destroy();
    m_world.destroy();
    m_renderer.destroy();
    m_assets.destroy();
    m_pipelines.destroy();
    m_device.destroy();
    m_map.close();
    m_window.close();
    SDL_Quit();
}

void Game::run() {
    start();
    m_lastTick = SDL_GetTicksNS();
    while (!m_quit) frame();
    stop();
}

void Game::handleWindow(const SDL_Event& e) {
    if (e.type == SDL_EVENT_QUIT) m_quit = true;
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && e.window.data1 > 0 && e.window.data2 > 0) {
        m_device.waitIdle();
        m_device.resize(uint32_t(e.window.data1), uint32_t(e.window.data2));
    }
}

void Game::loading(float progress, const std::string& what, bool frameIsOpen) {
    if (!frameIsOpen) m_device.begin();
    if (m_options.script.empty() || m_options.play) m_ui.loading(m_device.backBuffer(), float(m_device.width()), float(m_device.height()), progress, what);
    m_device.end(false);
    if (!m_options.loadingShot.empty() && progress > 0.5f) {
        savePicture(m_options.loadingShot);
        m_options.loadingShot.clear();
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) handleWindow(e); // Windows must see that the program is alive
}

void Game::loadWorldAround(DVec3 place, float from, float to, bool showLoading) {
    uint64_t begin = SDL_GetTicksNS();
    for (int i = 0; i < 100000 && !m_quit; i++) {
        m_device.begin();
        m_world.beginFrame();
        m_world.update(place, {}, 64ull << 20);
        if (showLoading) loading(lerp(from, to, m_world.loaded()), tr("Δρόμοι και τοπίο", "Roads and landscape"), true);
        else m_device.end(false);
        if (i > 1 && m_world.loaded() >= 1.0f) break;
        SDL_PumpEvents();
        SDL_Delay(2);
    }
    log::info("map around %.0f %.0f loaded in %.2f s, %d squares", place.x, place.z, double(SDL_GetTicksNS() - begin) / 1e9, m_world.statistics().squares);
    m_cut = true;
}

void Game::go(double x, double z, float heading, bool showLoading) { // heading in degrees, 0 north
    loadWorldAround({x, 0, z}, 0, 1, showLoading);
    placeOnRoad(x, z, radians(heading), true);
    m_rivals.clear();
    m_traffic.clear();
    m_ui.black(1);
    m_lastTick = SDL_GetTicksNS();
}

void Game::save() {
    if (m_vehicle.ready()) {
        DVec3 p = m_vehicle.physics().position();
        Vec3 f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
        m_progress.saved = true;
        m_progress.x = p.x;
        m_progress.z = p.z;
        m_progress.heading = std::atan2(f.x, -f.z);
        if (m_trial.on) m_progress.x = m_home.x, m_progress.z = m_home.z, m_progress.heading = m_homeHeading; // the own car waits there
    }
    if (m_online.on()) { // the clock of the room is not saved
        Progress own = m_progress;
        own.hour = m_ownClock.hour, own.timeSpeed = m_ownClock.timeSpeed, own.day = m_ownClock.day, own.weather = m_ownClock.weather;
        m_save.saveProgress(own);
    } else {
        m_save.saveProgress(m_progress);
    }
    if (!m_tale.lent) m_save.saveGarage(m_garage, m_log, m_finds, m_story); // a lent car is not written down
    m_save.saveSettings(m_settings, m_controls);
    m_saveTime = 0;
}

void Game::enter(State s) {
    if (s == State::Menu && m_vehicle.ready()) m_vehicle.physics().engine().reset(false); // the car stands still, only the surroundings are heard
    if (s == State::Driving && m_state == State::Menu) m_vehicle.startEngine();
    m_controls.stopTyping(InputManager::Typed::Cancelled); // a name that was being written: the keys drive again
    m_state = s;
    m_running = s == State::Driving;
    m_cameraOnCar = s == State::Driving || s == State::Paused || s == State::Shop || s == State::Scene;
    if (s != State::Shop) m_shopKind = 0;
    m_cut = true;
    if (s == State::Menu) {
        m_ui.open(m_progress.mode ? UIManager::Page::Main : UIManager::Page::Mode);
        m_ui.black(1);
    } else if (s == State::Paused) {
        m_ui.open(UIManager::Page::Pause);
    } else if (s == State::Scene) {
        m_view.cut();
    } else if (s == State::Shop) {
        m_audio.cue(Cue::Accept); // the caller opens the page
    } else {
        m_ui.close();
        m_view.cut();
    }
}

void Game::actions() {
    auto on = [&](Action a) { return m_controls.pressed(a); };
    DrivingSettings& d = m_settings.driving;
    static const char* const programmes[3] = {"COMFORT", "SPORT", "SPORT PLUS"};
    if (m_foot.outside() || m_footMenu) return; // the driver is not at the steering wheel
    if (on(Action::ShiftUp)) m_vehicle.shiftUp();
    if (on(Action::ShiftDown)) m_vehicle.shiftDown();
    if (on(Action::Camera)) {
        m_view.next();
        m_settings.view.camera = int(m_view.view);
    }
    if (on(Action::Lights)) {
        m_vehicle.setLights((m_vehicle.lights() + 1) % 4);
        static const char* const names[2][4] = {{"Φώτα: αυτόματα", "Φώτα: κλειστά", "Φώτα: θέσης", "Φώτα: μεσαία"}, {"Lights: automatic", "Lights: off", "Lights: parking", "Lights: low beam"}};
        m_ui.message(names[Language::now][m_vehicle.lights()], 2);
    }
    if (on(Action::HighBeam)) m_vehicle.toggleHighBeam();
    if (on(Action::IndicatorLeft)) m_vehicle.indicator(-1);
    if (on(Action::IndicatorRight)) m_vehicle.indicator(1);
    if (on(Action::Hazard)) m_vehicle.indicator(2);
    if (on(Action::Engine)) m_vehicle.toggleEngine();
    if (on(Action::GearMode)) {
        d.automatic = !d.automatic;
        m_ui.message(d.automatic ? tr("Αυτόματο κιβώτιο", "Automatic gearbox") : tr("Χειροκίνητο κιβώτιο", "Manual gearbox"), 2);
    }
    if (on(Action::Programme)) {
        d.programme = (d.programme + 1) % 3;
        m_ui.message(programmes[d.programme], 2);
    }
    if (on(Action::Stability)) {
        d.stability = Stability((int(d.stability) + 2) % 3);
        m_ui.message(d.stability == Stability::Full ? tr("DSC ανοιχτό", "DSC on") : (d.stability == Stability::Dynamic ? "M Dynamic Mode" : tr("DSC κλειστό", "DSC off")), 2);
    }
    if (on(Action::Park)) m_vehicle.select(Selector::Park);
    if (on(Action::Reverse)) m_vehicle.select(Selector::Reverse);
    if (on(Action::Neutral)) m_vehicle.select(Selector::Neutral);
    if (on(Action::Drive)) m_vehicle.select(Selector::Drive);
    if (on(Action::Display)) m_screens.next();
    if (on(Action::Music)) nextSong();
    if (on(Action::Analysis)) m_settings.view.analysis = !m_settings.view.analysis;
    if (on(Action::Reset)) backToRoad();
}

void Game::backToRoad() {
    DVec3 p = m_vehicle.physics().position();
    Vec3 f = rotate(m_vehicle.physics().rotation(), {0, 0, -1});
    if (placeOnRoad(p.x, p.z, std::atan2(f.x, -f.z), true)) {
        m_ui.black(1);
        m_cut = true;
    } else {
        m_ui.message(tr("Δεν υπάρχει δρόμος κοντά", "There is no road near"));
    }
}

void Game::menuEvents() { // after the frame, because some of them draw their own pictures
    std::vector<UIManager::Event> list;
    list.swap(m_ui.events);
    for (UIManager::Event e : list) {
        using Event = UIManager::Event;
        switch (e) {
            case Event::Drive:
            case Event::Resume:
                enter(State::Driving);
                if (m_firstDrive) m_ui.help(12);
                m_firstDrive = false;
                break;
            case Event::Place: {
                const StartPlace& p = startPlaces()[size_t(m_ui.place)];
                endTrial(false);
                m_missions.cancel(m_navigation);
                m_navigation.stop();
                go(p.x, p.z, p.heading, true);
                enter(State::Driving);
                if (m_firstDrive) m_ui.help(12);
                m_firstDrive = false;
                break;
            }
            case Event::MainMenu:
                endTrial(false);
                save();
                enter(State::Menu);
                break;
            case Event::Reset:
                backToRoad();
                enter(State::Driving);
                break;
            case Event::Quit: m_quit = m_monkey <= 0; break;
            case Event::Screen:
                m_window.setFullscreen(m_settings.screen.fullscreen);
                m_device.setHdr(m_settings.screen.hdr);
                break;
            case Event::Graphics:
                m_device.waitIdle();
                m_renderer.setSettings(m_settings.graphics);
                m_world.setViewDistance(m_settings.graphics.viewDistance);
                m_world.setPlantDetail(m_settings.graphics.vegetation);
                m_cut = true;
                break;
            case Event::Career: beginMode(1, false); break;
            case Event::Free: beginMode(2, false); break;
            case Event::NewCareer: beginMode(1, true); break;
            case Event::Traded:
                save();
                if (m_state == State::Shop && m_shopKind == 2) order(2);
                break;
            case Event::Saved: save(); break;
            case Event::Bought: bought(); break;
            case Event::TryOut: startTrial(m_ui.tryId, m_ui.tryPaint); break;
            case Event::TryEnd: endTrial(true); break;
            case Event::RepairHere: order(1); break;
            case Event::TyresHere: order(1); break; // the car goes on the lift as well
            case Event::ToDealer:
            case Event::ToWorkshop:
                if (const gr::Venue* v = m_world.places().nearest(e == Event::ToDealer ? VenueKind::Dealer : VenueKind::Workshop, m_vehicle.pose().position)) {
                    const VenueSpot p = m_world.places().spot(*v, "delivery");
                    m_navigation.go(p.place.x, p.place.z, e == Event::ToDealer ? tr("Αντιπροσωπεία", "Car dealer") : tr("Συνεργείο", "Workshop"));
                    enter(State::Driving);
                    m_firstDrive = false;
                }
                break;
            case Event::ToFuel: {
                DVec3 at;
                if (m_world.places().nearestFuel(m_vehicle.pose().position, at)) {
                    m_navigation.go(at.x, at.z, tr("Βενζινάδικο", "Petrol station"));
                    enter(State::Driving);
                    m_firstDrive = false;
                }
                break;
            }
            case Event::Look: m_missions.look(m_vehicle.pose().position, m_garage.worth()); break;
            case Event::Job:
                if (m_trial.on) {
                    m_ui.message(tr("Πρώτα δώσε πίσω το αυτοκίνητο του test drive", "First give back the car of the test drive"), 4);
                    break;
                }
                if (const auto& all = m_missions.offers(); size_t(m_ui.place) < all.size() && all[size_t(m_ui.place)].stake) m_garage.pay(all[size_t(m_ui.place)].stake, tr("Στοίχημα", "Bet"));
                m_missions.accept(size_t(m_ui.place), m_navigation);
                enter(State::Driving);
                m_firstDrive = false;
                break;
            case Event::Legend:
                if (m_trial.on) {
                    m_ui.message(tr("Πρώτα δώσε πίσω το αυτοκίνητο του test drive", "First give back the car of the test drive"), 4);
                    break;
                }
                m_missions.challenge(m_ui.place, m_vehicle.pose().position, m_log.beaten(m_ui.place) ? 0.25f : 1.0f);
                enter(State::Driving);
                m_ui.message(tr("Ψάχνω δρόμο για την κόντρα…", "Looking for a road for the race…"), 3);
                m_firstDrive = false;
                break;
            case Event::NewStory:
                beginMode(1, false);
                if (!m_story.told()) startStory(m_story.next());
                break;
            case Event::StoryPlay: startStory(m_ui.place); break;
            case Event::StoryAgain: startStory(m_tale.mission, false); break;
            case Event::StoryLeave:
                leaveStory();
                enter(State::Driving);
                break;
            case Event::CancelJob: m_missions.cancel(m_navigation); break;
            case Event::Navigate:
                m_navigation.go(m_ui.target.x, m_ui.target.z, m_ui.targetName);
                enter(State::Driving);
                m_firstDrive = false;
                break;
            case Event::StopNavigation: m_navigation.stop(); break;
            case Event::Weather: m_weather.set(Weather(m_progress.weather), true); break;
            case Event::Moved: m_audio.cue(Cue::Move); break;
            case Event::Accepted: m_audio.cue(Cue::Accept); break;
            case Event::Back:
                m_audio.cue(Cue::Back);
                m_save.saveSettings(m_settings, m_controls);
                break;
        }
    }
}

int Game::hidden(float side) const {
    const CarPose& p = m_vehicle.pose();
    const Vec3 f = rotate(p.rotation, {0, 0, -1}), flat = normalize(Vec3{f.x, 0, f.z}), right{-flat.z, 0, flat.x};
    const float half = 2.0f + seat().longer * 0.5f;
    int count = 0;
    for (float turn : {-0.3f, 0.0f, 0.3f}) {
        const Vec3 way = flat * std::cos(side + turn) + right * std::sin(side + turn);
        DVec3 eye = p.position + way * (7.4f + seat().longer * 1.2f) + Vec3{0, 1.05f, 0};
        eye.y = std::max(eye.y, m_world.surface(eye.x, eye.z).height + 0.55);
        for (float along : {-0.9f, -0.3f, 0.3f, 0.9f}) // from the car to the camera
            for (float height : {0.45f, 1.1f}) {
                DVec3 from = p.position + flat * (half * along) + Vec3{0, height, 0};
                Vec3 d = eye - from;
                if (m_vehicle.world().ray(from, d).hit) count++;
            }
        // and nothing just in front of the lens
        const Vec3 aside = normalize(cross(p.position - eye, Vec3{0, 1, 0}));
        for (float s : {-0.9f, 0.9f})
            if (m_vehicle.world().ray(eye, normalize(Vec3(p.position - eye) + aside * (s * 2.5f)) * 5.0f).hit) count++;
    }
    return count;
}

void Game::menuCamera(float dt) { // slowly around the car; into the car while the leather is chosen
    if (!m_vehicle.ready()) return;
    const CarPose& p = m_vehicle.pose();
    bool inside = m_ui.lookInside();
    if (inside != (m_menuInside > 0.5f)) {
        m_menuInside = inside ? 1.0f : 0.0f;
        m_cut = true;
    }
    Camera& c = m_input.camera;
    c.up = {0, 1, 0};
    if (inside) {
        Vec3 eye{0.02f, 1.13f, -0.36f}, look = normalize(Vec3{0.16f, -0.36f, 1.0f});
        c.position = p.position + rotate(p.rotation, eye);
        c.forward = rotate(p.rotation, look);
        c.fovY = radians(70);
        c.zNear = 0.04f;
        return;
    }
    m_menuAngle += dt * 0.055f;
    // In the workshop the camera stays between the walls, on the side without the lift, and sees more of the room instead
    const Vec3 ahead = rotate(p.rotation, {0, 0, -1}), aheadFlat = normalize(Vec3{ahead.x, 0, ahead.z}), toRight{-aheadFlat.z, 0, aheadFlat.x};
    const bool shop = m_state == State::Shop && m_shopKind == 2 && m_venue;
    const float sine = shop ? std::sin(m_venue->yaw) : 0, cosine = shop ? std::cos(m_venue->yaw) : 1;
    auto own = [&](Vec3 v) { return Vec3{v.x * cosine - v.z * sine, 0, v.x * sine + v.z * cosine}; }; // direction in the building
    const Vec3 stands = shop ? own(p.position - DVec3{m_venue->x, p.position.y, m_venue->z}) : Vec3{99, 0, 99};
    const bool hall = std::fabs(stands.x) < 7 && std::fabs(stands.z) < 5;
    if (hall) m_menuSide = own(toRight).x > 0 ? 0.66f : -0.66f;
    if (m_menuLook -= dt; !hall && m_ui.side() == UIManager::Side::Free && (m_cut || m_menuLook <= 0)) { // a free view of the car: trees, posts and parked cars may stand around it
        m_menuLook = 1.5f;
        if (int now = hidden(m_menuSide); now > 0) {
            float best = m_menuSide;
            int least = now;
            for (float side : {0.75f, -0.75f, 0.35f, -0.35f, 1.2f, -1.2f, 2.4f, -2.4f, 2.8f, -2.8f, 1.7f, -1.7f})
                if (int n = hidden(side); n < least) least = n, best = side;
            if (least * 3 < now * 2) m_menuSide = best, m_cut = true;
        }
    }
    // The part that is being chosen comes in front of the camera
    struct View {
        float angle, distance, eye, target, width;
    };
    static const View views[] = {{0, 7.4f, 1.05f, 0.62f, -1.75f}, {0.42f, 6.0f, 0.75f, 0.45f, -1.35f}, {1.45f, 6.6f, 0.95f, 0.58f, -1.45f}, {1.02f, 4.5f, 0.62f, 0.42f, -1.75f}, {2.62f, 6.2f, 1.35f, 0.72f, -1.40f}, {0, 7.4f, 1.05f, 0.62f, -1.75f}};
    static const View centre{0, 8.6f, 1.15f, 0.70f, 0}; // between the tabs and the tiles of the main page
    static const View above[] = {{0, 7.2f, 1.20f, 0.66f, 0}, {0.42f, 6.2f, 0.95f, 0.50f, 0}, {1.40f, 6.6f, 1.05f, 0.58f, 0}, {1.02f, 4.9f, 0.72f, 0.42f, 0}, {2.62f, 6.4f, 1.40f, 0.62f, 0}, {0, 7.2f, 1.2f, 0.66f, 0}}; // the workshop: above the cards
    const bool main = m_ui.page() == UIManager::Page::Main, cards = m_ui.page() == UIManager::Page::Tune;
    const View& view = main ? centre : (cards ? above : views)[int(m_ui.side())];
    const bool part = view.angle > 0;
    m_menuPart = damp(m_menuPart, part ? 1.0f : 0.0f, m_cut ? 0.001f : 0.18f, dt);
    if (part || m_cut) m_menuTurn = m_cut || m_menuPart < 0.05f ? (part ? view.angle : std::fabs(m_menuSide)) : damp(m_menuTurn, view.angle, 0.22f, dt);
    auto smooth = [&](float& v, float to) { v = damp(v, to, m_cut ? 0.001f : 0.20f, dt); };
    smooth(m_menuDistance, view.distance), smooth(m_menuEye, view.eye), smooth(m_menuTarget, view.target), smooth(m_menuWidth, view.width);
    const float free = m_menuSide + 0.3f * std::sin(m_menuAngle), sign = m_menuSide < 0 ? -1.0f : 1.0f;
    float swing = lerp(free, sign * m_menuTurn + 0.08f * std::sin(m_menuAngle), m_menuPart), tall = std::max(seat().higher - 0.6f, 0.0f), distance = m_menuDistance + seat().longer * 1.2f + tall * 3.0f; // a lorry needs more room
    Vec3 f = rotate(p.rotation, {0, 0, -1}), flat = normalize(Vec3{f.x, 0, f.z}), right{-flat.z, 0, flat.x};
    float nearer = 1;
    if (hall) {
        const Vec3 way = own(flat * std::cos(swing) + right * std::sin(swing));
        float most = distance;
        if (std::fabs(way.x) > 1e-3f) most = std::min(most, ((way.x > 0 ? 7.7f : -7.7f) - stands.x) / way.x);
        if (std::fabs(way.z) > 1e-3f) most = std::min(most, ((way.z > 0 ? 5.9f : -5.3f) - stands.z) / way.z);
        most = std::max(most, 3.6f);
        nearer = clamp(distance / most, 1.0f, 2.4f), distance = most;
    }
    DVec3 eye = p.position + (flat * std::cos(swing) + right * std::sin(swing)) * distance + Vec3{0, m_menuEye + tall * 0.8f, 0};
    eye.y = std::max(eye.y, m_world.surface(eye.x, eye.z).height + 0.55);
    Vec3 d = (p.position + Vec3{0, m_menuTarget + seat().higher * 0.5f, 0}) - eye, side = normalize(cross(d, Vec3{0, 1, 0}));
    d += side * m_menuWidth; // the car stands to the right of the menu
    c.position = eye;
    c.forward = normalize(d);
    m_menuLift = damp(m_menuLift, main ? 0.45f : (m_ui.look.id.empty() ? 0.0f : 1.0f), m_cut ? 0.001f : 0.12f, dt); // with a table below the car
    m_menuCards = damp(m_menuCards, cards ? 1.0f : 0.0f, m_cut ? 0.001f : 0.14f, dt);
    c.forward = normalize(c.forward + Vec3{0, -lerp(0.105f * m_menuLift, 0.135f * std::pow(nearer, 0.8f), m_menuCards), 0});
    c.fovY = 2 * std::atan(std::tan(radians(33 + 3 * m_menuLift + 3 * m_menuCards) * 0.5f) * std::pow(nearer, 0.8f));
    c.zNear = 0.1f;
}

void Game::photo() {
    std::string folder;
    if (const char* p = SDL_GetUserFolder(SDL_FOLDER_PICTURES)) folder = p;
    if (folder.empty()) folder = files::saveFolder();
    folder += "GreeceCarSimulator/";
    if (!files::makeFolder(folder)) {
        folder = files::saveFolder() + "photos/";
        files::makeFolder(folder);
    }
    SDL_Time now = 0;
    SDL_DateTime t{};
    SDL_GetCurrentTime(&now);
    SDL_TimeToDateTime(now, &t, true);
    std::string path = folder + format("%04d-%02d-%02d %02d.%02d.%02d.png", t.year, t.month, t.day, t.hour, t.minute, t.second);
    if (m_vehicle.ready() && (m_state == State::Driving || m_policeTest))
        if (const int k = m_finds.photo(m_input.camera.position, m_input.camera.forward, m_log, m_garage); k >= 0) {
            UIManager::Toast t;
            t.head = tr("ΦΩΤΟΓΡΑΦΙΑ", "PHOTO"), t.title = tr(sights()[size_t(k)].greek, sights()[size_t(k)].english), t.text = tr("Μπήκε στο άλμπουμ σου", "It is in your album now");
            t.money = m_garage.career() ? 150 : 0, t.xp = 150, t.colour = 0xFFC93C;
            m_ui.toast(t);
            m_audio.cue(Cue::Level);
        }
    m_ui.message(savePicture(path) ? tr("Φωτογραφία: ", "Photo: ") + path : tr("Η φωτογραφία δεν αποθηκεύτηκε", "The photo could not be saved"), 4);
}

void Game::updateFreeCamera(float dt) {
    const bool* k = SDL_GetKeyboardState(nullptr);
    float speed = k[SDL_SCANCODE_LSHIFT] ? 120.0f : 14.0f;
    m_yaw += (float(k[SDL_SCANCODE_RIGHT]) - float(k[SDL_SCANCODE_LEFT])) * dt * 1.2f;
    m_pitch = clamp(m_pitch + (float(k[SDL_SCANCODE_UP]) - float(k[SDL_SCANCODE_DOWN])) * dt, -1.5f, 1.5f);
    Vec3 f{std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), -std::cos(m_yaw) * std::cos(m_pitch)}, r{std::cos(m_yaw), 0, std::sin(m_yaw)};
    Vec3 move = f * (float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S])) + r * (float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]));
    m_input.camera.position = m_input.camera.position + move * (speed * dt);
    m_input.camera.forward = f;
    m_input.camera.up = {0, 1, 0};
}

void Game::rigCamera(float dt) {
    Rig& r = m_rig;
    const CarPose& car = m_vehicle.pose();
    const Vec3 f = rotate(car.rotation, {0, 0, -1});
    float yaw = std::atan2(f.x, -f.z);
    if (r.frame == 0) {
        m_cut = true;
        r.yaw = yaw;
    } else { // calmer than the car itself
        const float d = std::remainder(yaw - r.yaw, 6.2831853f);
        r.yaw += d * (1 - std::exp(-dt / 0.16f));
    }
    const auto world = [&](DVec3 p) {
        const double c = std::cos(r.yaw), s = std::sin(r.yaw);
        return DVec3{car.position.x + c * p.x - s * p.z, car.position.y + p.y, car.position.z + s * p.x + c * p.z};
    };
    if (r.frame == 0 && r.mode == 1)
        for (DVec3& p : r.from) p = world(p);
    if (r.frame == 0 && r.mode == 2)
    { // all heights above the ground at the first place
        const double h = m_world.surface(r.from[0].x, r.from[0].z).height;
        for (int k = 0; k < 2; k++) r.from[k].y += h, r.to[k].y += h;
    }
    float t = r.frames > 1 ? saturate(float(r.frame) / float(r.frames - 1)) : 0;
    t = lerp(t, t * t * (3 - 2 * t), 0.4f);
    const auto between = [&](const DVec3* p) { return DVec3{p[0].x + (p[1].x - p[0].x) * t, p[0].y + (p[1].y - p[0].y) * t, p[0].z + (p[1].z - p[0].z) * t}; };
    DVec3 place = between(r.from), target = between(r.to);
    if (r.mode == 0) place = world(place);
    if (r.mode < 2) target = world(target);
    if (r.mode < 2) place.y = std::max(place.y, m_world.surface(place.x, place.z).height + 0.12);
    const float s = float(r.frame) * dt, k = r.shake; // a hand, a running engine
    const Vec3 shake{k * (0.6f * std::sin(s * 7.3f) + 0.3f * std::sin(s * 17.9f + 1)), k * (0.6f * std::sin(s * 9.1f + 2) + 0.4f * std::sin(s * 23.3f)), 0};
    Camera& c = m_input.camera;
    c.position = place;
    Vec3 d = normalize(target - place);
    const Vec3 side = normalize(cross(d, Vec3{0, 1, 0}));
    d = normalize(d + side * (shake.x * 0.02f) + Vec3{0, shake.y * 0.02f, 0});
    c.forward = d;
    c.up = normalize(Vec3{0, 1, 0} + side * (k * 0.012f * std::sin(s * 5.1f)));
    c.fovY = radians(lerp(r.fov[0], r.fov[1], t));
    r.frame++;
}

void Game::drive(float dt) {
    if (!m_vehicle.ready()) return;
    if (m_running) {
        uint64_t t = SDL_GetTicksNS();
        DriverInput d = m_testDriver.active() ? m_testDriver.drive(m_vehicle, dt) : m_controls.driver();
        if (m_foot.outside() || m_footMenu) d = DriverInput(), d.handBrake = 1; // nobody at the pedals
        if ((m_wantOut > 0 || (m_footMenu && !m_foot.outside())) && std::fabs(m_vehicle.physics().speed()) > 0.5f) { // stops by itself; at rest the pedal would go to R
            d = DriverInput();
            const bool forward = m_vehicle.physics().speed() > 0;
            d.brake = forward ? 0.75f : 0, d.handBrake = std::fabs(m_vehicle.physics().speed()) < 3 || !forward ? 1.0f : 0.0f;
        } else if (m_wantOut > 0) d = DriverInput(), d.handBrake = 1;
        if (raceHold()) { // before the start: the hand brake holds, D is in; the pedal would go to R
            d = DriverInput();
            d.handBrake = 1;
            if (m_vehicle.physics().gearbox().selector() != Selector::Drive) m_vehicle.select(Selector::Drive);
        }
        m_vehicle.setDarkness(std::max(m_sky.night, m_weather.view().rain > 0.3f || m_weather.view().fog > 0.5f ? 0.3f : 0.0f));
        { // the air around the car: wind (between houses less of it), temperature of air and asphalt, the slipstream of the car ahead
            const WeatherView& w = m_weather.view();
            Air& air = m_vehicle.physics().air;
            const float gust = 1 + 0.45f * w.gust + 0.22f * std::sin(float(std::fmod(m_time * 0.9, 1e4))) * std::sin(float(std::fmod(m_time * 0.37, 1e4)) + 1.3f);
            const float strength = w.wind * 0.62f * std::max(gust, 0.0f) * (1 - 0.65f * saturate(m_around.town));
            air.wind = {w.windX * strength, 0, w.windZ * strength};
            air.temperature = m_weather.temperature(m_progress.hour, m_progress.day);
            air.road = air.temperature + 24 * saturate(m_sky.sunDir.y) * (1 - 0.75f * saturate(w.cloudCover)) * (1 - w.wetness);
            const CarPose& own = m_vehicle.pose();
            const Vec3 ahead = rotate(own.rotation, {0, 0, -1}), right = rotate(own.rotation, {1, 0, 0});
            float shelter = 0;
            for (const MovingCar& q : m_moving) {
                const Vec3 way = q.position - own.position;
                const float gap = dot(way, ahead) - 4.6f, off = std::fabs(dot(way, right));
                if (gap > -1 && gap < 60 && off < 3 && std::fabs(way.y) < 3) shelter = std::max(shelter, 0.42f * std::exp(-std::max(gap, 0.0f) / 17) * (1 - smoothstep(0.7f, 2.2f, off)));
            }
            air.shelter = damp(air.shelter, shelter, 0.25f, dt);
        }
        m_vehicle.update(d, m_settings.driving, dt);
        m_effects.update(m_vehicle, m_weather.view(), m_weather.temperature(m_progress.hour, m_progress.day), exhausts(), pops(), m_particles, dt);
        m_effects.broken(m_vehicle, m_shown.damage.state(), body().front, other() ? body().height * 0.62f : 0.84f, m_particles, dt);
        m_wreck.update(m_vehicle.world(), dt);
        const VehiclePhysics& p = m_vehicle.physics();
        float slide = 0;
        for (int i = 0; i < 4; i++) slide = std::max(slide, p.wheel(i).slide * smoothstep(500, 3000, p.wheel(i).load));
        m_controls.feedback(p.steeringTorque(), p.absWorks() ? 0.55f : 0.0f, saturate(slide * 0.06f) + saturate(m_vehicle.speedOfHit() * 0.12f), dt);
        m_physicsTime = damp(m_physicsTime, float(double(SDL_GetTicksNS() - t) / 1e6), 0.3f, dt);
    }
    if (!m_running && m_state != State::Paused) m_vehicle.rest(dt);
    if (m_state == State::Shop) return;
    if (m_cameraOnCar && m_foot.outside() && m_state != State::Paused) {
        m_foot.camera(m_input.camera, m_vehicle, m_world, m_cut, dt);
    } else if (m_cameraOnCar && m_state != State::Paused) {
        m_view.insideFov = m_settings.view.fov;
        m_view.headMovement = m_settings.view.headMovement;
        Vec2 drag{};
        if (m_controls.mouse.right) drag = {m_controls.mouse.dx * 0.0035f * m_controls.settings.mouseSpeed, m_controls.mouse.dy * 0.0030f * m_controls.settings.mouseSpeed};
        if (m_view.update(m_input.camera, m_vehicle, seat(), m_world, m_controls.look(), drag, m_controls.held(Action::LookBack), dt)) m_cut = true;
    }
}

void Game::sound(float dt) {
    if (!m_audio.running()) {
        m_vehicle.heard.clear();
        return;
    }
    m_audio.steps(m_vehicle.heard);
    const Collision hit = m_struck;
    float thunder = 0;
    if (m_weather.takeThunder(thunder)) m_audio.thunder(thunder);
    if (!m_vehicle.ready()) return;

    AudioScene s;
    const CarPose& p = m_vehicle.pose();
    const Camera& c = m_input.camera;
    Vec3 car = p.position - c.position;
    auto place = [&](Vec3 v) { return car + rotate(p.rotation, v); };
    if (hit.speed > 0.8f || hit.slide > 0.5f) m_audio.hit(hit.speed, hit.slide, dot(rotate(p.rotation, {0, 0, 1}), hit.place) > 0);
    s.drives = m_running;
    s.preview = m_ui.page() == UIManager::Page::Sound;
    s.inside = m_cameraOnCar ? inCabin() : std::fabs(dot(car, rotate(p.rotation, {1, 0, 0}))) < 0.8f && std::fabs(dot(car, rotate(p.rotation, {0, 0, 1}))) < 1.6f && car.y < 0 && car.y > -1.3f;
    s.quiet = m_state == State::Paused ? 0.4f : 1.0f;
    s.forward = c.forward;
    s.up = c.up;
    s.front = place({0, 0.6f, -1.5f});
    s.rear = place({0, 0.35f, 2.35f});
    for (int i = 0; i < 4; i++) s.wheel[i] = place(p.wheel[i].centre);
    s.programme = m_settings.driving.programme;
    s.exhaust = m_shown.tuning[Tune::Exhaust];
    s.voice = m_voice;
    s.bangs = m_effects.bangs(), s.bang = m_effects.bang();
    s.horn = m_running && m_controls.held(Action::Horn);
    s.hornKind = m_shown.tuning[Tune::Horn] ? m_shown.tuning[Tune::Horn] : (speakersOf(m_shown.tuning).horns || m_shown.id == CarCatalogue::kScania ? 1 : 0); // the trumpets on the roof
    s.steps = m_foot.steps;
    s.running = m_foot.speed() > 2.4f;
    s.hall = m_world.places().inside(m_foot.feet()) != nullptr;
    if (!s.hall && m_foot.outside() && m_vehicle.ready()) {
        const Ground g = m_vehicle.ground().at(0, m_foot.feet().x, m_foot.feet().z, m_foot.feet().y + 0.6).ground;
        s.softGround = g == Ground::Dirt || g == Ground::Grass || g == Ground::Soil || g == Ground::Sand;
    }
    const CarOpen& open = m_foot.open();
    const float lids[6] = {open.door[0], open.door[1], open.hood, open.trunk, open.rear[0], open.rear[1]};
    for (int i = 0; i < 6; i++) { // doors, hood, boot
        if (lids[i] > 0 && m_lids[i] <= 0) m_opened++;
        if (lids[i] <= 0.02f && m_lids[i] > 0.02f) m_shut++;
        m_lids[i] = lids[i];
    }
    s.opened = m_opened, s.shut = m_shut;
    s.pump = m_fuel.who && m_fuel.litres > m_poured;
    m_poured = m_fuel.litres;
    s.tools = m_job.stage == 2 || (m_repair.active() && m_foot.busy());
    s.lift = m_job.stage == 1 || m_job.stage == 3 ? 1.0f : 0.0f;
    s.indicator = m_vehicle.indicatorSide() != 0;
    s.indicatorLit = m_vehicle.indicatorLit();
    const WeatherView& w = m_weather.view();
    s.rain = w.rain;
    s.wetness = w.wetness;
    s.wind = w.wind;
    s.gust = w.gust;
    s.season = w.season;
    s.sun = m_sky.trueSunDir().y;
    s.hour = m_progress.hour;
    s.temperature = m_weather.temperature(m_progress.hour, m_progress.day);
    m_aroundTime -= dt;
    if (m_aroundTime < 0 || m_cut) {
        m_aroundTime = 0.7f;
        m_around = m_world.surroundings(c.position);
    }
    s.sea = m_around.sea;
    s.trees = m_around.trees;
    s.town = m_around.town;
    s.tunnel = m_around.tunnel;
    { // the nearest other cars; a car keeps its place while it is among them
        std::vector<std::pair<float, AudioScene::Other>> near;
        const Vec3 own = m_cameraOnCar ? m_vehicle.velocity() : Vec3{};
        auto add = [&](DVec3 position, Vec3 velocity, AudioScene::Other o, float weight) {
            const Vec3 d = position - c.position;
            const float far = std::max(length(d), 0.5f);
            if (!std::isfinite(far + o.speed + o.top + dot(own, own) + dot(velocity, velocity))) { // tell where it comes from, once
                static bool told = false;
                if (!told) log::warn("sound: car %u has no number for its place or speed: distance %.1f, speed %.1f, top %.1f, own %.1f, its velocity %.1f %.1f %.1f, race %d, players %d", o.number, double(far), double(o.speed), double(o.top), double(length(own)), double(velocity.x), double(velocity.y), double(velocity.z), int(m_rivals.heard().size()), int(m_remotes.size()));
                told = true;
                return;
            }
            if (far > 110) return;
            o.place = d + Vec3{0, 0.5f, 0};
            o.closing = dot(own - velocity, d) / far;
            for (uint32_t n : m_heardCars)
                if (n == o.number) weight *= 0.8f;
            near.push_back({far * weight, o});
        };
        for (const TrafficSystem::Heard& h : m_traffic.heard(c.position, 110)) {
            AudioScene::Other o;
            o.number = h.number + 16, o.speed = h.speed, o.horn = h.horn;
            add(h.position, h.velocity, o, h.horn ? 0.3f : (h.speed < 1 ? 1.6f : 1.0f));
        }
        uint32_t number = 1;
        for (const RivalSystem::Heard& h : m_rivals.heard()) {
            AudioScene::Other o;
            o.number = number++, o.speed = h.speed, o.top = h.top, o.cylinders = h.cylinders, o.hard = m_missions.closedRoad();
            add(h.position, h.velocity, o, 0.8f);
        }
        number = 0x20000001u;
        for (const PoliceSystem::Heard& h : m_police.heard()) {
            AudioScene::Other o;
            o.number = number++, o.speed = h.speed, o.top = 62, o.cylinders = 4, o.hard = h.siren, o.siren = h.siren;
            add(h.position, h.velocity, o, 0.25f);
        }
        for (const auto& [id, r] : m_remotes) { // other players
            const online::Remote* q = m_online.client.find(id);
            if (!r.there || !q || !q->seen || !(q->now.flags & online::CarState::Running)) continue;
            const CarOffer& car = m_catalogue.get(r.look.id);
            AudioScene::Other o;
            o.number = 0x40000000u + id, o.speed = std::fabs(r.speed), o.top = car.top / 3.6f, o.cylinders = car.electric ? 0 : car.cylinders, o.hard = q->now.throttle > 0.6f, o.horn = q->now.lamps & online::CarState::Horn;
            add(r.pose.position, {q->now.velocity[0], q->now.velocity[1], q->now.velocity[2]}, o, o.horn ? 0.3f : 0.7f);
        }
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (near.size() > size_t(AudioScene::kOthers)) near.resize(size_t(AudioScene::kOthers));
        for (int k = 0; k < AudioScene::kOthers; k++) {
            auto at = std::find_if(near.begin(), near.end(), [&](const auto& q) { return q.second.number == m_heardCars[k]; });
            if (at != near.end()) s.other[k] = at->second, near.erase(at);
            else m_heardCars[k] = 0;
        }
        for (int k = 0; k < AudioScene::kOthers && !near.empty(); k++)
            if (!m_heardCars[k]) s.other[k] = near.front().second, m_heardCars[k] = s.other[k].number, near.erase(near.begin());
    }
    const SoundSettings& v = m_settings.sound;
    s.volume = {v.master, v.engine, v.car, v.world, v.menu, v.music, v.voice};
    hear(s);
    talkSound(s);
    m_audio.update(s);
    if (!m_options.sound.empty()) m_audio.film(double(dt), m_filmSound);
}

void Game::writeSound() {
    if (m_options.sound.empty() || m_filmSound.empty()) return;
    uint32_t bytes = uint32_t(m_filmSound.size() * 2), head[11] = {0x46464952, bytes + 36, 0x45564157, 0x20746D66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, bytes};
    std::vector<uint8_t> file(sizeof head + bytes);
    std::memcpy(file.data(), head, sizeof head);
    std::memcpy(file.data() + sizeof head, m_filmSound.data(), bytes);
    if (!files::writeSafely(m_options.sound, file.data(), file.size())) log::error("cannot write %s", m_options.sound.c_str());
}

CarView Game::carView(DVec3 origin) const {
    CarView c;
    if (!m_vehicle.ready()) return c;
    const CarPose& p = m_vehicle.pose();
    const CarLamps& l = m_haveTestLamps ? m_testLamps : m_vehicle.lamps();
    c.present = true;
    c.x = rotate(p.rotation, {1, 0, 0});
    c.y = rotate(p.rotation, {0, 1, 0});
    c.z = rotate(p.rotation, {0, 0, 1});
    c.half = {0.93f, 0.62f, 2.38f};
    const auto& dents = m_shown.damage.dents();
    const CarDamage::State& broken = m_shown.damage.state();
    uint32_t panes = 0, lampsOut = 0;
    for (size_t i = 0; i < broken.glass.size(); i++) panes |= uint32_t(broken.glass[i]) << (i * 2);
    for (size_t i = 0; i < broken.lamp.size(); i++) lampsOut |= uint32_t(broken.lamp[i]) << i;
    c.damage = {float(dents.size()), float(panes), float(lampsOut), 0};
    for (size_t i = 0; i < dents.size() && i < CarDamage::kMost; i++) c.dents[i * 2] = Vec4(dents[i].place, dents[i].radius), c.dents[i * 2 + 1] = Vec4(dents[i].push, 0);
    Vec3 place = p.position - origin;
    c.centre = place + c.y * 0.78f + c.z * 0.107f;
    const CarOpen& open = m_foot.open();
    c.more = {std::max({open.door[0], open.door[1], open.rear[0], open.rear[1]}) * 1.0f, std::max(open.hood, open.trunk) * 0.7f, open.trunk * 0.3f};
    if (m_foot.outside()) { // the person is in the same picture of shadows while it stands beside the car
        const Vec3 p = m_foot.inCar(m_vehicle);
        if (std::fabs(p.x) < 2.6f && std::fabs(p.z) < 3.8f) c.more = {std::max(c.more.x, 1.8f), std::max(c.more.y, 0.7f), std::max(c.more.z, 1.6f)};
    }
    if (other()) {
        const TrafficModel& t = m_world.carModels()[size_t(m_model)];
        c.half = {(t.hi.x - t.lo.x) * 0.5f, (t.hi.y - 0.15f) * 0.5f, (t.hi.z - t.lo.z) * 0.5f};
        c.centre = place + c.y * (0.15f + c.half.y) + c.z * ((t.hi.z + t.lo.z) * 0.5f);
        for (int k = 0; k < 2; k++) {
            const float on = broken.lamp[size_t(k)] ? 0 : std::max(l.low, l.high);
            c.head[k] = Vec4(place + rotate(p.rotation, {(k ? 0.70f : -0.70f) * t.hi.x, 0.66f, t.lo.z + 0.02f}), 20.0f * on);
            c.headDir[k] = Vec4(rotate(p.rotation, normalize(Vec3{0, -0.014f, -1})), on > 0.02f ? 1.0f + l.high : 0.0f);
        }
        return c;
    }
    static const char* const low[2] = {"low_l", "low_r"};
    for (int k = 0; k < 2; k++) {
        Vec3 m = carNow().marker(low[k]) + Vec3{0, 0, -0.06f};
        const float on = broken.lamp[size_t(k)] ? 0 : std::max(l.low, l.high);
        c.head[k] = Vec4(place + rotate(p.rotation, m), 28.0f * on); // thousand candela
        c.headDir[k] = Vec4(rotate(p.rotation, normalize(Vec3{0, -0.012f, -1})), on > 0.02f ? 1.0f + l.high : 0.0f);
    }
    return c;
}

void Game::monkey() {
    auto dice = [&](int n) { // 0 .. n - 1
        m_monkeySeed ^= m_monkeySeed << 13, m_monkeySeed ^= m_monkeySeed >> 17, m_monkeySeed ^= m_monkeySeed << 5;
        return int(m_monkeySeed % uint32_t(n));
    };
    if (--m_monkey == 0) {
        log::info("the monkey is tired: nothing fell");
        m_quit = true;
        return;
    }
    if (m_monkey % 1000 == 0) {
        const DVec3 p = m_vehicle.ready() ? m_vehicle.pose().position : DVec3{};
        log::info("monkey: %d to go, state %d, page %d, %s at %.0f %.0f %.0f, %.0f km/h, %s", m_monkey, int(m_state), m_ui.isOpen() ? int(m_ui.page()) : -1, m_shown.id.c_str(), p.x, p.y, p.z, m_vehicle.ready() ? double(m_vehicle.physics().speed() * 3.6f) : 0.0, m_foot.outside() ? "on foot" : "in the car");
    }
    if (m_ui.isOpen()) {
        if (dice(3)) return;
        auto& m = m_controls.menu;
        const int k = dice(20);
        if (k < 7) m.y = 1;
        else if (k < 9) m.y = -1;
        else if (k < 11) m.x = 1;
        else if (k < 12) m.x = -1;
        else if (k < 18) m.accept = true;
        else m.back = true;
        return;
    }
    if (!dice(40)) m_controls.hold(Action::Throttle, dice(5) > 0);
    if (!dice(60)) m_controls.hold(Action::Brake, dice(6) == 0);
    if (!dice(25)) m_controls.hold(Action::SteerLeft, dice(4) == 0), m_controls.hold(Action::SteerRight, dice(4) == 0);
    if (!dice(90)) m_controls.hold(Action::Run, dice(2) == 0);
    if (!dice(18)) {
        const Action a = Action(dice(kActions));
        const bool rare = a == Action::Menu || a == Action::Map || a == Action::Interact || a == Action::Use || a == Action::Engine || a == Action::Park || a == Action::Neutral || a == Action::Reverse;
        if (a != Action::Photo && (!rare || !dice(m_foot.outside() ? 2 : 9))) m_controls.press(a), m_controls.menu.back = a == Action::Menu || a == Action::Reset; // Esc and Backspace mean both
        if (!dice(30)) m_controls.press(Action::Drive);
        if (!dice(400)) { // somewhere else, in another car
            const CarOffer& o = m_catalogue.all()[size_t(dice(int(m_catalogue.all().size())))];
            if (!m_foot.outside() && m_garage.mode() != GarageSystem::Mode::Career) showCar({o.id, dice(5), 0, {}, {}});
            const StartPlace& to = startPlaces()[size_t(dice(int(startPlaces().size())))];
            if (!m_foot.outside() && !m_missions.active()) go(to.x, to.z, to.heading, true);
        }
    }
}

void Game::frame() {
    m_controls.begin();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        handleWindow(e);
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST && m_state == State::Driving) enter(State::Paused);
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)) { // Alt + Enter
            m_settings.screen.fullscreen = !m_settings.screen.fullscreen;
            m_window.setFullscreen(m_settings.screen.fullscreen);
            continue;
        }
        float density = SDL_GetWindowPixelDensity(m_window.sdl()); // the menu counts in pixels
        if (e.type == SDL_EVENT_MOUSE_MOTION) e.motion.x *= density, e.motion.y *= density;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) e.button.x *= density, e.button.y *= density;
        m_controls.event(e);
    }
    uint64_t now = SDL_GetTicksNS();
    float dt = float(double(now - m_lastTick) / 1e9);
    m_lastTick = now;
    m_pictures = 1 / std::max(dt, 1e-4f);
    dt = m_options.step > 0 ? m_options.step : clamp(dt, 0.0001f, 0.1f);
    m_time += dt;

    m_controls.update(dt);
    m_script.step();
    if (m_monkey > 0) monkey();
    updateGarage(dt);
    if (m_state == State::Driving) {
        actions();
        if (m_controls.typedNow == InputManager::Typed::Nothing) {
            if (m_controls.pressed(Action::Menu) && !m_footMenu) enter(State::Paused); // Esc closes the small menu first
            else if (m_controls.pressed(Action::Map)) enter(State::Paused), m_ui.open(UIManager::Page::Map);
        }
        m_saveTime += dt;
        if (m_saveTime > 60) save();
    } else if (m_state == State::Paused && m_controls.pressed(Action::Menu) && m_ui.page() == UIManager::Page::Pause && m_controls.device() == InputDevice::Gamepad) {
        enter(State::Driving); // the Start button of a gamepad; Esc is handled by the menu
    } else if (m_state == State::Paused && m_ui.page() == UIManager::Page::Pause && m_controls.pressed(Action::Map)) {
        m_ui.open(UIManager::Page::Map);
    } else if (m_state == State::Test && m_running) {
        actions();
    }
    if (m_controls.pressed(Action::Photo) && !m_controls.capturing()) m_photo = m_ui.hidden = true;
    // The mouse pointer: always in the menu, in the car only while it moves
    m_mouseTime = m_controls.mouse.moved ? 2.0f : m_mouseTime - dt;
    bool cursor = m_ui.isOpen() || m_mouseTime > 0;
    const bool caught = m_state == State::Driving && m_foot.outside() && !m_ui.isOpen(); // on foot the mouse turns the view
    if (caught != m_mouseCaught) SDL_SetWindowRelativeMouseMode(m_window.sdl(), m_mouseCaught = caught);
    if (caught) cursor = false;
    if (cursor != m_cursor) (m_cursor = cursor) ? SDL_ShowCursor() : SDL_HideCursor();

    if (m_running && !m_online.on()) m_progress.hour = std::fmod(m_progress.hour + dt * m_progress.timeSpeed / 3600, 24.0f);
    m_sky.hour = m_progress.hour;
    if (m_sky.dayOfYear != m_progress.day) {
        m_sky.dayOfYear = m_progress.day;
        m_weather.setDay(m_progress.day);
    }
    m_weather.update(dt, m_sky.trueSunDir().y);
    m_sky.haze = m_weather.haze();
    m_sky.update();
    float traffic = m_state == State::Test ? m_trafficTest : m_settings.driving.traffic;
    if (m_state == State::Scene || storyClears()) traffic = 0;
    if (m_state != State::Paused && traffic >= 0) {
        DVec3 eye = m_input.camera.position;
        bool own = m_vehicle.ready() && (m_state != State::Test || m_cameraOnCar || m_running);
        m_traffic.update(own ? m_vehicle.pose().position : eye, m_input.camera.forward, own ? &m_vehicle : nullptr, m_missions.closedRoad() || m_online.on() ? 0 : traffic, m_progress.hour, m_time, m_sky.night, m_weather.view().rain > 0.3f, dt);
    }
    onFoot(dt);
    places(dt);
    voices(dt);
    drive(dt);
    sceneStep(dt);
    m_struck = m_vehicle.takeCollision();
    career(dt);
    playOnline(dt);
    fillOtherCar();
    m_moving = m_traffic.cars();
    m_moving.insert(m_moving.end(), m_rivals.cars().begin(), m_rivals.cars().end());
    for (const auto& [id, r] : m_remotes)
        if (r.there && !r.first) m_moving.push_back(r.shown);
    showCars();
    showScene();
    showActivities(m_state == State::Paused ? 0.0f : dt);
    crowd(m_state == State::Paused ? 0.0f : dt);
    prizes();
    if (m_state == State::Menu || (m_state == State::Paused && m_ui.page() == UIManager::Page::Car)) menuCamera(dt);
    else if (m_state == State::Shop) shopCamera(dt);
    else if (m_state == State::Scene) sceneCamera(dt);
    else if (m_state == State::Paused && m_foot.outside()) (void)0;
    else if (m_state == State::Paused) m_view.update(m_input.camera, m_vehicle, seat(), m_world, {}, {}, false, 0.0001f);
    else if (!m_cameraOnCar) updateFreeCamera(dt);
    if (m_portrait.who >= 0) portrait();
    if (m_rig.mode >= 0) rigCamera(dt);
    sound(dt);
    if (m_state != State::Paused) m_particles.update(dt, m_weather.view());

    m_device.begin();
    m_world.beginFrame();
    m_world.places().update(m_input.camera.position, m_state == State::Paused ? 0 : dt);
    bool onCar = m_state != State::Test || (m_cameraOnCar && m_vehicle.ready());
    m_world.update(onCar ? (m_foot.outside() ? m_foot.feet() : m_vehicle.pose().position) : m_input.camera.position, onCar && m_running ? m_vehicle.velocity() : Vec3{}, 12ull << 20);
    if (m_vehicle.ready()) {
        m_mapView.update(m_vehicle.pose().position);
        m_mapView.route = m_navigation.shared(), m_mapView.routeAt = m_navigation.driven();
        m_worldMap.upload();
        ScreenInfo info;
        info.hour = m_progress.hour;
        info.temperature = m_weather.temperature(m_progress.hour, m_progress.day);
        info.fuel = m_vehicle.fuel;
        info.miles = m_settings.view.miles;
        info.programme = m_settings.driving.programme;
        info.automatic = m_settings.driving.automatic;
        info.stability = m_settings.driving.stability;
        info.car = m_shown.id;
        AudioScene now;
        hear(now);
        if (now.music.on) info.song = tr(songName(now.music.song).greek, songName(now.music.song).english), info.number = now.music.song;
        m_audio.bands(info.bands);
        m_beat = m_testBeat >= 0 ? m_testBeat : m_audio.beat();
        if (m_testBeat >= 0)
            for (int i = 0; i < 8; i++) info.bands[i] = m_testBeat * (0.95f - 0.07f * float(i));
        info.beat = m_beat;
        m_screens.setQuality(m_device.height());
        carNow().setScreens(m_screens.dial(), m_screens.middle());
        m_screens.draw(m_ui.draw(), m_vehicle, m_mapView, info, m_state == State::Paused ? 0.0001f : dt);
        carNow().setNeedles(m_screens.needles());
    }
    bool ui = m_showUi || m_state != State::Test;
    if (ui) {
        UiContext c{m_settings, m_progress, m_vehicle, m_weather, m_controls, m_mapView, m_worldMap, m_device, m_garage, m_missions, m_navigation, m_map, m_online};
        m_mapView.marks.clear();
        for (const OnlinePlay::Tag& t : m_online.tags) m_mapView.marks.push_back({t.place, t.colour});
        activityMarks();
        c.log = &m_log, c.finds = &m_finds, c.skill = &m_skill, c.police = &m_police;
        c.progressOfStory = &m_story;
        fillStory(c.story);
        c.flash = m_flash, m_flash = std::max(m_flash - dt, 0.0f);
        c.shown = m_shown;
        c.m4 = !other();
        c.shop = m_shopKind;
        c.trial = m_trial.on ? &m_trial : nullptr, c.trialShop = m_trialVenue != nullptr;
        if (m_shopKind && m_venue) c.shopName = m_venue->name;
        c.camera = &m_input.camera;
        c.station = m_station;
        c.rivals = &m_rivals;
        if (const Route* r = m_navigation.route()) {
            DVec3 end{r->end.x, 0, r->end.z};
            c.targetNear = std::hypot(end.x - m_vehicle.pose().position.x, end.z - m_vehicle.pose().position.z) < 500;
            if (c.targetNear) end.y = m_world.surface(end.x, end.z).height;
            c.target = end;
        }
        c.pictures = m_pictures;
        c.inside = m_view.inside();
        fillFoot(c.foot);
        c.renderWidth = m_renderer.renderWidth();
        c.renderHeight = m_renderer.renderHeight();
        m_ui.frame(c, dt);
    }

    m_input.sky = m_sky;
    m_input.weather = m_weather.view();
    m_input.time = m_time;
    m_world.setTime(m_time);
    m_input.dt = dt;
    m_input.cut = m_cut;
    m_input.cabin = !other() && m_vehicle.ready() && inCabin();
    m_input.finished = m_frames > 4 && !(m_state == State::Scene && m_scene.time < 0.5f); // a scene begins with the right brightness
    DVec3 origin = m_renderer.originFor(m_input.camera.position);
    m_input.lamps.clear();
    if (m_sky.night > 0) m_world.collectLamps(m_input.camera.position, origin, 190, m_input.lamps);
    m_world.places().room(m_input.camera.position, origin, m_input.room, m_input.roomAxis);
    const size_t outside = m_input.lamps.size();
    m_world.places().collectLamps(m_input.camera.position, origin, m_input.lamps);
    const size_t rooms = m_input.lamps.size() - outside;
    fillStands(origin);
    neonLamps(origin);
    policeLamps(origin);
    sceneLamps(origin);
    m_traffic.collectLamps(m_moving, m_input.camera.position, origin, m_input.lamps);
    float town = saturate(float(m_input.lamps.size() - rooms) / 130.0f);
    m_input.town = m_cut ? town : damp(m_input.town, town, 1.5f, dt);
    m_input.white = m_world.isWhite(m_input.camera.position) ? 1.0f : 0.0f;
    m_input.car = carView(origin);
    bool car = m_input.car.present && !other();
    m_world.setPlayer(m_input.car.present && other() ? &m_otherCar : nullptr);
    m_peoplePicture.upload();
    m_peoplePicture.begin(m_cut);
    if (m_vehicle.ready() && m_input.car.present && m_state != State::Menu && m_shopKind != 1 && !m_scene.drivers && (m_cameraOnCar || m_foot.outside() || m_running)) {
        PersonView v;
        if (m_foot.view(v, m_vehicle)) {
            v.headless = inCabin();
            m_peoplePicture.add(1, v);
        }
    }
    showPeople();
    if (m_standDetail >= 0) {
        CarRenderer::State& c = m_standState;
        const float far = float(length(m_standPose.position - m_input.camera.position));
        c.before = m_cut || length(m_standPose.position - c.pose.position) > 1 ? m_standPose : c.pose, c.pose = m_standPose;
        c.level = far < 10 ? 0 : (far < 30 ? 1 : 2);
        m_detailed[m_standDetail].upload();
    }
    for (auto& [id, r] : m_remotes) { // detailed cars of others: only what can be seen
        r.drawn = r.detail >= 0 && r.there && length(r.pose.position - m_input.camera.position) < 900;
        if (r.drawn) m_detailed[r.detail].upload();
    }
    if (car) {
        carNow().upload();
        carNow().setDistance(float(length(m_vehicle.pose().position - m_input.camera.position)) * std::tan(m_input.camera.fovY * 0.5f) / 0.52f); // a long lens brings it nearer
        CarLamps lamps = m_haveTestLamps ? m_testLamps : m_vehicle.lamps();
        AudioScene now;
        hear(now);
        if (now.music.on) lamps.screens = std::max(lamps.screens, 1.4f); // the radio does not need the engine
        carNow().update(m_vehicle.pose(), lamps, m_cut);
    }
    m_dialsShown = m_input.car.present && other() && length(m_vehicle.pose().position - m_input.camera.position) < 12 && m_dials.showDials(m_shown.id);
    if (m_dialsShown) {
        m_dials.setScreens(m_screens.dial(), m_screens.middle());
        m_dials.setNeedles(m_screens.needles());
        m_dials.upload();
        m_dials.update(m_vehicle.pose(), m_haveTestLamps ? m_testLamps : m_vehicle.lamps(), m_cut);
    }
    SceneCallbacks scene;
    scene.surfaces = [&](const ViewConstants& v, DVec3 origin, const OcclusionMap& hidden) {
        m_world.draw(Pass::Main, v, origin, &hidden);
        if (car) carNow().drawSurfaces(origin);
        if (m_dialsShown) m_dials.drawSurfaces(origin);
        drawStand(0, origin);
        drawRemotes(0, origin);
        m_peoplePicture.draw(origin);
    };
    scene.shadows = [&](int map, const ViewConstants& v, DVec3 origin) {
        if (map == LightingSystem::kCarMap) {
            if (!other()) carNow().drawShadow(origin);
            if (!m_foot.outside() || m_input.car.more.x > 1.5f) m_peoplePicture.drawShadow(origin);
            return;
        }
        m_world.draw(Pass::Shadow, v, origin, nullptr);
        if (map < 2) m_peoplePicture.drawShadow(origin);
        if (map < 2) drawStand(1, origin);
        if (map < 2) drawRemotes(1, origin);
    };
    scene.environment = [&](const ViewConstants& v, DVec3 origin) { m_world.draw(Pass::Environment, v, origin, nullptr); };
    scene.forward = [&](const ViewConstants& v, DVec3 origin) {
        m_particles.drawTraces(origin);
        if (car) carNow().drawLit(origin);
        if (m_dialsShown) m_dials.drawLit(origin);
        drawStand(2, origin);
        drawRemotes(2, origin);
        m_world.drawGlass(origin);
        m_world.drawWater(v, origin, m_input.weather.wind);
        bool inside = inCabin();
        drawStand(3, origin);
        drawRemotes(3, origin);
        if (car && !inside) carNow().drawGlass(origin); // seen from the cabin the glass is in front of the rain, from outside behind it
        Vec3 motion = m_cut || dt <= 0 ? Vec3{} : (m_input.camera.position - m_lastCamera) * (1 / dt);
        m_particles.draw(origin, m_input.camera.position, motion, m_input.weather, m_around.tunnel, inside);
        if (car && inside) carNow().drawGlass(origin);
        if (m_dialsShown && inside) m_dials.drawGlass(origin);
    };
    if (ui) scene.overlay = [&](Texture& target) { m_ui.finish(target); };
    if (!m_blind) {
        m_renderer.render(m_input, scene);
    } else if (ui) { // only the menu
        Texture& t = m_device.backBuffer();
        m_device.transition(t, D3D12_RESOURCE_STATE_RENDER_TARGET);
        m_device.flushBarriers();
        const float grey[4] = {0.36f, 0.40f, 0.42f, 1};
        m_device.cmd()->ClearRenderTargetView(t.rtv[0], grey, 0, nullptr);
        m_ui.finish(t);
    }
    m_device.end(m_state != State::Test && m_settings.screen.vsync);
    m_lastCamera = m_input.camera.position;
    m_cut = false;
    m_frames++;

    if (m_photo) {
        m_photo = m_ui.hidden = false;
        photo();
    }
    menuEvents();
    if (m_state != State::Test && m_settings.screen.limit > 0) { // not more pictures than the player wants
        uint64_t step = 1000000000ull / uint64_t(m_settings.screen.limit), t = SDL_GetTicksNS();
        m_nextFrame = std::max(m_nextFrame + step, t > step ? t - step : 0);
        if (m_nextFrame > t) SDL_DelayPrecise(m_nextFrame - t);
    }

    if (!m_shotRequest.empty()) {
        savePicture(m_shotRequest);
        m_shotRequest.clear();
    }
    if (!m_options.film.empty() && m_frames > uint64_t(m_options.skip)) savePicture(m_options.film + format("/%05d.png", int(m_frames) - m_options.skip));
    if (m_options.frames > 0 && m_frames >= uint64_t(m_options.frames)) {
        if (!m_options.shot.empty()) savePicture(m_options.shot);
        m_quit = true;
    }
    if (!m_options.script.empty() && m_script.finished() && m_options.frames == 0) m_quit = true;
}

bool Game::placeOnRoad(double x, double z, float heading, bool keepDirection) {
    RoadPoint r = m_world.roads().nearest(x, z, 400);
    if (r.found) {
        float along = std::atan2(r.direction.x, -r.direction.z);
        bool turn = keepDirection && !r.oneWay && std::fabs(wrapAngle(heading - along)) > kPi * 0.5f;
        if (turn) r.direction = -r.direction, along += kPi;
        Vec3 side{-r.direction.z, 0, r.direction.x};
        float lane = turn ? r.laneBack : r.lane; // beside the parked cars
        x = r.x + double(side.x * lane);
        z = r.z + double(side.z * lane);
        heading = keepDirection ? along : along + heading;
    }
    seatAgain();
    jumped();
    m_vehicle.reset({x, 0, z}, wrapAngle(heading));
    m_vehicle.heard.clear();
    m_audio.moved();
    m_particles.clear();
    m_effects.reset();
    m_view.cut();
    log::info("car at %.1f %.1f %.1f on %s", x, m_vehicle.pose().position.y, z, r.name.c_str());
    return r.found;
}

bool Game::savePicture(const std::string& path) {
    uint32_t pitch = 0;
    Texture& t = m_device.backBuffer();
    std::vector<uint8_t> p = m_device.readBack(t, pitch);
    if (t.desc.format == DXGI_FORMAT_R16G16B16A16_FLOAT) { // brighter than white: as white as a picture can be
        std::vector<uint8_t> q(size_t(t.desc.width) * t.desc.height * 4);
        for (uint32_t y = 0; y < t.desc.height; y++)
            for (uint32_t x = 0; x < t.desc.width * 4; x++) {
                uint16_t h;
                memcpy(&h, &p[size_t(y) * pitch + x * 2], 2);
                const int e = h >> 10 & 31;
                const float v = h & 0x8000 ? 0.0f : std::ldexp(float(h & 1023) + (e ? 1024.0f : 0.0f), (e ? e : 1) - 25);
                q[size_t(y) * t.desc.width * 4 + x] = uint8_t(saturate(v) * 255 + 0.5f);
            }
        p.swap(q);
        pitch = t.desc.width * 4;
    }
    for (size_t i = 3; i < p.size(); i += 4) p[i] = 255;
    std::vector<uint8_t> file;
    auto write = [](void* f, void* data, int size) {
        auto* o = static_cast<std::vector<uint8_t>*>(f);
        o->insert(o->end(), static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
    };
    bool good = stbi_write_png_to_func(write, &file, int(t.desc.width), int(t.desc.height), 4, p.data(), int(pitch)) && files::writeSafely(path, file.data(), file.size()); // names with Greek letters too
    if (!good) log::error("cannot write %s", path.c_str());
    return good;
}

void Game::registerCommands() {
    activityCommands();
    storyCommands();
    m_script.add("camera", [this](const Script::Arguments& a) { // x z height yaw pitch [field of view]
        double x = Script::real(a, 0), z = Script::real(a, 1);
        loadWorldAround({x, 0, z});
        SurfacePoint s = m_world.surface(x, z);
        m_input.camera.position = {x, s.height + Script::real(a, 2, 2), z};
        m_yaw = radians(Script::number(a, 3));
        m_pitch = radians(Script::number(a, 4));
        m_input.camera.fovY = radians(Script::number(a, 5, 50));
        log::info("camera at %.1f %.1f %.1f, road %.1f m away, material %d", x, m_input.camera.position.y, z, double(s.toRoad), s.material);
    });
    m_script.add("road", [this](const Script::Arguments& a) { // x z height [turn] [pitch] [field of view]: in the right lane of the nearest road
        double x = Script::real(a, 0), z = Script::real(a, 1);
        loadWorldAround({x, 0, z});
        RoadPoint r = m_world.roads().nearest(x, z, 400);
        if (!r.found) return log::warn("no road near %.0f %.0f", x, z);
        Vec3 side{-r.direction.z, 0, r.direction.x};
        x = r.x + double(side.x * r.halfWidth * 0.5f);
        z = r.z + double(side.z * r.halfWidth * 0.5f);
        m_input.camera.position = {x, m_world.surface(x, z).height + Script::real(a, 2, 1.3), z};
        m_yaw = std::atan2(r.direction.x, -r.direction.z) + radians(Script::number(a, 3));
        m_pitch = radians(Script::number(a, 4));
        m_input.camera.fovY = radians(Script::number(a, 5, 50));
        log::info("road %s at %.1f %.1f, %.1f m wide, direction %.0f", r.name.c_str(), r.x, r.z, double(r.halfWidth * 2), double(degrees(m_yaw)));
    });
    m_script.add("look", [this](const Script::Arguments& a) { // kind [number] [distance] [height] [turn] [field of view]: stands before the nth nearest object of the map, see WorldManager::findObjects
        auto list = m_world.findObjects(int(Script::number(a, 0)), m_input.camera.position);
        size_t n = size_t(std::max(Script::number(a, 1), 0.0f));
        if (n >= list.size()) return log::warn("only %zu objects of kind %d here", list.size(), int(Script::number(a, 0)));
        const WorldManager::Found& f = list[n];
        float distance = Script::number(a, 2, 8), yaw = f.yaw + radians(Script::number(a, 4));
        DVec3 p = f.place + Vec3{std::sin(yaw), 0, std::cos(yaw)} * distance;
        m_input.camera.position = {p.x, f.place.y + Script::real(a, 3, 1.6), p.z};
        m_yaw = std::atan2(-std::sin(yaw) * sign(distance), std::cos(yaw) * sign(distance));
        m_pitch = 0;
        m_input.camera.fovY = radians(Script::number(a, 5, 50));
        m_cut = true;
        log::info("object %zu of %zu at %.1f %.1f: %s", n, list.size(), f.place.x, f.place.z, f.name.c_str());
    });
    m_script.add("exhibit", [this](const Script::Arguments& a) { // distance step kind ...: objects of the map in a row before the camera; 100 * variant + kind
        Vec3 f{std::sin(m_yaw), 0, -std::cos(m_yaw)}, right{-f.z, 0, f.x};
        float distance = Script::number(a, 0, 12), step = Script::number(a, 1, 6);
        std::vector<int> kinds;
        for (size_t i = 2; i < a.size(); i++) kinds.push_back(int(Script::number(a, i)));
        m_world.exhibit(m_input.camera.position + f * distance - right * (step * float(kinds.size() - 1) * 0.5f), right * step, kinds);
    });
    m_script.add("hide", [this](const Script::Arguments& a) { // numbers of the layers of the map that are not drawn (see WorldManager::hideLayers); none: everything is drawn
        uint32_t bits = 0;
        for (size_t i = 0; i < a.size(); i++) bits |= 1u << std::clamp(int(Script::number(a, i)), 0, 31);
        m_world.hideLayers(bits);
    });
    m_script.add("alone", [this](const Script::Arguments& a) { m_world.showOnlyExhibits(Script::number(a, 0, 1) > 0); }); // no landscape, only the exhibits
    m_script.add("car", [this](const Script::Arguments& a) { // x z [turn] [paint] [leather]: in the right lane of the nearest road
        double x = Script::real(a, 0), z = Script::real(a, 1);
        loadWorldAround({x, 0, z});
        carNow().setPaint(int(Script::number(a, 3)), int(Script::number(a, 4)));
        placeOnRoad(x, z, radians(Script::number(a, 2)), false);
    });
    m_script.add("start", [this](const Script::Arguments& a) { // number of a start place of the menu
        const StartPlace& p = startPlaces()[size_t(std::clamp(int(Script::number(a, 0)), 0, int(startPlaces().size()) - 1))];
        go(p.x, p.z, p.heading, false);
        m_ui.black(0);
    });
    m_script.add("venue", [this](const Script::Arguments& a) { // 1 dealer, 2 workshop [name of a place in it]: the car goes to the nearest one
        const gr::Venue* v = m_world.places().nearest(Script::number(a, 0, 1) < 1.5f ? VenueKind::Dealer : VenueKind::Workshop, m_vehicle.pose().position);
        if (!v) return log::warn("no such building");
        const VenueSpot p = m_world.places().spot(*v, a.size() > 1 ? a[1].c_str() : "delivery");
        loadWorldAround(p.place);
        seatAgain();
        m_vehicle.reset(p.place, p.heading);
        m_testVenue = v;
        m_cut = true;
        log::info("%s at %.0f %.0f %.1f, ground %.2f at the building", v->name.c_str(), v->x, v->z, double(v->y), m_world.surface(v->x, v->z).height);
    });
    m_script.add("shop", [this](const Script::Arguments& a) { // after "venue": the page of the dealer or of the workshop, as with the key at the counter [car]
        if (m_testVenue) setVenue(m_testVenue);
        openShop(a.empty() ? "" : a[0]);
        m_showUi = true;
        m_ui.black(0);
    });
    m_script.add("trial", [this](const Script::Arguments& a) { // car [paint]; "end"; "left" seconds
        if (!a.empty() && a[0] == "end") endTrial(true);
        else if (!a.empty() && a[0] == "left") m_trial.left = Script::number(a, 1, 1);
        else startTrial(a.empty() ? "" : a[0], int(Script::number(a, 1)));
        m_showUi = true;
        m_ui.black(0);
        log::info("trial: on %d, drives %s, own %s, %zu cars, state %d, page %d", int(m_trial.on), m_shown.id.c_str(), m_garage.cars()[size_t(m_garage.activeIndex())].id.c_str(), m_garage.cars().size(), int(m_state), int(m_ui.page()));
    });
    m_script.add("tap", [this](const Script::Arguments& a) { // up down left right ok back: a key of the menu, in this picture
        const std::string k = a.empty() ? "" : a[0];
        auto& m = m_controls.menu;
        m.y = k == "down" ? 1 : (k == "up" ? -1 : m.y), m.x = k == "right" ? 1 : (k == "left" ? -1 : m.x);
        m.accept |= k == "ok", m.back |= k == "back";
    });
    m_script.add("portrait", [this](const Script::Arguments& a) { // number of the person (0: the player, see showPeople), degrees, metres [field of view, height]
        m_portrait = {int(Script::number(a, 0, -1)), Script::number(a, 1), Script::number(a, 2, 0.7f), Script::number(a, 3, 30), Script::number(a, 4)};
        m_cut = true;
    });
    m_script.add("voices", [this](const Script::Arguments&) { // who is near, who speaks
        log::info("voices: state %d, on foot %d, attendant %d at %.1f m, venue %d, clerk at %.1f m, pumps %d, aboard %d, police at %.0f m", int(m_state), int(m_foot.outside()), int(m_attendant.there()), double(length(m_attendant.feet() - player())), int(m_venue != nullptr),
                  double(length(m_staff[0].feet() - player())), int(m_pumps.size()), int(m_aboard), double(length(m_policeNear - player())));
    });
    m_script.add("order", [this](const Script::Arguments& a) { order(int(Script::number(a, 0, 1))); }); // tests: 1 repair, 2 parts, as from the page of the workshop
    m_script.add("low_roads", [this](const Script::Arguments& a) { // x z radius: roads below the level of the sea
        const auto list = m_world.lowRoads(Script::real(a, 0), Script::real(a, 1), Script::number(a, 2, 1500));
        std::map<uint32_t, WorldManager::LowRoad> deepest;
        for (const auto& r : list)
            if (auto [it, fresh] = deepest.try_emplace(r.road, r); !fresh && r.height < it->second.height) it->second = r;
        log::info("low roads around %.0f %.0f: %d places on %d roads", Script::real(a, 0), Script::real(a, 1), int(list.size()), int(deepest.size()));
        for (const auto& [id, r] : deepest)
            if (r.height < 0.05f) log::info("  road %u: %.2f m at %.0f %.0f, %.0f m to the water", id, double(r.height), r.x, r.z, double(r.shore));
    });
    m_script.add("vcam", [this](const Script::Arguments& a) { // x y z, looks at x y z [field of view]: in that building
        if (!m_testVenue) return;
        const DVec3 p = m_world.places().world(*m_testVenue, {Script::number(a, 0), Script::number(a, 1), Script::number(a, 2)}), q = m_world.places().world(*m_testVenue, {Script::number(a, 3), Script::number(a, 4), Script::number(a, 5)});
        const Vec3 f = normalize(q - p);
        m_cameraOnCar = false;
        m_input.camera.position = p;
        m_yaw = std::atan2(f.x, -f.z), m_pitch = std::asin(f.y);
        m_input.camera.fovY = radians(Script::number(a, 6, 60));
        m_cut = true;
    });
    m_script.add("engine", [this](const Script::Arguments&) { m_vehicle.startEngine(); });
    m_script.add("monkey", [this](const Script::Arguments& a) { m_monkey = int(Script::number(a, 0, 1000)), m_monkeySeed = uint32_t(Script::number(a, 1, 1)); }); // pictures, number of the sequence: a player who presses whatever comes
    m_script.add("fall", [](const Script::Arguments&) { // tests: the report of a crash
        volatile int* nowhere = nullptr;
        *nowhere = 1;
    });
    m_script.add("run", [this](const Script::Arguments& a) { m_running = Script::number(a, 0, 1) > 0; }); // the car moves by itself or by the keys
    m_script.add("view", [this](const Script::Arguments& a) { // near far inside bonnet: the views of the game
        static const char* const names[] = {"near", "far", "inside", "bonnet"};
        for (int i = 0; i < 4; i++)
            if (!a.empty() && a[0] == names[i]) m_view.view = CameraView(i);
        m_cameraOnCar = true;
        m_view.cut();
    });
    m_script.add("follow", [this](const Script::Arguments& a) { // [limit km/h] [sideways m/s2] [km]: drives along the road by itself
        m_testDriver.start(m_world, m_vehicle, Script::number(a, 0, 80), Script::number(a, 1, 4), Script::number(a, 2, 5));
        m_running = true;
    });
    m_script.add("pedals", [this](const Script::Arguments& a) { // throttle brake [steering -1..1] [hand brake]
        DriverInput d;
        d.digital = false;
        d.throttle = Script::number(a, 0);
        d.brake = Script::number(a, 1);
        d.steer = Script::number(a, 2);
        d.handBrake = Script::number(a, 3);
        m_controls.setTest(d);
        m_running = true;
    });
    m_script.add("act", [this](const Script::Arguments& a) { // name of an action, as if its key was pressed
        for (int i = 0; i < kActions; i++)
            if (!a.empty() && a[0] == InputManager::id(Action(i))) m_controls.press(Action(i));
    });
    m_script.add("hold", [this](const Script::Arguments& a) { // name of an action, 1 or 0: as if its key was held down
        for (int i = 0; i < kActions; i++)
            if (!a.empty() && a[0] == InputManager::id(Action(i))) m_controls.hold(Action(i), Script::number(a, 1, 1) > 0);
    });
    m_script.add("still", [this](const Script::Arguments& a) { m_input.still = Script::number(a, 0, 1) > 0; }); // faster pictures without movement
    m_script.add("bare", [this](const Script::Arguments&) { log::info("bare land around the player in %d frames", m_world.bareFrames()); }); // tests: how often the fine squares were missing
    m_script.add("film", [this](const Script::Arguments& a) { m_input.film = int(Script::number(a, 0, 1)); }); // moving pictures in less time, see FrameInput
    m_script.add("blind", [this](const Script::Arguments& a) { m_blind = Script::number(a, 0, 1) > 0; });
    m_script.add("traffic", [this](const Script::Arguments& a) { // amount 0..1; without a number: a report
        if (!a.empty()) {
            m_trafficTest = float(std::atof(a[0].c_str()));
            return;
        }
        TrafficReport r = m_traffic.report();
        log::info("traffic: %d cars, mean %.1f km/h, %d stand, %d at red lights, %d hit, %d overlaps, %d off the road, %d ran a red light, %d reached an end in sight, %.1f km driven", r.cars, double(r.meanSpeed * 3.6f), r.waiting, r.atRed, r.hit, r.overlaps, r.offRoad, r.ranRed, r.lost, r.kilometres);
    });
    m_script.add("streets", [this](const Script::Arguments& a) { // x z radius [largest class]: the roads around a point
        const gr::Core& c = m_map.core();
        double x = Script::real(a, 0), z = Script::real(a, 1), r = Script::real(a, 2, 1000);
        int most = int(Script::number(a, 3, gr::TERTIARY));
        std::map<std::string, std::pair<float, uint32_t>> found;
        for (uint32_t e = 0; e < c.NE; e++) {
            double ex = c.nx[c.ea[e]] * 0.1, ez = c.nz[c.ea[e]] * 0.1;
            if (c.ecl[e] > most || std::fabs(ex - x) > r || std::fabs(ez - z) > r) continue;
            auto& f = found[format("class %d %s", c.ecl[e], m_map.roadName(e).c_str())];
            if (c.elen[e] > f.first) f.second = e;
            f.first += c.elen[e];
        }
        for (auto& f : found) log::info("%s: %.1f km, for example at %.0f %.0f", f.first.c_str(), double(f.second.first) / 1000, c.nx[c.ea[f.second.second]] * 0.1, c.nz[c.ea[f.second.second]] * 0.1);
    });
    m_script.add("places", [this](const Script::Arguments& a) { // part of a name: where that place is
        for (const Place& p : m_map.places())
            if (a.empty() || p.english.find(a[0]) != std::string::npos) log::info("%s, %s (%s): %.0f %.0f", p.name.c_str(), p.english.c_str(), p.kind.c_str(), p.x, p.z);
    });
    m_script.add("open", [this](const Script::Arguments& a) { // left door, right door, hood, trunk, rear left door, rear right door: 0..1
        m_foot.want = {{Script::number(a, 0), Script::number(a, 1)}, Script::number(a, 2), Script::number(a, 3), {Script::number(a, 4), Script::number(a, 5)}};
    });
    m_script.add("foot", [this](const Script::Arguments& a) { // leave [side] | enter | walk x y [run] | stop | look yaw pitch zoom | hold 0|1 | menu | choose n | at x z heading | who name
        const std::string what = a.empty() ? "" : a[0];
        if (what == "leave") leaveCar(int(Script::number(a, 1)));
        if (what == "enter") enterCar();
        if (what == "walk" || what == "stop") m_haveWalk = true, m_testWalk = {Script::number(a, 1), Script::number(a, 2)}, m_testRun = Script::number(a, 3) > 0;
        if (what == "look") m_foot.turnCamera(radians(Script::number(a, 1)));
        if (what == "hold") m_testHold = Script::number(a, 1) > 0;
        if (what == "menu") m_controls.press(Action::Interact);
        if (what == "use") m_controls.press(Action::Use);
        if (what == "in" && m_testVenue) { // place in the building: x z, heading against the road
            const DVec3 p = m_world.places().world(*m_testVenue, {Script::number(a, 1), 0.1f, Script::number(a, 2)});
            m_cameraOnCar = m_running = true;
            m_foot.put(m_vehicle, p, wrapAngle(kPi - m_testVenue->yaw - radians(Script::number(a, 3))));
        }
        if (what == "pump" && !m_pumps.empty()) m_cameraOnCar = m_running = true, m_foot.put(m_vehicle, m_pumps[size_t(Script::number(a, 1))].stand, m_pumps[size_t(Script::number(a, 1))].heading);
        if (what == "filler") {
            Vec3 out;
            const DVec3 p = filler(&out) + out * 0.75f;
            m_foot.put(m_vehicle, {p.x, m_foot.feet().y, p.z}, std::atan2(-out.x, out.z));
        }
        if (what == "choose") {
            footChoices();
            for (const FootChoice& c : m_choices) log::info("  %s | %s", c.text.c_str(), c.value.c_str());
            if (const size_t n = size_t(Script::number(a, 1)); n < m_choices.size()) m_choices[n].run();
        }
        if (what == "at") { // place in the space of the car: x z, heading against the car
            const CarPose& p = m_vehicle.pose();
            const Vec3 f = rotate(p.rotation, {0, 0, -1});
            m_foot.put(m_vehicle, p.position + rotate(p.rotation, {Script::number(a, 1), 0.02f, Script::number(a, 2)}), std::atan2(f.x, -f.z) + radians(Script::number(a, 3)));
        }
        if (what == "who" && a.size() > 1) m_foot.choose(m_people.person(a[1]));
        if (what == "state") log::info("on foot: stage %d, feet %.2f %.2f %.2f, %.2f m/s, %d steps, heat %.2f", int(m_foot.stage()), m_foot.feet().x, m_foot.feet().y, m_foot.feet().z, double(m_foot.speed()), m_foot.steps, double(m_vehicle.heat));
    });
    m_script.add("trace", [this](const Script::Arguments& a) { // begins to write down every step of the physics; with a path: saves it
        if (a.empty()) {
            m_trace.clear();
            m_vehicle.trace = &m_trace;
            return;
        }
        std::string t = "time,way,speed,height,pitch,roll,up,t0,t1,t2,t3,g0,g1,g2,g3,l0,l1,l2,l3\n";
        for (const VehicleSystem::Trace& r : m_trace) {
            t += format("%.4f,%.3f,%.3f,%.4f,%.5f,%.5f,%.4f", double(r.time), double(r.way), double(r.speed), double(r.height), double(r.pitch), double(r.roll), double(r.up));
            for (const float* f : {r.travel, r.ground, r.load})
                for (int i = 0; i < 4; i++) t += format(",%.4f", double(f[i]));
            t += "\n";
        }
        files::writeSafely(a[0], t.data(), t.size());
        m_vehicle.trace = nullptr;
    });
    m_script.add("state", [this](const Script::Arguments&) { // where the car is and what it does
        const VehiclePhysics& p = m_vehicle.physics();
        DVec3 q = p.position();
        if (m_audio.running()) log::info("sound: %s, mixing takes %.1f %% of the time, %d interruptions", m_audio.heard() ? m_audio.device().c_str() : "no loudspeaker", double(m_audio.load().share * 100), m_audio.load().interruptions);
        if (m_rivals.present()) log::info("%s", m_rivals.report().c_str());
        log::info("squares: %d, waiting %d, loaded %.0f %%", m_world.statistics().squares, m_world.statistics().waiting, double(m_world.loaded() * 100));
        log::info("exhaust: %d flames, %d pops and bangs heard", m_effects.bangs(), EngineSound::popped.load());
        const WheelState& rear = p.wheel(2);
        log::info("%d particles, wheel on ground %d, load %.0f N, slides %.1f m/s", m_particles.count(), int(rear.contact.ground), double(rear.load), double(rear.slide));
        log::info("car at %.1f %.2f %.1f, %.1f km/h, gear %d, %.0f rpm, boost %.2f, %d wheels down, %.2f m from the road edge, driven %.0f m, %.2f m off the line, physics %.2f ms", q.x, q.y, q.z, double(p.speed() * 3.6f),
                  p.gearbox().gear(), double(p.engine().rpm()), double(p.engine().boost()), p.wheelsOnGround(), double(m_vehicle.ground().toRoad(q.x, q.z)), double(m_testDriver.driven()), double(m_testDriver.worst()), double(m_physicsTime));
    });
    m_script.add("orbit", [this](const Script::Arguments& a) { // angle distance height [field of view] [height of the target] [1: goes on from the last picture, for films]: around the car, 0 = from the front
        float angle = radians(Script::number(a, 0)), distance = Script::number(a, 1, 6), fov = Script::number(a, 3, 35);
        Vec3 f = rotate(m_vehicle.pose().rotation, {0, 0, -1}), flat = normalize(Vec3{f.x, 0, f.z}), right{-flat.z, 0, flat.x};
        DVec3 p = m_vehicle.pose().position + (flat * std::cos(angle) + right * std::sin(angle)) * distance + Vec3{0, Script::number(a, 2, 1.4f), 0};
        p.y = std::max(p.y, m_world.surface(p.x, p.z).height + 0.15);
        Vec3 d = normalize((m_vehicle.pose().position + Vec3{0, Script::number(a, 4, 0.62f), 0}) - p);
        m_input.camera.position = p;
        m_yaw = std::atan2(d.x, -d.z);
        m_pitch = std::asin(d.y);
        m_input.camera.fovY = radians(fov);
        if (Script::number(a, 5) == 0) m_cut = true;
        m_cameraOnCar = false;
    });
    m_script.add("rig", [this](const Script::Arguments& a) { // mode, place x y z, target x y z, view, the same seven for the end, frames, shake: see Rig; without numbers: off
        m_rig = Rig();
        if (a.empty()) return;
        m_rig.mode = int(Script::number(a, 0));
        for (int k = 0; k < 2; k++) {
            const size_t i = 1 + size_t(k) * 7;
            m_rig.from[k] = {Script::real(a, i), Script::real(a, i + 1), Script::real(a, i + 2)}, m_rig.to[k] = {Script::real(a, i + 3), Script::real(a, i + 4), Script::real(a, i + 5)};
            m_rig.fov[k] = Script::number(a, i + 6, 50);
        }
        m_rig.frames = int(Script::number(a, 15, 1)), m_rig.shake = Script::number(a, 16);
        if (m_rig.mode < 2) m_view.view = CameraView(1), m_cameraOnCar = true;
    });
    m_script.add("inside", [this](const Script::Arguments& a) { // [turn] [pitch] [field of view] [x y z]: the eyes of the driver
        Vec3 eye = seat().eye;
        if (a.size() >= 6) eye = {Script::number(a, 3), Script::number(a, 4), Script::number(a, 5)};
        Vec3 f = rotate(m_vehicle.pose().rotation, {0, 0, -1});
        m_input.camera.position = m_vehicle.pose().position + rotate(m_vehicle.pose().rotation, eye);
        m_yaw = std::atan2(f.x, -f.z) + radians(Script::number(a, 0));
        m_pitch = std::asin(f.y) + radians(Script::number(a, 1));
        m_input.camera.fovY = radians(Script::number(a, 2, 58));
        m_input.camera.zNear = 0.05f;
        m_cut = true;
        m_cameraOnCar = false;
    });
    m_script.add("lamps", [this](const Script::Arguments& a) { // day low high brake rear reverse left right cabin
        CarLamps& l = m_testLamps;
        float* v[] = {&l.day, &l.low, &l.high, &l.brake, &l.rear, &l.reverse, &l.left, &l.right, &l.cabin};
        m_haveTestLamps = !a.empty();
        for (size_t i = 0; i < std::size(v) && i < a.size(); i++) *v[i] = Script::number(a, i);
    });
    m_script.add("time", [this](const Script::Arguments& a) { m_progress.hour = Script::number(a, 0, 10.5f); });
    m_script.add("day", [this](const Script::Arguments& a) { m_progress.day = int(Script::number(a, 0, 172)); });
    m_script.add("haze", [this](const Script::Arguments& a) { m_weather.setHaze(Script::number(a, 0, 1)); });
    m_script.add("clouds", [this](const Script::Arguments& a) { m_weather.freeze(true), m_weather.edit().cloudCover = Script::number(a, 0, 0.35f); });
    m_script.add("wet", [this](const Script::Arguments& a) {
        m_weather.freeze(true);
        m_weather.edit().wetness = Script::number(a, 0);
        m_weather.edit().puddles = Script::number(a, 1);
        m_weather.edit().rain = Script::number(a, 2);
    });
    m_script.add("season", [this](const Script::Arguments& a) { m_weather.edit().season = {Script::number(a, 0), Script::number(a, 1), Script::number(a, 2), Script::number(a, 3)}; });
    m_script.add("preset", [this](const Script::Arguments& a) { // quality of the graphics as in the settings
        m_settings.screen.preset = int(Script::number(a, 0, 2));
        m_settings.graphics = graphicsPreset(m_settings.screen.preset);
        m_renderer.setSettings(m_settings.graphics);
        m_world.setViewDistance(m_settings.graphics.viewDistance);
        m_world.setPlantDetail(m_settings.graphics.vegetation);
    });
    m_script.add("host", [this](const Script::Arguments& a) { // name: opens a room in this network
        m_online.host(a.empty() ? "Host" : a[0], packLook(m_shown), {m_progress.hour, m_progress.timeSpeed, uint16_t(m_progress.day), uint8_t(m_progress.weather)}, false);
    });
    m_script.add("join", [this](const Script::Arguments& a) { m_online.join(a.empty() ? "127.0.0.1" : a[0], a.size() > 1 ? a[1] : "Guest", packLook(m_shown)); }); // address name
    m_script.add("leave", [this](const Script::Arguments&) { m_online.leave(); });
    m_script.add("say", [this](const Script::Arguments& a) {
        std::string t;
        for (const std::string& w : a) t += (t.empty() ? "" : " ") + w;
        m_online.client.say(t);
    });
    m_script.add("race", [this](const Script::Arguments& a) { // offer | join | quit
        if (a.empty() || a[0] == "offer") m_online.race = OnlinePlay::Wish::Near;
        else if (a[0] == "target") m_online.race = OnlinePlay::Wish::ToTarget;
        else if (a[0] == "join") m_online.client.joinRace();
        else m_online.client.quitRace();
    });
    m_script.add("online", [this](const Script::Arguments&) {
        const online::Race& r = m_online.client.race();
        log::info("online: phase %d, number %d, ping %.0f ms, %zu others, race phase %d with %zu, %.1f s, way %.0f m, own place %.1f %.1f, %.0f km/h", int(m_online.client.phase()), m_online.client.id(), double(m_online.client.ping()), m_online.client.others().size(), int(r.phase), r.drivers.size(), double(m_online.client.untilRace()), double(m_online.raceWay), m_vehicle.pose().position.x, m_vehicle.pose().position.z, double(m_vehicle.physics().speed() * 3.6f));
        for (const auto& [id, q] : m_remotes) log::info("  %d %s: %s at %.1f %.1f, %.1f km/h, %s%s", int(id), q.name.c_str(), q.look.id.c_str(), q.pose.position.x, q.pose.position.z, double(q.speed * 3.6f), q.body != UINT32_MAX ? "solid" : "ghost", q.detail >= 0 ? ", detailed" : "");
        for (const online::Race::Driver& d : r.drivers) log::info("  race: %s %.2f s%s", d.name.c_str(), double(d.time) / 1000, d.out ? " out" : "");
        for (const auto& l : m_online.chat) log::info("  chat: %s%s%s", l.name.c_str(), l.room ? "" : ": ", l.text.c_str());
    });
    m_script.add("text", [this](const Script::Arguments& a) { // as if it came from the keyboard
        static std::string t;
        t = a.empty() ? "" : a[0];
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.text = t.c_str();
        m_controls.event(e);
    });
    m_script.add("key", [](const Script::Arguments& a) { // enter esc backspace, or the name of a key: as if it was pressed
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = a.empty() || a[0] == "enter" ? SDL_SCANCODE_RETURN : (a[0] == "esc" ? SDL_SCANCODE_ESCAPE : SDL_GetScancodeFromName(a[0].c_str()));
        e.key.down = true;
        SDL_PushEvent(&e);
    });
    m_script.add("where", [this](const Script::Arguments& a) { log::info("where %s: state %d, page %d, small menu %d", a.empty() ? "" : a[0].c_str(), int(m_state), m_ui.isOpen() ? int(m_ui.page()) : 0, int(m_footMenu)); });
    m_script.add("analysis", [this](const Script::Arguments& a) { m_settings.view.analysis = Script::number(a, 0, 1) != 0; });
    m_script.add("wear", [this](const Script::Arguments& a) { // percent, of all tyres
        for (int i = 0; i < 4; i++) m_garage.active().tyres[size_t(i)] = float(Script::number(a, 0, 0)) / 100, m_vehicle.physics().setWear(i, float(Script::number(a, 0, 0)) / 100);
    });
    m_script.add("showopen", [this](const Script::Arguments& a) { m_ui.showOpen = Script::number(a, 0, 1) > 0; }); // the button of the dealer that opens the car on show
    m_script.add("debug", [this](const Script::Arguments& a) { m_input.debugView = uint32_t(Script::number(a, 0)); });
    m_script.add("wait", [this](const Script::Arguments& a) { m_script.waitFrames(int(Script::number(a, 0, 1))); });
    m_script.add("shot", [this](const Script::Arguments& a) {
        if (!a.empty()) m_shotRequest = a[0];
        if (m_input.film) m_script.endFrame(); // one picture after the other
        else m_script.waitFrames(1);
    });
    m_script.add("raw", [this](const Script::Arguments& a) { // the light of the last frame, for tools: width, height, exposure, four half floats for every point
        Texture& t = m_renderer.light();
        uint32_t pitch = 0;
        const std::vector<uint8_t> p = m_device.readBack(t, pitch);
        const float head[4] = {float(t.desc.width), float(t.desc.height), m_renderer.constants().exposure, 0};
        std::vector<uint8_t> file(sizeof head);
        memcpy(file.data(), head, sizeof head);
        for (uint32_t y = 0; y < t.desc.height; y++) file.insert(file.end(), p.begin() + y * pitch, p.begin() + y * pitch + t.desc.width * 8);
        if (!a.empty()) files::writeSafely(a[0], file.data(), file.size());
    });
    m_script.add("hdr", [this](const Script::Arguments& a) { m_device.setHdr(Script::number(a, 0, 1) > 0.5f, true); });
    m_script.add("speed", [this](const Script::Arguments&) {
        for (const GpuTiming& t : m_device.timings()) log::info("%-16s %8.2f ms", t.name, double(t.milliseconds));
        const WorldStatistics& s = m_world.statistics();
        log::info("exposure %g, sun %.2f %.2f %.2f, light %.1f %.1f %.1f", double(m_renderer.constants().exposure), double(m_renderer.constants().sunDir.x),
                  double(m_renderer.constants().sunDir.y), double(m_renderer.constants().sunDir.z), double(m_renderer.constants().sunColour.x),
                  double(m_renderer.constants().sunColour.y), double(m_renderer.constants().sunColour.z));
        log::info("%d squares, %d waiting, %d draw calls, %.2f million triangles, %d hidden", s.squares, s.waiting, s.drawCalls, double(s.triangles) / 1e6, s.hiddenSquares);
    });
    m_script.add("roads", [this](const Script::Arguments&) {
        NetworkReport r = m_world.roads().validate();
        log::info("road network: %u junctions, %u roads, %.0f km, %.1f %% joined together, %u groups, %u dead ends, %u broken", r.junctions, r.roads, r.kilometres,
                  r.connectedKilometres / r.kilometres * 100, r.groups, r.deadEnds, r.brokenLinks);
    });
    m_script.add("weather", [this](const Script::Arguments& a) { m_weather.set(Weather(std::clamp(int(Script::number(a, 0)), 0, 7)), true); });
    m_script.add("play", [this](const Script::Arguments&) { enterGame(); }); // from here on as for a player
    m_script.add("page", [this](const Script::Arguments& a) { // opens a page of the menu
        m_showUi = true;
        m_ui.black(0);
        if (Script::number(a, 0) > 0) m_ui.open(UIManager::Page(int(Script::number(a, 0))));
        else m_ui.close();
    });
    m_script.add("hud", [this](const Script::Arguments& a) { m_showUi = Script::number(a, 0, 1) > 0, m_ui.black(0); });
    m_script.add("language", [this](const Script::Arguments& a) { m_settings.language = int(Script::number(a, 0)); });
    m_script.add("nav", [this](const Script::Arguments& a) { // x y accept back: one step in the menu
        m_controls.menu.x = int(Script::number(a, 0));
        m_controls.menu.y = int(Script::number(a, 1));
        m_controls.menu.accept = Script::number(a, 2) > 0;
        m_controls.menu.back = Script::number(a, 3) > 0;
        m_controls.menu.zoom = Script::number(a, 4);
        m_script.waitFrames(1);
    });
    m_script.add("vehicle", [this](const Script::Arguments& a) { // id of a car [paint] [leather]
        if (a.empty() || !m_catalogue.has(a[0])) return log::warn("no such car");
        showCar({a[0], int(Script::number(a, 1)), int(Script::number(a, 2)), {}, {}});
    });
    m_script.add("dent", [this](const Script::Arguments& a) { // place x y z, way into the car x y z, m/s [half width of the obstacle]
        if (a.size() < 7) return log::warn("dent x y z  wx wy wz  speed [half width]");
        const Vec3 way{Script::number(a, 3), Script::number(a, 4), Script::number(a, 5)};
        crash({Script::number(a, 0), Script::number(a, 1), Script::number(a, 2)}, normalize(Vec3{-way.z, 0, way.x}) * Script::number(a, 7), way, Script::number(a, 6));
    });
    m_script.add("repair", [this](const Script::Arguments&) {
        m_shown.damage.repair();
        m_garage.active().damage.repair();
        m_garage.active().condition = m_vehicle.condition = 1;
        showCar(m_shown);
        m_wreck.clear();
    });
    m_script.add("tune", [this](const Script::Arguments& a) { // name of a place, number of the option, ...
        CarLook look = m_shown;
        for (size_t i = 0; i + 1 < a.size(); i += 2)
            for (int k = 0; k < kTunes; k++)
                if (a[i] == tunePlace(Tune(k)).id) look.tuning[Tune(k)] = std::clamp(int(Script::number(a, i + 1)), 0, int(tunePlace(Tune(k)).options.size()) - 1);
        showCar(look);
    });
    m_script.add("music", [this](const Script::Arguments& a) { m_testSong = int(Script::number(a, 0)); }); // number of the song
    m_script.add("beat", [this](const Script::Arguments& a) { m_testBeat = Script::number(a, 0); });       // 0..1: for pictures without sound
    m_script.add("mode", [this](const Script::Arguments& a) { beginMode(int(Script::number(a, 0, 1)), true); });
    m_script.add("own", [this](const Script::Arguments& a) { // id of a car of the garage: the player drives this one from now on
        for (size_t i = 0; !a.empty() && i < m_garage.cars().size(); i++)
            if (m_garage.cars()[i].id == a[0]) m_garage.use(int(i)), showCar({a[0], m_garage.active().paint, m_garage.active().leather, m_garage.active().tuning, m_garage.active().damage});
    });
    m_script.add("money", [this](const Script::Arguments& a) { m_garage.earn(Script::real(a, 0), "test"); });
    m_script.add("offers", [this](const Script::Arguments&) { // makes offers and writes them
        m_missions.look(m_vehicle.pose().position, m_garage.worth());
        for (int i = 0; i < 1200 && m_missions.looking(); i++) SDL_Delay(50), m_missions.collect();
        for (const Job& j : m_missions.offers())
            log::info("offer %d: %s, from %s to %s, %.0f m + %.0f m, %d euro, calm %.0f s, %zu turns", int(j.kind), j.cargo.c_str(), j.from.c_str(), j.to.c_str(), double(j.approach), double(j.route->length), j.pay, double(j.route->time), j.route->turns.size());
    });
    m_script.add("contest", [this](const Script::Arguments& a) { // [km/h] [m/s2]: tests: takes the first race with others, stands at its start and drives by itself
        const auto& all = m_missions.offers();
        for (size_t k = 0; k < all.size(); k++)
            if (all[k].kind == JobKind::Race && all[k].rivals > 0) {
                m_missions.accept(k, m_navigation);
                m_vehicle.reset({m_missions.job().x, m_world.surface(m_missions.job().x, m_missions.job().z).height, m_missions.job().z}, 0);
                m_running = m_auto = m_cameraOnCar = true;
                m_autoLimit = Script::number(a, 0, 120), m_autoBend = Script::number(a, 1, 5);
                m_autoRoute = nullptr;
                return log::info("contest %zu: %s with %d rivals", k, m_missions.job().to.c_str(), m_missions.job().rivals);
            }
        log::info("no race with rivals here");
    });
    m_script.add("job", [this](const Script::Arguments& a) { m_missions.accept(size_t(Script::number(a, 0)), m_navigation); });
    m_script.add("work", [this](const Script::Arguments& a) { // tests: the car does job number a by itself. [km/h] [sideways m/s2]
        m_missions.accept(size_t(Script::number(a, 0)), m_navigation);
        m_autoLimit = Script::number(a, 1, 60);
        m_autoBend = Script::number(a, 2, 3);
        m_running = m_auto = m_cameraOnCar = true;
        m_autoRoute = nullptr;
    });
    m_script.add("until", [this](const Script::Arguments& a) { // waits until the job is done, at most so many frames
        if (m_missions.active() && m_waited < int(Script::number(a, 0, 100000))) {
            if (++m_waited % 4000 == 0) log::info("%.0f m of the way, %.0f m beside it, %.0f km/h, %.0f m left, throttle %.2f, brake %.2f, engine %d, gear %d", double(m_navigation.driven()), double(m_navigation.beside()), double(m_vehicle.physics().speed() * 3.6f), double(m_navigation.left()), double(m_vehicle.throttlePedal()), double(m_vehicle.brakePedal()), int(m_vehicle.physics().engine().running()), m_vehicle.physics().gearbox().gear());
            m_script.again();
        }
        else m_waited = 0;
    });
    m_script.add("pump", [this](const Script::Arguments& a) { // tests: beside the nearest petrol pump that is loaded, tank at a %
        auto list = m_world.findObjects(gr::I_FUEL, m_vehicle.pose().position);
        if (DVec3 at; list.empty() && m_world.places().nearestFuel(m_vehicle.pose().position, at)) {
            loadWorldAround(at);
            m_vehicle.reset(at, 0);
            list = m_world.findObjects(gr::I_FUEL, at);
        }
        if (list.empty()) return log::warn("no petrol station near here");
        const auto& f = list[0];
        const float s = std::sin(f.yaw), c = std::cos(f.yaw); // beside the pumps, on the side of the road
        const DVec3 q = f.place + Vec3{c * -2.6f + s * 2.45f, 0, s * 2.6f + c * 2.45f};
        m_vehicle.reset({q.x, f.place.y, q.z}, std::atan2(c, s));
        m_cameraOnCar = true;
        m_vehicle.fuel = m_garage.active().fuel = Script::number(a, 0, 20) / 100;
        m_running = true;
        log::info("petrol station at %.0f %.0f", f.place.x, f.place.z);
    });
    m_script.add("travel", [this](const Script::Arguments& a) { // x z [km/h] [m/s2]: tests: the car drives there by itself
        m_navigation.go(Script::real(a, 0), Script::real(a, 1), "test");
        m_autoLimit = Script::number(a, 2, 120);
        m_autoBend = Script::number(a, 3, 3);
        m_running = m_auto = m_cameraOnCar = true;
        m_autoRoute = nullptr;
        m_waited = 0;
    });
    m_script.add("arrive", [this](const Script::Arguments& a) { // waits until the car is there, at most so many frames
        const bool there = m_navigation.route() && m_navigation.left() < 150;
        if (!there && !m_navigation.failed() && ++m_waited < int(Script::number(a, 0, 100000))) {
            if (m_waited % 500 == 0) log::info("%.0f %.0f %.1f: gear %d, throttle %.2f, brake %.2f, %.1f of %.1f km, %.0f m beside it, %.0f km/h", m_vehicle.pose().position.x, m_vehicle.pose().position.z, m_vehicle.pose().position.y, m_vehicle.physics().gearbox().gear(), double(m_vehicle.throttlePedal()), double(m_vehicle.brakePedal()), double(m_navigation.driven() / 1000), m_navigation.route() ? double(m_navigation.route()->length / 1000) : 0.0, double(m_navigation.beside()), double(m_vehicle.physics().speed() * 3.6f));
            return m_script.again();
        }
        log::info("%s after %.1f minutes of driving", there ? "arrived" : "NOT there", m_travelTime / 60);
    });
    m_script.add("jump", [this](const Script::Arguments&) { // tests: to the end of the way
        if (const Route* r = m_navigation.route()) {
            const float all = r->length;
            const DVec3 end{r->end.x, 0, r->end.z};
            if (m_missions.closedRoad()) loadWorldAround(end), placeOnRoad(end.x, end.z, 0, true); // the others go on
            else go(end.x, end.z, 0, false);
            m_navigation.jump(all - 6);
        }
    });
    m_script.add("quit", [this](const Script::Arguments&) { m_quit = true; });
}

} // namespace gcs

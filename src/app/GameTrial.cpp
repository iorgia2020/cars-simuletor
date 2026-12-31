// Test drive: a car of the dealer (or of the collection) for some minutes, before it is bought
#include "app/Game.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

namespace {
constexpr float kLast = 75; // s before the end: the way back is shown
}

void Game::takeActive() { // the car in the world gets the values of the one in the garage
    const OwnedCar& c = m_garage.active();
    showCar(activeLook());
    m_vehicle.fuel = c.fuel, m_vehicle.odometer = c.kilometres, m_vehicle.condition = c.condition, m_vehicle.heat = 0;
    for (int i = 0; i < 4; i++) m_vehicle.physics().setWear(i, c.tyres[size_t(i)]);
}

bool Game::startTrial(const std::string& id, int paint) {
    if (!m_vehicle.ready() || !m_catalogue.has(id) || m_garage.trying()) return false;
    if (m_missions.active() || m_tale.stage != Tale::Stage::None) {
        m_ui.message(tr("Τελείωσε πρώτα τη δουλειά που έχεις", "Finish the job you have first"), 4);
        return false;
    }
    m_trial = TestDrive();
    m_trial.on = true, m_trial.id = id, m_trial.paint = paint;
    const CarPose& p = m_vehicle.pose();
    const Vec3 f = rotate(p.rotation, {0, 0, -1});
    m_home = p.position, m_homeHeading = std::atan2(f.x, -f.z);
    m_trialVenue = m_state == State::Shop && m_shopKind == 1 ? m_venue : nullptr;
    m_rivals.clear();
    m_navigation.stop();
    m_ui.look = CarLook();
    m_garage.lend(id, paint);
    takeActive();
    if (m_trialVenue) {
        const VenueSpot s = m_world.places().spot(*m_trialVenue, "delivery");
        m_vehicle.reset(s.place, s.heading);
    }
    jumped();
    seatAgain();
    m_trialLast = m_vehicle.pose().position;
    enter(State::Driving);
    m_firstDrive = false;
    m_vehicle.startEngine();
    m_vehicle.select(Selector::Drive);
    m_ui.black(1);
    m_ui.message(tr("Test drive! Έχεις 5 λεπτά, δωρεάν. Αν το χτυπήσεις, πληρώνεις μέχρι ", "Test drive! You have 5 minutes, free of charge. If you damage it you pay up to ") + format("%.0f €", GarageSystem::kExcess), 7);
    log::info("test drive: %s%s", id.c_str(), m_trialVenue ? (" from " + m_trialVenue->name).c_str() : "");
    return true;
}

void Game::trialStep(float dt) { // while driving
    TestDrive& t = m_trial;
    if (!t.on) return;
    const VehiclePhysics& p = m_vehicle.physics();
    const float v = std::fabs(p.speed()) * 3.6f;
    const DVec3 at = p.position();
    const float step = float(std::hypot(at.x - m_trialLast.x, at.z - m_trialLast.z));
    if (step < 30) t.metres += step;
    m_trialLast = at;
    t.top = std::max(t.top, v);
    if (v < 1) t.clock = 0, t.ready = true;
    else if (t.ready) {
        t.clock += dt;
        if (v >= 100) t.ready = false, t.best = t.best > 0 ? std::min(t.best, t.clock) : t.clock;
    }
    const float before = t.left;
    t.left -= dt;
    if (before >= kLast && t.left < kLast) {
        m_ui.message(tr("Το test drive τελειώνει σε λίγο", "The test drive ends soon"), 5);
        if (m_trialVenue && !m_navigation.active()) {
            const VenueSpot s = m_world.places().spot(*m_trialVenue, "delivery");
            m_navigation.go(s.place.x, s.place.z, tr("Αντιπροσωπεία", "Car dealer"));
        }
    }
    const bool back = m_trialVenue && t.metres > 400 && v < 2 && m_world.places().on(at) == m_trialVenue;
    if (t.left <= 0 || back) endTrial(true);
}

// home: the player goes back to where it began, and is asked how it was. Otherwise only the car is given back
void Game::endTrial(bool home) {
    if (!m_trial.on) return;
    m_trial.on = false;
    TestDrive done = m_trial;
    done.fee = m_garage.giveBack(m_catalogue.get(done.id).title);
    m_ui.trial = done;
    m_ui.message("", 0);
    m_navigation.stop();
    log::info("test drive over: %s, %.0f s left, %.0f m, %.0f km/h, 0-100 %.1f s, damage %.0f euro", done.id.c_str(), double(done.left), double(done.metres), double(done.top), double(done.best), done.fee);
    const gr::Venue* v = m_trialVenue;
    m_trialVenue = nullptr;
    takeActive();
    if (length(m_vehicle.pose().position - m_home) > 60) loadWorldAround(m_home, 0, 1, m_state != State::Test);
    jumped();
    m_vehicle.reset(m_home, m_homeHeading);
    m_vehicle.physics().engine().reset(false);
    m_vehicle.select(Selector::Park);
    seatAgain();
    m_traffic.clear();
    m_police.clear();
    m_cut = true;
    m_lastTick = SDL_GetTicksNS();
    if (!home) return;
    m_ui.black(1);
    if (v) {
        const VenueSpot s = m_world.places().spot(*v, "talk");
        m_foot.put(m_vehicle, s.place, s.heading);
        setVenue(v);
        openShop(done.id);
        m_ui.trialOver(m_catalogue, done);
        say("dealer", Moment::Offer, AudioScene::Talk::World, 102);
    } else {
        enter(State::Paused);
        m_ui.trialOver(m_catalogue, done);
    }
    save();
}

} // namespace gcs

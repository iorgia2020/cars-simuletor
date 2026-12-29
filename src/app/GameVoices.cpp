// People speak: in the scenes of the story, over the telephone, at the counter, in the seat beside, over the loudspeaker of the police
#include "activities/Discoveries.h"
#include "app/Game.h"
#include "core/Files.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

namespace {
double flat(DVec3 a, DVec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
// numbers of the people in the picture, see showPeople()
constexpr uint32_t kStaff = 101, kAttendant = 150, kScene = 300, kPassenger = 1, kPolice = 2, kRival = 3;
} // namespace

void Game::loadVoices() {
    for (int k = 0; k < 2; k++)
        if (!m_voices[k].load(files::data(k ? "voices/english.bin" : "voices/greek.bin"))) log::warn("voices: %s is missing", k ? "english.bin" : "greek.bin");
    log::info("voices: %d Greek lines, %d English lines", int(m_voices[0].size()), int(m_voices[1].size()));
}

Bystander* Game::somebody(uint32_t number) {
    if (number >= kStaff && number < kStaff + m_staff.size()) return m_staff[number - kStaff].there() ? &m_staff[number - kStaff] : nullptr;
    if (number == kAttendant) return m_attendant.there() ? &m_attendant : nullptr;
    if (number >= 0x20000000u) return inCrowd(number);
    if (number >= kScene)
        for (auto& [who, b] : m_scene.people)
            if (uint32_t(who) == number - kScene) return &b;
    return nullptr;
}

float Game::say(const std::string& voice, const char* greek, const char* english, AudioScene::Talk::Way way, uint32_t who, float level) {
    const bool en = std::string(tr("g", "e")) == "e";
    const SpeechPtr s = m_voices[en].get(voice, en ? english : greek);
    if (!s) return 0;
    Bystander* b = somebody(who);
    size_t slot = 0;
    for (size_t i = 0; i < m_talks.size(); i++) // the same person stops the old sentence; otherwise the one that is over
        if (m_talks[i].who == who && m_talks[i].way == way) slot = i, i = m_talks.size();
        else if (m_talks[i].left < m_talks[slot].left) slot = i;
    m_talks[slot] = {s, ++m_talkNumber, way, who, level, s->seconds()};
    if (b) b->speak(s);
    if (!m_script.finished()) log::info("voice: %s says \"%s\", %.1f s", voice.c_str(), en ? english : greek, double(s->seconds()));
    return s->seconds();
}

float Game::say(const std::string& voice, Moment m, AudioScene::Talk::Way way, uint32_t who, float level) {
    const TalkLine* l = m_picker.pick(voice, m);
    if (!l) return 0;
    const float seconds = say(voice, l->greek, l->english, way, who, level);
    if (seconds > 0 && way != AudioScene::Talk::Near) m_ui.says(tr(l->greek, l->english), seconds + 0.4f);
    return seconds;
}

void Game::hush() {
    for (Talking& t : m_talks) t = {nullptr, ++m_talkNumber, t.way, 0, 0, 0};
    m_ui.says("", 0);
}

bool Game::anybodySpeaks() const {
    for (const Talking& t : m_talks)
        if (t.left > 0) return true;
    return false;
}

void Game::sceneVoice() { // the line of this shot
    SceneRun& s = m_scene;
    hush();
    s.voiced = 0;
    const StoryLine& l = s.scene->lines[std::min(s.line, s.scene->lines.size() - 1)];
    bool here = false;
    for (auto& [who, b] : s.people) {
        b.speak(nullptr);
        here |= who == l.who;
    }
    using T = AudioScene::Talk;
    s.voiced = say(storyVoice(l.who), l.greek, l.english, here ? T::World : (l.who == Who::Nobody || l.who == Who::You ? T::Near : T::Phone), here ? kScene + uint32_t(l.who) : 0, here ? 1.0f : 0.8f);
}

void Game::voices(float dt) {
    const bool paused = m_state == State::Paused || m_state == State::Menu;
    if (!paused)
        for (Talking& t : m_talks) t.left = std::max(t.left - dt, 0.0f);
    if (m_state == State::Menu) return hush();
    if (paused || m_state == State::Scene || !m_vehicle.ready()) return;
    using T = AudioScene::Talk;
    const DVec3 me = player(), eyes = m_foot.outside() ? m_foot.feet() + Vec3{0, 1.62f, 0} : m_input.camera.position;
    const bool walks = m_foot.outside() && m_state != State::Shop;
    m_talkWait = std::max(m_talkWait - dt, 0.0f);
    const float hour = m_progress.hour;
    auto greet = [&](const char* voice, uint32_t who) {
        const Moment m = hour > 4 && hour < 11.5f ? Moment::Morning : (hour > 18.5f || hour <= 4 ? Moment::Evening : Moment::Welcome);
        if (m_greetings++ % 2 == 0 && say(voice, m, T::World, who) > 0) return;
        say(voice, Moment::Welcome, T::World, who);
    };

    // At a counter
    const bool dealer = m_venue && m_venue->kind == int(VenueKind::Dealer);
    static const char* const names[2][3] = {{"woman", "mechanic", "mechanic"}, {"saleswoman", "dealer", ""}};
    m_apart = m_venue ? 0 : m_apart + dt;
    if (m_apart > 90) m_met = 0; // comes back later: says hello again
    if (m_venue && (std::fabs(m_venue->x - m_talkVenue.x) > 1 || std::fabs(m_venue->z - m_talkVenue.z) > 1)) m_talkVenue = {m_venue->x, 0, m_venue->z}, m_met = 0, m_chats = 0, m_idle = 0; // another one
    const Bystander* close = nullptr;
    int nearest = -1;
    for (int i = 0; i < 3; i++) {
        Bystander& b = m_staff[size_t(i)];
        if (!b.there()) continue;
        const double far = flat(b.feet(), me);
        b.watch(walks && far < 7 ? &eyes : nullptr);
        if (walks && far < 3.4 && (!close || far < flat(close->feet(), me))) close = &b, nearest = i;
    }
    if (m_attendant.there()) {
        const double far = flat(m_attendant.feet(), me);
        m_attendant.watch(far < 8 ? &eyes : nullptr);
        if (walks && far < 3.4 && !close) close = &m_attendant, nearest = 3;
        const bool arrives = far < 16 && !walks && std::fabs(m_vehicle.physics().speed()) < 0.6f;
        if (!m_metAttendant && !m_fuel.who && (arrives || (walks && far < 3)) && !anybodySpeaks()) m_metAttendant = true, greet("mechanic", kAttendant), m_talkWait = 9;
        if (far > 60) m_metAttendant = false;
    } else m_metAttendant = false;
    if (close) {
        const DVec3 face = close->mouth() + Vec3{0, 0.05f, 0};
        m_foot.watch(&face);
    } else m_foot.watch(nullptr);
    if (nearest >= 0 && nearest < 3) {
        const uint32_t who = kStaff + uint32_t(nearest);
        const char* voice = names[dealer][nearest];
        const bool works = m_job.kind && nearest == 2;
        if (!(m_met & 1u << nearest) && !anybodySpeaks() && !works) {
            m_met |= 1u << nearest;
            greet(voice, who);
            m_idle = 0, m_talkWait = 1.2f;
        } else if (!m_noCar && !dealer && nearest == 0 && !m_job.kind && !anybodySpeaks() && m_talkWait <= 0 && m_world.places().on(m_vehicle.pose().position) != m_venue) {
            m_noCar = true;
            say(voice, Moment::NoCar, T::World, who);
        } else if (!anybodySpeaks() && !works && m_chats < 4) {
            m_idle += dt;
            if (m_idle > 11 + 5 * float(m_chats)) m_idle = 0, m_chats++, say(voice, Moment::Idle, T::World, who);
        }
        m_talkedTo = nearest;
    } else if (m_talkedTo >= 0 && m_venue) { // goes away
        Bystander& b = m_staff[size_t(m_talkedTo)];
        if (!b.there() || m_state == State::Shop) {
            if (!b.there()) m_talkedTo = -1;
        } else if (!m_world.places().inside(me) || !walks) {
            if (!anybodySpeaks() && !m_job.kind && flat(b.feet(), me) < 22) say(names[dealer][m_talkedTo], Moment::Bye, T::World, kStaff + uint32_t(m_talkedTo));
            m_talkedTo = -1, m_noCar = false;
        }
    }
    if (!m_venue) m_talkedTo = -1, m_noCar = false;
    if (dealer && walks && !anybodySpeaks() && m_met && m_staff[1].there()) // beside a car
        for (size_t k = 0; k < m_stands.size(); k++)
            if (!m_stands[k].id.empty() && !(m_offered & 1u << k) && flat(me, m_stands[k].place) < 3.2 && m_talkWait <= 0) {
                m_offered |= 1u << k, m_talkWait = 14;
                say("dealer", Moment::Offer, T::World, kStaff + 1);
                break;
            }
    if (!dealer) m_offered = 0;

    // Somebody sits in the car
    const Job& job = m_missions.job();
    const auto phase = m_missions.phase();
    bool aboard = m_missions.active() && phase == MissionSystem::Phase::Under && (job.kind == JobKind::Passenger || job.kind == JobKind::Taxi);
    const int stage = m_missions.stage();
    if (aboard && job.kind == JobKind::Taxi && stage > 0 && job.more[size_t(stage) - 1].pickup) aboard = false; // on the way to somebody
    const char* passenger = (m_rides & 1) ? "passenger2" : "passenger";
    if (aboard && (!m_aboard || stage != m_aboardStage)) {
        if (m_aboard) m_rides++, passenger = (m_rides & 1) ? "passenger2" : "passenger"; // the next one
        say(passenger, Moment::GetIn, T::World, kPassenger, 0.8f);
        m_talkWait = 12;
    } else if (!aboard && m_aboard) {
        if (m_arrived || (m_missions.active() && job.kind == JobKind::Taxi)) say(passenger, Moment::Arrived, T::World, kPassenger, 0.8f);
        m_rides++;
    }
    m_arrived = false;
    m_aboard = aboard, m_aboardStage = stage;
    if (aboard && m_struck.speed > 2.5f && m_bangWait <= 0) say(passenger, Moment::Bang, T::World, kPassenger, 1.0f), m_bangWait = 9, m_talkWait = 9;
    m_bangWait -= dt;
    const float speed = std::fabs(m_vehicle.physics().speed());
    const Vec3 felt = m_vehicle.physics().acceleration();
    m_fear = clamp(m_fear + (std::hypot(felt.x, felt.z) > 6.0f || speed * 3.6f > float(std::max(m_mapView.limit, 50)) * 1.55f ? dt : -dt * 0.5f), 0, 3);
    if (aboard && m_fear > 1.3f && m_talkWait <= 0 && !anybodySpeaks()) say(passenger, Moment::Fast, T::World, kPassenger, 0.9f), m_talkWait = 26, m_fear = 0;

    // Police: the nearest car speaks
    m_policeNear = {};
    double near = 1e9;
    for (const PoliceSystem::Heard& h : m_police.heard())
        if (h.siren && length(h.position - me) < near) near = length(h.position - me), m_policeNear = h.position + Vec3{0, 1.5f, 0};
    m_policeWait -= dt;
    if (near < 42 && m_policeWait <= 0 && !anybodySpeaks()) {
        say("police", m_halted++ ? Moment::More : Moment::Halt, T::World, kPolice, 1.6f);
        m_policeWait = 15;
    }
    if (near > 1e8) m_halted = 0, m_policeWait = std::min(m_policeWait, 1.0f);

    // Rivals: a word before the race and one after it
    const bool line = phase == MissionSystem::Phase::Countdown && isRace(job.kind) && job.rivals > 0 && job.kind != JobKind::Story;
    if (line && !m_atLine) {
        if (job.legend >= 0) {
            const Legend& q = legends()[size_t(job.legend)];
            const float seconds = say(legendVoice(job.legend), q.text, q.textEnglish, T::Phone, kRival, 0.9f);
            if (seconds > 0) m_ui.says(std::string(tr(q.text, q.textEnglish)), seconds + 0.4f);
        } else if (!m_missions.stage()) say(m_rides++ & 2 ? "rival2" : "rival", Moment::Challenge, T::Phone, kRival, 0.9f);
    }
    m_atLine = line;
}

void Game::raceSaid(const MissionSystem::Result& r) {
    if (r.kind == JobKind::Passenger) m_arrived = r.good;
    if (!isRace(r.kind) || r.kind == JobKind::Story || r.kind == JobKind::Legend || !r.last || m_missions.starters < 2) return;
    say(hash32(uint32_t(m_rides++)) & 1 ? "rival2" : "rival", r.win ? Moment::Beaten : Moment::Winner, AudioScene::Talk::Phone, kRival, 0.9f);
}

void Game::talkSound(AudioScene& s) const { // who is heard, and from where
    const DVec3 from = m_input.camera.position;
    const bool shut = s.inside && m_foot.open().door[0] < 0.1f && m_foot.open().door[1] < 0.1f;
    for (size_t i = 0; i < m_talks.size(); i++) {
        const Talking& t = m_talks[i];
        AudioScene::Talk& q = s.talk[i];
        q.speech = t.speech, q.number = t.number, q.way = t.way, q.level = t.level;
        q.hold = m_state == State::Paused || m_state == State::Menu;
        if (t.way != AudioScene::Talk::World) continue;
        DVec3 place = from;
        if (const Bystander* b = const_cast<Game*>(this)->somebody(t.who)) place = b->mouth(), q.dull = shut;
        else if (t.who == kPassenger) place = m_vehicle.pose().position + rotate(m_vehicle.pose().rotation, {0.36f, 1.12f, 0.9f});
        else if (t.who == 4) place = m_waitingVoice, q.dull = shut;
        else if (t.who == kPolice) place = m_policeNear, q.dull = shut;
        q.place = place - from;
    }
    // Steps of others
    float near = 25;
    int steps = 0;
    for (const Bystander& b : m_staff)
        if (b.there()) {
            steps += b.steps();
            if (const float d = length(b.feet() - from); d < near && !b.arrived()) near = d, s.theirPlace = b.feet() - from;
        }
    if (m_attendant.there()) {
        steps += m_attendant.steps();
        if (const float d = length(m_attendant.feet() - from); d < near && !m_attendant.arrived()) near = d, s.theirPlace = m_attendant.feet() - from;
    }
    s.theirSteps = near < 25 ? steps : 0;
}

void Game::portrait() { // the camera before a face
    const Bystander* b = somebody(uint32_t(m_portrait.who));
    DVec3 face = b ? b->mouth() + Vec3{0, 0.05f, 0} : m_foot.feet() + Vec3{0, 1.62f, 0};
    if (m_portrait.far < 0) face = b ? b->feet() + Vec3{0, 1.62f, 0} : face, m_portrait.far = -m_portrait.far;
    float a = (b ? b->heading() : m_foot.heading()) + radians(m_portrait.angle);
    if (m_portrait.car)
        for (const MovingCar& c : m_moving)
            if (c.who == m_portrait.car && c.model >= 0) face = c.position + rotate(fromAxes(c.x, c.y, c.z), modelOf(c)->eye), a = std::atan2(-c.z.x, c.z.z) + radians(m_portrait.angle);
    Camera& c = m_input.camera;
    c.position = face + Vec3{std::sin(a) * m_portrait.far, m_portrait.up, -std::cos(a) * m_portrait.far};
    c.forward = normalize(Vec3(face + Vec3{0, m_portrait.far > 1.5f ? -0.72f : 0, 0} - c.position));
    c.up = {0, 1, 0};
    c.fovY = radians(m_portrait.fov);
    c.zNear = 0.05f;
}

} // namespace gcs

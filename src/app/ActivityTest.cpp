// Checks of everything there is to do: levels, prizes, chapters, points for the driving, businesses, saving
#include "activities/Discoveries.h"
#include "activities/DriverLog.h"
#include "activities/SkillChain.h"
#include "app/PhysicsTest.h"
#include "core/Files.h"
#include "core/Log.h"
#include "garage/GarageSystem.h"
#include "audio/VoiceBank.h"
#include "people/Face.h"
#include "people/Talk.h"
#include "story/Story.h"
#include "weather/WeatherSystem.h"
#include <set>

namespace gcs {

int testActivities() {
    int checks = 0, failed = 0;
    auto check = [&](const std::string& name, bool good) {
        checks++;
        if (!good) failed++, log::error("BAD activities: %s", name.c_str());
    };
    CarCatalogue cars;
    cars.load();
    GarageSystem g;
    g.init(cars);
    g.begin(GarageSystem::Mode::Career);
    DriverLog d;

    // Lists: nothing twice, nothing missing
    std::set<std::string> ids;
    for (int i = 0; i < kStats; i++) check(std::string("sum ") + std::to_string(i), statInfo(Stat(i)).id && ids.insert(statInfo(Stat(i)).id).second && *statInfo(Stat(i)).greek);
    ids.clear();
    for (const Achievement& a : achievements()) check(std::string("achievement ") + a.id, ids.insert(a.id).second && a.target > 0 && a.xp > 0);
    for (const Chapter& c : chapters()) check(std::string("chapter ") + c.english, c.goals.size() >= 4 && c.money > 0 && (!c.car || cars.has(c.car)));
    for (const BarnFind& b : barnFinds()) check(std::string("forgotten car ") + b.car, cars.has(b.car) && !cars.get(b.car).model.empty() && b.condition > 0 && b.condition < 0.5f);
    for (const Legend& l : legends()) check(std::string("legend ") + l.english, cars.has(l.car) && !cars.get(l.car).model.empty() && l.money > 0);
    // Every goal can be reached: there is enough of everything
    for (const Achievement& a : achievements()) {
        if (a.stat == Stat::Sights || a.stat == Stat::Photos) check("enough sights", a.target <= double(sights().size()));
        if (a.stat == Stat::Barns) check("enough forgotten cars", a.target <= double(barnFinds().size()));
        if (a.stat == Stat::Legends) check("enough legends", a.target <= double(legends().size()));
        if (a.stat == Stat::Islands) check("enough islands", a.target <= double(islands().size()));
        if (a.stat == Stat::Cars) check("enough cars", a.target <= double(cars.all().size()));
        if (a.stat == Stat::Businesses) check("enough businesses", a.target <= kBusinesses);
    }

    // Islands with a bridge: the mainland on the other side does not count
    {
        const struct { double x, z; const char* name; } mainland[] = {{-20400, 33396, "Euboea"}, {-35600, -8300, "Euboea"}};
        for (const auto& m : mainland)
            for (const Island& i : islands())
                if (std::string(i.english) == m.name) check("mainland near an island", std::hypot(i.x - m.x, i.z - m.z) > double(i.reach));
    }

    // Voices: every line has been spoken, in both languages, and the mouth moves with it
    {
        std::string list; // for tools/build_voices.py
        VoiceBank bank[2];
        const bool there[2] = {bank[0].load(files::data("voices/greek.bin")), bank[1].load(files::data("voices/english.bin"))};
        check("voices, Greek", there[0]), check("voices, English", there[1]);
        double seconds = 0;
        int lines = 0;
        auto line = [&](const std::string& who, const char* greek, const char* english) {
            for (int k = 0; k < 2; k++) {
                const std::string t = k ? english : greek;
                list += who + (k ? "\ten\t" : "\tel\t") + t + "\n";
                if (!there[k]) continue;
                const SpeechPtr s = bank[k].get(who, t);
                check("spoken by " + who + ": " + t, s && s->seconds() > 0.3f && s->seconds() < 22);
                if (!s) continue;
                float loud = 0, open = 0;
                for (const float v : s->x) loud = std::max(loud, std::fabs(v));
                for (const auto& m : s->mouth) open = std::max(open, m.open);
                check("voice is heard: " + t, loud > 0.15f && loud < 1.3f && open > 0.4f && s->at(s->seconds() + 1).open == 0);
                seconds += double(s->seconds()), lines++;
            }
        };
        for (const StoryLine& l : storyLines()) line(storyVoice(l.who), l.greek, l.english);
        for (const TalkLine& l : talkLines()) line(l.who, l.greek, l.english);
        for (size_t i = 0; i < legends().size(); i++) line(legendVoice(int(i)), legends()[i].text, legends()[i].textEnglish);
        files::writeSafely(files::saveFolder() + "voices.txt", list.data(), list.size());
        log::info("voices: %d lines, %.1f minutes", lines, seconds / 60);
        TalkPicker p;
        const TalkLine *a = p.pick("woman", Moment::Welcome), *b = p.pick("woman", Moment::Welcome);
        check("another greeting the second time", a && b && a != b && !p.pick("woman", Moment::Halt));
    }

    { // The face: an open mouth goes down, closed lids too, eyes look up and to the right
        Vec3 pivot[kFaceParts];
        for (Vec3& p : pivot) p = {0, 1.6f, -0.05f};
        pivot[int(FacePart::Jaw)] = {0, 1.6f, 0.01f};
        Mat4 rest[kFaceParts], moved[kFaceParts];
        moveFace(Face(), pivot, rest);
        Face f;
        f.jaw = 1, f.shut[0] = f.shut[1] = 1, f.gazeX = 0.3f;
        moveFace(f, pivot, moved);
        auto at = [](const Mat4& m, Vec3 p) { return transformPoint(m, p); };
        const Vec3 chin{0, 1.56f, -0.08f}, lid{0, 1.61f, -0.067f}, pupil{0, 1.6f, -0.067f};
        const float jaw = at(moved[int(FacePart::Jaw)], chin).y - at(rest[int(FacePart::Jaw)], chin).y, down = at(moved[int(FacePart::LidLeft)], lid).y - at(rest[int(FacePart::LidLeft)], lid).y;
        check("mouth opens downwards", jaw < -0.010f && jaw > -0.035f);
        check("lids close downwards", down < -0.006f && down > -0.016f);
        check("eyes to the right", at(moved[int(FacePart::EyeLeft)], pupil).x > 0.003f);
        f = Face(), f.gazeY = 0.3f;
        moveFace(f, pivot, moved);
        check("eyes up", at(moved[int(FacePart::EyeLeft)], pupil).y > pupil.y + 0.003f);
        LivingFace l(5);
        int blinks = 0;
        bool shut = false;
        for (int i = 0; i < 6000; i++) {
            l.update(0.01f, false, 0, 0, {}, 0);
            const bool now = l.face().shut[0] > 0.8f;
            blinks += now && !shut, shut = now;
        }
        check("blinks 8 to 40 times a minute", blinks >= 8 && blinks <= 40);
    }

    // Levels
    const double begin = g.money();
    d.experience(100);
    d.settle(g);
    check("level 1 needs 400", d.level() == 1 && d.xp() == 100 && g.money() == begin);
    d.experience(300);
    d.settle(g);
    check("level 2 and money", d.level() == 2 && d.xp() == 0 && g.money() > begin);
    d.experience(-5), d.experience(std::nan(""));
    d.add(Stat::Kilometres, -3), d.add(Stat::Kilometres, std::nan(""));
    check("wrong numbers change nothing", d.xp() == 0 && d.value(Stat::Kilometres) == 0);
    // Achievements are paid once
    d.news.clear();
    d.add(Stat::Kilometres, 10.5);
    d.settle(g);
    double money = g.money();
    check("achievement", d.has(0) && d.achieved() == 1 && !d.news.empty());
    d.settle(g), d.settle(g);
    check("paid once", g.money() == money);
    // A chapter
    check("chapter 1 is open", d.chapter() == 0);
    d.add(Stat::Jobs), d.add(Stat::Coins, 3);
    d.settle(g);
    check("chapter not complete", d.chapter() == 0);
    d.add(Stat::Traps);
    money = g.money();
    d.settle(g);
    check("chapter complete", d.chapter() == 1 && g.money() >= money + chapters()[0].money);
    // The last chapter gives a car
    {
        DriverLog all;
        for (int i = 0; i < kStats; i++) all.add(Stat(i), 2e7);
        for (int i = 0; i < 40; i++) all.settle(g);
        check("everything can be done", all.chapter() == int(chapters().size()) && all.achieved() == int(achievements().size()) && all.presents.size() == 1);
        check("present", g.gift(all.presents[0], 0, 1) && g.owns(all.presents[0]) && !g.gift("no_such_car", 0, 1));
        all.experience(9e6);
        for (int i = 0; i < 5; i++) all.settle(g);
        check("the levels end", all.level() == DriverLog::kMostLevel);
    }
    // Days
    d.news.clear();
    money = g.money();
    d.day(20261231, g);
    check("present of the day", d.streak() == 1 && g.money() == money + 100 && d.week().size() == 3);
    d.day(20261231, g);
    check("one a day", g.money() == money + 100);
    d.day(20270101, g);
    check("in a row over the new year", d.streak() == 2 && g.money() == money + 300);
    d.day(20270103, g);
    check("a day was left out", d.streak() == 1);
    d.day(20270101, g);
    check("the clock put back brings nothing", d.streak() == 1 && g.money() == money + 400);
    check("days are counted right", dayNumber(20280301) - dayNumber(20280228) == 2 && dayNumber(20270301) - dayNumber(20270228) == 1);
    // The week
    for (const WeekGoal& q : d.week()) d.add(q.stat, q.target);
    const double weeklies = d.value(Stat::Weeklies);
    d.settle(g), d.settle(g);
    check("challenges of the week", d.value(Stat::Weeklies) == weeklies + 3);
    // Businesses
    {
        DriverLog b;
        GarageSystem h;
        h.init(cars);
        h.begin(GarageSystem::Mode::Career);
        h.earn(9000, "x");
        check("a business needs a level", !b.open(0, h));
        b.experience(400), b.settle(h);
        const double had = h.money();
        check("the first business", b.open(0, h) && b.owns(0) == 1 && had - h.money() == businesses()[0].price);
        check("another one needs more", !b.open(6, h));
        for (int i = 0; i < 3600 * 10; i++) b.work(0.1);
        check("income of an hour", std::fabs(b.till() - businesses()[0].perHour) < 1);
        for (int i = 0; i < 3600 * 40; i++) b.work(0.1);
        check("the till is full after three hours", std::fabs(b.till() - 3 * businesses()[0].perHour) < 1);
        const double before = h.money(), out = b.empty(h);
        check("emptying it", out > 1900 && h.money() == before + out && b.till() < 1 && b.empty(h) == 0);
        check("larger", b.open(0, h) && b.open(0, h) && !b.open(0, h) && b.owns(0) == 3);
        // The money comes back in a sensible time
        for (int i = 0; i < kBusinesses; i++) check(std::string("pays back ") + businesses()[size_t(i)].id, businesses()[size_t(i)].price / businesses()[size_t(i)].perHour > 3 && businesses()[size_t(i)].price / businesses()[size_t(i)].perHour < 10);
    }

    // Points for the driving
    {
        DriverLog s;
        SkillChain k;
        DrivingNow n;
        const float dt = 0.02f;
        auto drive = [&](float seconds) {
            for (float t = 0; t < seconds; t += dt) {
                n.place = n.place + n.velocity * dt;
                k.update(n, s, dt);
                n.hit = 0;
            }
        };
        n.velocity = {0, 0, -20}, n.speed = 20;
        drive(5);
        check("driving straight gives no points", !k.open() && s.value(Stat::DriftPoints) == 0);
        n.sideways = 9, n.speed = 17.8f;
        drive(3);
        check("a drift is counted", k.drift() > 800 && s.value(Stat::DriftPoints) > 800);
        n.sideways = 0, n.speed = 20;
        drive(1);
        check("then it is in the combo", k.open() && k.drift() == 0 && s.value(Stat::BestDrift) > 800);
        drive(4);
        check("and counted", !k.open() && s.value(Stat::BestChain) > 800 && s.allXp() > 10);
        // Past a car that comes towards us, 0.5 m between the mirrors
        auto pass = [&](float gap, Vec3 v, bool crash) {
            DrivingNow::Other o{77, n.place + Vec3{n.wide + 0.92f + gap, 0, v.z > 0 ? -60.0f : -30.0f}, v};
            for (float t = 0; t < 5; t += dt) {
                n.place = n.place + n.velocity * dt, o.place = o.place + o.velocity * dt;
                n.others = {o};
                if (crash && std::fabs(o.place.z - n.place.z) < 0.5) n.hit = 6;
                k.update(n, s, dt);
                n.hit = 0;
            }
            n.others.clear();
            drive(9);
        };
        double misses = s.value(Stat::NearMisses);
        pass(0.5f, {0, 0, 15}, false);
        check("near miss", s.value(Stat::NearMisses) == misses + 1);
        pass(2.5f, {0, 0, 15}, false);
        check("not so near", s.value(Stat::NearMisses) == misses + 1 && s.value(Stat::Overtakes) == 0);
        pass(2.5f, {0, 0, -10}, false);
        check("overtaking", s.value(Stat::Overtakes) == 1);
        pass(0.1f, {0, 0, 15}, true);
        check("a hit is no near miss", s.value(Stat::NearMisses) == misses + 1);
        n.wheels = 0;
        drive(0.8f);
        n.wheels = 4;
        drive(0.2f);
        check("jump", s.value(Stat::Jumps) == 1 && s.value(Stat::BestJump) > 12);
        check("points are open", k.open());
        n.hit = 8;
        drive(0.05f);
        check("a hit loses them", !k.open() && k.last().lost);
    }

    // Stars
    {
        float goal[3];
        for (SpotKind kind : {SpotKind::Trap, SpotKind::Speed, SpotKind::Drift})
            for (int limit : {30, 50, 80, 130}) {
                Spot s{kind, 1, 0, 0, 900, limit, {}};
                Discoveries::goals(s, goal);
                check("goals rise", goal[0] > 0 && goal[1] > goal[0] && goal[2] > goal[1]);
                check("goals can be reached", kind == SpotKind::Drift || goal[2] <= 245);
            }
    }

    // The story
    {
        ids.clear();
        const auto& all = storyMissions();
        check("missions", all.size() >= 20 && storyChapters().size() == 6);
        static_assert(int(Weather::Cloudy) == 2 && int(Weather::Rain) == 5 && int(Weather::Drizzle) == 4);
        auto scene = [&](const std::string& name, const StoryScene& q) {
            for (const StoryLine& l : q.lines) check(name + ": a line in both languages", *l.greek && *l.english && l.who < Who::Count);
            for (const StoryCar& c : q.cars) check(name + ": car " + c.car, cars.has(c.car));
            for (const StoryActor& a : q.actors) check(name + ": stands before the car", a.ahead > 1.5f && a.ahead < 6 && a.who != Who::Nobody);
            for (size_t i = 0; i < q.actors.size(); i++)
                for (size_t k = 0; k < i; k++) check(name + ": nobody stands in another", std::hypot(q.actors[i].right - q.actors[k].right, q.actors[i].ahead - q.actors[k].ahead) > 0.6f);
        };
        for (const StoryMission& q : all) {
            const std::string n = q.id;
            check(n + ": once", ids.insert(n).second);
            const bool way = q.kind != StoryKind::Escape && q.kind != StoryKind::Skill;
            check(n + ": where to", way ? q.toX != 0 || q.kind == StoryKind::Drive : q.toX == 0);
            check(n + ": rivals", (q.kind != StoryKind::Race || (q.rivals > 0 && q.rivals <= 5)) && (q.kind != StoryKind::Duel || (q.rival != Who::Nobody && cars.has(q.rivalCar) && !cars.get(q.rivalCar).model.empty())));
            check(n + ": chase", (q.kind != StoryKind::Tail && q.kind != StoryKind::Catch) || (q.limit > 10 && cars.has(q.rivalCar) && !cars.get(q.rivalCar).model.empty()));
            check(n + ": police", (q.kind == StoryKind::Escape) == (q.heat > 0));
            check(n + ": points", (q.kind == StoryKind::Skill) == (q.points > 0));
            check(n + ": lent car", !q.loan || cars.has(q.loan));
            check(n + ": reward and weather", q.money > 0 && q.xp > 0 && q.weather >= 0 && q.weather < int(Weather::Count) && q.hour >= 0 && q.hour < 24);
            float before = -1;
            for (const StoryRadio& r : q.radio) check(n + ": radio in order", r.at > before && r.at < 1 && *r.line.greek && *r.line.english), before = r.at;
            scene(n, q.before), scene(n + " after", q.after);
        }
        for (int f = 0; f < 8; f++) check("an end", storyEnding(f).lines.size() >= 6), scene("end", storyEnding(f));
        StoryProgress p;
        p.done(3);
        check("nothing is left out", p.next() == 0);
        p.done(0), p.done(1), p.set(kSpared, true), p.fails = 2;
        Ini f;
        p.save(f);
        StoryProgress q;
        q.load(f);
        check("the story is saved", q.next() == 2 && q.flags() == kSpared && q.fails == 2 && !q.told());
        for (size_t i = 0; i < all.size(); i++) q.done(int(i));
        check("it can be told", q.told());
        check("chapters", storyChapterOf(0) == 0 && storyChapterOf(int(all.size()) - 1) == 5);
    }

    // Saving
    {
        Ini f;
        g.save(f), d.save(f);
        Discoveries finds;
        finds.save(f);
        const std::string path = files::saveFolder() + "activity_test.ini";
        check("written", f.save(path));
        Ini r;
        check("read", r.load(path));
        DriverLog e;
        e.load(r);
        bool same = e.level() == d.level() && std::fabs(e.xp() - d.xp()) < 0.2 && e.chapter() == d.chapter() && e.achieved() == d.achieved() && e.streak() == d.streak() && e.week().size() == 3;
        for (int i = 0; i < kStats; i++) same &= std::fabs(e.value(Stat(i)) - d.value(Stat(i))) < 0.01;
        check("the same after loading", same);
        const double had = g.money();
        e.settle(g);
        check("nothing is paid again", g.money() == had);
        e.day(20270103, g);
        check("the present neither", g.money() == had);
        Ini broken;
        broken.parse("[driver]\nlevel = 99999\nxp = nan\nchapter = -4\nweek = x\n[log]\nkilometres = -3\ncoins = 1e300\n[week]\nstat0 = nothing\n[found]\nlist = zz 12 -1\nrecords = 5:9:nan 7:2:55");
        DriverLog b;
        b.load(broken);
        finds.load(broken);
        check("a broken file does no harm", b.level() == 100 && b.xp() == 0 && b.chapter() == 0 && b.value(Stat::Kilometres) == 0 && b.week().empty() && finds.record(7).stars == 2 && finds.record(5).stars == 0);
        std::remove(path.c_str());
    }
    log::info("activities: %d checks, %d failed", checks, failed);
    return failed;
}

} // namespace gcs

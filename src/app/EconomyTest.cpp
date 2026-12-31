#include "app/PhysicsTest.h"
#include "core/Files.h"
#include "core/Log.h"
#include "garage/GarageSystem.h"

namespace gcs {

int testEconomy() {
    int checks = 0, failed = 0;
    auto check = [&](const char* name, bool good) {
        checks++;
        if (!good) failed++, log::error("BAD economy: %s", name);
    };
    CarCatalogue cars;
    cars.load();
    GarageSystem g;
    g.init(cars);
    g.load(Ini());
    check("nothing chosen at the first start", g.mode() == GarageSystem::Mode::None && g.cars().size() == 1);
    g.begin(GarageSystem::Mode::Career);
    check("career: one car and the savings", g.cars().size() == 1 && g.money() == GarageSystem::kStart && g.active().id == "nissan_micra_2014");
    check("an expensive car cannot be bought", !g.buy(CarCatalogue::kM4, 0) && g.cars().size() == 1 && g.money() == GarageSystem::kStart);
    { // used cars
        GarageSystem u;
        u.init(cars);
        u.begin(GarageSystem::Mode::Career);
        u.newDay(20270102);
        u.advertise();
        check("six used cars", u.used().size() == 6);
        bool good = true, gain = false;
        for (const UsedCar& q : u.used()) good = good && q.price > 0 && q.price < cars.get(q.id).price && q.worth > 0, gain = gain || q.worth - q.price - q.repair > 0;
        check("sensible prices of used cars", good);
        check("a profit can be made", gain);
        const std::string first = u.used()[0].id;
        u.earn(1e6, "x");
        const double had = u.money();
        const UsedCar q = u.used()[0];
        check("buying a used one", u.buyUsed(0) && !u.buyUsed(0) && had - u.money() == q.price && u.cars().back().condition == q.condition);
        check("no profit without a repair", u.value(u.cars().back()) < q.price);
        Ini f;
        u.save(f);
        GarageSystem w;
        w.init(cars);
        w.load(f);
        w.newDay(20270102);
        w.advertise();
        check("the advertisements are kept", w.used().size() == 6 && w.used()[0].id == first && w.used()[0].sold && !w.used()[1].sold && w.cars().back().paid == q.price);
        u.use(int(u.cars().size()) - 1);
        u.repair();
        check("worth more after the repair", std::fabs(u.value(u.active()) - q.worth) < 11);
        const double before = u.money();
        u.sell(u.activeIndex());
        check("sold with a profit", u.money() - before == q.worth || std::fabs(u.money() - before - q.worth) < 11);
        u.drive(26000, false, false, false);
        u.advertise();
        bool other = false;
        for (size_t i = 0; i < 6; i++) other = other || u.used()[i].id != w.used()[i].id;
        check("other ones after 25 km", other && !u.used()[0].sold);
    }
    check("the last car cannot be sold", !g.sell(0));
    check("an unknown car cannot be bought", !g.buy("no_such_car", 0));
    double before = g.money();
    check("a cheap car can be bought", g.buy("citroen_c3_2005", 3) && g.money() == before - 3200 && g.active().id == "citroen_c3_2005" && g.active().paint == 3);
    check("money is never made by buying and selling", g.value(g.active()) < 3200);
    before = g.money();
    double value = g.value(g.cars()[0]);
    check("selling the other car", g.sell(0) && g.cars().size() == 1 && g.active().id == "citroen_c3_2005" && std::fabs(g.money() - before - value) < 0.01);
    // Fuel
    g.active().tyres = {0.5f, 0.4f, 0, 0.02f};
    {
        const double cost = g.tyrePrice(g.active()), had = g.money();
        check("new tyres for the worn axle only", cost > 100 && cost < 1200 && g.changeTyres() && std::fabs(had - g.money() - cost) < 0.01 && g.active().tyres[0] == 0 && g.active().tyres[3] == 0.02f && g.tyrePrice(g.active()) == 0 && !g.changeTyres());
        g.active().tyres = {};
    }
    g.active().fuel = 0.5f;
    before = g.money();
    double price = g.fillPrice(g.active(), false);
    check("price of half a tank", std::fabs(price - 22.5 * 1.79) < 0.1);
    check("delivery costs more", g.fillPrice(g.active(), true) > price + 20);
    check("filling up", g.fill(false) && g.active().fuel == 1 && std::fabs(before - g.money() - price) < 0.01 && !g.fill(false));
    g.pay(g.money() - 9, "x");
    g.active().fuel = 0;
    check("little money buys a little petrol", g.fill(false) && g.active().fuel > 0.05f && g.active().fuel < 0.2f && g.money() < 0.01);
    g.active().fuel = 0;
    check("without money the road service helps", g.fill(true) && g.active().fuel > 0.05f);
    // Damage
    check("a touch does nothing", g.hit(1.5f) == 0);
    float a = g.hit(5), b = g.hit(14);
    check("harder hits cost more", a > 0 && b > a * 4 && g.active().condition < 1);
    check("a repair needs money", !g.repair());
    g.earn(5000, "x");
    before = g.money();
    price = g.repairPrice(g.active());
    check("repair", g.repair() && g.active().condition == 1 && std::fabs(before - g.money() - price) < 0.01 && g.repairPrice(g.active()) == 0);
    for (int i = 0; i < 40; i++) g.hit(25);
    check("condition stays between 0 and 1, the car is worth something", g.active().condition >= 0 && g.value(g.active()) >= 150);
    // Damage that can be seen
    {
        const CarDamage::Body body;
        CarDamage d;
        d.hit({0, 0.5f, -2.3f}, {}, {0, 0, 1}, 1.8f, body);
        check("a touch leaves no dent", !d.any());
        d.hit({0, 0.5f, -2.3f}, {0.8f, 0, 0}, {0, 0, 1}, 6, body);
        check("a slow hit bends the front", d.any() && d.state().hood > 0.0f && d.state().piece[size_t(CarPiece::FrontBumper)] < 2 && d.state().engine < 0.05f && !d.state().lamp[2]);
        d.hit({0, 0.5f, -2.3f}, {0.8f, 0, 0}, {0, 0, 1}, 22, body);
        check("a hard hit takes the bumper off", d.state().piece[size_t(CarPiece::FrontBumper)] == 2 && d.state().piece[size_t(CarPiece::RearBumper)] == 0 && d.state().lamp[0] && d.state().lamp[1] && !d.state().lamp[3] && d.state().radiator > 0.5f);
        CarDamage side;
        side.hit({-0.93f, 0.6f, -1.4f}, {}, {1, 0, 0}, 14, body);
        check("a hit on a wheel bends this wheel", side.state().wheel[0] > 0.2f && side.state().wheel[1] < 0.05f && side.state().wheel[2] < 0.05f);
        for (int i = 0; i < 60; i++) d.hit({float(i % 7) * 0.3f - 0.9f, 0.6f, float(i % 11) * 0.4f - 2}, {}, {float(i % 3) - 1, 0, float(i % 2) * 2 - 1}, 5 + float(i % 13), body);
        bool sane = d.dents().size() <= CarDamage::kMost;
        for (const Dent& q : d.dents()) sane = sane && length(q.push) <= 0.451f && std::fabs(q.place.x) <= body.half + 0.001f;
        check("many hits stay within bounds", sane);
        Ini f;
        d.save(f, "car0");
        CarDamage back;
        back.load(f, "car0");
        check("damage is saved", back.dents().size() == d.dents().size() && back.state().piece == d.state().piece && back.state().lamp == d.state().lamp && back.state().glass == d.state().glass && std::fabs(back.state().hood - d.state().hood) < 0.01f);
        g.active().damage = d, g.active().condition = 0.5f;
        g.earn(20000, "x");
        check("the repair takes the dents away", g.repair() && !g.active().damage.any());
        g.active().condition = 0;
    }
    // Parts
    {
        const CarData& m4 = cars.get(CarCatalogue::kM4).data;
        CarTuning a, all;
        check("no parts cost nothing", tunePrice(a, a, m4) == 0);
        for (int k = 0; k < kTunes; k++)
            for (int option = 1; option < int(tunePlace(Tune(k)).options.size()); option++)
                if (tuneFits(Tune(k), option, m4, CarCatalogue::kM4)) all[Tune(k)] = option;
        check("the kit and the loudspeakers of the Smart do not fit the M4, the engine of a motorcycle is too weak for it", !all[Tune::Kit] && !all[Tune::BootSound] && all[Tune::Swap] == 5 && all[Tune::Spoiler] == 2 && all[Tune::Neon] && all[Tune::Horn]);
        {
            const CarData& smart = cars.get(CarCatalogue::kSmart).data;
            CarTuning loud;
            loud[Tune::Kit] = 2, loud[Tune::BootSound] = 2, loud[Tune::DoorSound] = 2, loud[Tune::RoofSound] = 2, loud[Tune::NoseSound] = 1, loud[Tune::Swap] = 6;
            const CarData then = tuned(smart, loud);
            check("loudspeakers and kit weigh something and make the Smart wider", then.mass > smart.mass + 120 && then.axle[1].track > smart.axle[1].track + 0.1f && then.dragArea > smart.dragArea + 0.08f);
            check("the engine of a motorcycle revs higher and is stronger than the small turbo", then.engine.limit > 10000 && then.engine.power > smart.engine.power * 1.3f);
            check("more loudspeakers are louder and go deeper", speakersOf(loud).outside > speakersOf(CarTuning()).outside * 6 && speakersOf(loud).deep < 40 && speakersOf(loud).horns);
        }
        double sum = tunePrice(a, all, m4);
        check("all parts have a price, taking them off is free", sum > 60000 && sum < 125000 && tunePrice(all, a, m4) == 0);
        check("parts are never worth more than they cost", tuneWorth(all, m4) < sum * 0.5);
        const CarData fast = tuned(m4, all);
        check("a stronger engine, better tyres, lower, pressed down by the air", fast.engine.power > m4.engine.power * 1.4f && fast.axle[0].tyre.gripY > m4.axle[0].tyre.gripY * 1.1f && fast.lower > 0.03f && fast.axle[1].lift < -0.2f);
        const CarData as = tuned(m4, a);
        check("without parts the car stays as it is", as.engine.power == m4.engine.power && as.mass == m4.mass && as.lower == 0 && as.axle[0].spring == m4.axle[0].spring);
        for (const CarOffer& o : cars.all()) {
            CarTuning t;
            for (int k = 0; k < kTunes; k++)
                if (tuneFits(Tune(k), o.data, o.id)) t[Tune(k)] = 1;
            check(("parts for " + o.id).c_str(), tunePrice(CarTuning(), t, o.data) > 0 && t[Tune::Wheels] == (CarCatalogue::detailed(o.id) ? 1 : 0) && (t[Tune::Exhaust] == 0) == o.electric);
        }
        g.active().tuning[Tune::Engine] = 2;
        g.active().tuning[Tune::Height] = 3;
        g.active().tuning[Tune::Ecu] = 1;
        g.active().tuning.ecu.boost = 12, g.active().tuning.ecu.timing = 3, g.active().tuning.ecu.pops = 2, g.active().tuning.ecu.launch = 3500;
        g.presets() = {{"Πίστα", g.active().tuning.ecu}};
        Ini file;
        g.save(file);
        GarageSystem other;
        other.init(cars);
        other.load(file);
        check("parts are saved with the car", other.active().tuning == g.active().tuning);
        check("the programmes of the control unit are saved", other.presets().size() == 1 && other.presets()[0].name == "Πίστα" && other.presets()[0].map == g.presets()[0].map);
        g.active().tuning = CarTuning();
    }
    // Challenges
    g.newDay(20261225);
    check("three different challenges", g.challenges().size() == 3 && g.challenges()[0].kind != g.challenges()[1].kind && g.challenges()[1].kind != g.challenges()[2].kind && g.challenges()[0].kind != g.challenges()[2].kind);
    before = g.money();
    double all = 0;
    for (const DailyChallenge& c : g.challenges()) all += c.reward;
    for (int i = 0; i < 60000; i++) g.drive(1, true, true, true);
    for (int i = 0; i < 5; i++) g.finishedJob(true), g.finishedJob(false);
    check("challenges pay once, good driving every 5 km", std::fabs(g.money() - before - all - 12 * 90) < 100);
    double now = g.money();
    g.newDay(20261225);
    g.finishedJob(true);
    check("the same day gives nothing new", g.money() == now);
    g.newDay(20261226);
    check("a new day brings new challenges", !g.challenges()[0].paid && g.challenges()[0].done == 0);
    // The card of the workshop: a third at once, the rest from the next earnings
    {
        g.earn(2000, "x");
        double had = g.money();
        check("a third of the price is paid at once", g.canCard(900) && g.payCard(900, "x") && std::fabs(had - g.money() - 300) < 0.01 && std::fabs(g.owed() - 600) < 0.01);
        had = g.money();
        g.earn(500, "x");
        check("40 % of what is earned goes into the instalments", std::fabs(g.money() - had - 300) < 0.01 && std::fabs(g.owed() - 400) < 0.01);
        check("the card has a limit", !g.canCard(GarageSystem::kCardLimit * 2) && !g.payCard(GarageSystem::kCardLimit * 2, "x") && std::fabs(g.owed() - 400) < 0.01);
        had = g.money();
        g.settle();
        check("paid off", g.owed() == 0 && std::fabs(had - g.money() - 400) < 0.01);
        g.payCard(300, "x");
    }
    // Saving
    Ini f;
    g.save(f);
    std::string path = files::saveFolder() + "economy_test.ini";
    check("written", f.save(path));
    Ini r;
    check("read", r.load(path));
    GarageSystem h;
    h.init(cars);
    h.load(r);
    check("the saved game is the same", std::fabs(h.money() - g.money()) < 0.011 && std::fabs(h.owed() - g.owed()) < 0.011 && g.owed() > 100 && h.cars().size() == g.cars().size() && h.active().id == g.active().id && h.active().paint == g.active().paint &&
                                              std::fabs(h.active().condition - g.active().condition) < 1e-3 && h.bookings().size() == g.bookings().size() && h.bookings().front().text == g.bookings().front().text &&
                                              h.challenges().size() == 3 && h.challenges()[2].goal == g.challenges()[2].goal);
    // Test drive
    {
        const double had = g.money();
        const std::string own = g.active().id;
        const size_t many = g.cars().size();
        const std::string id = cars.all().back().id;
        g.lend(id, 1);
        check("test drive: the other car is driven, it is not owned", g.trying() && g.active().id == id && g.cars().size() == many && g.money() == had);
        Ini t;
        g.save(t);
        GarageSystem k;
        k.init(cars);
        k.load(t);
        check("a test drive is not saved", !k.trying() && k.active().id == own && k.cars().size() == many);
        check("brought back whole: free", g.giveBack("x") == 0 && !g.trying() && g.active().id == own && g.money() == had);
        g.lend(id, 1);
        for (int i = 0; i < 5; i++) g.hit(25);
        const double fee = g.giveBack("x");
        check("brought back broken: a part is paid, never more than there is", fee >= 0 && fee <= GarageSystem::kExcess && fee <= had && (fee > 0 || had < 1) && std::fabs(had - g.money() - fee) < 0.01);
    }
    // Free driving
    g.begin(GarageSystem::Mode::Free);
    check("free driving: all cars, nothing costs money", g.cars().size() == cars.all().size() && g.active().id == CarCatalogue::kM4 && g.can(1e9));
    g.active().fuel = 0.1f;
    check("free petrol", g.fill(true) && g.active().fuel == 1 && g.money() == 0);
    // Every car can be bought and read again
    g.begin(GarageSystem::Mode::Career);
    g.earn(1e6, "x");
    bool good = true;
    for (const CarOffer& o : cars.all()) good = good && g.buy(o.id, 1) && g.value(g.active()) < o.price && g.value(g.active()) > o.price * 0.5;
    check("every car can be bought", good && g.cars().size() == cars.all().size() + 1);
    while (g.cars().size() > 1) good = good && g.sell(int(g.cars().size()) - 1);
    check("every car can be sold", good && g.money() < 1e6 + GarageSystem::kStart);
    log::info("economy: %d checks, %d failed", checks, failed);
    return failed;
}

} // namespace gcs

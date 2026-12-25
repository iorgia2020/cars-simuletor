#include "garage/CarCatalogue.h"
#include "core/Files.h"
#include "core/Log.h"
#include <sstream>

namespace gcs {

const std::vector<StreetPaint>& streetPaints() {
    static const std::vector<StreetPaint> list = {
        {"Λευκό", "White", {0.72f, 0.73f, 0.72f}},        {"Μαύρο", "Black", {0.010f, 0.010f, 0.012f}},     {"Ασημί", "Silver", {0.42f, 0.43f, 0.44f}},
        {"Γκρι σκούρο", "Dark grey", {0.075f, 0.080f, 0.088f}}, {"Κόκκινο", "Red", {0.36f, 0.010f, 0.012f}}, {"Μπλε", "Blue", {0.012f, 0.055f, 0.26f}},
        {"Γαλάζιο", "Light blue", {0.16f, 0.32f, 0.46f}}, {"Πράσινο", "Green", {0.018f, 0.105f, 0.045f}},   {"Κίτρινο", "Yellow", {0.70f, 0.42f, 0.010f}},
        {"Πορτοκαλί", "Orange", {0.62f, 0.13f, 0.008f}}, {"Μπεζ", "Beige", {0.46f, 0.38f, 0.26f}}};
    return list;
}

void CarCatalogue::load() {
    Ini f;
    if (!f.load(files::data("cars/cars.ini"))) fatal("data/cars/cars.ini is missing. Unpack the whole folder of the game again.");
    std::istringstream names(f.text("cars", "list"));
    for (std::string id; names >> id;) {
        CarOffer o;
        o.id = id;
        const char* s = id.c_str();
        o.title = f.text(s, "title");
        o.year = f.integer(s, "year");
        o.price = f.integer(s, "price");
        o.category[0] = f.text(s, "category");
        o.category[1] = f.text(s, "category_en");
        o.text[0] = f.text(s, "text");
        o.text[1] = f.text(s, "text_en");
        o.drive = f.text(s, "drive");
        o.power = f.integer(s, "power");
        o.torque = f.integer(s, "torque");
        o.mass = f.integer(s, "mass");
        o.cylinders = f.integer(s, "cylinders");
        o.t100 = f.number(s, "t100");
        o.top = f.number(s, "top");
        Ini car;
        if (!car.load(files::data("cars/" + id + "/car.ini"))) fatal("data/cars/" + id + "/car.ini is missing. Unpack the whole folder of the game again.");
        o.data.read(car);
        o.model = car.text("model", "traffic");
        o.tank = o.data.tank;
        o.electric = o.data.engine.electric;
        m_all.push_back(o);
    }
    if (!has(kM4)) fatal("data/cars/cars.ini is damaged. Unpack the whole folder of the game again.");
}

bool CarCatalogue::has(const std::string& id) const {
    for (const CarOffer& o : m_all)
        if (o.id == id) return true;
    return false;
}
const CarOffer& CarCatalogue::get(const std::string& id) const {
    for (const CarOffer& o : m_all)
        if (o.id == id) return o;
    return m_all.front();
}

} // namespace gcs

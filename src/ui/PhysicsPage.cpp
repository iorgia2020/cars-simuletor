// The physics of the car as numbers and curves, over the driving picture (F2): every value comes straight from VehiclePhysics
#include "core/Log.h"
#include "ui/Language.h"
#include "ui/UIManager.h"
#include "vehicle/VehicleSystem.h"

namespace gcs {

using namespace look;

namespace {
Colour warmth(float t) { // blue cold, green good, yellow hot, red too hot
    const Colour cold = Colour::hex(0x4A8DFF), good = kGreen, hot = kAmber, burnt = kRed;
    return t < 45 ? mix(cold, good, smoothstep(12, 45, t)) : (t < 112 ? mix(good, hot, smoothstep(85, 112, t)) : mix(hot, burnt, smoothstep(112, 160, t)));
}
} // namespace

void UIManager::analysis(UiContext& c, float dt) {
    const VehiclePhysics& p = c.car.physics();
    const float g = 9.81f;
    m_sampleWait += dt;
    if (m_sampleWait > 0.05f) {
        m_sampleWait = std::min(m_sampleWait - 0.05f, 0.05f);
        const Vec3 a = p.acceleration();
        m_samples.push_back({p.speed() * 3.6f, c.car.throttlePedal(), c.car.brakePedal(), p.controls.steering / p.data().steeringLock, a.x / g, -a.z / g});
        if (m_samples.size() > 200) m_samples.pop_front();
    }
    if (!c.settings.view.analysis || m_samples.empty()) return;

    const float s = m_s, w = 600 * s, h = 706 * s, x = m_w - w - 34 * s, y = 34 * s;
    m_draw.box(x, y, w, h, Colour::hex(0x0A0E14, 0.84f), 14 * s);
    m_draw.text(Font::Head, 26 * s, x + 24 * s, y + 20 * s, tr("Ανάλυση φυσικής", "Physics analysis"), kWhite);
    m_draw.text(Font::Text, 15 * s, x + w - 24 * s, y + 27 * s, tr("960 υπολογισμοί το δευτερόλεπτο  ·  F2", "960 calculations per second  ·  F2"), kFaint, Align::Right);

    // ---- the four wheels, seen from above
    static const char* const names[2][4] = {{"ΜΠΡΟΣΤΑ ΑΡΙΣΤΕΡΑ", "ΜΠΡΟΣΤΑ ΔΕΞΙΑ", "ΠΙΣΩ ΑΡΙΣΤΕΡΑ", "ΠΙΣΩ ΔΕΞΙΑ"}, {"FRONT LEFT", "FRONT RIGHT", "REAR LEFT", "REAR RIGHT"}};
    for (int i = 0; i < 4; i++) {
        const WheelState& q = p.wheel(i);
        const TyreState& t = q.tyre;
        const CarData::Axle& axle = p.data().axle[i / 2];
        const bool right = i & 1;
        const float cw = 276 * s, cx = x + 16 * s + (right ? cw + 16 * s : 0), cy = y + (i / 2 ? 216 : 66) * s, ch = 142 * s;
        m_draw.box(cx, cy, cw, ch, Colour{1, 1, 1, 0.045f}, 10 * s);
        m_draw.text(Font::Strong, 13 * s, cx + 14 * s, cy + 11 * s, names[Language::now][i], kFaint, Align::Left, 0.8f * s);
        // Outside the tread, inside the carcass; it turns with the steering
        const float tx = cx + 38 * s, ty = cy + 82 * s, tw = 36 * s, th = 84 * s;
        m_draw.box(tx - tw / 2, ty - th / 2, tw, th, warmth(t.tread), 9 * s);
        m_draw.box(tx - tw / 2 + 7 * s, ty - th / 2 + 8 * s, tw - 14 * s, th - 16 * s, mix(warmth(t.core), Colour::hex(0x0A0E14), 0.25f), 5 * s);
        // Force between tyre and road, an arrow from the middle of the wheel
        const float scale = 40 * s / std::max(q.grip, 1500.0f);
        const Vec2 tip{tx + (q.forceX * std::sin(q.steer) + q.forceY * std::cos(q.steer)) * scale, ty - (q.forceX * std::cos(q.steer) - q.forceY * std::sin(q.steer)) * scale};
        m_draw.line(tx, ty, tip.x, tip.y, 3 * s, kWhite);
        m_draw.disc(tip.x, tip.y, 3.5f * s, kWhite);
        const float ax = cx + 72 * s, bx = cx + cw - 14 * s;
        auto row = [&](int k, const std::string& name, const std::string& value, Colour colour) {
            const float ry = cy + (34 + 19.5f * float(k)) * s;
            m_draw.text(Font::Text, 14.5f * s, ax, ry, name, kSoft);
            m_draw.digits(Font::Strong, 15 * s, bx, ry, value, colour, Align::Right);
        };
        row(0, tr("Πέλμα / σκελετός", "Tread / carcass"), format("%.0f° / %.0f°", double(t.tread), double(t.core)), warmth(t.tread));
        row(1, tr("Πίεση", "Pressure"), format("%.2f bar", double(t.pressure())), kWhite);
        row(2, tr("Προφίλ", "Profile"), format("%.1f mm", double(t.depth())), t.wear > 0.95f ? kRed : (t.wear > 0.7f ? kAmber : kWhite));
        row(3, tr("Φορτίο", "Load"), format("%.0f kg", double(q.load / g)), kWhite);
        row(4, tr("Πρόσφυση σε χρήση", "Grip in use"), format("%.0f %%", double(std::min(q.use, 9.99f) * 100)), q.use > 1.05f ? kRed : (q.use > 0.8f ? kAmber : kGreen));
        // Travel of the spring at the outer edge
        const float ex = right ? cx + cw - 5 * s : cx + 5 * s, middle = cy + 82 * s, way = clamp(q.travel / (q.travel > 0 ? axle.travelIn : axle.travelOut), -1.1f, 1.1f) * 40 * s;
        m_draw.box(ex - 2 * s, middle - 44 * s, 4 * s, 88 * s, Colour{1, 1, 1, 0.12f}, 2 * s);
        m_draw.box(ex - 2 * s, std::min(middle, middle - way), 4 * s, std::max(std::fabs(way), 2 * s), std::fabs(way) > 36 * s ? kRed : kAccent, 2 * s);
    }

    // ---- acceleration in g with the way of the last seconds
    const float gx = x + 98 * s, gy = y + 462 * s, gr = 74 * s, one = gr / 1.3f;
    m_draw.ring(gx, gy, gr, 1.5f * s, 0, 2 * kPi, Colour{1, 1, 1, 0.22f});
    m_draw.ring(gx, gy, one, 1 * s, 0, 2 * kPi, Colour{1, 1, 1, 0.16f});
    m_draw.line(gx - gr, gy, gx + gr, gy, 1 * s, Colour{1, 1, 1, 0.12f});
    m_draw.line(gx, gy - gr, gx, gy + gr, 1 * s, Colour{1, 1, 1, 0.12f});
    const size_t n = m_samples.size();
    auto dot_ = [&](const Sample& q) { return Vec2{gx + clamp(q.side, -1.3f, 1.3f) * one, gy + clamp(q.ahead, -1.3f, 1.3f) * one}; };
    for (size_t i = n > 60 ? n - 60 : 0; i < n; i++) {
        const Vec2 q = dot_(m_samples[i]);
        m_draw.disc(q.x, q.y, 2 * s, kAccent.fade(0.15f + 0.6f * float(60 - std::min<size_t>(n - i, 60)) / 60));
    }
    const Vec2 now = dot_(m_samples.back());
    m_draw.disc(now.x, now.y, 6 * s, kWhite);
    m_draw.digits(Font::Strong, 15 * s, gx, gy + gr + 9 * s, format("%.2f g", double(std::hypot(m_samples.back().side, m_samples.back().ahead))), kWhite, Align::Centre);

    // ---- numbers of the whole car
    const AirForces& f = p.airForces();
    const Engine& e = p.engine();
    const float lx = x + 198 * s, lw = w - 198 * s - 24 * s;
    int k = 0;
    auto line = [&](const std::string& name, const std::string& value, Colour colour = kWhite) {
        const float cx = lx + float(k % 2) * (lw / 2 + 9 * s), cy = y + (380 + 28 * float(k / 2)) * s, cw = lw / 2 - 9 * s;
        m_draw.text(Font::Text, 14 * s, cx, cy, name, kSoft);
        m_draw.digits(Font::Strong, 14.5f * s, cx + cw, cy, value, colour, Align::Right);
        k++;
    };
    const float drift = std::fabs(p.speed()) > 2 ? degrees(std::atan2(p.sideSpeed(), std::fabs(p.speed()))) : 0;
    line(tr("Ροπή", "Torque"), format("%.0f Nm", double(e.torque())));
    line(tr("Ισχύς", "Power"), format("%.0f PS", double(std::max(e.torque() * e.speed / 735.5f, 0.0f))));
    line(tr("Αντίσταση αέρα", "Drag"), format("%.0f N", double(f.drag)));
    line(tr("Πλάγιος αέρας", "Side wind"), format("%+.0f N", double(f.side)));
    line(tr("Αέρας εμπρός", "Air, front"), format("%+.0f N", double(f.front)));
    line(tr("Αέρας πίσω", "Air, rear"), format("%+.0f N", double(f.rear)));
    line(tr("Γωνία ολίσθησης", "Drift angle"), format("%.1f°", double(drift)), std::fabs(drift) > 8 ? kAmber : kWhite);
    line(tr("Στροφή", "Yaw"), format("%.0f°/s", double(degrees(p.yawRate()))));
    line(tr("Δίσκοι εμπρός", "Front discs"), format("%.0f °C", double(std::max(p.wheel(0).discHeat, p.wheel(1).discHeat) - 273.15f)), std::max(p.wheel(0).discHeat, p.wheel(1).discHeat) > 850 ? kRed : kWhite);
    line(tr("Δίσκοι πίσω", "Rear discs"), format("%.0f °C", double(std::max(p.wheel(2).discHeat, p.wheel(3).discHeat) - 273.15f)));
    line(tr("Βάρος", "Weight"), format("%.0f kg", double(p.mass())));
    line(tr("Δρόμος / αέρας", "Road / air"), format("%.0f° / %.0f°", double(p.air.road), double(p.air.temperature)));

    // ---- the last ten seconds
    const float px = x + 24 * s, py = y + 578 * s, pw = w - 48 * s, ph = 86 * s;
    m_draw.box(px, py, pw, ph, Colour{1, 1, 1, 0.05f}, 6 * s);
    float top = 60;
    for (const Sample& q : m_samples) top = std::max(top, std::fabs(q.speed) * 1.1f);
    auto curve = [&](auto&& value, Colour colour, float thick) {
        for (size_t i = 1; i < n; i++) {
            const float x0 = px + pw * float(200 - n + i - 1) / 199, x1 = px + pw * float(200 - n + i) / 199;
            m_draw.line(x0, py + ph - 3 * s - saturate(value(m_samples[i - 1])) * (ph - 6 * s), x1, py + ph - 3 * s - saturate(value(m_samples[i])) * (ph - 6 * s), thick, colour);
        }
    };
    curve([](const Sample& q) { return q.steer * 0.5f + 0.5f; }, kWhite.fade(0.45f), 1.5f * s);
    curve([](const Sample& q) { return q.brake; }, kRed, 2 * s);
    curve([](const Sample& q) { return q.throttle; }, kGreen, 2 * s);
    curve([&](const Sample& q) { return std::fabs(q.speed) / top; }, kAccent, 2.5f * s);
    float kx = px;
    auto key = [&](const std::string& name, Colour colour) {
        m_draw.disc(kx + 5 * s, py + ph + 20 * s, 4 * s, colour);
        kx += 16 * s + m_draw.text(Font::Text, 14 * s, kx + 15 * s, py + ph + 15 * s, name, kSoft) + 22 * s;
    };
    key(tr("ταχύτητα", "speed") + format(" (0-%.0f km/h)", double(top)), kAccent);
    key(tr("γκάζι", "throttle"), kGreen);
    key(tr("φρένο", "brake"), kRed);
    key(tr("τιμόνι", "steering"), kWhite.fade(0.6f));
}

} // namespace gcs

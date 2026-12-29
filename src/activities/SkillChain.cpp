#include "activities/SkillChain.h"
#include "activities/DriverLog.h"
#include "core/Log.h"
#include "ui/Language.h"

namespace gcs {

void SkillChain::reset() {
    loose();
    m_seen.clear(), m_waiting.clear();
    m_drift = m_driftRest = m_driftTime = m_air = m_way = m_fast = m_fastPoints = 0;
}

void SkillChain::add(const std::string& what, float points, float factor) {
    m_points += points;
    m_factor = std::min(m_factor + factor, kMostFactor);
    m_rest = kWait;
    m_lines.push_back({what, points, 0});
    if (m_lines.size() > 4) m_lines.erase(m_lines.begin());
}

void SkillChain::bank(DriverLog& log) {
    const float all = m_points * m_factor, xp = std::min(all / 40, 1500.0f);
    total += double(all);
    m_last = {all, xp, 0, false};
    log.reach(Stat::BestChain, all);
    log.experience(xp);
    loose();
}

void SkillChain::update(const DrivingNow& n, DriverLog& log, float dt) {
    if (!(dt > 0) || dt > 0.2f) return;
    m_last.age += dt;
    m_shock = std::max(m_shock - dt, 0.0f);
    for (Line& l : m_lines) l.age += dt;
    if (n.hit > 2.6f) { // that was too much
        if (m_points > 0 || m_drift > 150) m_last = {(m_points + m_drift) * m_factor, 0, 0, true};
        loose();
        m_waiting.clear();
        m_drift = m_driftTime = m_driftRest = m_air = m_way = 0;
        m_shock = 1.2f;
        return;
    }
    const float speed = std::hypot(n.velocity.x, n.velocity.z), kmh = speed * 3.6f;

    // Drift: the car looks somewhere else than it goes
    const float angle = speed > 3 ? std::fabs(std::atan2(n.sideways, std::fabs(n.speed))) * 57.29578f : 0;
    const bool slides = m_shock <= 0 && n.upright && n.wheels >= 2 && speed > 6.5f && n.speed > 1 && angle > 11 && angle < 80;
    if (slides) {
        const float gain = std::min(angle, 55.0f) * std::min(speed, 45.0f) * dt * (n.dirt ? 0.5f : 1.0f);
        m_drift += gain, m_driftTime += dt, m_driftRest = 0.55f;
        log.add(Stat::DriftPoints, gain);
        m_rest = std::max(m_rest, 1.2f); // keeps the combo alive
    } else if (m_drift > 0) {
        m_driftRest -= dt;
        if (m_driftRest <= 0) {
            if (m_drift > 140) {
                log.reach(Stat::BestDrift, m_drift);
                add(m_drift > 6000 ? tr("Τρελό ντριφτ", "Insane drift") : (m_drift > 2200 ? tr("Μεγάλο ντριφτ", "Long drift") : tr("Ντριφτ", "Drift")), m_drift, m_drift > 2200 ? 1.0f : 0.5f);
            }
            m_drift = m_driftTime = 0;
        }
    }

    // Through the air
    if (n.wheels == 0 && speed > 7) {
        m_air += dt, m_way += speed * dt;
    } else if (m_air > 0 && n.wheels >= 2) {
        if (m_air > 0.32f && n.upright && m_way > 5 && m_shock <= 0) {
            log.add(Stat::Jumps), log.reach(Stat::BestJump, m_way);
            add(tr("Άλμα ", "Jump ") + format("%.0f m", double(m_way)), m_way * 45, 0.5f);
        }
        m_air = m_way = 0;
    }

    // Fast
    if (kmh > std::max(n.limit + 45, 135.0f) && n.wheels >= 3) {
        m_fast += dt, m_fastPoints += (kmh - 90) * 0.9f * dt;
        m_rest = std::max(m_rest, 1.2f);
        if (m_fast > 3) add(tr("Ταχύτητα ", "Speed ") + format("%.0f km/h", double(kmh)), m_fastPoints, 0.1f), m_fast = m_fastPoints = 0;
    } else {
        m_fast = m_fastPoints = 0;
    }

    // Past other cars
    const Vec3 f = normalize(Vec3{n.forward.x, 0, n.forward.z}), right{-f.z, 0, f.x};
    for (auto& [number, s] : m_seen) s.age += dt, s.quiet = std::max(s.quiet - dt, 0.0f);
    for (const DrivingNow::Other& o : n.others) {
        const Vec3 d = o.place - n.place;
        const float ahead = dot(d, f), side = dot(d, right), closing = n.speed - dot(o.velocity, f);
        Seen& s = m_seen[o.number];
        const bool crossed = !s.fresh && s.age < 0.3f && s.ahead > 0 && ahead <= 0 && s.ahead - ahead < 12;
        if (crossed && m_shock <= 0 && s.quiet <= 0 && std::fabs(d.y) < 2.5f && speed > 9 && closing > 3) {
            const float gap = std::fabs(side) - n.wide - 0.92f;
            const bool towards = dot(o.velocity, f) < -2;
            if (gap > -0.3f && gap < 1.05f && closing > 8.5f) {
                m_waiting.push_back({gap < 0.4f ? tr("Στο χιλιοστό!", "By a hair!") : (towards ? tr("Ξυστά με αντίθετο", "Near miss, oncoming") : tr("Ξυστό πέρασμα", "Near miss")), (90 + closing * 5) * (towards ? 1.5f : 1.0f) * (gap < 0.4f ? 1.6f : 1.0f), 0.45f, true});
                s.quiet = 6;
            } else if (!towards && gap < 6 && length(o.velocity) > 3) {
                m_waiting.push_back({tr("Προσπέραση", "Overtaking"), 30 + closing * 2, 0.45f, false});
                s.quiet = 6;
            }
        }
        s.ahead = ahead, s.side = side, s.age = 0, s.fresh = false;
    }
    std::erase_if(m_seen, [](const auto& p) { return p.second.age > 8; });
    for (size_t i = 0; i < m_waiting.size();) {
        if ((m_waiting[i].wait -= dt) > 0) {
            i++;
            continue;
        }
        const Waiting w = m_waiting[i];
        m_waiting.erase(m_waiting.begin() + ptrdiff_t(i));
        log.add(w.miss ? Stat::NearMisses : Stat::Overtakes);
        add(w.text, w.points, w.miss ? 0.5f : 0.2f);
    }

    if (m_points > 0) {
        m_rest -= dt;
        if (m_rest <= 0) bank(log);
    }
}

} // namespace gcs

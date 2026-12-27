#include "navigation/Journey.h"
#include <algorithm>

namespace gcs {

namespace {
constexpr float kEnds = 95, kMiddle = 38, kPause = 5; // seconds: first and last leg, a leg in between, the dark picture
}

float Journey::speed(const Route& r, size_t i) {
    const float limit = i < r.limit.size() ? float(r.limit[i]) : 50.0f;
    return std::min(limit, 130.0f) / 3.6f * (limit >= 100 ? 0.93f : (limit >= 70 ? 0.85f : 0.68f)); // junctions and traffic lights in towns
}

void Journey::plan(const std::shared_ptr<const Route>& route, float at) {
    const Route& r = *route;
    clear();
    m_route = route;
    const size_t n = r.points.size();
    if (n < 3) return;
    std::vector<float> time(n, 0); // seconds from the start
    for (size_t i = 1; i < n; i++) time[i] = time[i - 1] + (r.along[i] - r.along[i - 1]) / speed(r, i);
    auto secondsAt = [&](float way) {
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::lower_bound(r.along.begin(), r.along.end(), way) - r.along.begin(), 1, ptrdiff_t(n) - 1));
        const float l = r.along[i] - r.along[i - 1];
        return time[i - 1] + (l > 0 ? (way - r.along[i - 1]) / l : 0) * (time[i] - time[i - 1]);
    };
    auto wayAt = [&](float seconds) {
        const size_t i = size_t(std::clamp<ptrdiff_t>(std::lower_bound(time.begin(), time.end(), seconds) - time.begin(), 1, ptrdiff_t(n) - 1));
        const float d = time[i] - time[i - 1];
        return r.along[i - 1] + (d > 0 ? saturate((seconds - time[i - 1]) / d) : 0) * (r.along[i] - r.along[i - 1]);
    };
    const float begin = secondsAt(at), end = time.back(), all = end - begin, budget = kMinutes * 60;
    m_minutes = all / 60;
    if (all <= budget + 60) { // short enough
        m_legs = {{at, r.length}};
        return;
    }
    const float first = wayAt(begin + kEnds), last = wayAt(end - kEnds);
    const int count = std::clamp(int((budget - 2 * kEnds - kPause) / (kMiddle + kPause)), 1, int((last - first) / 9000));
    m_legs.push_back({at, first});
    for (int k = 0; k < count; k++) { // spread over the way; a good place: a wide road, no bridge or tunnel at the start, no turn soon
        const float middle = lerp(first, last, (float(k) + 0.5f) / float(count)), half = (last - first) / float(count) * 0.36f;
        float best = -1e9f, place = middle;
        for (int j = -20; j <= 20; j++) {
            const float way = middle + half * float(j) / 20;
            const size_t i = size_t(std::clamp<ptrdiff_t>(std::lower_bound(r.along.begin(), r.along.end(), way) - r.along.begin(), 1, ptrdiff_t(n) - 2));
            float value = speed(r, i) * 3.6f - std::fabs(float(j)) * 0.6f;
            if (i < r.covered.size() && r.covered[i]) value -= 90;
            const float until = way + speed(r, i) * kMiddle;
            for (const Turn& t : r.turns)
                if (t.at > way - 60 && t.at < until) value -= t.at < way + 250 ? 60.0f : 8.0f;
            if (value > best) best = value, place = r.along[i];
        }
        const float stop = wayAt(secondsAt(place) + kMiddle);
        if (place > m_legs.back().to + 1500 && stop < last - 1500) m_legs.push_back({place, stop});
    }
    m_legs.push_back({last, r.length});
    float driven = 0;
    for (const Leg& l : m_legs) driven += secondsAt(l.to) - secondsAt(l.from);
    m_minutes = (driven + float(m_legs.size() - 1) * kPause) / 60;
}

int Journey::due(float at) const {
    if (!active()) return -1;
    for (size_t i = 0; i + 1 < m_legs.size(); i++)
        if (at >= m_legs[i].to && at < m_legs[i + 1].from - 400) return int(i) + 1;
    return -1;
}

} // namespace gcs

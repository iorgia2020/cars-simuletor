#include "core/Jobs.h"
#include <memory>

namespace gcs {

void Jobs::start(int threads) {
    m_quit = false;
    for (int i = 0; i < threads; i++) m_threads.emplace_back([this] { run(); });
}

void Jobs::stop() {
    {
        std::lock_guard lock(m_mutex);
        m_quit = true;
        m_queue.clear();
    }
    m_wake.notify_all();
    for (auto& t : m_threads) t.join();
    m_threads.clear();
}

void Jobs::add(std::function<void()> job) {
    {
        std::lock_guard lock(m_mutex);
        m_queue.push_back(std::move(job));
    }
    m_wake.notify_one();
}

int Jobs::waiting() {
    std::lock_guard lock(m_mutex);
    return int(m_queue.size());
}

void Jobs::run() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(m_mutex);
            m_wake.wait(lock, [this] { return m_quit || !m_queue.empty(); });
            if (m_quit) return;
            job = std::move(m_queue.front());
            m_queue.pop_front();
        }
        job();
    }
}

void Jobs::parallelFor(int count, const std::function<void(int)>& f) {
    if (count <= 0) return;
    struct Shared {
        std::atomic<int> next{0}, done{0};
        std::mutex mutex;
        std::condition_variable finished;
    };
    auto shared = std::make_shared<Shared>();
    const auto* function = &f; // only used while this call waits: a helper that comes late finds no work left
    auto work = [shared, count, function] {
        for (;;) {
            int i = shared->next++;
            if (i >= count) return;
            (*function)(i);
            if (++shared->done == count) {
                std::lock_guard lock(shared->mutex);
                shared->finished.notify_all();
            }
        }
    };
    int helpers = std::min(count - 1, threads());
    for (int i = 0; i < helpers; i++) add(work);
    work();
    std::unique_lock lock(shared->mutex);
    shared->finished.wait(lock, [&] { return shared->done == count; });
}

} // namespace gcs

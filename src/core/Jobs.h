// Worker threads for everything that must not make a frame longer: map squares, textures, pipelines.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace gcs {

class Jobs {
public:
    void start(int threads);
    void stop(); // finishes the job every thread is on and forgets the rest
    void add(std::function<void()> job);
    int threads() const { return int(m_threads.size()); }
    int waiting();
    // Runs f(0..count-1) on the workers and on the calling thread, returns when all are done
    void parallelFor(int count, const std::function<void(int)>& f);

private:
    void run();
    std::vector<std::thread> m_threads;
    std::deque<std::function<void()>> m_queue;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_quit = false;
};

} // namespace gcs

// Asks the router of the home (UPnP) to let friends from the internet in, and what its address looks like from outside
#pragma once
#include "online/Socket.h"
#include <atomic>
#include <mutex>
#include <thread>

namespace gcs::online {

class Doorway {
public:
    enum class State { Off, Working, Open, Refused, Shared }; // Refused: the router does not do that; Shared: the provider gives one address to many customers
    ~Doorway() { close(); }
    void open(uint16_t port); // on its own thread
    void close();             // the router forgets it again
    State state() const { return m_state; }
    Address outside() const; // Open

private:
    void work(uint16_t port);
    std::thread m_thread;
    std::atomic<State> m_state{State::Off};
    std::atomic<bool> m_quit{false};
    mutable std::mutex m_mutex;
    Address m_outside, m_router;
    std::string m_path, m_service;
    uint16_t m_port = 0;
};

} // namespace gcs::online

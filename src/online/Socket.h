// UDP sockets for Windows and Linux. This folder knows nothing of the game, so that the server also runs without it
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gcs::online {

struct Address {
    uint32_t ip = 0; // 127.0.0.1 is 0x7F000001
    uint16_t port = 0;
    bool operator==(const Address&) const = default;
    explicit operator bool() const { return ip != 0 && port != 0; }
    std::string text() const;
    bool local() const { return ip >> 24 == 127; }
    bool inside() const; // of a home or shop network, not reachable from the internet
};
bool parse(const std::string& text, Address& out, uint16_t usualPort); // 1.2.3.4 or 1.2.3.4:5; no names

bool startSockets(); // once for every program; may be called again
uint32_t milliseconds(); // of a clock that never goes back

class UdpSocket {
public:
    ~UdpSocket() { close(); }
    UdpSocket() = default;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    bool open(uint16_t port); // 0: any free one
    void close();
    bool isOpen() const { return m_socket != kNo; }
    uint16_t port() const { return m_port; }
    int receive(uint8_t* data, int size, Address& from); // bytes, 0: nothing there
    bool send(const Address& to, const uint8_t* data, int size);
    bool send(const Address& to, const std::vector<uint8_t>& data) { return send(to, data.data(), int(data.size())); }
    void wait(int ms); // until something arrives

private:
    static constexpr uint64_t kNo = ~0ull;
    uint64_t m_socket = kNo;
    uint16_t m_port = 0;
};

std::vector<Address> broadcasts(); // of all networks of this computer; port 0
std::vector<Address> addresses();  // of this computer; port 0
bool lookUp(const std::string& name, Address& out, uint16_t usualPort); // name or name:port; waits for the answer of the name server

} // namespace gcs::online

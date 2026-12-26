#include "online/Socket.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
using Length = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
using Length = socklen_t;
#endif

namespace gcs::online {

std::string Address::text() const {
    char t[32];
    std::snprintf(t, sizeof t, "%u.%u.%u.%u:%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255, port);
    return t;
}
bool Address::inside() const {
    return ip >> 24 == 10 || ip >> 24 == 127 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8 || ip >> 16 == 0xA9FE || ip >> 22 == 0x191; // the last one: 100.64/10, shared by the customers of a provider
}

bool parse(const std::string& s, Address& out, uint16_t usual) {
    unsigned a, b, c, d, p = usual;
    int end = 0;
    if (std::sscanf(s.c_str(), "%3u.%3u.%3u.%3u%n", &a, &b, &c, &d, &end) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
    if (s[size_t(end)] == ':') {
        int more = 0;
        if (std::sscanf(s.c_str() + end + 1, "%5u%n", &p, &more) != 1 || p == 0 || p > 65535) return false;
        end += 1 + more;
    }
    if (size_t(end) != s.size()) return false;
    out = {a << 24 | b << 16 | c << 8 | d, uint16_t(p)};
    return out.ip != 0;
}

bool startSockets() {
#ifdef _WIN32
    static const bool good = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return good;
#else
    return true;
#endif
}

uint32_t milliseconds() {
    static const auto begin = std::chrono::steady_clock::now() - std::chrono::seconds(100);
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count());
}

bool UdpSocket::open(uint16_t port) {
    close();
    if (!startSockets()) return false;
    SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
    if (s == INVALID_SOCKET) return false;
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
    BOOL off = FALSE; // an answer "nobody there" must not close the socket for everybody else
    DWORD bytes = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, nullptr, 0, &bytes, nullptr, nullptr);
#else
    if (s < 0) return false;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int yes = 1, room = 1 << 20;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof yes);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room), sizeof room);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&room), sizeof room);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    m_socket = uint64_t(s);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        close();
        return false;
    }
    Length n = sizeof a;
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
    m_port = ntohs(a.sin_port);
    return true;
}

void UdpSocket::close() {
    if (m_socket == kNo) return;
#ifdef _WIN32
    closesocket(SOCKET(m_socket));
#else
    ::close(SOCKET(m_socket));
#endif
    m_socket = kNo;
    m_port = 0;
}

int UdpSocket::receive(uint8_t* data, int size, Address& from) {
    if (m_socket == kNo) return 0;
    sockaddr_in a{};
    Length n = sizeof a;
    const int got = int(recvfrom(SOCKET(m_socket), reinterpret_cast<char*>(data), size_t(size), 0, reinterpret_cast<sockaddr*>(&a), &n));
    if (got <= 0) return 0;
    from = {ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)};
    return got;
}

bool UdpSocket::send(const Address& to, const uint8_t* data, int size) {
    if (m_socket == kNo || !to) return false;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(to.ip);
    a.sin_port = htons(to.port);
    return int(sendto(SOCKET(m_socket), reinterpret_cast<const char*>(data), size_t(size), 0, reinterpret_cast<const sockaddr*>(&a), sizeof a)) == size;
}

void UdpSocket::wait(int ms) {
    if (m_socket == kNo) return;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(SOCKET(m_socket), &set);
    timeval t{ms / 1000, (ms % 1000) * 1000};
    select(int(m_socket) + 1, &set, nullptr, nullptr, &t);
}

namespace {
template <class F> void networks(F&& each) { // address, mask
#ifdef _WIN32
    ULONG size = 0;
    GetIpAddrTable(nullptr, &size, FALSE);
    std::vector<uint8_t> b(size + 64);
    size = ULONG(b.size());
    auto* t = reinterpret_cast<MIB_IPADDRTABLE*>(b.data());
    if (GetIpAddrTable(t, &size, FALSE) != NO_ERROR) return;
    for (DWORD i = 0; i < t->dwNumEntries; i++) each(ntohl(t->table[i].dwAddr), ntohl(t->table[i].dwMask));
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return;
    for (ifaddrs* i = list; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_netmask && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP))
            each(ntohl(reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr.s_addr), ntohl(reinterpret_cast<sockaddr_in*>(i->ifa_netmask)->sin_addr.s_addr));
    freeifaddrs(list);
#endif
}
} // namespace

std::vector<Address> broadcasts() {
    startSockets();
    std::vector<Address> r{{0xFFFFFFFFu, 0}, {0x7F000001u, 0}};
    networks([&](uint32_t ip, uint32_t mask) {
        if (ip && ip >> 24 != 127) r.push_back({ip | ~mask, 0});
    });
    return r;
}
std::vector<Address> addresses() {
    startSockets();
    std::vector<Address> r;
    networks([&](uint32_t ip, uint32_t) {
        if (ip && ip >> 24 != 127 && ip >> 16 != 0xA9FE) r.push_back({ip, 0});
    });
    return r;
}

bool lookUp(const std::string& name, Address& out, uint16_t usual) {
    if (parse(name, out, usual)) return true;
    startSockets();
    std::string host = name;
    unsigned port = usual;
    if (const size_t p = host.rfind(':'); p != std::string::npos) port = unsigned(std::atoi(host.c_str() + p + 1)), host.resize(p);
    if (host.empty() || host.size() > 200 || port == 0 || port > 65535) return false;
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host.c_str(), nullptr, &want, &found) != 0 || !found) return false;
    out = {ntohl(reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr.s_addr), uint16_t(port)};
    freeaddrinfo(found);
    return bool(out);
}

} // namespace gcs::online

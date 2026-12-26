#include "online/Doorway.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
#define closesocket ::close
#endif

namespace gcs::online {

namespace {
// One question over TCP; the whole answer, or nothing. mine: the own address on the way there
std::string ask(const Address& to, const std::string& question, Address* mine = nullptr) {
    std::string out;
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#ifdef _WIN32
    if (s == INVALID_SOCKET) return out;
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    if (s < 0) return out;
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(to.ip), a.sin_port = htons(to.port);
    connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
    auto ready = [&](bool write) {
        fd_set set, bad;
        FD_ZERO(&set);
        FD_ZERO(&bad);
        FD_SET(s, &set);
        FD_SET(s, &bad);
        timeval t{3, 0};
        return select(int(s) + 1, write ? nullptr : &set, write ? &set : nullptr, &bad, &t) > 0 && FD_ISSET(s, &set);
    };
    if (ready(true)) {
        if (mine) {
            sockaddr_in m{};
#ifdef _WIN32
            int n = sizeof m;
#else
            socklen_t n = sizeof m;
#endif
            getsockname(s, reinterpret_cast<sockaddr*>(&m), &n);
            *mine = {ntohl(m.sin_addr.s_addr), ntohs(m.sin_port)};
        }
        if (send(s, question.data(), int(question.size()), 0) == int(question.size())) {
            char b[2048];
            while (out.size() < 300000 && ready(false)) {
                const int n = int(recv(s, b, sizeof b, 0));
                if (n <= 0) break;
                out.append(b, size_t(n));
                // Some routers leave the line open: the length says when it is all there
                const size_t head = out.find("\r\n\r\n");
                if (head == std::string::npos) continue;
                std::string low = out.substr(0, head);
                for (char& c : low) c = char(std::tolower(uint8_t(c)));
                const size_t l = low.find("content-length:");
                if (l != std::string::npos && out.size() >= head + 4 + size_t(std::strtoul(low.c_str() + l + 15, nullptr, 10))) break;
            }
        }
    }
    closesocket(s);
    return out;
}
std::string between(const std::string& s, const std::string& a, const std::string& b, size_t from = 0) {
    const size_t i = s.find(a, from);
    if (i == std::string::npos) return "";
    const size_t j = s.find(b, i + a.size());
    return j == std::string::npos ? "" : s.substr(i + a.size(), j - i - a.size());
}
std::string order(const Address& router, const std::string& path, const std::string& service, const std::string& what, const std::string& with, Address* mine = nullptr) {
    const std::string body = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + what +
                             " xmlns:u=\"" + service + "\">" + with + "</u:" + what + "></s:Body></s:Envelope>\r\n";
    return ask(router, "POST " + path + " HTTP/1.1\r\nHost: " + router.text() + "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + service + "#" + what + "\"\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body, mine);
}
bool good(const std::string& answer) { return answer.compare(0, 7, "HTTP/1.") == 0 && answer.size() > 12 && answer.compare(9, 3, "200") == 0; }
} // namespace

Address Doorway::outside() const {
    std::lock_guard lock(m_mutex);
    return m_outside;
}

void Doorway::open(uint16_t port) {
    close();
    startSockets();
    m_quit = false;
    m_state = State::Working;
    m_thread = std::thread([this, port] { work(port); });
}

void Doorway::close() {
    m_quit = true;
    if (m_thread.joinable()) m_thread.join();
    if (m_port) order(m_router, m_path, m_service, "DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(m_port) + "</NewExternalPort><NewProtocol>UDP</NewProtocol>");
    m_port = 0;
    m_state = State::Off;
}

void Doorway::work(uint16_t port) {
    m_state = State::Refused; // until it is better
    auto done = [&](State s) { m_state = s; };
    done(State::Working);
    UdpSocket call;
    if (!call.open(0)) return done(State::Refused);
    static const char* const kinds[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "upnp:rootdevice"};
    std::vector<std::string> seen;
    const uint32_t begun = milliseconds();
    uint32_t called = begun - 5000;
    while (!m_quit && milliseconds() - begun < 6000) {
        if (milliseconds() - called > 1500) {
            called = milliseconds();
            for (const char* k : kinds) {
                const std::string q = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: ") + k + "\r\n\r\n";
                call.send({0xEFFFFFFA, 1900}, reinterpret_cast<const uint8_t*>(q.data()), int(q.size()));
            }
        }
        call.wait(100);
        uint8_t data[2048];
        Address from;
        const int n = call.receive(data, sizeof data, from);
        if (n <= 0) continue;
        std::string answer(reinterpret_cast<char*>(data), size_t(n)), low = answer;
        for (char& c : low) c = char(std::tolower(uint8_t(c)));
        const size_t l = low.find("location:");
        if (l == std::string::npos) continue;
        std::string url = answer.substr(l + 9, answer.find_first_of("\r\n", l) - l - 9);
        url.erase(0, url.find_first_not_of(' '));
        if (url.compare(0, 7, "http://") != 0 || std::find(seen.begin(), seen.end(), url) != seen.end() || seen.size() > 12) continue;
        seen.push_back(url);
        const size_t slash = url.find('/', 7);
        Address router;
        if (slash == std::string::npos || !parse(url.substr(7, slash - 7), router, 80) || router.ip != from.ip || !router.inside()) continue; // only the device that has answered itself
        const std::string text = ask(router, "GET " + url.substr(slash) + " HTTP/1.1\r\nHost: " + router.text() + "\r\nConnection: close\r\n\r\n");
        for (const char* service : {"urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1"}) {
            const size_t at = text.find(service);
            if (at == std::string::npos || m_quit) continue;
            std::string path = between(text, "<controlURL>", "</controlURL>", at);
            if (path.compare(0, 7, "http://") == 0) path = path.find('/', 7) == std::string::npos ? "/" : path.substr(path.find('/', 7));
            if (path.empty() || path.size() > 200 || path.find_first_of(" \r\n") != std::string::npos) continue;
            if (path[0] != '/') path = "/" + path;
            Address mine, outside;
            const std::string ip = between(order(router, path, service, "GetExternalIPAddress", "", &mine), "<NewExternalIPAddress>", "</NewExternalIPAddress>");
            if (!parse(ip, outside, port) || !mine.ip) continue;
            const Address own{mine.ip, 0};
            const std::string head = "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" + std::to_string(port) +
                                     "</NewInternalPort><NewInternalClient>" + own.text().substr(0, own.text().find(':')) + "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Greece Car Simulator</NewPortMappingDescription><NewLeaseDuration>";
            bool open = good(order(router, path, service, "AddPortMapping", head + "14400</NewLeaseDuration>"));
            if (!open) open = good(order(router, path, service, "AddPortMapping", head + "0</NewLeaseDuration>")); // some know only "for ever"
            if (!open) continue;
            m_router = router, m_path = path, m_service = service, m_port = port;
            {
                std::lock_guard lock(m_mutex);
                m_outside = outside;
            }
            return done(outside.inside() ? State::Shared : State::Open);
        }
    }
    done(State::Refused);
}

} // namespace gcs::online

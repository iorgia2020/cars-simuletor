#include "app/OnlinePlay.h"
#include "core/Files.h"
#include "core/Log.h"
#include "ui/Language.h"
#include <windows.h>
#include <winhttp.h>

namespace gcs {

namespace {
constexpr uint8_t kLookVersion = 1;

// online/rooms.txt of the project: rooms that are always open. Nothing about the player is sent
std::vector<std::string> fetchRooms() {
    std::vector<std::string> list;
    auto lines = [&](const std::string& text) {
        std::string line;
        for (char c : text + "\n") {
            if (c != '\n' && c != '\r') {
                line += c;
                continue;
            }
            const size_t end = line.find_last_not_of(" \t"), begin = line.find_first_not_of(" \t");
            if (begin != std::string::npos && line[begin] != '#' && end - begin < 100 && list.size() < 30) list.push_back(line.substr(begin, end - begin + 1));
            line.clear();
        }
    };
    HINTERNET s = WinHttpOpen(L"GreeceCarSimulator", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return list;
    WinHttpSetTimeouts(s, 4000, 4000, 4000, 4000);
    HINTERNET c = WinHttpConnect(s, L"raw.githubusercontent.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/iorgia2020/cars-simuletor/main/online/rooms.txt", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    std::string text;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD status = 0, size = sizeof status;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        char b[2048];
        for (DWORD n = 0; status == 200 && text.size() < 20000 && WinHttpReadData(r, b, sizeof b, &n) && n;) text.append(b, n);
    }
    for (HINTERNET h : {r, c, s})
        if (h) WinHttpCloseHandle(h);
    lines(text);
    return list;
}
} // namespace

std::vector<uint8_t> packLook(const CarLook& l) {
    std::vector<uint8_t> b{kLookVersion, uint8_t(l.id.size())};
    b.insert(b.end(), l.id.begin(), l.id.end());
    b.push_back(uint8_t(l.paint)), b.push_back(uint8_t(l.leather)), b.push_back(uint8_t(kTunes));
    for (int k = 0; k < kTunes; k++) b.push_back(uint8_t(l.tuning[Tune(k)]));
    return b;
}

bool unpackLook(const std::vector<uint8_t>& b, const CarCatalogue& cars, CarLook& l) {
    if (b.size() < 2 || b[0] != kLookVersion || b.size() < size_t(b[1]) + 5) return false;
    const std::string id(b.begin() + 2, b.begin() + 2 + b[1]);
    if (!cars.has(id)) return false;
    l = CarLook();
    l.id = id;
    size_t at = 2u + b[1];
    l.paint = std::min<int>(b[at], (CarCatalogue::detailed(id) ? 9 : int(streetPaints().size())) - 1);
    l.leather = std::min<int>(b[at + 1], 3);
    const int count = b[at + 2];
    at += 3;
    const CarData& data = cars.get(id).data;
    for (int k = 0; k < std::min(count, kTunes) && at + size_t(k) < b.size(); k++)
        if (tuneFits(Tune(k), data, id)) l.tuning[Tune(k)] = std::min<int>(b[at + size_t(k)], int(tunePlace(Tune(k)).options.size()) - 1);
    return true;
}

void OnlinePlay::host(const std::string& name, const std::vector<uint8_t>& look_, const online::World& world, bool internet) {
    leave();
    online::ServerOptions o;
    o.name = name;
    o.players = 16;
    o.world = world;
    if (!m_server.start(o)) {
        trouble = tr("Δεν άνοιξε το δωμάτιο: η θύρα UDP 47650 είναι πιασμένη ή κλειδωμένη.", "The room could not be opened: UDP port 47650 is taken or locked.");
        return;
    }
    m_server.runAlone();
    m_hosting = true, m_internet = internet, m_open = 0;
    if (internet) m_door.open(m_server.port());
    client.join(online::Address{0x7F000001, m_server.port()}.text(), name, look_, m_server.ownerKey());
    log::info("online: own room on port %u%s", m_server.port(), internet ? ", with a door to the internet" : "");
}

void OnlinePlay::join(const std::string& address, const std::string& name, const std::vector<uint8_t>& look_) {
    leave();
    client.join(address, name, look_);
}

void OnlinePlay::leave() {
    client.leave();
    if (m_hosting) m_server.stop(), m_door.close();
    m_hosting = m_internet = false;
    tags.clear(), order.clear();
    trouble.clear();
    raceWay = 0, racePossible = true;
}

std::string OnlinePlay::code() const {
    if (!m_hosting) return "";
    if (m_door.state() == online::Doorway::State::Open) return online::codeOf({m_door.outside().ip, m_server.port()});
    const auto own = online::addresses();
    return own.empty() ? "" : online::codeOf({own[0].ip, m_server.port()});
}

std::string OnlinePlay::doorText() const {
    using State = online::Doorway::State;
    if (!m_internet) return tr("Μπαίνουν όσοι είναι στο ίδιο δίκτυο (σπίτι, internet café). Το δωμάτιο εμφανίζεται μόνο του στη λίστα τους.", "Players in the same network can come in (home, internet café). The room shows up in their list by itself.");
    switch (m_door.state()) {
        case State::Working: return tr("Ανοίγω την πόρτα προς το internet…", "Opening the door to the internet…");
        case State::Open: return tr("Έτοιμο: δώσε τον κωδικό στους φίλους σου. Μπαίνουν από όπου και αν είναι.", "Ready: give the code to your friends. They can come in from anywhere.");
        case State::Shared: return tr("Ο πάροχός σου μοιράζει μία διεύθυνση σε πολλούς πελάτες. Από το internet δεν μπορεί να μπει κανείς εδώ. Ας ανοίξει το δωμάτιο ένας φίλος σου.", "Your provider shares one address between many customers. Nobody can come in from the internet. Let a friend open the room.");
        default: return tr("Το router δεν άνοιξε μόνο του. Άνοιξε σε αυτό τη θύρα UDP 47650 προς αυτόν τον υπολογιστή, ή ας ανοίξει το δωμάτιο ένας φίλος σου. Στο ίδιο δίκτυο δουλεύει κανονικά.", "The router did not open by itself. Forward UDP port 47650 to this computer, or let a friend open the room. In the same network it works.");
    }
}

void OnlinePlay::look(bool on) {
    if (on == m_looking) return;
    m_looking = on;
    if (!on) return browser.close();
    browser.open({});
    if (!m_asked) m_asked = true, m_list = std::async(std::launch::async, fetchRooms);
}

void OnlinePlay::update(const online::CarState& own, float dt) {
    if (m_list.valid() && m_list.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        browser.ask(m_list.get());
        m_asked = false; // the next time the page opens it is read again
    }
    if (m_looking) browser.update();
    if (m_hosting && m_internet && (m_open += dt) > 3 * 3600) m_open = 0, m_door.open(m_server.port()); // the router forgets it after four hours
    const Phase before = client.phase();
    client.update(own);
    for (const online::Client::Line& l : client.news) {
        if (l.from == 0xFF) {
            const std::string who = l.text.size() > 2 ? l.text.substr(2) : "";
            if (who != client.name()) note(l.text[0] == '+' ? who + tr(" μπήκε", " came in") : who + tr(" έφυγε", " has left"));
        } else if (!muted.count(l.name)) {
            chat.push_back({l.name, l.text, false, 0});
        }
    }
    client.news.clear();
    while (chat.size() > 40) chat.pop_front();
    for (ChatLine& l : chat) l.age += dt;
    if (client.phase() == Phase::Online && before != Phase::Online) {
        trouble.clear();
        note(tr("Είσαι online: ", "You are online: ") + client.room());
        log::info("online: in the room \"%s\" as number %d", client.room().c_str(), client.id());
    }
    if (client.phase() == Phase::Failed && before != Phase::Failed) {
        using online::Refusal;
        switch (client.why()) {
            case Refusal::Full: trouble = tr("Το δωμάτιο είναι γεμάτο.", "The room is full."); break;
            case Refusal::OldGame: trouble = tr("Το δωμάτιο έχει νεότερη έκδοση του παιχνιδιού. Κατέβασε την καινούρια.", "The room has a newer version of the game. Get the new one."); break;
            case Refusal::OldServer: trouble = tr("Το δωμάτιο έχει παλιά έκδοση του παιχνιδιού.", "The room has an old version of the game."); break;
            case Refusal::Kicked: trouble = tr("Ο ιδιοκτήτης σε έβγαλε από το δωμάτιο.", "The owner has sent you out of the room."); break;
            case Refusal::Closed: trouble = tr("Το δωμάτιο έκλεισε ή χάθηκε η σύνδεση.", "The room was closed or the connection was lost."); break;
            case Refusal::Name: trouble = tr("Γράψε πρώτα ένα όνομα.", "Write a name first."); break;
            default: trouble = tr("Κανείς δεν απάντησε. Έλεγξε τον κωδικό, και αν το δωμάτιο είναι ανοιχτό.", "Nobody has answered. Check the code, and whether the room is open."); break;
        }
        note(trouble);
        log::info("online: left (%d)", int(client.why()));
        if (m_hosting) m_server.stop(), m_door.close(), m_hosting = false;
        tags.clear(), order.clear();
    }
}

} // namespace gcs

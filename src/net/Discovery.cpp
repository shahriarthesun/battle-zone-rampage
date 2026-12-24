#include "net/Discovery.hpp"

#include "core/Log.hpp"
#include "net/Protocol.hpp"

#include <SFML/Network/Packet.hpp>

#include <algorithm>
#include <cctype>
#include <random>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace bzr::net {

namespace {

constexpr std::uint32_t kMagic = 0x425A5244;  // "BZRD"
constexpr std::uint8_t kQuery = 1;
constexpr std::uint8_t kAnswer = 2;
constexpr float kResendInterval = 0.25f;

bool validCode(std::uint32_t code) { return code >= kRoomCodeMin && code <= kRoomCodeMax; }

sf::Packet header(std::uint8_t kind, std::uint32_t code) {
    sf::Packet p;
    p << kMagic << kProtocolVersion << kind << code;
    return p;
}

bool readHeader(sf::Packet& p, std::uint8_t& kind, std::uint32_t& code) {
    std::uint32_t magic = 0;
    std::uint16_t version = 0;
    if (!(p >> magic >> version >> kind >> code)) return false;
    return magic == kMagic && version == kProtocolVersion && validCode(code);
}

// Every IPv4 address of this machine (Wi-Fi, Ethernet, virtual adapters).
std::vector<sf::IpAddress> localAddresses() {
    std::vector<sf::IpAddress> out;
    char name[256] = {};
    if (gethostname(name, sizeof(name) - 1) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        addrinfo* list = nullptr;
        if (getaddrinfo(name, nullptr, &hints, &list) == 0) {
            for (addrinfo* a = list; a; a = a->ai_next) {
                const auto* sin = reinterpret_cast<const sockaddr_in*>(a->ai_addr);
                const sf::IpAddress ip(ntohl(sin->sin_addr.s_addr));
                if (ip != sf::IpAddress::LocalHost && std::find(out.begin(), out.end(), ip) == out.end()) out.push_back(ip);
            }
            freeaddrinfo(list);
        }
    }
    if (auto ip = sf::IpAddress::getLocalAddress(); ip && std::find(out.begin(), out.end(), *ip) == out.end())
        out.push_back(*ip);
    return out;
}

}  // namespace

std::uint32_t generateRoomCode() {
    std::random_device rd;
    std::uniform_int_distribution<std::uint32_t> dist(kRoomCodeMin, kRoomCodeMax);
    return dist(rd);
}

std::optional<std::uint32_t> parseRoomCode(const std::string& text) {
    std::string digits;
    for (char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isdigit(c)) digits += ch;
        else if (ch != ' ' && ch != '-') return std::nullopt;
    }
    if (digits.size() != 6) return std::nullopt;
    const auto code = static_cast<std::uint32_t>(std::stoul(digits));
    if (!validCode(code)) return std::nullopt;
    return code;
}

std::string formatRoomCode(std::uint32_t code) {
    std::string s = std::to_string(code);
    if (s.size() == 6) s.insert(3, " ");
    return s;
}

// ---------------------------------------------------------------- beacon

bool RoomBeacon::open(unsigned short port) {
    close();
    m_socket.setBlocking(false);
    if (m_socket.bind(port) != sf::Socket::Status::Done) {
        log::warn("[discovery] UDP port ", port, " is busy; players will not find this room by code");
        return false;
    }
    m_open = true;
    log::info("[discovery] answering room-code queries on UDP port ", port);
    return true;
}

void RoomBeacon::close() {
    if (m_open) m_socket.unbind();
    m_open = false;
}

void RoomBeacon::poll(const RoomInfo& info) {
    if (!m_open) return;
    for (int guard = 0; guard < 32; ++guard) {
        sf::Packet in;
        std::optional<sf::IpAddress> from;
        unsigned short fromPort = 0;
        if (m_socket.receive(in, from, fromPort) != sf::Socket::Status::Done || !from) return;
        std::uint8_t kind = 0;
        std::uint32_t code = 0;
        if (!readHeader(in, kind, code) || kind != kQuery || code != info.code) continue;
        sf::Packet out = header(kAnswer, info.code);
        out << static_cast<std::uint16_t>(info.tcpPort) << info.players << info.maxPlayers << static_cast<std::uint8_t>(info.inMatch ? 1 : 0);
        (void)m_socket.send(out, *from, fromPort);
    }
}

// ---------------------------------------------------------------- finder

bool RoomFinder::start(std::uint32_t code, float timeoutSeconds, unsigned short port, std::vector<sf::IpAddress> extraTargets) {
    stop();
    m_error.clear();
    m_host.reset();
    m_room = {};
    if (!validCode(code)) {
        m_error = "Room codes have 6 digits";
        m_result = Result::NotFound;
        return false;
    }
    m_socket.setBlocking(false);
    if (m_socket.bind(sf::Socket::AnyPort) != sf::Socket::Status::Done) {
        m_error = "Could not open a UDP socket for the search";
        m_result = Result::NotFound;
        return false;
    }
    m_code = code;
    m_port = port;
    m_timeout = timeoutSeconds;
    m_elapsed = 0.f;
    m_resend = 0.f;

    // Limited broadcast reaches the adapter of the default route; directed
    // broadcasts (assuming the usual /24 home network) cover every other
    // adapter; loopback finds a host running on this same PC.
    m_targets = {sf::IpAddress::Broadcast, sf::IpAddress::LocalHost};
    for (const sf::IpAddress& ip : localAddresses()) {
        const sf::IpAddress directed((ip.toInteger() & 0xFFFFFF00u) | 0xFFu);
        if (std::find(m_targets.begin(), m_targets.end(), directed) == m_targets.end()) m_targets.push_back(directed);
    }
    for (const auto& t : extraTargets)
        if (std::find(m_targets.begin(), m_targets.end(), t) == m_targets.end()) m_targets.push_back(t);

    m_result = Result::Searching;
    sendQueries();
    log::info("[discovery] searching for room ", formatRoomCode(code), " (", m_targets.size(), " targets)");
    return true;
}

void RoomFinder::stop() {
    m_socket.unbind();
    if (m_result == Result::Searching) m_result = Result::Idle;
}

void RoomFinder::sendQueries() {
    sf::Packet q = header(kQuery, m_code);  // UdpSocket::send takes a non-const packet
    for (const auto& t : m_targets) (void)m_socket.send(q, t, m_port);
}

RoomFinder::Result RoomFinder::update(float dt) {
    if (m_result != Result::Searching) return m_result;

    for (int guard = 0; guard < 32; ++guard) {
        sf::Packet in;
        std::optional<sf::IpAddress> from;
        unsigned short fromPort = 0;
        if (m_socket.receive(in, from, fromPort) != sf::Socket::Status::Done || !from) break;
        std::uint8_t kind = 0;
        std::uint32_t code = 0;
        std::uint16_t tcpPort = 0;
        std::uint8_t players = 0, maxPlayers = 0, inMatch = 0;
        if (!readHeader(in, kind, code) || kind != kAnswer || code != m_code) continue;
        if (!(in >> tcpPort >> players >> maxPlayers >> inMatch) || tcpPort == 0) continue;
        m_room = {code, tcpPort, players, maxPlayers, inMatch != 0};
        m_host = *from;
        m_result = Result::Found;
        m_socket.unbind();
        log::info("[discovery] room ", formatRoomCode(code), " is hosted at ", from->toString(), ":", tcpPort);
        return m_result;
    }

    m_elapsed += dt;
    m_resend += dt;
    if (m_resend >= kResendInterval) {
        m_resend = 0.f;
        sendQueries();
    }
    if (m_elapsed >= m_timeout) {
        m_socket.unbind();
        m_result = Result::NotFound;
        m_error = "No room " + formatRoomCode(m_code) +
                  " found. Check the code and that you are on the host's Wi-Fi; "
                  "the host's firewall must allow Battle Zone Rampage.";
        log::warn("[discovery] room ", formatRoomCode(m_code), " not found");
    }
    return m_result;
}

}  // namespace bzr::net

#pragma once
// LAN room discovery by 6-digit code.
//
// A host owns a random room code (100000-999999). Its server thread polls a
// RoomBeacon: a UDP socket on kDiscoveryPort that answers queries carrying the
// same code with the TCP port to connect to. A joining player's RoomFinder
// broadcasts the query on the local network (plus loopback, for two copies on
// one PC) and resends it until a host answers or the search times out.
//
// Packets are tiny sf::Packets with a magic number and the protocol version;
// anything else is ignored. The code is also checked again by the server in
// the TCP handshake, so it doubles as the room's password.

#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/UdpSocket.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bzr::net {

inline constexpr unsigned short kDiscoveryPort = 53001;
inline constexpr std::uint32_t kRoomCodeMin = 100000;
inline constexpr std::uint32_t kRoomCodeMax = 999999;

[[nodiscard]] std::uint32_t generateRoomCode();
// Accepts "482915", "482 915" or "482-915". Returns nullopt for anything else.
[[nodiscard]] std::optional<std::uint32_t> parseRoomCode(const std::string& text);
[[nodiscard]] std::string formatRoomCode(std::uint32_t code);  // "482 915"

struct RoomInfo {
    std::uint32_t code = 0;
    unsigned short tcpPort = 0;
    std::uint8_t players = 0;
    std::uint8_t maxPlayers = 0;
    bool inMatch = false;
};

// Server side. Not thread-safe; owned and polled by the server thread.
class RoomBeacon {
public:
    bool open(unsigned short port = kDiscoveryPort);
    void close();
    [[nodiscard]] bool isOpen() const { return m_open; }
    // Answers every pending query whose code matches info.code. Non-blocking.
    void poll(const RoomInfo& info);

private:
    sf::UdpSocket m_socket;
    bool m_open = false;
};

// Client side. Polled from the main thread; never blocks.
class RoomFinder {
public:
    enum class Result { Idle, Searching, Found, NotFound };

    // extraTargets: additional addresses to query directly (tests, unusual networks).
    bool start(std::uint32_t code, float timeoutSeconds = 4.f, unsigned short port = kDiscoveryPort,
               std::vector<sf::IpAddress> extraTargets = {});
    void stop();
    Result update(float dt);

    [[nodiscard]] Result result() const { return m_result; }
    [[nodiscard]] const RoomInfo& room() const { return m_room; }
    [[nodiscard]] std::optional<sf::IpAddress> hostAddress() const { return m_host; }
    [[nodiscard]] const std::string& error() const { return m_error; }

private:
    void sendQueries();

    sf::UdpSocket m_socket;
    Result m_result = Result::Idle;
    std::uint32_t m_code = 0;
    unsigned short m_port = kDiscoveryPort;
    float m_elapsed = 0.f;
    float m_timeout = 4.f;
    float m_resend = 0.f;
    std::vector<sf::IpAddress> m_targets;
    RoomInfo m_room;
    std::optional<sf::IpAddress> m_host;
    std::string m_error;
};

}  // namespace bzr::net

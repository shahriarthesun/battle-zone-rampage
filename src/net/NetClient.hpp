#pragma once
// Client side of the LAN protocol. Runs on the main thread (polled each
// frame); only the initial TCP connect happens on a worker so the UI never
// freezes while a host is unreachable.

#include "net/Connection.hpp"
#include "net/Discovery.hpp"
#include "net/Protocol.hpp"

#include <SFML/System/Clock.hpp>

#include <array>
#include <deque>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace bzr::net {

class NetClient {
public:
    enum class State { Idle, Searching, Connecting, Handshaking, Connected, Failed, Closed };

    NetClient();
    ~NetClient();
    NetClient(const NetClient&) = delete;
    NetClient& operator=(const NetClient&) = delete;

    void connect(const std::string& host, unsigned short port, const HelloMsg& hello);
    // Finds the room by code on the LAN (UDP broadcast), then connects to it.
    // hello.roomCode is set to the code.
    void joinRoom(std::uint32_t code, const HelloMsg& hello, unsigned short discoveryPort = kDiscoveryPort,
                  std::vector<sf::IpAddress> extraTargets = {});
    [[nodiscard]] std::string hostAddress() const { return m_hostAddress; }
    void disconnect();
    void update();  // call every frame

    [[nodiscard]] State state() const { return m_state; }
    [[nodiscard]] const std::string& error() const { return m_error; }
    [[nodiscard]] std::uint8_t clientId() const { return m_clientId; }
    [[nodiscard]] bool inMatch() const { return m_inMatch; }
    [[nodiscard]] std::uint16_t rttMs() const { return m_rtt; }
    [[nodiscard]] float kbpsIn() const { return m_kbpsIn; }
    [[nodiscard]] float kbpsOut() const { return m_kbpsOut; }

    // Lobby
    [[nodiscard]] const LobbyStateMsg& lobby() const { return m_lobby; }
    [[nodiscard]] std::uint32_t lobbyVersion() const { return m_lobbyVersion; }
    void requestTeam(sim::Team team);

    // Match
    std::optional<MatchStartMsg> takeMatchStart();
    std::optional<MatchEndMsg> takeMatchEnd();
    std::deque<SnapshotMsg>& snapshots() { return m_snapshots; }
    [[nodiscard]] const std::array<sim::RosterEntry, sim::kMaxFighters>& roster() const { return m_roster; }
    [[nodiscard]] std::uint32_t rosterVersion() const { return m_rosterVersion; }
    void sendInput(const sim::InputCmd& cmd);  // batched; flushed in update()

private:
    void handle(Msg type, sf::Packet& p);
    void fail(const std::string& why);

    State m_state = State::Idle;
    std::string m_error;
    HelloMsg m_hello;
    RoomFinder m_finder;
    std::string m_hostAddress;
    std::future<std::unique_ptr<sf::TcpSocket>> m_pending;
    std::shared_ptr<std::string> m_workerError;
    std::unique_ptr<Connection> m_conn;
    std::uint8_t m_clientId = 0;
    bool m_inMatch = false;

    LobbyStateMsg m_lobby;
    std::uint32_t m_lobbyVersion = 0;
    std::optional<MatchStartMsg> m_matchStart;
    std::optional<MatchEndMsg> m_matchEnd;
    std::deque<SnapshotMsg> m_snapshots;
    std::array<sim::RosterEntry, sim::kMaxFighters> m_roster{};
    std::uint32_t m_rosterVersion = 0;
    std::vector<sim::InputCmd> m_outInputs;

    sf::Clock m_clock;
    float m_pingTimer = 0.f;
    std::uint16_t m_rtt = 0;
    float m_handshakeTimer = 0.f;
    float m_silence = 0.f;
    float m_rateTimer = 0.f;
    std::uint64_t m_lastIn = 0, m_lastOut = 0;
    float m_kbpsIn = 0.f, m_kbpsOut = 0.f;
    float m_lastUpdate = 0.f;
};

}  // namespace bzr::net

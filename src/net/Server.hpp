#pragma once
// Authoritative LAN server.
//
// One thread owns everything (sockets, lobby, World), so there are no data
// races by construction. The UI thread talks to it only through the small
// mutex-protected request/status API below. The host plays by connecting to
// its own server over loopback, exactly like any other client.

#include "net/Connection.hpp"
#include "net/Discovery.hpp"
#include "net/Protocol.hpp"
#include "sim/TileMap.hpp"
#include "sim/World.hpp"

#include <SFML/Network/SocketSelector.hpp>
#include <SFML/Network/TcpListener.hpp>

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace bzr::net {

struct ServerStatus {
    bool running = false;
    bool inMatch = false;
    LobbyStateMsg lobby;
    std::string lastError;
    std::uint64_t bytesSent = 0;
    std::uint64_t bytesReceived = 0;
    float tickMs = 0.f;  // average simulation cost per tick
};

class Server {
public:
    Server();
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // roomCode 0 = open server (tests); otherwise clients must present the code,
    // and the server answers LAN discovery queries for it on discoveryPort.
    bool start(unsigned short port, const LobbySettings& settings, std::string* error = nullptr,
               std::uint32_t roomCode = 0, unsigned short discoveryPort = kDiscoveryPort);
    [[nodiscard]] std::uint32_t roomCode() const { return m_roomCode.load(); }
    void stop();
    [[nodiscard]] bool running() const { return m_running.load(); }

    // Thread-safe host controls.
    void setSettings(const LobbySettings& settings);
    void requestStartMatch();
    void requestReturnToLobby();
    [[nodiscard]] ServerStatus status() const;

private:
    struct Client {
        std::uint8_t clientId = 0;
        std::unique_ptr<Connection> conn;
        bool greeted = false;
        float connectedFor = 0.f;
        std::string name;
        std::uint8_t character = 0;
        std::uint8_t special = 0;
        sim::Team team = sim::Team::None;
        bool isHost = false;
        std::uint8_t fighter = sim::kNoFighter;
        std::deque<sim::InputCmd> inputs;
        std::uint32_t ackSeq = 0;
        std::uint16_t ping = 0;
        int malformed = 0;
        int inputBudget = 0;  // rate limiting
        float silence = 0.f;  // seconds since last packet
    };

    void threadMain();
    void acceptClients();
    void receiveFrom(Client& c);
    void handlePacket(Client& c, Msg type, sf::Packet& p);
    void handleHello(Client& c, sf::Packet& p);
    void dropClient(Client& c, const std::string& reason);
    void removeDeadClients();

    void applyHostRequests();
    void broadcast(const sf::Packet& p);
    void broadcastLobby();
    void sendRoster();
    void assignTeams();
    bool startMatch();
    void joinMatch(Client& c);
    void returnToLobby();
    void tickMatch();
    void sendSnapshots();
    void updateStatus();
    [[nodiscard]] LobbyStateMsg buildLobby() const;
    [[nodiscard]] std::string uniqueName(const std::string& wanted, const Client* self) const;

    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_stopRequested{false};

    mutable std::mutex m_mutex;  // guards the three fields below
    LobbySettings m_pendingSettings;
    bool m_settingsDirty = false;
    bool m_startRequested = false;
    bool m_lobbyRequested = false;
    ServerStatus m_status;

    // ---- owned by the server thread only
    unsigned short m_port = kDefaultPort;
    std::atomic<std::uint32_t> m_roomCode{0};
    RoomBeacon m_beacon;
    sf::TcpListener m_listener;
    sf::SocketSelector m_selector;
    std::vector<std::unique_ptr<Client>> m_clients;
    LobbySettings m_settings;
    std::uint8_t m_nextClientId = 1;
    bool m_inMatch = false;
    std::unique_ptr<sim::TileMap> m_map;
    std::unique_ptr<sim::World> m_world;
    std::vector<sim::GameEvent> m_pendingEvents;
    bool m_matchEndSent = false;
    float m_endTimer = 0.f;
    float m_lobbyBroadcastTimer = 0.f;
    float m_rosterTimer = 0.f;
    std::map<std::string, std::uint8_t> m_abandoned;  // name -> fighter kept alive by a bot
    std::uint64_t m_bytesSent = 0;
    std::uint64_t m_bytesReceived = 0;
    float m_tickCostMs = 0.f;
};

}  // namespace bzr::net

#include "net/NetClient.hpp"

#include "core/Log.hpp"

#include <SFML/Network/IpAddress.hpp>

namespace bzr::net {

using namespace bzr::sim;

NetClient::NetClient() = default;

NetClient::~NetClient() { disconnect(); }

void NetClient::connect(const std::string& host, unsigned short port, const HelloMsg& hello) {
    disconnect();
    m_hello = hello;
    m_hostAddress = host;
    m_state = State::Connecting;
    m_error.clear();
    m_inMatch = false;
    m_lobby = {};
    m_snapshots.clear();
    m_matchStart.reset();
    m_matchEnd.reset();
    m_roster = {};
    auto errorSlot = std::make_shared<std::string>();
    m_workerError = errorSlot;
    m_pending = std::async(std::launch::async, [host, port, errorSlot]() -> std::unique_ptr<sf::TcpSocket> {
        const auto address = sf::IpAddress::resolve(host);
        if (!address) {
            *errorSlot = "Unknown host '" + host + "'";
            return nullptr;
        }
        auto socket = std::make_unique<sf::TcpSocket>();
        if (socket->connect(*address, port, sf::seconds(4.f)) != sf::Socket::Status::Done) {
            *errorSlot = "No game found at " + address->toString() + ":" + std::to_string(port);
            return nullptr;
        }
        return socket;
    });
    log::info("[client] connecting to ", host, ":", port);
}

void NetClient::joinRoom(std::uint32_t code, const HelloMsg& hello, unsigned short discoveryPort,
                         std::vector<sf::IpAddress> extraTargets) {
    disconnect();
    m_hello = hello;
    m_hello.roomCode = code;
    m_error.clear();
    if (!m_finder.start(code, 4.f, discoveryPort, std::move(extraTargets))) {
        fail(m_finder.error());
        return;
    }
    m_state = State::Searching;
}

void NetClient::disconnect() {
    m_finder.stop();
    if (m_conn && m_conn->alive()) {
        m_conn->send(encodeGoodbye());
        m_conn->flush();
        m_conn->close();
    }
    m_conn.reset();
    if (m_pending.valid()) m_pending.wait();  // worker finishes within its 4 s timeout
    m_pending = {};
    if (m_state != State::Failed) m_state = State::Idle;
    m_inMatch = false;
}

void NetClient::fail(const std::string& why) {
    log::warn("[client] ", why);
    m_error = why;
    m_state = State::Failed;
    m_inMatch = false;
    if (m_conn) m_conn->close();
}

void NetClient::update() {
    const float now = m_clock.getElapsedTime().asSeconds();
    const float dt = std::min(now - m_lastUpdate, 0.25f);
    m_lastUpdate = now;

    if (m_state == State::Searching) {
        const auto r = m_finder.update(dt);
        if (r == RoomFinder::Result::Found) {
            const HelloMsg hello = m_hello;
            connect(m_finder.hostAddress()->toString(), m_finder.room().tcpPort, hello);
        } else if (r == RoomFinder::Result::NotFound) {
            fail(m_finder.error());
        }
        return;
    }

    if (m_state == State::Connecting && m_pending.valid() &&
        m_pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto socket = m_pending.get();
        if (!socket) {
            fail(m_workerError ? *m_workerError : std::string("Connection failed"));
            return;
        }
        m_conn = std::make_unique<Connection>(std::move(socket));
        m_conn->send(encodeHello(m_hello));
        m_state = State::Handshaking;
        m_handshakeTimer = 0.f;
        m_silence = 0.f;
    }
    if (!m_conn) return;

    sf::Packet packet;
    int guard = 0;
    while (m_conn->alive() && guard++ < 512 && m_conn->receive(packet)) {
        m_silence = 0.f;
        Msg type{};
        if (readType(packet, type)) handle(type, packet);
        else log::warn("[client] ignoring malformed packet");
        packet.clear();
        if (m_state == State::Failed || m_state == State::Closed) return;
    }
    if (!m_conn->alive()) {
        if (m_state != State::Failed) fail(m_inMatch ? "Lost connection to the host" : "Disconnected from the host");
        return;
    }

    m_silence += dt;
    if (m_silence > 10.f) {
        fail("The host stopped responding");
        return;
    }
    if (m_state == State::Handshaking) {
        m_handshakeTimer += dt;
        if (m_handshakeTimer > 5.f) {
            fail("Handshake timed out");
            return;
        }
    }

    if (m_state == State::Connected) {
        m_pingTimer += dt;
        if (m_pingTimer > 1.f) {
            m_pingTimer = 0.f;
            m_conn->send(encodePing(static_cast<std::uint32_t>(m_clock.getElapsedTime().asMilliseconds()), m_rtt));
        }
        if (!m_outInputs.empty()) {
            m_conn->send(encodeInputs(m_outInputs));
            m_outInputs.clear();
        }
    }
    m_conn->flush();

    m_rateTimer += dt;
    if (m_rateTimer >= 1.f) {
        m_kbpsIn = static_cast<float>(m_conn->bytesReceived() - m_lastIn) / 1024.f / m_rateTimer;
        m_kbpsOut = static_cast<float>(m_conn->bytesSent() - m_lastOut) / 1024.f / m_rateTimer;
        m_lastIn = m_conn->bytesReceived();
        m_lastOut = m_conn->bytesSent();
        m_rateTimer = 0.f;
    }
}

void NetClient::handle(Msg type, sf::Packet& p) {
    switch (type) {
        case Msg::Welcome:
            if (decodeWelcome(p, m_clientId)) {
                m_state = State::Connected;
                log::info("[client] joined as client ", int(m_clientId));
            }
            break;
        case Msg::Reject: {
            std::string reason;
            decodeReject(p, reason);
            fail(reason.empty() ? std::string("Rejected by host") : reason);
            break;
        }
        case Msg::LobbyState: {
            LobbyStateMsg m;
            if (decodeLobbyState(p, m)) {
                m_lobby = std::move(m);
                ++m_lobbyVersion;
                if (!m_lobby.inMatch) m_inMatch = false;
            }
            break;
        }
        case Msg::MatchStart: {
            MatchStartMsg m;
            if (decodeMatchStart(p, m)) {
                m_matchStart = m;
                m_matchEnd.reset();
                m_inMatch = true;
                m_snapshots.clear();
            }
            break;
        }
        case Msg::Snapshot: {
            SnapshotMsg m;
            if (decodeSnapshot(p, m)) {
                m_snapshots.push_back(std::move(m));
                while (m_snapshots.size() > 64) m_snapshots.pop_front();
            } else {
                log::warn("[client] dropped malformed snapshot");
            }
            break;
        }
        case Msg::Roster: {
            RosterMsg m;
            if (decodeRoster(p, m)) {
                m_roster = {};
                for (const auto& [id, e] : m.entries) m_roster[id] = e;
                ++m_rosterVersion;
            }
            break;
        }
        case Msg::Pong: {
            std::uint32_t t = 0;
            if (decodePong(p, t)) {
                const auto now = static_cast<std::uint32_t>(m_clock.getElapsedTime().asMilliseconds());
                const std::uint32_t sample = now >= t ? now - t : 0;
                m_rtt = m_rtt == 0 ? static_cast<std::uint16_t>(std::min<std::uint32_t>(sample, 9999))
                                   : static_cast<std::uint16_t>((m_rtt * 3 + std::min<std::uint32_t>(sample, 9999)) / 4);
            }
            break;
        }
        case Msg::MatchEnd: {
            MatchEndMsg m;
            if (decodeMatchEnd(p, m)) m_matchEnd = std::move(m);
            break;
        }
        case Msg::Goodbye:
            m_state = State::Closed;
            m_error = "The host closed the session";
            m_inMatch = false;
            m_conn->close();
            break;
        default: break;
    }
}

void NetClient::requestTeam(Team team) {
    if (m_conn && m_state == State::Connected) m_conn->send(encodeTeamRequest(team));
}

std::optional<MatchStartMsg> NetClient::takeMatchStart() {
    auto out = m_matchStart;
    m_matchStart.reset();
    return out;
}

std::optional<MatchEndMsg> NetClient::takeMatchEnd() {
    auto out = m_matchEnd;
    m_matchEnd.reset();
    return out;
}

void NetClient::sendInput(const InputCmd& cmd) {
    m_outInputs.push_back(cmd);
    // update() flushes once per frame; at very low frame rates send early to bound latency.
    if (m_outInputs.size() >= 8 && m_conn && m_state == State::Connected) {
        m_conn->send(encodeInputs(m_outInputs));
        m_outInputs.clear();
    }
}

}  // namespace bzr::net

#include "net/Server.hpp"

#include "core/Log.hpp"
#include "sim/MapCatalog.hpp"
#include "sim/Tuning.hpp"

#include <SFML/System/Clock.hpp>
#include <SFML/System/Sleep.hpp>

#include <algorithm>
#include <chrono>
#include <random>

namespace bzr::net {

using namespace bzr::sim;

namespace {
constexpr float kHelloTimeout = 5.f;
constexpr float kSilenceTimeout = 10.f;
constexpr int kMaxMalformed = 20;
constexpr std::size_t kMaxQueuedInputs = 24;

const char* const kBotNames[] = {"Viper", "Rook", "Nova", "Talon", "Echo", "Rampart", "Wraith", "Blitz"};
}  // namespace

Server::Server() = default;

Server::~Server() { stop(); }

bool Server::start(unsigned short port, const LobbySettings& settings, std::string* error, std::uint32_t roomCode,
                   unsigned short discoveryPort) {
    stop();
    m_port = port;
    m_roomCode = roomCode;
    m_settings = settings;
    m_listener.setBlocking(false);
    if (m_listener.listen(port) != sf::Socket::Status::Done) {
        const std::string msg = "Could not open TCP port " + std::to_string(port) + " (already in use?)";
        log::error("[server] ", msg);
        if (error) *error = msg;
        return false;
    }
    m_selector.clear();
    m_selector.add(m_listener);
    m_clients.clear();
    m_inMatch = false;
    m_world.reset();
    m_map.reset();
    m_nextClientId = 1;
    m_stopRequested = false;
    m_running = true;
    {
        std::lock_guard lock(m_mutex);
        m_status = ServerStatus{};
        m_status.running = true;
        m_settingsDirty = false;
        m_startRequested = false;
        m_lobbyRequested = false;
    }
    if (roomCode != 0) m_beacon.open(discoveryPort);
    m_thread = std::thread(&Server::threadMain, this);
    log::info("[server] listening on TCP port ", port, roomCode != 0 ? " for room " + formatRoomCode(roomCode) : std::string());
    return true;
}

void Server::stop() {
    if (m_thread.joinable()) {
        m_stopRequested = true;
        m_thread.join();
    }
    m_beacon.close();
    m_running = false;
}

void Server::setSettings(const LobbySettings& settings) {
    std::lock_guard lock(m_mutex);
    m_pendingSettings = settings;
    m_settingsDirty = true;
}

void Server::requestStartMatch() {
    std::lock_guard lock(m_mutex);
    m_startRequested = true;
}

void Server::requestReturnToLobby() {
    std::lock_guard lock(m_mutex);
    m_lobbyRequested = true;
}

ServerStatus Server::status() const {
    std::lock_guard lock(m_mutex);
    return m_status;
}

// ---------------------------------------------------------------- thread

void Server::threadMain() {
    sf::Clock clock;
    double accumulator = 0.0;
    float statusTimer = 0.f;
    while (!m_stopRequested) {
        const float frame = std::min(clock.restart().asSeconds(), 0.25f);
        accumulator += frame;
        statusTimer += frame;
        m_lobbyBroadcastTimer += frame;
        m_rosterTimer += frame;

        acceptClients();
        if (m_beacon.isOpen()) {
            RoomInfo info;
            info.code = m_roomCode;
            info.tcpPort = m_port;
            for (const auto& c : m_clients) info.players += c->greeted ? 1 : 0;
            info.maxPlayers = static_cast<std::uint8_t>(kMaxHumans);
            info.inMatch = m_inMatch;
            m_beacon.poll(info);
        }
        for (auto& c : m_clients) {
            c->connectedFor += frame;
            c->silence += frame;
            c->inputBudget = std::min(c->inputBudget + static_cast<int>(frame * kTickRate * 2.f) + 1, kTickRate * 2);
            receiveFrom(*c);
            if (!c->greeted && c->connectedFor > kHelloTimeout) dropClient(*c, "Handshake timed out");
            if (c->silence > kSilenceTimeout) dropClient(*c, "Connection timed out");
        }
        applyHostRequests();

        while (accumulator >= kDt) {
            accumulator -= kDt;
            if (m_inMatch) tickMatch();
        }

        if (!m_inMatch && m_lobbyBroadcastTimer > 1.f) broadcastLobby();
        if (m_inMatch && m_rosterTimer > 2.f) sendRoster();

        for (auto& c : m_clients) c->conn->flush();
        removeDeadClients();
        if (statusTimer > 0.2f) {
            statusTimer = 0.f;
            updateStatus();
        }

        // Sleep until the next tick or until a socket has data.
        const float remaining = static_cast<float>(kDt - accumulator);
        if (remaining > 0.0005f) (void)m_selector.wait(sf::seconds(std::min(remaining, 0.004f)));
    }

    // Graceful shutdown: tell everyone, give the packets a moment to leave.
    const sf::Packet bye = encodeGoodbye();
    for (auto& c : m_clients) {
        c->conn->send(bye);
        c->conn->flush();
    }
    sf::sleep(sf::milliseconds(50));
    for (auto& c : m_clients) c->conn->close();
    m_clients.clear();
    m_selector.clear();
    m_listener.close();
    m_world.reset();
    m_map.reset();
    m_running = false;
    std::lock_guard lock(m_mutex);
    m_status.running = false;
    m_status.inMatch = false;
    log::info("[server] stopped");
}

void Server::acceptClients() {
    for (int i = 0; i < 4; ++i) {
        auto socket = std::make_unique<sf::TcpSocket>();
        if (m_listener.accept(*socket) != sf::Socket::Status::Done) return;
        auto client = std::make_unique<Client>();
        client->clientId = m_nextClientId++;
        if (m_nextClientId == 0) m_nextClientId = 1;
        client->conn = std::make_unique<Connection>(std::move(socket));
        log::info("[server] connection from ", client->conn->remoteAddress(), " (client ", int(client->clientId), ")");
        int humans = 0;
        for (const auto& c : m_clients) humans += c->conn->alive() ? 1 : 0;
        if (humans >= kMaxHumans) {
            client->conn->send(encodeReject("Server is full (4 players maximum)"));
            client->conn->flush();
            client->conn->close();
            continue;
        }
        m_selector.add(client->conn->socket());
        m_clients.push_back(std::move(client));
    }
}

void Server::receiveFrom(Client& c) {
    sf::Packet packet;
    int guard = 0;
    while (c.conn->alive() && guard++ < 256 && c.conn->receive(packet)) {
        c.silence = 0.f;
        Msg type{};
        if (!readType(packet, type)) {
            if (++c.malformed > kMaxMalformed) dropClient(c, "Too many malformed packets");
            continue;
        }
        handlePacket(c, type, packet);
        packet.clear();
    }
}

void Server::handlePacket(Client& c, Msg type, sf::Packet& p) {
    if (!c.greeted && type != Msg::Hello) {
        dropClient(c, "Protocol violation (expected hello)");
        return;
    }
    switch (type) {
        case Msg::Hello: handleHello(c, p); break;
        case Msg::TeamRequest: {
            Team t{};
            if (!decodeTeamRequest(p, t)) { ++c.malformed; break; }
            if (!m_inMatch && isTeamMode(m_settings.mode) && t != Team::None) {
                c.team = t;
                broadcastLobby();
            }
            break;
        }
        case Msg::Input: {
            std::vector<InputCmd> cmds;
            if (!decodeInputs(p, cmds)) { ++c.malformed; break; }
            for (const auto& cmd : cmds) {
                if (c.inputBudget <= 0) break;  // flood protection
                --c.inputBudget;
                if (cmd.seq <= c.ackSeq && c.ackSeq != 0) continue;  // stale / duplicate
                if (!c.inputs.empty() && cmd.seq <= c.inputs.back().seq) continue;
                c.inputs.push_back(cmd);
            }
            while (c.inputs.size() > kMaxQueuedInputs) c.inputs.pop_front();
            break;
        }
        case Msg::Ping: {
            std::uint32_t t = 0;
            std::uint16_t rtt = 0;
            if (!decodePing(p, t, rtt)) { ++c.malformed; break; }
            c.ping = std::min<std::uint16_t>(rtt, 9999);
            c.conn->send(encodePong(t));
            break;
        }
        case Msg::Goodbye: dropClient(c, "Left the game"); break;
        default: ++c.malformed; break;  // server-to-client message types are invalid here
    }
}

std::string Server::uniqueName(const std::string& wanted, const Client* self) const {
    std::string name = wanted;
    for (int n = 2; n < 20; ++n) {
        bool clash = false;
        for (const auto& c : m_clients)
            if (c.get() != self && c->greeted && c->name == name) clash = true;
        if (!clash) return name;
        name = wanted.substr(0, kMaxNameLength - 3) + " #" + std::to_string(n);
    }
    return name;
}

void Server::handleHello(Client& c, sf::Packet& p) {
    if (c.greeted) { ++c.malformed; return; }
    HelloMsg hello;
    if (!decodeHello(p, hello)) {
        dropClient(c, "Malformed handshake");
        return;
    }
    if (hello.version != kProtocolVersion) {
        c.conn->send(encodeReject("Version mismatch: host runs protocol v" + std::to_string(kProtocolVersion) +
                                  ", you run v" + std::to_string(hello.version)));
        dropClient(c, "version mismatch");
        return;
    }
    if (m_roomCode != 0 && hello.roomCode != m_roomCode) {
        c.conn->send(encodeReject("Wrong room code"));
        dropClient(c, "wrong room code");
        return;
    }
    if (hello.tuningHash != tuning().hash()) {
        c.conn->send(encodeReject("Gameplay settings differ from the host (assets/config/gameplay.json)"));
        dropClient(c, "tuning mismatch");
        return;
    }
    c.greeted = true;
    c.name = uniqueName(sanitizeName(hello.name), &c);
    c.character = hello.character;
    c.special = hello.special;
    // The first loopback client is the host's own game.
    bool hostExists = false;
    for (const auto& o : m_clients) hostExists |= o->greeted && o->isHost;
    c.isHost = !hostExists && c.conn->remoteAddress() == "127.0.0.1";
    c.conn->send(encodeWelcome(c.clientId));
    log::info("[server] ", c.name, " joined", c.isHost ? " (host)" : "");

    if (m_inMatch) {
        joinMatch(c);
    } else {
        assignTeams();
        broadcastLobby();
    }
}

void Server::dropClient(Client& c, const std::string& reason) {
    if (!c.conn->alive()) return;
    log::info("[server] dropping client ", int(c.clientId), " (", c.name.empty() ? "?" : c.name, "): ", reason);
    c.conn->send(encodeGoodbye());
    c.conn->flush();
    c.conn->close();
}

void Server::removeDeadClients() {
    bool changed = false;
    for (auto it = m_clients.begin(); it != m_clients.end();) {
        Client& c = **it;
        if (c.conn->alive()) {
            ++it;
            continue;
        }
        m_selector.remove(c.conn->socket());
        if (c.greeted) {
            changed = true;
            log::info("[server] ", c.name, " disconnected");
            if (m_inMatch && m_world && c.fighter != kNoFighter) {
                // Disconnect recovery: a bot keeps the slot (and score) warm.
                m_world->setBotControl(c.fighter, true, BotDifficulty::Normal);
                m_world->renameFighter(c.fighter, c.name + " [bot]");
                m_abandoned[c.name] = c.fighter;
            }
        }
        it = m_clients.erase(it);
    }
    if (changed) {
        if (m_inMatch) sendRoster();
        else broadcastLobby();
    }
}

// ---------------------------------------------------------------- lobby

void Server::applyHostRequests() {
    bool start = false, lobby = false;
    {
        std::lock_guard lock(m_mutex);
        if (m_settingsDirty) {
            m_settingsDirty = false;
            if (!m_inMatch) {
                m_settings = m_pendingSettings;
                m_settings.mapIndex = static_cast<std::uint8_t>(
                    std::min<int>(m_settings.mapIndex, static_cast<int>(mapCatalog().size()) - 1));
                assignTeams();
                broadcastLobby();
            }
        }
        start = m_startRequested;
        lobby = m_lobbyRequested;
        m_startRequested = m_lobbyRequested = false;
    }
    if (start && !m_inMatch) {
        if (!startMatch()) {
            std::lock_guard lock(m_mutex);
            m_status.lastError = "Failed to load map";
        }
    }
    if (lobby && m_inMatch) returnToLobby();
}

void Server::assignTeams() {
    if (!isTeamMode(m_settings.mode)) {
        for (auto& c : m_clients) c->team = Team::None;
        return;
    }
    int red = 0, blue = 0;
    for (auto& c : m_clients) {
        if (!c->greeted) continue;
        if (c->team == Team::Red) ++red;
        else if (c->team == Team::Blue) ++blue;
    }
    for (auto& c : m_clients) {
        if (!c->greeted || c->team != Team::None) continue;
        c->team = red <= blue ? Team::Red : Team::Blue;
        (c->team == Team::Red ? red : blue)++;
    }
}

LobbyStateMsg Server::buildLobby() const {
    LobbyStateMsg m;
    m.settings = m_settings;
    m.inMatch = m_inMatch;
    for (const auto& c : m_clients) {
        if (!c->greeted || !c->conn->alive()) continue;
        LobbyPlayer p;
        p.clientId = c->clientId;
        p.name = c->name;
        p.character = c->character;
        p.special = c->special;
        p.team = c->team;
        p.isHost = c->isHost;
        p.ping = c->ping;
        m.players.push_back(p);
    }
    return m;
}

void Server::broadcast(const sf::Packet& p) {
    for (auto& c : m_clients)
        if (c->greeted) c->conn->send(p);
}

void Server::broadcastLobby() {
    m_lobbyBroadcastTimer = 0.f;
    broadcast(encodeLobbyState(buildLobby()));
}

void Server::sendRoster() {
    m_rosterTimer = 0.f;
    if (!m_world) return;
    RosterMsg roster;
    for (std::uint8_t id = 0; id < kMaxFighters; ++id) {
        RosterEntry e = m_world->rosterEntry(id);
        if (!e.active) continue;
        for (const auto& c : m_clients)
            if (c->fighter == id) e.ping = c->ping;
        roster.entries.emplace_back(id, e);
    }
    broadcast(encodeRoster(roster));
}

// ---------------------------------------------------------------- match

bool Server::startMatch() {
    const MapInfo& info = mapInfo(m_settings.mapIndex);
    auto map = std::make_unique<TileMap>();
    std::string err;
    if (!map->loadFromFile(info.file, &err)) {
        log::error("[server] cannot start match: ", err);
        return false;
    }
    map->setName(info.name);
    MatchConfig cfg;
    cfg.mode = m_settings.mode;
    cfg.scoreLimit = m_settings.scoreLimit;
    cfg.timeLimit = static_cast<float>(m_settings.timeLimitMinutes) * 60.f;
    std::random_device rd;
    cfg.seed = (static_cast<std::uint64_t>(rd()) << 32) ^ rd();
    m_map = std::move(map);
    m_world = std::make_unique<World>(*m_map, cfg);
    m_pendingEvents.clear();
    m_abandoned.clear();
    m_matchEndSent = false;
    m_endTimer = 0.f;

    assignTeams();
    int red = 0, blue = 0;
    for (auto& c : m_clients) {
        if (!c->greeted || !c->conn->alive()) continue;
        FighterSetup s;
        s.name = c->name;
        s.character = c->character;
        s.special = static_cast<Special>(c->special);
        s.team = c->team;
        c->fighter = m_world->addFighter(s);
        c->inputs.clear();
        c->ackSeq = 0;
        if (c->team == Team::Red) ++red;
        if (c->team == Team::Blue) ++blue;
    }

    int humans = 0;
    for (const auto& c : m_clients) humans += c->fighter != kNoFighter ? 1 : 0;
    int bots = m_settings.botCount;
    if (m_settings.mode == GameMode::Duel) bots = humans <= 1 ? 1 : 0;  // 1v1: a bot stands in
    std::uint32_t nameSeed = static_cast<std::uint32_t>(cfg.seed);
    for (int i = 0; i < bots; ++i) {
        FighterSetup s;
        s.isBot = true;
        s.difficulty = m_settings.botDifficulty;
        s.name = std::string("Bot ") + kBotNames[(nameSeed + static_cast<std::uint32_t>(i)) % std::size(kBotNames)];
        s.character = static_cast<std::uint8_t>(4 + i % 3);
        s.special = static_cast<Special>((nameSeed + static_cast<std::uint32_t>(i)) % kSpecialCount);
        if (isTeamMode(m_settings.mode)) {
            s.team = red <= blue ? Team::Red : Team::Blue;
            (s.team == Team::Red ? red : blue)++;
        }
        if (m_world->addFighter(s) == kNoFighter) break;
    }

    m_inMatch = true;
    for (auto& c : m_clients) {
        if (!c->greeted) continue;
        MatchStartMsg ms;
        ms.settings = m_settings;
        ms.seed = cfg.seed;
        ms.yourFighter = c->fighter;
        ms.startTick = m_world->tick();
        c->conn->send(encodeMatchStart(ms));
    }
    sendRoster();
    broadcastLobby();
    log::info("[server] match started: ", modeName(cfg.mode), " on ", info.name, " with ",
              m_world->activeFighterCount(), " fighters");
    return true;
}

void Server::joinMatch(Client& c) {
    if (!m_world) return;
    auto it = m_abandoned.find(c.name);
    if (it != m_abandoned.end() && m_world->fighter(it->second)) {
        // Reconnection: take back the slot a bot was keeping warm.
        c.fighter = it->second;
        m_world->setBotControl(c.fighter, false);
        m_world->renameFighter(c.fighter, c.name);
        m_abandoned.erase(it);
    } else {
        FighterSetup s;
        s.name = c.name;
        s.character = c.character;
        s.special = static_cast<Special>(c.special);
        if (isTeamMode(m_settings.mode)) {
            int red = 0, blue = 0;
            for (const auto& f : m_world->fighters()) {
                if (!f.active) continue;
                (f.setup.team == Team::Red ? red : blue)++;
            }
            s.team = red <= blue ? Team::Red : Team::Blue;
        }
        c.team = s.team;
        c.fighter = m_world->addFighter(s);
        if (c.fighter == kNoFighter) {
            // Full: replace a bot.
            for (const auto& f : m_world->fighters()) {
                if (f.active && f.setup.isBot) {
                    const std::uint8_t id = f.id;
                    m_world->removeFighter(id);
                    c.fighter = m_world->addFighter(s);
                    break;
                }
            }
        }
    }
    if (c.fighter == kNoFighter) {
        c.conn->send(encodeReject("Match is full"));
        dropClient(c, "match full");
        return;
    }
    c.inputs.clear();
    c.ackSeq = 0;
    MatchStartMsg ms;
    ms.settings = m_settings;
    ms.yourFighter = c.fighter;
    ms.startTick = m_world->tick();
    c.conn->send(encodeLobbyState(buildLobby()));
    c.conn->send(encodeMatchStart(ms));
    sendRoster();
    log::info("[server] ", c.name, " joined the match in progress");
}

void Server::returnToLobby() {
    m_inMatch = false;
    m_world.reset();
    m_map.reset();
    m_abandoned.clear();
    for (auto& c : m_clients) {
        c->fighter = kNoFighter;
        c->inputs.clear();
    }
    broadcastLobby();
    log::info("[server] back to lobby");
}

void Server::tickMatch() {
    const auto t0 = std::chrono::steady_clock::now();
    for (auto& c : m_clients) {
        if (c->fighter == kNoFighter || !c->conn->alive()) continue;
        // Consume one input per tick; catch up gently if the client runs ahead. When two
        // commands are merged, OR their buttons so a short tap is never lost.
        if (c->inputs.empty()) continue;
        InputCmd cmd = c->inputs.front();
        c->inputs.pop_front();
        if (c->inputs.size() > 6) {
            const std::uint16_t earlier = cmd.buttons;
            cmd = c->inputs.front();
            c->inputs.pop_front();
            cmd.buttons |= earlier;
        }
        c->ackSeq = cmd.seq;
        m_world->setInput(c->fighter, cmd);
    }
    m_world->step();
    const auto& ev = m_world->events();
    m_pendingEvents.insert(m_pendingEvents.end(), ev.begin(), ev.end());
    m_world->clearEvents();
    if (m_world->tick() % kSnapshotInterval == 0) sendSnapshots();

    if (m_world->phase() == MatchPhase::Ended) {
        m_endTimer += kDt;
        if (!m_matchEndSent && m_endTimer > 0.3f) {
            m_matchEndSent = true;
            MatchEndMsg end;
            end.winner = m_world->winner();
            end.winningTeam = m_world->winningTeam();
            end.standings = m_world->standings();
            broadcast(encodeMatchEnd(end));
        }
        if (m_endTimer > 20.f) returnToLobby();
    }
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    m_tickCostMs = m_tickCostMs * 0.98f + ms * 0.02f;
}

void Server::sendSnapshots() {
    SnapshotMsg msg;
    m_world->makeSnapshot(msg.snapshot);
    msg.events = std::move(m_pendingEvents);
    m_pendingEvents.clear();
    for (auto& c : m_clients) {
        if (!c->greeted || c->fighter == kNoFighter) continue;
        msg.ackSeq = c->ackSeq;
        c->conn->send(encodeSnapshot(msg));
    }
}

void Server::updateStatus() {
    std::uint64_t sent = 0, recv = 0;
    for (const auto& c : m_clients) {
        sent += c->conn->bytesSent();
        recv += c->conn->bytesReceived();
    }
    std::lock_guard lock(m_mutex);
    m_status.running = true;
    m_status.inMatch = m_inMatch;
    m_status.lobby = buildLobby();
    m_status.bytesSent = sent;
    m_status.bytesReceived = recv;
    m_status.tickMs = m_tickCostMs;
}

}  // namespace bzr::net

#pragma once
// Wire protocol (TCP, SFML packets). Every message starts with a Msg byte.
// All read functions validate ranges and counts and return false on malformed
// data, so a buggy or hostile peer cannot crash the receiver.

#include "sim/Snapshot.hpp"
#include "sim/World.hpp"

#include <SFML/Network/Packet.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace bzr::net {

inline constexpr std::uint16_t kProtocolVersion = 3;  // v3: room code in Hello
inline constexpr unsigned short kDefaultPort = 53000;
inline constexpr int kSnapshotInterval = 4;  // ticks between snapshots (30 Hz at 120 Hz sim)
inline constexpr std::size_t kMaxNameLength = 16;

enum class Msg : std::uint8_t {
    Hello = 1,      // C->S
    Welcome,        // S->C
    Reject,         // S->C
    LobbyState,     // S->C
    TeamRequest,    // C->S
    MatchStart,     // S->C
    Input,          // C->S
    Snapshot,       // S->C
    Roster,         // S->C
    Ping,           // C->S
    Pong,           // S->C
    MatchEnd,       // S->C
    Goodbye,        // both
    Count
};

struct HelloMsg {
    std::uint16_t version = kProtocolVersion;
    std::uint32_t tuningHash = 0;
    std::string name;
    std::uint8_t character = 0;
    std::uint8_t special = 0;
    std::uint32_t roomCode = 0;  // must match the host's code (0 only for open test servers)
};

struct LobbyPlayer {
    std::uint8_t clientId = 0;
    std::string name;
    std::uint8_t character = 0;
    std::uint8_t special = 0;
    sim::Team team = sim::Team::None;
    bool isHost = false;
    std::uint16_t ping = 0;
};

struct LobbySettings {
    sim::GameMode mode = sim::GameMode::FreeForAll;
    std::uint8_t mapIndex = 0;
    std::uint16_t scoreLimit = 20;
    std::uint8_t timeLimitMinutes = 8;
    std::uint8_t botCount = 0;
    sim::BotDifficulty botDifficulty = sim::BotDifficulty::Normal;
};

struct LobbyStateMsg {
    LobbySettings settings;
    bool inMatch = false;
    std::vector<LobbyPlayer> players;
};

struct MatchStartMsg {
    LobbySettings settings;
    std::uint64_t seed = 0;
    std::uint8_t yourFighter = sim::kNoFighter;
    std::uint32_t startTick = 0;
};

struct RosterMsg {
    std::vector<std::pair<std::uint8_t, sim::RosterEntry>> entries;
};

struct SnapshotMsg {
    std::uint32_t ackSeq = 0;
    sim::Snapshot snapshot;
    std::vector<sim::GameEvent> events;
};

struct MatchEndMsg {
    std::uint8_t winner = sim::kNoFighter;
    sim::Team winningTeam = sim::Team::None;
    std::vector<sim::Standing> standings;
};

// Name sanitising shared by client UI and server validation.
std::string sanitizeName(const std::string& raw);

// ---- encoders (each writes the Msg byte first)
sf::Packet encodeHello(const HelloMsg& m);
sf::Packet encodeWelcome(std::uint8_t clientId);
sf::Packet encodeReject(const std::string& reason);
sf::Packet encodeLobbyState(const LobbyStateMsg& m);
sf::Packet encodeTeamRequest(sim::Team team);
sf::Packet encodeMatchStart(const MatchStartMsg& m);
sf::Packet encodeInputs(const std::vector<sim::InputCmd>& cmds);
sf::Packet encodeSnapshot(const SnapshotMsg& m);
sf::Packet encodeRoster(const RosterMsg& m);
sf::Packet encodePing(std::uint32_t timeMs, std::uint16_t rttMs);
sf::Packet encodePong(std::uint32_t timeMs);
sf::Packet encodeMatchEnd(const MatchEndMsg& m);
sf::Packet encodeGoodbye();

// ---- decoders: call readType first, then the matching decoder
bool readType(sf::Packet& p, Msg& out);
bool decodeHello(sf::Packet& p, HelloMsg& m);
bool decodeWelcome(sf::Packet& p, std::uint8_t& clientId);
bool decodeReject(sf::Packet& p, std::string& reason);
bool decodeLobbyState(sf::Packet& p, LobbyStateMsg& m);
bool decodeTeamRequest(sf::Packet& p, sim::Team& team);
bool decodeMatchStart(sf::Packet& p, MatchStartMsg& m);
bool decodeInputs(sf::Packet& p, std::vector<sim::InputCmd>& cmds);
bool decodeSnapshot(sf::Packet& p, SnapshotMsg& m);
bool decodeRoster(sf::Packet& p, RosterMsg& m);
bool decodePing(sf::Packet& p, std::uint32_t& timeMs, std::uint16_t& rttMs);
bool decodePong(sf::Packet& p, std::uint32_t& timeMs);
bool decodeMatchEnd(sf::Packet& p, MatchEndMsg& m);

}  // namespace bzr::net

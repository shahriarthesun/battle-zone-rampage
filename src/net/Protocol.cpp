#include "net/Protocol.hpp"

#include <cmath>

namespace bzr::net {

using namespace bzr::sim;

namespace {
constexpr std::size_t kMaxProjectiles = 2048;
constexpr std::size_t kMaxPickups = 128;
constexpr std::size_t kMaxBarrels = 64;
constexpr std::size_t kMaxEvents = 1024;
constexpr std::size_t kMaxInputsPerPacket = 32;

template <typename T>
bool rd(sf::Packet& p, T& v) {
    return static_cast<bool>(p >> v);
}

bool rdFloat(sf::Packet& p, float& v, float lo = -1e7f, float hi = 1e7f) {
    if (!(p >> v)) return false;
    return std::isfinite(v) && v >= lo && v <= hi;
}

bool rdVec(sf::Packet& p, Vec2& v) { return rdFloat(p, v.x) && rdFloat(p, v.y); }
void wrVec(sf::Packet& p, Vec2 v) { p << v.x << v.y; }

template <typename E>
bool rdEnum(sf::Packet& p, E& out, int count) {
    std::uint8_t raw = 0;
    if (!(p >> raw) || raw >= count) return false;
    out = static_cast<E>(raw);
    return true;
}

bool rdString(sf::Packet& p, std::string& s, std::size_t maxLen) {
    if (!(p >> s)) return false;
    return s.size() <= maxLen;
}

sf::Packet begin(Msg m) {
    sf::Packet p;
    p << static_cast<std::uint8_t>(m);
    return p;
}

void writeSettings(sf::Packet& p, const LobbySettings& s) {
    p << static_cast<std::uint8_t>(s.mode) << s.mapIndex << s.scoreLimit << s.timeLimitMinutes << s.botCount
      << static_cast<std::uint8_t>(s.botDifficulty);
}

bool readSettings(sf::Packet& p, LobbySettings& s) {
    return rdEnum(p, s.mode, static_cast<int>(GameMode::Count)) && rd(p, s.mapIndex) && rd(p, s.scoreLimit) &&
           rd(p, s.timeLimitMinutes) && rd(p, s.botCount) && s.botCount <= kMaxFighters &&
           rdEnum(p, s.botDifficulty, static_cast<int>(BotDifficulty::Count));
}
}  // namespace

std::string sanitizeName(const std::string& raw) {
    std::string out;
    for (const char c : raw) {
        if (c >= 32 && c < 127) out.push_back(c);
        if (out.size() >= kMaxNameLength) break;
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? std::string("Player") : out;
}

bool readType(sf::Packet& p, Msg& out) {
    std::uint8_t raw = 0;
    if (!(p >> raw) || raw == 0 || raw >= static_cast<std::uint8_t>(Msg::Count)) return false;
    out = static_cast<Msg>(raw);
    return true;
}

// ---------------------------------------------------------------- hello / lobby

sf::Packet encodeHello(const HelloMsg& m) {
    auto p = begin(Msg::Hello);
    p << m.version << m.tuningHash << m.name << m.character << m.special << m.roomCode;
    return p;
}

bool decodeHello(sf::Packet& p, HelloMsg& m) {
    return rd(p, m.version) && rd(p, m.tuningHash) && rdString(p, m.name, 64) && rd(p, m.character) &&
           rd(p, m.special) && rd(p, m.roomCode) && m.character < 4 && m.special < kSpecialCount;
}

sf::Packet encodeWelcome(std::uint8_t clientId) {
    auto p = begin(Msg::Welcome);
    p << clientId;
    return p;
}

bool decodeWelcome(sf::Packet& p, std::uint8_t& clientId) { return rd(p, clientId); }

sf::Packet encodeReject(const std::string& reason) {
    auto p = begin(Msg::Reject);
    p << reason;
    return p;
}

bool decodeReject(sf::Packet& p, std::string& reason) { return rdString(p, reason, 256); }

sf::Packet encodeLobbyState(const LobbyStateMsg& m) {
    auto p = begin(Msg::LobbyState);
    writeSettings(p, m.settings);
    p << m.inMatch << static_cast<std::uint8_t>(m.players.size());
    for (const auto& pl : m.players)
        p << pl.clientId << pl.name << pl.character << pl.special << static_cast<std::uint8_t>(pl.team) << pl.isHost
          << pl.ping;
    return p;
}

bool decodeLobbyState(sf::Packet& p, LobbyStateMsg& m) {
    std::uint8_t count = 0;
    if (!readSettings(p, m.settings) || !rd(p, m.inMatch) || !rd(p, count) || count > kMaxHumans * 2) return false;
    m.players.clear();
    for (int i = 0; i < count; ++i) {
        LobbyPlayer pl;
        if (!rd(p, pl.clientId) || !rdString(p, pl.name, kMaxNameLength * 2) || !rd(p, pl.character) ||
            !rd(p, pl.special) || !rdEnum(p, pl.team, 3) || !rd(p, pl.isHost) || !rd(p, pl.ping))
            return false;
        m.players.push_back(pl);
    }
    return true;
}

sf::Packet encodeTeamRequest(Team team) {
    auto p = begin(Msg::TeamRequest);
    p << static_cast<std::uint8_t>(team);
    return p;
}

bool decodeTeamRequest(sf::Packet& p, Team& team) { return rdEnum(p, team, 3); }

sf::Packet encodeMatchStart(const MatchStartMsg& m) {
    auto p = begin(Msg::MatchStart);
    writeSettings(p, m.settings);
    p << m.seed << m.yourFighter << m.startTick;
    return p;
}

bool decodeMatchStart(sf::Packet& p, MatchStartMsg& m) {
    return readSettings(p, m.settings) && rd(p, m.seed) && rd(p, m.yourFighter) && rd(p, m.startTick) &&
           (m.yourFighter < kMaxFighters || m.yourFighter == kNoFighter);
}

// ---------------------------------------------------------------- inputs

sf::Packet encodeInputs(const std::vector<InputCmd>& cmds) {
    auto p = begin(Msg::Input);
    const std::size_t n = std::min(cmds.size(), kMaxInputsPerPacket);
    p << static_cast<std::uint8_t>(n);
    for (std::size_t i = cmds.size() - n; i < cmds.size(); ++i) {
        const auto& c = cmds[i];
        p << c.seq << c.buttons << c.moveX << c.weaponSlot << c.aim;
    }
    return p;
}

bool decodeInputs(sf::Packet& p, std::vector<InputCmd>& cmds) {
    std::uint8_t n = 0;
    if (!rd(p, n) || n > kMaxInputsPerPacket) return false;
    cmds.clear();
    for (int i = 0; i < n; ++i) {
        InputCmd c;
        if (!rd(p, c.seq) || !rd(p, c.buttons) || !rd(p, c.moveX) || !rd(p, c.weaponSlot) ||
            !rdFloat(p, c.aim, -100.f, 100.f))
            return false;
        c.buttons &= Button::All;
        c.moveX = static_cast<std::int8_t>(std::clamp<int>(c.moveX, -100, 100));
        if (c.weaponSlot > kWeaponCount) c.weaponSlot = 0;
        cmds.push_back(c);
    }
    return true;
}

// ---------------------------------------------------------------- snapshot

sf::Packet encodeSnapshot(const SnapshotMsg& m) {
    auto p = begin(Msg::Snapshot);
    const Snapshot& s = m.snapshot;
    p << s.tick << m.ackSeq << static_cast<std::uint8_t>(s.phase) << s.phaseTime << s.teamScore[1] << s.teamScore[2];

    p << static_cast<std::uint8_t>(s.fighters.size());
    for (const auto& f : s.fighters) {
        p << f.id << f.flags;
        wrVec(p, f.pos);
        wrVec(p, f.vel);
        p << f.aim << f.health << f.shield << f.fuel << static_cast<std::uint8_t>(f.weapon) << f.ownedWeapons << f.mag
          << f.reserve << f.grenades << f.actionProgress << f.dashCooldown << f.specialCooldown << f.specialActive
          << f.overdriveTime << f.hasteTime << f.regenTime << f.respawnTime << f.kills << f.deaths << f.assists
          << f.score << f.streak;
    }

    const std::size_t np = std::min(s.projectiles.size(), kMaxProjectiles);
    p << static_cast<std::uint16_t>(np);
    for (std::size_t i = 0; i < np; ++i) {
        const auto& pr = s.projectiles[i];
        p << pr.id << static_cast<std::uint8_t>(pr.type) << pr.owner << pr.state;
        wrVec(p, pr.pos);
        wrVec(p, pr.vel);
    }

    const std::size_t nk = std::min(s.pickups.size(), kMaxPickups);
    p << static_cast<std::uint8_t>(nk);
    for (std::size_t i = 0; i < nk; ++i) {
        const auto& pk = s.pickups[i];
        p << pk.id << static_cast<std::uint8_t>(pk.type) << pk.active << pk.temporary;
        wrVec(p, pk.pos);
    }

    const std::size_t nb = std::min(s.barrels.size(), kMaxBarrels);
    p << static_cast<std::uint8_t>(nb);
    for (std::size_t i = 0; i < nb; ++i) {
        wrVec(p, s.barrels[i].pos);
        p << s.barrels[i].alive;
    }

    const std::size_t ne = std::min(m.events.size(), kMaxEvents);
    p << static_cast<std::uint16_t>(ne);
    for (std::size_t i = m.events.size() - ne; i < m.events.size(); ++i) {
        const auto& e = m.events[i];
        p << static_cast<std::uint8_t>(e.type) << e.a << e.b << e.c << e.d;
        wrVec(p, e.pos);
        wrVec(p, e.pos2);
        p << e.value;
    }
    return p;
}

bool decodeSnapshot(sf::Packet& p, SnapshotMsg& m) {
    Snapshot& s = m.snapshot;
    if (!rd(p, s.tick) || !rd(p, m.ackSeq) || !rdEnum(p, s.phase, 3) || !rdFloat(p, s.phaseTime) ||
        !rd(p, s.teamScore[1]) || !rd(p, s.teamScore[2]))
        return false;

    std::uint8_t nf = 0;
    if (!rd(p, nf) || nf > kMaxFighters) return false;
    s.fighters.resize(nf);
    for (auto& f : s.fighters) {
        if (!rd(p, f.id) || f.id >= kMaxFighters || !rd(p, f.flags) || !rdVec(p, f.pos) || !rdVec(p, f.vel) ||
            !rdFloat(p, f.aim, -100.f, 100.f) || !rd(p, f.health) || !rd(p, f.shield) || !rd(p, f.fuel) ||
            !rdEnum(p, f.weapon, kWeaponCount) || !rd(p, f.ownedWeapons) || !rd(p, f.mag) || !rd(p, f.reserve) ||
            !rd(p, f.grenades) || !rd(p, f.actionProgress) || !rd(p, f.dashCooldown) || !rd(p, f.specialCooldown) ||
            !rd(p, f.specialActive) || !rd(p, f.overdriveTime) || !rd(p, f.hasteTime) || !rd(p, f.regenTime) ||
            !rd(p, f.respawnTime) || !rd(p, f.kills) || !rd(p, f.deaths) || !rd(p, f.assists) || !rd(p, f.score) ||
            !rd(p, f.streak))
            return false;
    }

    std::uint16_t np = 0;
    if (!rd(p, np) || np > kMaxProjectiles) return false;
    s.projectiles.resize(np);
    for (auto& pr : s.projectiles) {
        if (!rd(p, pr.id) || !rdEnum(p, pr.type, static_cast<int>(ProjectileType::Count)) || !rd(p, pr.owner) ||
            !rd(p, pr.state) || !rdVec(p, pr.pos) || !rdVec(p, pr.vel))
            return false;
    }

    std::uint8_t nk = 0;
    if (!rd(p, nk) || nk > kMaxPickups) return false;
    s.pickups.resize(nk);
    for (auto& pk : s.pickups) {
        if (!rd(p, pk.id) || !rdEnum(p, pk.type, static_cast<int>(PickupType::Count)) || !rd(p, pk.active) ||
            !rd(p, pk.temporary) || !rdVec(p, pk.pos))
            return false;
    }

    std::uint8_t nb = 0;
    if (!rd(p, nb) || nb > kMaxBarrels) return false;
    s.barrels.resize(nb);
    for (auto& b : s.barrels)
        if (!rdVec(p, b.pos) || !rd(p, b.alive)) return false;

    std::uint16_t ne = 0;
    if (!rd(p, ne) || ne > kMaxEvents) return false;
    m.events.resize(ne);
    for (auto& e : m.events) {
        if (!rdEnum(p, e.type, static_cast<int>(GameEvent::Type::Count)) || !rd(p, e.a) || !rd(p, e.b) ||
            !rd(p, e.c) || !rd(p, e.d) || !rdVec(p, e.pos) || !rdVec(p, e.pos2) || !rdFloat(p, e.value))
            return false;
    }
    return true;
}

// ---------------------------------------------------------------- roster, ping, end

sf::Packet encodeRoster(const RosterMsg& m) {
    auto p = begin(Msg::Roster);
    p << static_cast<std::uint8_t>(m.entries.size());
    for (const auto& [id, r] : m.entries)
        p << id << r.active << r.isBot << r.name << r.character << static_cast<std::uint8_t>(r.special)
          << static_cast<std::uint8_t>(r.team) << r.ping;
    return p;
}

bool decodeRoster(sf::Packet& p, RosterMsg& m) {
    std::uint8_t n = 0;
    if (!rd(p, n) || n > kMaxFighters) return false;
    m.entries.clear();
    for (int i = 0; i < n; ++i) {
        std::uint8_t id = 0;
        RosterEntry r;
        if (!rd(p, id) || id >= kMaxFighters || !rd(p, r.active) || !rd(p, r.isBot) ||
            !rdString(p, r.name, kMaxNameLength * 2) || !rd(p, r.character) || r.character > 7 ||
            !rdEnum(p, r.special, kSpecialCount) || !rdEnum(p, r.team, 3) || !rd(p, r.ping))
            return false;
        m.entries.emplace_back(id, r);
    }
    return true;
}

sf::Packet encodePing(std::uint32_t timeMs, std::uint16_t rttMs) {
    auto p = begin(Msg::Ping);
    p << timeMs << rttMs;
    return p;
}

sf::Packet encodePong(std::uint32_t timeMs) {
    auto p = begin(Msg::Pong);
    p << timeMs;
    return p;
}

bool decodePing(sf::Packet& p, std::uint32_t& timeMs, std::uint16_t& rttMs) { return rd(p, timeMs) && rd(p, rttMs); }
bool decodePong(sf::Packet& p, std::uint32_t& timeMs) { return rd(p, timeMs); }

sf::Packet encodeMatchEnd(const MatchEndMsg& m) {
    auto p = begin(Msg::MatchEnd);
    p << m.winner << static_cast<std::uint8_t>(m.winningTeam) << static_cast<std::uint8_t>(m.standings.size());
    for (const auto& s : m.standings)
        p << s.id << s.name << static_cast<std::uint8_t>(s.team) << s.isBot << static_cast<std::int16_t>(s.kills)
          << static_cast<std::int16_t>(s.deaths) << static_cast<std::int16_t>(s.assists)
          << static_cast<std::int32_t>(s.score) << static_cast<std::int16_t>(s.bestStreak)
          << static_cast<std::int32_t>(s.shotsFired) << static_cast<std::int32_t>(s.shotsHit) << s.damage;
    return p;
}

bool decodeMatchEnd(sf::Packet& p, MatchEndMsg& m) {
    std::uint8_t n = 0;
    if (!rd(p, m.winner) || !rdEnum(p, m.winningTeam, 3) || !rd(p, n) || n > kMaxFighters) return false;
    m.standings.clear();
    for (int i = 0; i < n; ++i) {
        Standing s;
        std::int16_t k = 0, d = 0, a = 0, best = 0;
        std::int32_t score = 0, fired = 0, hit = 0;
        if (!rd(p, s.id) || !rdString(p, s.name, kMaxNameLength * 2) || !rdEnum(p, s.team, 3) || !rd(p, s.isBot) ||
            !rd(p, k) || !rd(p, d) || !rd(p, a) || !rd(p, score) || !rd(p, best) || !rd(p, fired) || !rd(p, hit) ||
            !rdFloat(p, s.damage))
            return false;
        s.kills = k;
        s.deaths = d;
        s.assists = a;
        s.score = score;
        s.bestStreak = best;
        s.shotsFired = fired;
        s.shotsHit = hit;
        m.standings.push_back(s);
    }
    return true;
}

sf::Packet encodeGoodbye() { return begin(Msg::Goodbye); }

}  // namespace bzr::net

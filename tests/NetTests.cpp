// Protocol round-trip / robustness tests and a real loopback server test.

#include "TestFramework.hpp"

#include "net/NetClient.hpp"
#include "net/Protocol.hpp"
#include "net/Server.hpp"
#include "sim/TileMap.hpp"
#include "sim/Tuning.hpp"
#include "sim/World.hpp"

#include <chrono>
#include <thread>

using namespace bzr;
using namespace bzr::net;
using namespace bzr::sim;

namespace {

TileMap& testMap() {
    static TileMap map;
    static bool loaded = false;
    if (!loaded) {
        std::string err;
        loaded = map.loadFromFile("assets/maps/mapu.json", &err);
        if (!loaded) throw bzrtest::Failure{"cannot load map: " + err};
    }
    return map;
}

sf::Packet copyPrefix(const sf::Packet& src, std::size_t bytes) {
    sf::Packet p;
    p.append(src.getData(), bytes);
    return p;
}

}  // namespace

TEST_CASE("protocol: snapshot from a live world round-trips exactly") {
    MatchConfig cfg;
    cfg.warmupTime = 0.f;
    World w(testMap(), cfg);
    for (int i = 0; i < 6; ++i) {
        FighterSetup s;
        s.name = "B" + std::to_string(i);
        s.isBot = true;
        w.addFighter(s);
    }
    for (int i = 0; i < kTickRate * 20; ++i) {
        w.clearEvents();
        w.step();
    }

    SnapshotMsg in;
    in.ackSeq = 4242;
    w.makeSnapshot(in.snapshot);
    in.events = w.events();
    REQUIRE(!in.snapshot.fighters.empty());

    sf::Packet p = encodeSnapshot(in);
    Msg type{};
    REQUIRE(readType(p, type) && type == Msg::Snapshot);
    SnapshotMsg out;
    REQUIRE(decodeSnapshot(p, out));
    REQUIRE(out.ackSeq == 4242);
    REQUIRE(out.snapshot.tick == in.snapshot.tick);
    REQUIRE(out.snapshot.fighters.size() == in.snapshot.fighters.size());
    REQUIRE(out.snapshot.projectiles.size() == in.snapshot.projectiles.size());
    REQUIRE(out.snapshot.pickups.size() == in.snapshot.pickups.size());
    REQUIRE(out.snapshot.barrels.size() == in.snapshot.barrels.size());
    REQUIRE(out.events.size() == in.events.size());
    for (std::size_t i = 0; i < in.snapshot.fighters.size(); ++i) {
        const auto& a = in.snapshot.fighters[i];
        const auto& b = out.snapshot.fighters[i];
        REQUIRE(a.id == b.id && a.flags == b.flags && a.health == b.health && a.weapon == b.weapon);
        REQUIRE(a.pos == b.pos && a.vel == b.vel && a.aim == b.aim);
    }
    std::cout << "       snapshot (6 fighters, " << in.snapshot.projectiles.size() << " projectiles): "
              << p.getDataSize() << " bytes\n";
}

TEST_CASE("protocol: every truncation of every message is rejected without crashing") {
    MatchConfig cfg;
    World w(testMap(), cfg);
    for (int i = 0; i < 4; ++i) {
        FighterSetup s;
        s.isBot = true;
        w.addFighter(s);
    }
    for (int i = 0; i < kTickRate * 6; ++i) w.step();
    SnapshotMsg snap;
    w.makeSnapshot(snap.snapshot);

    LobbyStateMsg lobby;
    lobby.players.push_back({1, "Alpha", 1, 2, Team::Red, true, 12});
    lobby.players.push_back({2, "Beta", 0, 0, Team::Blue, false, 30});
    MatchStartMsg start;
    start.seed = 99;
    start.yourFighter = 1;
    RosterMsg roster;
    for (std::uint8_t i = 0; i < 4; ++i) roster.entries.emplace_back(i, w.rosterEntry(i));
    MatchEndMsg end;
    end.standings = w.standings();
    std::vector<InputCmd> inputs(5);
    HelloMsg hello;
    hello.name = "Tester";

    const std::vector<std::pair<sf::Packet, std::function<bool(sf::Packet&)>>> cases = {
        {encodeHello(hello), [](sf::Packet& p) { HelloMsg m; return decodeHello(p, m); }},
        {encodeLobbyState(lobby), [](sf::Packet& p) { LobbyStateMsg m; return decodeLobbyState(p, m); }},
        {encodeMatchStart(start), [](sf::Packet& p) { MatchStartMsg m; return decodeMatchStart(p, m); }},
        {encodeInputs(inputs), [](sf::Packet& p) { std::vector<InputCmd> m; return decodeInputs(p, m); }},
        {encodeSnapshot(snap), [](sf::Packet& p) { SnapshotMsg m; return decodeSnapshot(p, m); }},
        {encodeRoster(roster), [](sf::Packet& p) { RosterMsg m; return decodeRoster(p, m); }},
        {encodeMatchEnd(end), [](sf::Packet& p) { MatchEndMsg m; return decodeMatchEnd(p, m); }},
    };
    for (const auto& [full, decode] : cases) {
        // Full packet decodes.
        sf::Packet ok = copyPrefix(full, full.getDataSize());
        Msg t{};
        REQUIRE(readType(ok, t));
        REQUIRE_MSG(decode(ok), "full message type " << int(t) << " failed to decode");
        // Every strict prefix fails cleanly.
        for (std::size_t n = 1; n < full.getDataSize(); ++n) {
            sf::Packet cut = copyPrefix(full, n);
            Msg tt{};
            if (!readType(cut, tt)) continue;
            REQUIRE_MSG(!decode(cut), "type " << int(t) << " accepted a " << n << "-byte prefix");
        }
    }
}

TEST_CASE("protocol: hostile values are rejected or clamped") {
    // Absurd fighter count in a snapshot.
    sf::Packet p;
    p << static_cast<std::uint8_t>(Msg::Snapshot) << std::uint32_t{1} << std::uint32_t{1} << std::uint8_t{0}
      << 0.f << std::int16_t{0} << std::int16_t{0} << std::int16_t{0} << std::uint8_t{250};
    Msg t{};
    REQUIRE(readType(p, t));
    SnapshotMsg m;
    REQUIRE(!decodeSnapshot(p, m));

    // NaN aim in an input must not be accepted.
    std::vector<InputCmd> cmds(1);
    cmds[0].aim = std::numeric_limits<float>::quiet_NaN();
    sf::Packet q = encodeInputs(cmds);
    REQUIRE(readType(q, t));
    std::vector<InputCmd> outCmds;
    REQUIRE(!decodeInputs(q, outCmds));

    // Names are sanitised.
    REQUIRE(sanitizeName("") != "");
    REQUIRE(sanitizeName(std::string(200, 'x')).size() <= 16);
    REQUIRE(sanitizeName("a\x01\x02" "b").find('\x01') == std::string::npos);
}

namespace {

bool pump(std::vector<NetClient*> clients, const std::function<bool()>& until, float seconds) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<int>(seconds * 1000));
    while (std::chrono::steady_clock::now() < deadline) {
        for (auto* c : clients) c->update();
        if (until()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

}  // namespace

TEST_CASE("net: loopback server lobby, match start, inputs, snapshots, acks") {
    const unsigned short port = 53917;
    Server server;
    LobbySettings settings;
    settings.mode = GameMode::FreeForAll;
    settings.botCount = 2;
    settings.timeLimitMinutes = 5;
    std::string err;
    REQUIRE_MSG(server.start(port, settings, &err), err);

    HelloMsg hello;
    hello.tuningHash = tuning().hash();
    hello.name = "Host";
    NetClient a;
    a.connect("127.0.0.1", port, hello);
    hello.name = "Host";  // duplicate name: server must make it unique
    NetClient b;
    b.connect("127.0.0.1", port, hello);

    REQUIRE_MSG(pump({&a, &b}, [&] {
        return a.state() == NetClient::State::Connected && b.state() == NetClient::State::Connected &&
               a.lobby().players.size() == 2 && b.lobby().players.size() == 2;
    }, 6.f), "lobby never filled: a=" << int(a.state()) << " " << a.error() << " b=" << int(b.state()) << " " << b.error());
    REQUIRE(a.lobby().players[0].name != a.lobby().players[1].name);
    int hosts = 0;
    for (const auto& pl : a.lobby().players) hosts += pl.isHost ? 1 : 0;
    REQUIRE(hosts == 1);

    // Wrong tuning hash is refused with a reason.
    HelloMsg bad = hello;
    bad.tuningHash ^= 0xdeadbeef;
    NetClient c;
    c.connect("127.0.0.1", port, bad);
    REQUIRE(pump({&a, &b, &c}, [&] { return c.state() == NetClient::State::Failed; }, 6.f));
    REQUIRE(!c.error().empty());

    server.requestStartMatch();
    std::optional<MatchStartMsg> sa, sb;
    REQUIRE(pump({&a, &b}, [&] {
        if (!sa) sa = a.takeMatchStart();
        if (!sb) sb = b.takeMatchStart();
        return sa && sb;
    }, 6.f));
    REQUIRE(sa->yourFighter != kNoFighter && sb->yourFighter != kNoFighter && sa->yourFighter != sb->yourFighter);

    // Drive client A toward the map centre and verify the server moves its fighter and acks inputs.
    std::uint32_t seq = 0;
    std::int8_t dir = 0;  // walk toward the middle of the map so a wall cannot block the check
    float startX = -1.f, lastX = -1.f, maxTravel = 0.f;
    std::uint32_t lastAck = 0;
    std::size_t snapshotsSeen = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(5500)) {
        InputCmd cmd;
        cmd.seq = ++seq;
        cmd.moveX = dir;
        if ((seq / 40) % 2 == 0) cmd.buttons = Button::Jump;  // hop over ledges
        a.sendInput(cmd);
        a.update();
        b.update();
        while (!a.snapshots().empty()) {
            const auto& s = a.snapshots().front();
            lastAck = std::max(lastAck, s.ackSeq);
            if (const auto* f = s.snapshot.fighter(sa->yourFighter)) {
                if (dir == 0 && (f->flags & 1u)) dir = f->pos.x > testMap().width() * 16.f ? -100 : 100;
                if (f->flags & FighterFlag::Alive) {
                    if (startX < 0.f) startX = f->pos.x;
                    lastX = f->pos.x;
                    maxTravel = std::max(maxTravel, std::fabs(f->pos.x - startX));
                }
            }
            ++snapshotsSeen;
            a.snapshots().pop_front();
        }
        b.snapshots().clear();
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    std::cout << "       loopback: " << snapshotsSeen << " snapshots in 5.5 s, last ack " << lastAck << "/" << seq
              << ", rtt " << a.rttMs() << " ms, in " << a.kbpsIn() << " KiB/s\n";
    REQUIRE(snapshotsSeen > 100);  // ~30 Hz
    REQUIRE(lastAck > 0 && lastAck <= seq);
    REQUIRE(startX >= 0.f);
    REQUIRE_MSG(maxTravel > 24.f, "fighter barely moved: start " << startX << " last " << lastX);

    // Disconnect B: the server keeps running and A still gets snapshots.
    b.disconnect();
    a.snapshots().clear();
    REQUIRE(pump({&a}, [&] { return a.snapshots().size() > 10; }, 3.f));

    const auto st = server.status();
    REQUIRE(st.running && st.inMatch);
    std::cout << "       server tick cost: " << st.tickMs << " ms/tick\n";
    a.disconnect();
    server.stop();
    REQUIRE(!server.running());
}

TEST_CASE("rooms: code generation, parsing and formatting") {
    for (int i = 0; i < 200; ++i) {
        const std::uint32_t c = generateRoomCode();
        REQUIRE(c >= kRoomCodeMin && c <= kRoomCodeMax);
        const auto back = parseRoomCode(formatRoomCode(c));
        REQUIRE(back && *back == c);
    }
    REQUIRE(formatRoomCode(482915) == "482 915");
    REQUIRE(parseRoomCode("482915") == std::optional<std::uint32_t>(482915));
    REQUIRE(parseRoomCode("482-915") == std::optional<std::uint32_t>(482915));
    REQUIRE(!parseRoomCode(""));
    REQUIRE(!parseRoomCode("12345"));
    REQUIRE(!parseRoomCode("1234567"));
    REQUIRE(!parseRoomCode("012345"));  // below the 100000 floor
    REQUIRE(!parseRoomCode("48a915"));
}

TEST_CASE("rooms: join by code over loopback discovery; wrong code is refused") {
    // Non-default ports so a game running on this PC cannot interfere.
    const unsigned short port = 53927, discovery = 53928;
    const std::uint32_t code = 731504;
    Server server;
    LobbySettings settings;
    settings.botCount = 1;
    std::string err;
    REQUIRE_MSG(server.start(port, settings, &err, code, discovery), err);
    REQUIRE(server.roomCode() == code);

    HelloMsg hello;
    hello.tuningHash = tuning().hash();
    hello.name = "Joiner";

    // Finder answers within the timeout and reports the server's TCP port.
    RoomFinder finder;
    REQUIRE(finder.start(code, 3.f, discovery, {sf::IpAddress::LocalHost}));
    RoomFinder::Result r = RoomFinder::Result::Searching;
    for (int i = 0; i < 300 && r == RoomFinder::Result::Searching; ++i) {
        r = finder.update(0.01f);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE_MSG(r == RoomFinder::Result::Found, finder.error());
    REQUIRE(finder.room().tcpPort == port);
    REQUIRE(finder.room().maxPlayers == kMaxHumans);

    // A different code gets no answer.
    RoomFinder other;
    REQUIRE(other.start(code == 999999 ? 100000 : code + 1, 0.6f, discovery, {sf::IpAddress::LocalHost}));
    for (int i = 0; i < 200 && other.update(0.01f) == RoomFinder::Result::Searching; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    REQUIRE(other.result() == RoomFinder::Result::NotFound);
    REQUIRE(!other.error().empty());

    // Full client path: search by code, connect, reach the lobby.
    NetClient a;
    a.joinRoom(code, hello, discovery, {sf::IpAddress::LocalHost});
    REQUIRE(a.state() == NetClient::State::Searching);
    REQUIRE_MSG(pump({&a}, [&] { return a.state() == NetClient::State::Connected && a.lobby().players.size() == 1; }, 6.f),
                "state " << int(a.state()) << " " << a.error());

    // Connecting straight to the port with the wrong code is rejected by the handshake.
    HelloMsg wrong = hello;
    wrong.roomCode = code + 1;
    NetClient b;
    b.connect("127.0.0.1", port, wrong);
    REQUIRE(pump({&a, &b}, [&] { return b.state() == NetClient::State::Failed; }, 6.f));
    REQUIRE_MSG(b.error().find("room code") != std::string::npos, b.error());

    a.disconnect();
    server.stop();
}

#include "TestFramework.hpp"

#include "core/Rng.hpp"
#include "sim/Movement.hpp"
#include "sim/Navigation.hpp"
#include "sim/Physics.hpp"
#include "sim/World.hpp"

#include <chrono>

using namespace bzr;
using namespace bzr::sim;

namespace {
TileMap boxMap() {
    TileMap m;
    m.loadFromAscii({
        "####################",
        "#..................#",
        "#..................#",
        "#.......####.......#",
        "#..................#",
        "#..................#",
        "#....#.............#",
        "#....#......##.....#",
        "#....#.............#",
        "####################",
    });
    return m;
}

InputCmd idle() { return InputCmd{}; }
}  // namespace

TEST_CASE("physics: falling box lands exactly on the floor") {
    TileMap m = boxMap();
    Vec2 pos{100.f, 60.f};
    Vec2 vel{0.f, 0.f};
    for (int i = 0; i < 600; ++i) {
        vel.y += 1600.f * kDt;
        moveBoxSubstepped(m, pos, vel, kFighterHalf, kDt);
        REQUIRE(!boxOverlapsSolid(m, pos, kFighterHalf));
    }
    // floor row 9 starts at y = 288
    REQUIRE_NEAR(pos.y + kFighterHalf.y, 288.f, 0.05f);
    REQUIRE(isGrounded(m, pos, kFighterHalf));
}

TEST_CASE("physics: random motion never penetrates walls") {
    TileMap m = boxMap();
    Rng rng(7);
    for (int trial = 0; trial < 200; ++trial) {
        Vec2 pos{rng.range(60.f, 580.f), rng.range(60.f, 250.f)};
        if (!findFreeSpot(m, pos, kFighterHalf)) continue;
        for (int i = 0; i < 240; ++i) {
            Vec2 vel{rng.range(-2500.f, 2500.f), rng.range(-2500.f, 2500.f)};
            moveBoxSubstepped(m, pos, vel, kFighterHalf, kDt);
            REQUIRE_MSG(!boxOverlapsSolid(m, pos, kFighterHalf), "trial " << trial << " step " << i);
        }
    }
}

TEST_CASE("physics: raycast agrees with dense sampling") {
    TileMap m = boxMap();
    Rng rng(3);
    for (int i = 0; i < 2000; ++i) {
        const Vec2 a{rng.range(40.f, 600.f), rng.range(40.f, 280.f)};
        const Vec2 b{rng.range(40.f, 600.f), rng.range(40.f, 280.f)};
        if (m.isSolidAt(a)) continue;
        const RayHit hit = raycastTiles(m, a, b);
        bool sampled = false;
        float firstT = 1.f;
        for (int s = 0; s <= 4000; ++s) {
            const float t = static_cast<float>(s) / 4000.f;
            if (m.isSolidAt(lerp(a, b, t))) { sampled = true; firstT = t; break; }
        }
        REQUIRE_MSG(hit.hit == sampled, "segment " << i);
        if (hit.hit) REQUIRE_NEAR(hit.t, firstT, 0.01f);
    }
}

TEST_CASE("physics: segment vs box") {
    const Aabb box{{10.f, 10.f}, {20.f, 20.f}};
    float t = 0.f;
    Vec2 n;
    REQUIRE(segmentVsAabb({0.f, 15.f}, {30.f, 15.f}, box, t, &n));
    REQUIRE_NEAR(t, 1.f / 3.f, 1e-4f);
    REQUIRE(n.x == -1.f);
    REQUIRE(!segmentVsAabb({0.f, 0.f}, {30.f, 5.f}, box, t));
    REQUIRE(segmentVsAabb({15.f, 15.f}, {40.f, 40.f}, box, t));  // starts inside
    REQUIRE_NEAR(t, 0.f, 1e-6f);
}

TEST_CASE("nav: finds a path and fails fast when unreachable") {
    TileMap m;
    m.loadFromAscii({
        "##########",
        "#....#...#",
        "#....#...#",
        "#........#",
        "#........#",
        "##########",
    });
    NavGrid nav;
    nav.build(m);
    std::vector<sf::Vector2i> path;
    REQUIRE(nav.findPath({1, 2}, {8, 2}, path));
    REQUIRE(!path.empty());
    REQUIRE(path.back() == sf::Vector2i(8, 2));
    for (std::size_t i = 1; i < path.size(); ++i) {
        const auto d = path[i] - path[i - 1];
        REQUIRE(std::abs(d.x) <= 1 && std::abs(d.y) <= 1);
        REQUIRE(nav.walkable(path[i].x, path[i].y));
    }

    TileMap sealed;
    sealed.loadFromAscii({
        "##########",
        "#....#...#",
        "#....#...#",
        "#....#...#",
        "##########",
    });
    nav.build(sealed);
    const auto t0 = std::chrono::steady_clock::now();
    REQUIRE(!nav.findPath({1, 2}, {8, 2}, path));
    REQUIRE(path.empty());
    REQUIRE(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(50));
}

TEST_CASE("movement: jump, jetpack and fuel") {
    TileMap m = boxMap();
    std::vector<PlatformState> platforms;
    MovementEnv env{&m, &platforms, nullptr, 1.f};
    MoveState s;
    s.pos = {100.f, 200.f};
    s.fuel = tuning().move.fuelMax;
    for (int i = 0; i < 120; ++i) stepMovement(s, idle(), env, kDt);
    REQUIRE(s.onGround);
    const float groundY = s.pos.y;

    // Tap jump: rises then lands again.
    InputCmd jump;
    jump.buttons = Button::Jump;
    stepMovement(s, jump, env, kDt);
    float peak = s.pos.y;
    for (int i = 0; i < 4; ++i) { stepMovement(s, jump, env, kDt); peak = std::min(peak, s.pos.y); }
    for (int i = 0; i < 200; ++i) { stepMovement(s, idle(), env, kDt); peak = std::min(peak, s.pos.y); }
    REQUIRE(groundY - peak > 20.f);
    REQUIRE(s.onGround);
    REQUIRE_NEAR(s.pos.y, groundY, 0.5f);

    // Holding jump ignites the jetpack and burns fuel.
    for (int i = 0; i < 60; ++i) stepMovement(s, idle(), env, kDt);
    for (int i = 0; i < 90; ++i) stepMovement(s, jump, env, kDt);
    REQUIRE(s.fuel < tuning().move.fuelMax - 10.f);
    REQUIRE(!s.onGround);
}

TEST_CASE("movement: one-way platform carries the rider") {
    TileMap m = boxMap();
    std::vector<PlatformDef> defs{{{60.f, 230.f}, {60.f, 150.f}, {120.f, 12.f}, 4.f, 0.f}};
    std::vector<PlatformState> states;
    MovementEnv env{&m, &states, nullptr, 1.f};
    MoveState s;
    s.pos = {120.f, 150.f};
    float t = 0.f;
    bool rode = false;
    for (int i = 0; i < 600; ++i) {
        t += kDt;
        computePlatforms(defs, t, kDt, states);
        stepMovement(s, idle(), env, kDt);
        if (s.riding == 0) {
            rode = true;
            REQUIRE_NEAR(s.pos.y + kFighterHalf.y, states[0].box.min.y, 1.0f);
        }
        REQUIRE(!boxOverlapsSolid(m, s.pos, kFighterHalf));
    }
    REQUIRE(rode);
}

namespace {
const TileMap& realMap() {
    static TileMap map;
    static bool loaded = false;
    if (!loaded) {
        std::string err;
        loaded = map.loadFromFile("assets/maps/mapu.json", &err);
        if (!loaded) throw bzrtest::Failure{"cannot load assets/maps/mapu.json (run tests from the project root): " + err};
    }
    return map;
}
}  // namespace

TEST_CASE("map: real map loads with collision and entities") {
    const TileMap& m = realMap();
    REQUIRE(m.width() == 130);
    REQUIRE(m.height() == 70);
    REQUIRE(m.solidCount() == 3084);
    REQUIRE(m.spawns().size() >= 8);
    REQUIRE(m.pickups().size() >= 6);
    for (const auto& s : m.spawns()) REQUIRE(!boxOverlapsSolid(m, s.pos, kFighterHalf));
}

TEST_CASE("world: bot soak test keeps invariants (5 simulated minutes)") {
    const TileMap& m = realMap();
    MatchConfig cfg;
    cfg.mode = GameMode::FreeForAll;
    cfg.timeLimit = 0.f;
    cfg.scoreLimit = 0;
    cfg.seed = 1234;
    World w(m, cfg);
    for (int i = 0; i < kMaxFighters; ++i) {
        FighterSetup s;
        s.name = "Bot" + std::to_string(i);
        s.isBot = true;
        s.difficulty = static_cast<BotDifficulty>(i % 4);
        s.special = static_cast<Special>(i % kSpecialCount);
        s.character = static_cast<std::uint8_t>(4 + i % 3);
        REQUIRE(w.addFighter(s) != kNoFighter);
    }
    REQUIRE(w.addFighter(FighterSetup{}) == kNoFighter);  // full

    const int ticks = kTickRate * 300;
    std::size_t maxProjectiles = 0;
    int kills = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int t = 0; t < ticks; ++t) {
        w.step();
        for (const auto& e : w.events())
            if (e.type == GameEvent::Type::Kill) ++kills;
        w.clearEvents();
        maxProjectiles = std::max(maxProjectiles, w.projectiles().size());
        if (t % 30 == 0) {
            for (const auto& f : w.fighters()) {
                if (!f.active || !f.alive) continue;
                REQUIRE(isFinite(f.move.pos) && isFinite(f.move.vel));
                REQUIRE_MSG(!boxOverlapsSolid(m, f.move.pos, kFighterHalf), "fighter " << int(f.id) << " in wall at tick " << t);
                REQUIRE(f.health <= tuning().combat.maxHealth + 0.01f);
            }
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "       soak: " << ticks << " ticks in " << secs << " s (" << static_cast<int>(ticks / secs)
              << " ticks/s), kills=" << kills << ", peak projectiles=" << maxProjectiles << "\n";
    REQUIRE(kills > 10);           // bots actually find and fight each other
    REQUIRE(maxProjectiles < 1500);
    REQUIRE(ticks / secs > kTickRate * 4);  // simulation is far cheaper than real time
}

TEST_CASE("world: rocket jump hurts less than an enemy rocket and launches upward") {
    const TileMap& m = realMap();
    MatchConfig cfg;
    cfg.warmupTime = 0.f;
    cfg.supplyDrops = false;
    World w(m, cfg);
    const auto id = w.addFighter(FighterSetup{});
    w.step();
    Fighter* f = w.mutableFighter(id);
    REQUIRE(f);
    for (int i = 0; i < 240; ++i) w.step();  // settle onto the ground, spawn protection ends
    f->spawnProtection = 0.f;
    REQUIRE(f->move.onGround);
    auto& slot = f->weapons[static_cast<std::size_t>(WeaponId::Rocket)];
    slot.owned = true;
    slot.mag = 3;
    InputCmd fire;
    fire.weaponSlot = static_cast<std::uint8_t>(WeaponId::Rocket) + 1;
    fire.aim = kPi / 2.f;  // straight down
    w.setInput(id, fire);
    for (int i = 0; i < 60; ++i) w.step();  // switch
    fire.buttons = Button::Fire;
    w.setInput(id, fire);
    float minVy = 0.f;
    for (int i = 0; i < 30; ++i) {
        w.step();
        minVy = std::min(minVy, f->move.vel.y);
    }
    REQUIRE(f->health < tuning().combat.maxHealth);
    REQUIRE(f->health > 40.f);  // self damage is scaled down
    REQUIRE(minVy < -400.f);    // launched
}

TEST_CASE("world: team deathmatch has no friendly fire and scores teams") {
    const TileMap& m = realMap();
    MatchConfig cfg;
    cfg.mode = GameMode::TeamDeathmatch;
    cfg.warmupTime = 0.f;
    cfg.scoreLimit = 1;
    World w(m, cfg);
    FighterSetup red;
    red.team = Team::Red;
    FighterSetup red2 = red;
    FighterSetup blue;
    blue.team = Team::Blue;
    const auto a = w.addFighter(red);
    const auto b = w.addFighter(red2);
    const auto c = w.addFighter(blue);
    REQUIRE(!w.isEnemy(a, b));
    REQUIRE(w.isEnemy(a, c));
    w.step();
    Fighter* fb = w.mutableFighter(b);
    Fighter* fc = w.mutableFighter(c);
    fb->spawnProtection = fc->spawnProtection = 0.f;
    // Place teammate b and enemy c right in front of a.
    Fighter* fa = w.mutableFighter(a);
    fb->move.pos = fa->move.pos + Vec2{60.f, 0.f};
    fc->move.pos = fa->move.pos + Vec2{60.f, 0.f};
    const float bHealth = fb->health;
    InputCmd fire;
    fire.aim = 0.f;
    fire.buttons = Button::Fire;
    for (int i = 0; i < kTickRate * 3 && w.phase() == MatchPhase::Playing; ++i) {
        fb->move.pos = fa->move.pos + Vec2{60.f, 0.f};
        fc->move.pos = fa->move.pos + Vec2{60.f, 0.f};
        fb->move.vel = fc->move.vel = {0.f, 0.f};
        w.setInput(a, fire);
        w.step();
    }
    REQUIRE(fb->health == bHealth);
    REQUIRE(w.teamScore(Team::Red) == 1);
    REQUIRE(w.phase() == MatchPhase::Ended);
    REQUIRE(w.winningTeam() == Team::Red);
}

TEST_CASE("world: pickups heal, respawn and power-ups do not stack") {
    const TileMap& m = realMap();
    MatchConfig cfg;
    cfg.warmupTime = 0.f;
    World w(m, cfg);
    const auto id = w.addFighter(FighterSetup{});
    w.step();
    Fighter* f = w.mutableFighter(id);
    const PickupInstance* health = nullptr;
    for (const auto& p : w.pickups())
        if (p.type == PickupType::Health && p.active) health = &p;
    REQUIRE(health);
    const Vec2 spot = health->pos;
    f->health = 20.f;
    f->move.pos = spot;
    w.step();
    REQUIRE(f->health >= 69.f);
    bool respawned = false;
    for (int i = 0; i < kTickRate * 16 && !respawned; ++i) {
        f->move.pos = {40.f, 40.f};  // stay away
        w.step();
        for (const auto& e : w.events()) respawned |= e.type == GameEvent::Type::PickupSpawn;
        w.clearEvents();
    }
    REQUIRE(respawned);
}

#pragma once
// Authoritative game simulation. Advances in fixed ticks of kDt seconds.
// Used directly for solo play and by the LAN server; never touches graphics,
// audio or sockets.

#include "core/Rng.hpp"
#include "sim/Movement.hpp"
#include "sim/Navigation.hpp"
#include "sim/Snapshot.hpp"
#include "sim/TileMap.hpp"
#include "sim/Tuning.hpp"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace bzr::sim {

class BotBrain;

struct MatchConfig {
    GameMode mode = GameMode::FreeForAll;
    int scoreLimit = 20;          // kills (FFA/Duel) or team kills (TDM); 0 = none
    float timeLimit = 300.f;      // seconds; 0 = none
    float warmupTime = 3.f;
    std::uint64_t seed = 1;
    bool infiniteAmmoForHumans = false;  // training
    bool supplyDrops = true;
};

struct FighterSetup {
    std::string name = "Player";
    std::uint8_t character = 0;
    Special special = Special::Aegis;
    Team team = Team::None;
    bool isBot = false;
    BotDifficulty difficulty = BotDifficulty::Normal;
    bool passiveBot = false;  // training dummies never shoot
};

struct WeaponSlot {
    bool owned = false;
    int mag = 0;
    int reserve = 0;
};

struct DamageRecord {
    std::uint8_t attacker = kNoFighter;
    float amount = 0.f;
    float time = -100.f;
};

struct Fighter {
    // identity
    bool active = false;
    std::uint8_t id = kNoFighter;
    FighterSetup setup;

    // movement (predicted on clients)
    MoveState move;
    InputCmd input;
    std::uint16_t prevButtons = 0;

    // life
    bool alive = false;
    float health = 0.f;
    float shield = 0.f;
    float respawnTimer = 0.f;
    float spawnProtection = 0.f;
    float lastDamageTime = -100.f;
    float hazardTick = 0.f;

    // weapons
    std::array<WeaponSlot, kWeaponCount> weapons{};
    WeaponId current = WeaponId::Rifle;
    float fireCooldown = 0.f;
    float reloadTimer = 0.f;
    float switchTimer = 0.f;
    float bloomDeg = 0.f;
    int grenades = 0;
    float grenadeCooldown = 0.f;
    float grenadeRecharge = 0.f;

    // abilities & power-ups
    float specialCooldown = 0.f;
    float specialTimer = 0.f;   // active duration remaining (Aegis/Cloak/Adrenaline)
    float revealTimer = 0.f;    // cloak broken by firing
    float scannedTimer = 0.f;   // marked by an enemy Pulse Scan
    float overdriveTimer = 0.f;
    float hasteTimer = 0.f;
    float regenPowerTimer = 0.f;

    // stats
    int kills = 0;
    int deaths = 0;
    int assists = 0;
    int score = 0;
    int streak = 0;
    int bestStreak = 0;
    int shotsFired = 0;
    int shotsHit = 0;
    float damageDealt = 0.f;
    float lastKillTime = -100.f;
    int multiKill = 0;
    std::array<DamageRecord, 6> damageLog{};

    [[nodiscard]] Vec2 eye() const { return move.pos + Vec2{0.f, -8.f}; }
    [[nodiscard]] Aabb bounds() const { return Aabb::fromCenter(move.pos, kFighterHalf); }
    [[nodiscard]] bool cloaked() const {
        return specialTimer > 0.f && setup.special == Special::Cloak && revealTimer <= 0.f;
    }
};

struct Projectile {
    std::uint16_t id = 0;
    ProjectileType type = ProjectileType::Bullet;
    std::uint8_t owner = kNoFighter;
    Team team = Team::None;
    WeaponId weapon = WeaponId::Rifle;
    Vec2 pos;
    Vec2 vel;
    float life = 1.f;
    float age = 0.f;
    float damage = 0.f;
    float gravity = 0.f;
    float radius = 0.f;      // explosion radius
    float knockback = 0.f;
    bool deployed = false;   // gravity orb has become a well
    bool alive = true;
};

struct PickupInstance {
    std::uint16_t id = 0;
    PickupType type = PickupType::Health;
    Vec2 pos;
    bool active = false;
    float timer = 0.f;      // respawn countdown (fixed) or lifetime (temporary)
    bool temporary = false; // supply drops / weapon drops disappear after use
    bool falling = false;
    int ammo = -1;          // weapon drops keep the dropped ammo
};

struct Barrel {
    Vec2 pos;
    float health = 0.f;
    bool alive = true;
    float respawnTimer = 0.f;
    std::uint8_t lastAttacker = kNoFighter;
};

struct Standing {
    std::uint8_t id = kNoFighter;
    std::string name;
    Team team = Team::None;
    bool isBot = false;
    int kills = 0, deaths = 0, assists = 0, score = 0, bestStreak = 0;
    int shotsFired = 0, shotsHit = 0;
    float damage = 0.f;
};

class World {
public:
    World(const TileMap& map, const MatchConfig& config);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Returns the fighter id, or kNoFighter when full.
    std::uint8_t addFighter(const FighterSetup& setup);
    void removeFighter(std::uint8_t id);
    // Hands a slot over to a bot (disconnect recovery) or back to a human.
    void setBotControl(std::uint8_t id, bool isBot, BotDifficulty difficulty = BotDifficulty::Normal);
    void renameFighter(std::uint8_t id, const std::string& name);

    void setInput(std::uint8_t id, const InputCmd& cmd);
    void step();

    // ---- read access
    [[nodiscard]] const TileMap& map() const { return m_map; }
    [[nodiscard]] const MatchConfig& config() const { return m_config; }
    [[nodiscard]] const NavGrid& nav() const { return m_nav; }
    [[nodiscard]] std::uint32_t tick() const { return m_tick; }
    [[nodiscard]] float time() const { return static_cast<float>(m_tick) * kDt; }
    [[nodiscard]] MatchPhase phase() const { return m_phase; }
    [[nodiscard]] float phaseTimer() const { return m_phaseTimer; }
    [[nodiscard]] float timeLeft() const;
    [[nodiscard]] int teamScore(Team t) const { return m_teamScore[static_cast<int>(t)]; }
    [[nodiscard]] const std::array<Fighter, kMaxFighters>& fighters() const { return m_fighters; }
    [[nodiscard]] const Fighter* fighter(std::uint8_t id) const;
    [[nodiscard]] const std::vector<Projectile>& projectiles() const { return m_projectiles; }
    [[nodiscard]] const std::vector<PickupInstance>& pickups() const { return m_pickups; }
    [[nodiscard]] const std::vector<Barrel>& barrels() const { return m_barrels; }
    [[nodiscard]] const std::vector<PlatformState>& platforms() const { return m_platformStates; }
    [[nodiscard]] const std::vector<GameEvent>& events() const { return m_events; }
    void clearEvents() { m_events.clear(); }
    [[nodiscard]] bool isEnemy(std::uint8_t a, std::uint8_t b) const;
    [[nodiscard]] int activeFighterCount() const;
    [[nodiscard]] std::uint8_t winner() const { return m_winner; }        // FFA winner id
    [[nodiscard]] Team winningTeam() const { return m_winningTeam; }

    void makeSnapshot(Snapshot& out) const;
    [[nodiscard]] RosterEntry rosterEntry(std::uint8_t id) const;
    [[nodiscard]] std::vector<Standing> standings() const;

    // Debug/test helpers
    void forceEnd();
    Fighter* mutableFighter(std::uint8_t id);

private:
    friend class BotBrain;

    void updateFighter(Fighter& f);
    void updateWeapons(Fighter& f, std::uint16_t pressed);
    void fireWeapon(Fighter& f);
    Vec2 fireHitscan(Fighter& f, const WeaponDef& def, float angle, float damage);
    void useSpecial(Fighter& f);
    void throwGrenade(Fighter& f);
    void updateProjectiles();
    void updateGravityWells();
    void updatePickups();
    void updateBarrels();
    void updateHazards(Fighter& f);
    void updateMatchRules();
    void spawnFighter(Fighter& f);
    [[nodiscard]] Vec2 chooseSpawn(const Fighter& f);
    void applyDamage(Fighter& victim, std::uint8_t attacker, float amount, std::uint8_t cause, Vec2 hitPos,
                     Vec2 knockDir, float knockback);
    void killFighter(Fighter& victim, std::uint8_t killer, std::uint8_t cause);
    void explode(Vec2 pos, float radius, float damage, float knockback, std::uint8_t owner, std::uint8_t cause,
                 std::uint8_t kind);
    void damageBarrel(Barrel& b, float amount, std::uint8_t attacker);
    void collectPickup(Fighter& f, PickupInstance& p);
    void spawnSupplyDrop();
    void dropWeapon(const Fighter& f);
    void announce(std::uint8_t code, std::uint8_t fighter = kNoFighter);
    void emit(const GameEvent& e) { m_events.push_back(e); }
    [[nodiscard]] float damageMultiplier(const Fighter& shooter) const;
    [[nodiscard]] bool canCollect(const Fighter& f, const PickupInstance& p) const;
    [[nodiscard]] static float pickupRespawnTime(PickupType t);

    const TileMap& m_map;
    MatchConfig m_config;
    NavGrid m_nav;
    Rng m_rng;
    std::uint32_t m_tick = 0;
    MatchPhase m_phase = MatchPhase::Warmup;
    float m_phaseTimer = 0.f;
    float m_playTime = 0.f;
    bool m_oneMinuteAnnounced = false;
    bool m_firstBlood = false;
    float m_supplyTimer = 0.f;
    std::array<int, 3> m_teamScore{};
    std::uint8_t m_winner = kNoFighter;
    Team m_winningTeam = Team::None;

    std::array<Fighter, kMaxFighters> m_fighters{};
    std::array<std::unique_ptr<BotBrain>, kMaxFighters> m_brains;
    std::vector<Projectile> m_projectiles;
    std::vector<PickupInstance> m_pickups;
    std::vector<Barrel> m_barrels;
    std::vector<PlatformState> m_platformStates;
    std::vector<GameEvent> m_events;
    std::uint16_t m_nextProjectileId = 1;
    std::uint16_t m_nextPickupId = 1;
};

}  // namespace bzr::sim

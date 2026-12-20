#pragma once
// Snapshot = everything the presentation layer needs to draw one tick.
// The local World produces snapshots every tick (solo play); the server sends
// them over the network. The renderer only ever consumes snapshots, so solo and
// LAN games share one rendering path.

#include "sim/Common.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace bzr::sim {

namespace FighterFlag {
inline constexpr std::uint16_t Alive = 1 << 0;
inline constexpr std::uint16_t OnGround = 1 << 1;
inline constexpr std::uint16_t Thrusting = 1 << 2;
inline constexpr std::uint16_t FacingLeft = 1 << 3;
inline constexpr std::uint16_t Cloaked = 1 << 4;
inline constexpr std::uint16_t Aegis = 1 << 5;
inline constexpr std::uint16_t SpawnProtected = 1 << 6;
inline constexpr std::uint16_t Reloading = 1 << 7;
inline constexpr std::uint16_t Dashing = 1 << 8;
inline constexpr std::uint16_t Overdrive = 1 << 9;
inline constexpr std::uint16_t Haste = 1 << 10;
inline constexpr std::uint16_t Revealed = 1 << 11;
inline constexpr std::uint16_t Adrenaline = 1 << 12;
inline constexpr std::uint16_t RegenPower = 1 << 13;
inline constexpr std::uint16_t Switching = 1 << 14;
}  // namespace FighterFlag

struct FighterSnap {
    std::uint8_t id = kNoFighter;
    std::uint16_t flags = 0;
    Vec2 pos;
    Vec2 vel;
    float aim = 0.f;
    std::uint8_t health = 0;
    std::uint8_t shield = 0;
    std::uint8_t fuel = 0;           // percent
    WeaponId weapon = WeaponId::Rifle;
    std::uint8_t ownedWeapons = 1;   // bitmask
    std::uint8_t mag = 0;
    std::int16_t reserve = 0;        // -1 = infinite
    std::uint8_t grenades = 0;
    std::uint8_t actionProgress = 0; // reload / switch progress 0..255
    std::uint8_t dashCooldown = 0;   // fraction remaining 0..255
    std::uint8_t specialCooldown = 0;// fraction remaining 0..255
    std::uint8_t specialActive = 0;  // remaining active time, tenths of a second
    std::uint8_t overdriveTime = 0;  // seconds remaining
    std::uint8_t hasteTime = 0;
    std::uint8_t regenTime = 0;
    std::uint8_t respawnTime = 0;    // tenths of a second
    std::int16_t kills = 0;
    std::int16_t deaths = 0;
    std::int16_t assists = 0;
    std::int16_t score = 0;
    std::uint8_t streak = 0;

    [[nodiscard]] bool has(std::uint16_t f) const { return (flags & f) != 0; }
};

struct ProjectileSnap {
    std::uint16_t id = 0;
    ProjectileType type = ProjectileType::Bullet;
    std::uint8_t owner = kNoFighter;
    std::uint8_t state = 0;  // gravity orb: 1 = deployed well
    Vec2 pos;
    Vec2 vel;
};

struct PickupSnap {
    std::uint16_t id = 0;
    PickupType type = PickupType::Health;
    bool active = false;
    bool temporary = false;  // supply drops and weapon drops
    Vec2 pos;
};

struct BarrelSnap {
    Vec2 pos;
    bool alive = true;
};

struct Snapshot {
    std::uint32_t tick = 0;
    MatchPhase phase = MatchPhase::Warmup;
    float phaseTime = 0.f;   // warmup: countdown; playing: time left (or elapsed if no limit)
    std::int16_t teamScore[3] = {0, 0, 0};
    std::vector<FighterSnap> fighters;
    std::vector<ProjectileSnap> projectiles;
    std::vector<PickupSnap> pickups;
    std::vector<BarrelSnap> barrels;

    [[nodiscard]] const FighterSnap* fighter(std::uint8_t id) const {
        for (const auto& f : fighters)
            if (f.id == id) return &f;
        return nullptr;
    }
};

// Per-fighter information that rarely changes (sent on change, not per tick).
struct RosterEntry {
    bool active = false;
    bool isBot = false;
    std::string name;
    std::uint8_t character = 0;  // 0..3 human skins, 4..6 bot skins
    Special special = Special::Aegis;
    Team team = Team::None;
    std::uint16_t ping = 0;
};

struct GameEvent {
    enum class Type : std::uint8_t {
        Fire,          // a=shooter c=weapon pos=muzzle pos2=end (hitscan) value=aim
        Hit,           // a=attacker b=victim value=damage c=flags(1 shield,2 lethal) pos=point
        Kill,          // a=killer b=victim c=cause d=assister value=killer streak
        Explosion,     // a=owner c=kind(0 rocket,1 grenade,2 barrel,3 implosion) pos value=radius
        Pickup,        // a=fighter c=pickup type pos
        PickupSpawn,   // c=pickup type pos
        Jump,          // a pos
        Land,          // a pos value=impact speed
        Reload,        // a c=weapon
        DryFire,       // a
        WeaponSwitch,  // a c=weapon
        Dash,          // a pos value=direction(sign)
        AbilityStart,  // a c=special pos
        AbilityEnd,    // a c=special
        Respawn,       // a pos
        JumpPad,       // a pos
        Announcement,  // c=code a=fighter
        SupplyDrop,    // c=pickup type pos=landing point
        Bounce,        // pos
        ShieldBreak,   // a pos
        Grenade,       // a pos (throw)
        Count
    };
    Type type = Type::Fire;
    std::uint8_t a = kNoFighter;
    std::uint8_t b = kNoFighter;
    std::uint8_t c = 0;
    std::uint8_t d = kNoFighter;
    Vec2 pos;
    Vec2 pos2;
    float value = 0.f;
};

// Kill causes beyond weapon ids.
namespace Cause {
inline constexpr std::uint8_t HandGrenade = 10;
inline constexpr std::uint8_t Barrel = 11;
inline constexpr std::uint8_t GravityWell = 12;
inline constexpr std::uint8_t Hazard = 13;
inline constexpr std::uint8_t Suicide = 14;
}  // namespace Cause

namespace Announce {
inline constexpr std::uint8_t FirstBlood = 1;
inline constexpr std::uint8_t KillingSpree = 2;  // 3
inline constexpr std::uint8_t Rampage = 3;       // 5
inline constexpr std::uint8_t Unstoppable = 4;   // 7
inline constexpr std::uint8_t Godlike = 5;       // 10
inline constexpr std::uint8_t DoubleKill = 6;
inline constexpr std::uint8_t TripleKill = 7;
inline constexpr std::uint8_t MultiKill = 8;
inline constexpr std::uint8_t OneMinute = 9;
inline constexpr std::uint8_t Fight = 10;
inline constexpr std::uint8_t MatchOver = 11;
inline constexpr std::uint8_t Shutdown = 12;     // ended someone's streak
}  // namespace Announce

}  // namespace bzr::sim

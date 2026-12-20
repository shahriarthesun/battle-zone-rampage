#pragma once
// Shared simulation types and constants. No graphics or audio here: the
// simulation runs identically in solo games, on the LAN server and in tests.

#include "core/MathUtil.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace bzr::sim {

inline constexpr int kTickRate = 120;
inline constexpr float kDt = 1.f / static_cast<float>(kTickRate);
inline constexpr int kMaxFighters = 8;
inline constexpr int kMaxHumans = 4;
inline constexpr Vec2 kFighterHalf{14.f, 23.f};  // 28 x 46 hitbox
inline constexpr std::uint8_t kNoFighter = 0xFF;

enum class GameMode : std::uint8_t { FreeForAll, TeamDeathmatch, Duel, Training, Count };
enum class Team : std::uint8_t { None = 0, Red = 1, Blue = 2 };
enum class MatchPhase : std::uint8_t { Warmup, Playing, Ended };

enum class WeaponId : std::uint8_t { Rifle, Scatter, Rail, Rocket, Bouncer, Count };
inline constexpr int kWeaponCount = static_cast<int>(WeaponId::Count);

enum class Special : std::uint8_t { Aegis, Cloak, GravityWell, Scan, Adrenaline, Count };
inline constexpr int kSpecialCount = static_cast<int>(Special::Count);

enum class ProjectileType : std::uint8_t { Bullet, Pellet, Rocket, Grenade, HandGrenade, GravityOrb, Count };

enum class PickupType : std::uint8_t {
    Health,
    Armor,
    WeaponScatter,
    WeaponRail,
    WeaponRocket,
    WeaponBouncer,
    Overdrive,
    Haste,
    Regen,
    Count
};

enum class BotDifficulty : std::uint8_t { Easy, Normal, Hard, Insane, Count };

// Input button bits (held state; edges are derived inside the simulation).
namespace Button {
inline constexpr std::uint16_t Jump = 1 << 0;
inline constexpr std::uint16_t Fire = 1 << 1;
inline constexpr std::uint16_t Reload = 1 << 2;
inline constexpr std::uint16_t Dash = 1 << 3;
inline constexpr std::uint16_t Ability = 1 << 4;
inline constexpr std::uint16_t Grenade = 1 << 5;
inline constexpr std::uint16_t Down = 1 << 6;
inline constexpr std::uint16_t NextWeapon = 1 << 7;
inline constexpr std::uint16_t PrevWeapon = 1 << 8;
inline constexpr std::uint16_t All = 0x01FF;
}  // namespace Button

struct InputCmd {
    std::uint32_t seq = 0;
    std::uint16_t buttons = 0;
    std::int8_t moveX = 0;       // -100..100 (analog), keyboard gives +-100
    std::uint8_t weaponSlot = 0; // 0 = no change, 1..kWeaponCount selects
    float aim = 0.f;             // radians, world space

    [[nodiscard]] bool held(std::uint16_t b) const { return (buttons & b) != 0; }
};

inline const char* modeName(GameMode m) {
    switch (m) {
        case GameMode::FreeForAll: return "Free-for-All";
        case GameMode::TeamDeathmatch: return "Team Deathmatch";
        case GameMode::Duel: return "Duel (1v1)";
        case GameMode::Training: return "Training";
        default: return "?";
    }
}

inline const char* difficultyName(BotDifficulty d) {
    switch (d) {
        case BotDifficulty::Easy: return "Easy";
        case BotDifficulty::Normal: return "Normal";
        case BotDifficulty::Hard: return "Hard";
        case BotDifficulty::Insane: return "Insane";
        default: return "?";
    }
}

inline bool isTeamMode(GameMode m) { return m == GameMode::TeamDeathmatch; }

}  // namespace bzr::sim

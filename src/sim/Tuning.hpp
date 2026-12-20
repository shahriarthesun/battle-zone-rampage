#pragma once
// Data-driven gameplay values. Defaults live here; assets/config/gameplay.json
// may override any field by name. A hash of all values is exchanged in the
// network handshake so host and clients always simulate the same rules.

#include "sim/Common.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace bzr::sim {

struct MovementTuning {
    float runSpeed = 275.f;
    float groundAccel = 2600.f;
    float groundFriction = 3200.f;
    float airAccel = 1500.f;
    float airFriction = 500.f;
    float gravity = 1650.f;
    float maxFallSpeed = 980.f;
    float jumpSpeed = 610.f;
    float jumpCutFactor = 0.45f;   // upward velocity kept when jump is released early
    float coyoteTime = 0.10f;
    float jumpBufferTime = 0.12f;
    float jetDelay = 0.16f;        // time after a ground jump before the jetpack engages
    float jetAccel = 3150.f;       // upward acceleration (gravity still applies)
    float jetMaxRise = 430.f;
    float fuelMax = 100.f;
    float fuelDrain = 36.f;        // per second while thrusting
    float fuelRegenGround = 70.f;
    float fuelRegenAir = 12.f;
    float fuelRegenDelay = 0.35f;
    float jetMinFuel = 6.f;
    float fastFallAccel = 1900.f;
    float dashSpeed = 980.f;
    float dashTime = 0.16f;
    float dashCooldown = 2.4f;
    float jumpPadSpeed = 1180.f;
    float hasteMultiplier = 1.35f;
    float maxHorizontalSpeed = 1400.f;  // safety clamp after knockback
};

struct CombatTuning {
    float maxHealth = 100.f;
    float maxShield = 100.f;
    float respawnDelay = 3.f;
    float spawnProtection = 1.6f;
    float regenDelay = 6.f;
    float regenRate = 8.f;
    float regenCap = 60.f;
    float assistWindow = 8.f;
    float assistMinDamage = 20.f;
    float grenadesPerLife = 2.f;
    float grenadeRecharge = 14.f;
    float grenadeCooldown = 0.8f;
    float grenadeSpeed = 820.f;
    float grenadeDamage = 55.f;
    float grenadeRadius = 110.f;
    float grenadeFuse = 1.6f;
    float overdriveDuration = 12.f;
    float overdriveMultiplier = 1.8f;
    float hasteDuration = 10.f;
    float regenPowerDuration = 10.f;
    float regenPowerRate = 12.f;
    float healthPickupAmount = 50.f;
    float armorPickupAmount = 50.f;
    float selfDamageScale = 0.45f;
    float barrelHealth = 30.f;
    float barrelDamage = 70.f;
    float barrelRadius = 140.f;
    float barrelRespawn = 25.f;
    float supplyDropInterval = 55.f;
    float killScore = 100.f;
    float assistScore = 50.f;
};

struct WeaponDef {
    std::string name;
    std::string shortName;
    float fireInterval = 0.1f;
    int magSize = 30;
    int maxReserve = -1;     // -1 = infinite
    int pickupAmmo = 0;
    float reloadTime = 1.3f;
    float damage = 9.f;
    int pellets = 1;
    float spreadDeg = 1.f;
    float bloomPerShot = 0.f;
    float maxBloomDeg = 0.f;
    float bloomRecovery = 8.f;  // degrees per second
    float projectileSpeed = 1500.f;
    float projectileLife = 1.4f;
    float projectileGravity = 0.f;
    float selfRecoil = 0.f;      // impulse applied to the shooter, opposite to aim
    float knockback = 40.f;      // impulse applied to the target
    float explosionRadius = 0.f;
    float switchTime = 0.2f;
    float cameraKick = 2.f;
    float botRange = 450.f;      // preferred engagement distance for bots
    bool automatic = true;
    bool hitscan = false;
    bool pierce = false;
    ProjectileType projectile = ProjectileType::Bullet;
};

struct AbilityDef {
    std::string name;
    std::string description;
    float cooldown = 12.f;
    float duration = 3.f;
    float strength = 1.f;  // ability-specific (see World.cpp)
    float radius = 0.f;
};

struct Tuning {
    MovementTuning move;
    CombatTuning combat;
    std::array<WeaponDef, kWeaponCount> weapons;
    std::array<AbilityDef, kSpecialCount> abilities;

    Tuning();  // fills defaults

    // Loads overrides from a JSON file. Missing file is not an error.
    bool loadOverrides(const std::string& path, std::string* error = nullptr);
    [[nodiscard]] std::uint32_t hash() const;

    // Visits every numeric field with a stable name (used for JSON + hashing).
    void forEachField(const std::function<void(const std::string&, float&)>& visit);
};

// Global, read-mostly tuning. Set once at startup (and by tests).
const Tuning& tuning();
Tuning& mutableTuning();

inline const WeaponDef& weaponDef(WeaponId id) { return tuning().weapons[static_cast<std::size_t>(id)]; }
inline const AbilityDef& abilityDef(Special s) { return tuning().abilities[static_cast<std::size_t>(s)]; }

}  // namespace bzr::sim

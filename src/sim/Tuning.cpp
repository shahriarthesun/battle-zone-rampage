#include "sim/Tuning.hpp"

#include "core/Json.hpp"
#include "core/Log.hpp"

#include <cstring>
#include <fstream>

namespace bzr::sim {

namespace {
Tuning& storage() {
    static Tuning t;
    return t;
}

std::string lowerId(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out.push_back(c);
    }
    return out;
}
}  // namespace

const Tuning& tuning() { return storage(); }
Tuning& mutableTuning() { return storage(); }

Tuning::Tuning() {
    auto& rifle = weapons[static_cast<std::size_t>(WeaponId::Rifle)];
    rifle.name = "Pulse Rifle";
    rifle.shortName = "RIFLE";
    rifle.fireInterval = 0.095f;
    rifle.magSize = 30;
    rifle.maxReserve = -1;
    rifle.reloadTime = 1.3f;
    rifle.damage = 9.f;
    rifle.spreadDeg = 1.0f;
    rifle.bloomPerShot = 0.55f;
    rifle.maxBloomDeg = 5.f;
    rifle.bloomRecovery = 10.f;
    rifle.projectileSpeed = 1550.f;
    rifle.projectileLife = 1.3f;
    rifle.selfRecoil = 10.f;
    rifle.knockback = 45.f;
    rifle.cameraKick = 1.6f;
    rifle.botRange = 420.f;
    rifle.projectile = ProjectileType::Bullet;

    auto& scatter = weapons[static_cast<std::size_t>(WeaponId::Scatter)];
    scatter.name = "Scatter Cannon";
    scatter.shortName = "SCATTER";
    scatter.fireInterval = 0.85f;
    scatter.magSize = 6;
    scatter.maxReserve = 24;
    scatter.pickupAmmo = 12;
    scatter.reloadTime = 1.8f;
    scatter.damage = 9.f;
    scatter.pellets = 9;
    scatter.spreadDeg = 11.f;
    scatter.projectileSpeed = 1150.f;
    scatter.projectileLife = 0.34f;
    scatter.selfRecoil = 430.f;
    scatter.knockback = 70.f;
    scatter.cameraKick = 7.f;
    scatter.botRange = 190.f;
    scatter.automatic = false;
    scatter.projectile = ProjectileType::Pellet;

    auto& rail = weapons[static_cast<std::size_t>(WeaponId::Rail)];
    rail.name = "Rail Lance";
    rail.shortName = "RAIL";
    rail.fireInterval = 1.15f;
    rail.magSize = 4;
    rail.maxReserve = 12;
    rail.pickupAmmo = 8;
    rail.reloadTime = 2.0f;
    rail.damage = 75.f;
    rail.spreadDeg = 0.f;
    rail.projectileSpeed = 0.f;
    rail.projectileLife = 0.f;
    rail.selfRecoil = 240.f;
    rail.knockback = 380.f;
    rail.cameraKick = 9.f;
    rail.botRange = 780.f;
    rail.automatic = false;
    rail.hitscan = true;
    rail.pierce = true;
    rail.switchTime = 0.3f;

    auto& rocket = weapons[static_cast<std::size_t>(WeaponId::Rocket)];
    rocket.name = "Thumper Rockets";
    rocket.shortName = "ROCKET";
    rocket.fireInterval = 0.95f;
    rocket.magSize = 3;
    rocket.maxReserve = 9;
    rocket.pickupAmmo = 6;
    rocket.reloadTime = 1.9f;
    rocket.damage = 80.f;
    rocket.spreadDeg = 0.f;
    rocket.projectileSpeed = 720.f;
    rocket.projectileLife = 3.f;
    rocket.selfRecoil = 140.f;
    rocket.knockback = 1050.f;
    rocket.explosionRadius = 125.f;
    rocket.cameraKick = 6.f;
    rocket.botRange = 520.f;
    rocket.automatic = false;
    rocket.projectile = ProjectileType::Rocket;
    rocket.switchTime = 0.35f;

    auto& bouncer = weapons[static_cast<std::size_t>(WeaponId::Bouncer)];
    bouncer.name = "Bouncer Launcher";
    bouncer.shortName = "BOUNCER";
    bouncer.fireInterval = 0.62f;
    bouncer.magSize = 5;
    bouncer.maxReserve = 15;
    bouncer.pickupAmmo = 10;
    bouncer.reloadTime = 2.0f;
    bouncer.damage = 62.f;
    bouncer.spreadDeg = 1.5f;
    bouncer.projectileSpeed = 800.f;
    bouncer.projectileLife = 1.4f;  // fuse
    bouncer.projectileGravity = 1300.f;
    bouncer.selfRecoil = 60.f;
    bouncer.knockback = 800.f;
    bouncer.explosionRadius = 105.f;
    bouncer.cameraKick = 4.f;
    bouncer.botRange = 380.f;
    bouncer.automatic = false;
    bouncer.projectile = ProjectileType::Grenade;
    bouncer.switchTime = 0.3f;

    auto& aegis = abilities[static_cast<std::size_t>(Special::Aegis)];
    aegis.name = "Aegis Shield";
    aegis.description = "Project a barrier that blocks 70% of incoming damage and knockback.";
    aegis.cooldown = 15.f;
    aegis.duration = 3.5f;
    aegis.strength = 0.3f;  // damage multiplier while active

    auto& cloak = abilities[static_cast<std::size_t>(Special::Cloak)];
    cloak.name = "Phase Cloak";
    cloak.description = "Turn nearly invisible and silent. Firing reveals you briefly.";
    cloak.cooldown = 16.f;
    cloak.duration = 5.f;
    cloak.strength = 0.6f;  // seconds revealed after firing

    auto& well = abilities[static_cast<std::size_t>(Special::GravityWell)];
    well.name = "Gravity Well";
    well.description = "Throw a singularity that drags enemies in, then implodes.";
    well.cooldown = 14.f;
    well.duration = 2.2f;
    well.strength = 2600.f;  // pull acceleration
    well.radius = 200.f;

    auto& scan = abilities[static_cast<std::size_t>(Special::Scan)];
    scan.name = "Pulse Scan";
    scan.description = "Reveal enemies on your minimap and mark them to take +15% damage.";
    scan.cooldown = 12.f;
    scan.duration = 6.f;
    scan.strength = 1.15f;
    scan.radius = 1500.f;

    auto& adren = abilities[static_cast<std::size_t>(Special::Adrenaline)];
    adren.name = "Adrenaline";
    adren.description = "Heal 45 HP over time, move 30% faster and fire 20% faster.";
    adren.cooldown = 18.f;
    adren.duration = 4.f;
    adren.strength = 45.f;  // total heal
}

void Tuning::forEachField(const std::function<void(const std::string&, float&)>& visit) {
    auto& m = move;
    visit("move.runSpeed", m.runSpeed);
    visit("move.groundAccel", m.groundAccel);
    visit("move.groundFriction", m.groundFriction);
    visit("move.airAccel", m.airAccel);
    visit("move.airFriction", m.airFriction);
    visit("move.gravity", m.gravity);
    visit("move.maxFallSpeed", m.maxFallSpeed);
    visit("move.jumpSpeed", m.jumpSpeed);
    visit("move.jumpCutFactor", m.jumpCutFactor);
    visit("move.coyoteTime", m.coyoteTime);
    visit("move.jumpBufferTime", m.jumpBufferTime);
    visit("move.jetDelay", m.jetDelay);
    visit("move.jetAccel", m.jetAccel);
    visit("move.jetMaxRise", m.jetMaxRise);
    visit("move.fuelMax", m.fuelMax);
    visit("move.fuelDrain", m.fuelDrain);
    visit("move.fuelRegenGround", m.fuelRegenGround);
    visit("move.fuelRegenAir", m.fuelRegenAir);
    visit("move.fuelRegenDelay", m.fuelRegenDelay);
    visit("move.jetMinFuel", m.jetMinFuel);
    visit("move.fastFallAccel", m.fastFallAccel);
    visit("move.dashSpeed", m.dashSpeed);
    visit("move.dashTime", m.dashTime);
    visit("move.dashCooldown", m.dashCooldown);
    visit("move.jumpPadSpeed", m.jumpPadSpeed);
    visit("move.hasteMultiplier", m.hasteMultiplier);
    visit("move.maxHorizontalSpeed", m.maxHorizontalSpeed);

    auto& c = combat;
    visit("combat.maxHealth", c.maxHealth);
    visit("combat.maxShield", c.maxShield);
    visit("combat.respawnDelay", c.respawnDelay);
    visit("combat.spawnProtection", c.spawnProtection);
    visit("combat.regenDelay", c.regenDelay);
    visit("combat.regenRate", c.regenRate);
    visit("combat.regenCap", c.regenCap);
    visit("combat.assistWindow", c.assistWindow);
    visit("combat.assistMinDamage", c.assistMinDamage);
    visit("combat.grenadesPerLife", c.grenadesPerLife);
    visit("combat.grenadeRecharge", c.grenadeRecharge);
    visit("combat.grenadeCooldown", c.grenadeCooldown);
    visit("combat.grenadeSpeed", c.grenadeSpeed);
    visit("combat.grenadeDamage", c.grenadeDamage);
    visit("combat.grenadeRadius", c.grenadeRadius);
    visit("combat.grenadeFuse", c.grenadeFuse);
    visit("combat.overdriveDuration", c.overdriveDuration);
    visit("combat.overdriveMultiplier", c.overdriveMultiplier);
    visit("combat.hasteDuration", c.hasteDuration);
    visit("combat.regenPowerDuration", c.regenPowerDuration);
    visit("combat.regenPowerRate", c.regenPowerRate);
    visit("combat.healthPickupAmount", c.healthPickupAmount);
    visit("combat.armorPickupAmount", c.armorPickupAmount);
    visit("combat.selfDamageScale", c.selfDamageScale);
    visit("combat.barrelHealth", c.barrelHealth);
    visit("combat.barrelDamage", c.barrelDamage);
    visit("combat.barrelRadius", c.barrelRadius);
    visit("combat.barrelRespawn", c.barrelRespawn);
    visit("combat.supplyDropInterval", c.supplyDropInterval);
    visit("combat.killScore", c.killScore);
    visit("combat.assistScore", c.assistScore);

    for (std::size_t i = 0; i < weapons.size(); ++i) {
        auto& w = weapons[i];
        const std::string p = "weapon." + lowerId(w.shortName) + ".";
        float mag = static_cast<float>(w.magSize);
        float reserve = static_cast<float>(w.maxReserve);
        float pickup = static_cast<float>(w.pickupAmmo);
        float pellets = static_cast<float>(w.pellets);
        visit(p + "fireInterval", w.fireInterval);
        visit(p + "magSize", mag);
        visit(p + "maxReserve", reserve);
        visit(p + "pickupAmmo", pickup);
        visit(p + "reloadTime", w.reloadTime);
        visit(p + "damage", w.damage);
        visit(p + "pellets", pellets);
        visit(p + "spreadDeg", w.spreadDeg);
        visit(p + "bloomPerShot", w.bloomPerShot);
        visit(p + "maxBloomDeg", w.maxBloomDeg);
        visit(p + "bloomRecovery", w.bloomRecovery);
        visit(p + "projectileSpeed", w.projectileSpeed);
        visit(p + "projectileLife", w.projectileLife);
        visit(p + "projectileGravity", w.projectileGravity);
        visit(p + "selfRecoil", w.selfRecoil);
        visit(p + "knockback", w.knockback);
        visit(p + "explosionRadius", w.explosionRadius);
        visit(p + "switchTime", w.switchTime);
        visit(p + "cameraKick", w.cameraKick);
        visit(p + "botRange", w.botRange);
        w.magSize = std::max(1, static_cast<int>(mag));
        w.maxReserve = static_cast<int>(reserve);
        w.pickupAmmo = std::max(0, static_cast<int>(pickup));
        w.pellets = std::max(1, static_cast<int>(pellets));
    }
    for (auto& a : abilities) {
        const std::string p = "ability." + lowerId(a.name) + ".";
        visit(p + "cooldown", a.cooldown);
        visit(p + "duration", a.duration);
        visit(p + "strength", a.strength);
        visit(p + "radius", a.radius);
    }
}

bool Tuning::loadOverrides(const std::string& path, std::string* error) {
    std::ifstream probe(path);
    if (!probe) return true;  // optional file
    probe.close();
    auto parsed = json::parseFile(path);
    if (!parsed.ok) {
        if (error) *error = parsed.error;
        log::warn("Gameplay config ignored: ", parsed.error);
        return false;
    }
    int applied = 0;
    forEachField([&](const std::string& key, float& value) {
        // keys are "group.field" or "group.item.field"; JSON mirrors that nesting
        const json::Value* node = &parsed.value;
        std::size_t start = 0;
        while (node && start <= key.size()) {
            const auto dot = key.find('.', start);
            const std::string part = key.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
            const json::Value& next = (*node)[part];
            if (next.isNull()) { node = nullptr; break; }
            node = &next;
            if (dot == std::string::npos) break;
            start = dot + 1;
        }
        if (node && node->isNumber()) {
            value = node->asFloat(value);
            ++applied;
        }
    });
    log::info("Gameplay config: applied ", applied, " override(s) from ", path);
    return true;
}

std::uint32_t Tuning::hash() const {
    std::uint32_t h = 2166136261u;  // FNV-1a
    auto copy = *this;
    copy.forEachField([&](const std::string& key, float& value) {
        for (char c : key) { h ^= static_cast<std::uint8_t>(c); h *= 16777619u; }
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        for (int i = 0; i < 4; ++i) { h ^= (bits >> (i * 8)) & 0xFFu; h *= 16777619u; }
    });
    return h;
}

}  // namespace bzr::sim

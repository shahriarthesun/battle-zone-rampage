#include "sim/World.hpp"

#include "core/Log.hpp"
#include "sim/BotBrain.hpp"

#include <algorithm>
#include <cmath>

namespace bzr::sim {

namespace {
constexpr float kBarrelHalfW = 13.f;
constexpr float kBarrelHalfH = 16.f;
constexpr float kPickupRadius = 18.f;
constexpr float kMuzzleDistance = 24.f;
constexpr float kRailRange = 2400.f;

bool isExplosive(ProjectileType t) {
    return t == ProjectileType::Rocket || t == ProjectileType::Grenade || t == ProjectileType::HandGrenade;
}

std::uint8_t toByte(float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 255.f)); }
std::uint8_t fraction255(float remaining, float total) {
    if (total <= 0.f || remaining <= 0.f) return 0;
    return toByte(remaining / total * 255.f);
}
}  // namespace

World::World(const TileMap& map, const MatchConfig& config) : m_map(map), m_config(config), m_rng(config.seed) {
    m_nav.build(map);
    m_phase = MatchPhase::Warmup;
    m_phaseTimer = config.warmupTime;
    for (std::size_t i = 0; i < m_fighters.size(); ++i) m_fighters[i].id = static_cast<std::uint8_t>(i);

    for (const auto& spot : map.pickups()) {
        PickupInstance p;
        p.id = m_nextPickupId++;
        p.type = spot.type;
        p.pos = spot.pos;
        const bool power = spot.type == PickupType::Overdrive || spot.type == PickupType::Haste ||
                           spot.type == PickupType::Regen;
        p.active = !power;
        p.timer = power ? 30.f : 0.f;
        m_pickups.push_back(p);
    }
    for (const auto& pos : map.barrels()) {
        Barrel b;
        b.pos = pos;
        b.health = tuning().combat.barrelHealth;
        m_barrels.push_back(b);
    }
    computePlatforms(map.platforms(), 0.f, kDt, m_platformStates);
}

World::~World() = default;

std::uint8_t World::addFighter(const FighterSetup& setup) {
    for (auto& f : m_fighters) {
        if (f.active) continue;
        const std::uint8_t id = f.id;
        f = Fighter{};
        f.id = id;
        f.active = true;
        f.setup = setup;
        if (m_config.mode != GameMode::TeamDeathmatch) f.setup.team = Team::None;
        f.move.pos = m_map.worldSize() * 0.5f;
        f.respawnTimer = 0.f;
        spawnFighter(f);
        if (setup.isBot) m_brains[id] = std::make_unique<BotBrain>(id, setup.difficulty, m_rng.next(), setup.passiveBot);
        return id;
    }
    return kNoFighter;
}

void World::removeFighter(std::uint8_t id) {
    if (id >= kMaxFighters) return;
    // Remove projectiles' ownership so kill credit does not point at a recycled slot.
    for (auto& p : m_projectiles)
        if (p.owner == id) p.owner = kNoFighter;
    m_fighters[id].active = false;
    m_fighters[id].alive = false;
    m_brains[id].reset();
}

void World::setBotControl(std::uint8_t id, bool isBot, BotDifficulty difficulty) {
    if (id >= kMaxFighters || !m_fighters[id].active) return;
    Fighter& f = m_fighters[id];
    f.setup.isBot = isBot;
    f.setup.difficulty = difficulty;
    f.input = InputCmd{};
    if (isBot) m_brains[id] = std::make_unique<BotBrain>(id, difficulty, m_rng.next(), false);
    else m_brains[id].reset();
}

void World::renameFighter(std::uint8_t id, const std::string& name) {
    if (id < kMaxFighters) m_fighters[id].setup.name = name;
}

void World::setInput(std::uint8_t id, const InputCmd& cmd) {
    if (id >= kMaxFighters || !m_fighters[id].active) return;
    InputCmd clean = cmd;
    clean.buttons &= Button::All;
    clean.moveX = static_cast<std::int8_t>(std::clamp<int>(clean.moveX, -100, 100));
    if (!std::isfinite(clean.aim)) clean.aim = 0.f;
    if (clean.weaponSlot > kWeaponCount) clean.weaponSlot = 0;
    m_fighters[id].input = clean;
}

const Fighter* World::fighter(std::uint8_t id) const {
    if (id >= kMaxFighters || !m_fighters[id].active) return nullptr;
    return &m_fighters[id];
}

Fighter* World::mutableFighter(std::uint8_t id) {
    if (id >= kMaxFighters || !m_fighters[id].active) return nullptr;
    return &m_fighters[id];
}

bool World::isEnemy(std::uint8_t a, std::uint8_t b) const {
    if (a == b || a >= kMaxFighters || b >= kMaxFighters) return false;
    const Fighter& fa = m_fighters[a];
    const Fighter& fb = m_fighters[b];
    if (!fa.active || !fb.active) return false;
    if (isTeamMode(m_config.mode)) return fa.setup.team != fb.setup.team;
    return true;
}

int World::activeFighterCount() const {
    int n = 0;
    for (const auto& f : m_fighters) n += f.active ? 1 : 0;
    return n;
}

float World::timeLeft() const {
    if (m_config.timeLimit <= 0.f) return 0.f;
    return std::max(0.f, m_config.timeLimit - m_playTime);
}

float World::damageMultiplier(const Fighter& shooter) const {
    return shooter.overdriveTimer > 0.f ? tuning().combat.overdriveMultiplier : 1.f;
}

void World::announce(std::uint8_t code, std::uint8_t fighter) {
    GameEvent e;
    e.type = GameEvent::Type::Announcement;
    e.c = code;
    e.a = fighter;
    emit(e);
}

// ---------------------------------------------------------------- main step

void World::step() {
    const float dt = kDt;
    computePlatforms(m_map.platforms(), time() + dt, dt, m_platformStates);

    if (m_phase == MatchPhase::Warmup) {
        m_phaseTimer -= dt;
        if (m_phaseTimer <= 0.f) {
            m_phase = MatchPhase::Playing;
            m_phaseTimer = 0.f;
            announce(Announce::Fight);
        }
    } else if (m_phase == MatchPhase::Ended) {
        m_phaseTimer += dt;
        ++m_tick;
        return;  // world frozen on the results screen
    }

    for (std::size_t i = 0; i < m_fighters.size(); ++i) {
        if (m_fighters[i].active && m_brains[i]) m_fighters[i].input = m_brains[i]->think(*this, dt);
    }
    for (auto& f : m_fighters) updateFighter(f);
    updateProjectiles();
    updateGravityWells();
    updatePickups();
    updateBarrels();
    if (m_phase == MatchPhase::Playing) updateMatchRules();
    ++m_tick;
}

void World::updateFighter(Fighter& f) {
    if (!f.active) return;
    const float dt = kDt;
    const CombatTuning& ct = tuning().combat;

    if (!f.alive) {
        f.respawnTimer -= dt;
        f.prevButtons = f.input.buttons;
        if (f.respawnTimer <= 0.f) spawnFighter(f);
        return;
    }

    const std::uint16_t pressed = static_cast<std::uint16_t>(f.input.buttons & ~f.prevButtons);

    // Timers
    const bool specialWasActive = f.specialTimer > 0.f;
    f.specialCooldown = std::max(0.f, f.specialCooldown - dt);
    f.specialTimer = std::max(0.f, f.specialTimer - dt);
    f.revealTimer = std::max(0.f, f.revealTimer - dt);
    f.scannedTimer = std::max(0.f, f.scannedTimer - dt);
    f.overdriveTimer = std::max(0.f, f.overdriveTimer - dt);
    f.hasteTimer = std::max(0.f, f.hasteTimer - dt);
    f.regenPowerTimer = std::max(0.f, f.regenPowerTimer - dt);
    f.spawnProtection = std::max(0.f, f.spawnProtection - dt);
    f.grenadeCooldown = std::max(0.f, f.grenadeCooldown - dt);
    if (specialWasActive && f.specialTimer <= 0.f) {
        GameEvent e;
        e.type = GameEvent::Type::AbilityEnd;
        e.a = f.id;
        e.c = static_cast<std::uint8_t>(f.setup.special);
        emit(e);
    }
    if (f.grenades < static_cast<int>(ct.grenadesPerLife)) {
        f.grenadeRecharge += dt;
        if (f.grenadeRecharge >= ct.grenadeRecharge) {
            f.grenadeRecharge = 0.f;
            ++f.grenades;
        }
    }

    // Movement
    float speedMul = 1.f;
    if (f.hasteTimer > 0.f) speedMul *= tuning().move.hasteMultiplier;
    const bool adrenaline = f.specialTimer > 0.f && f.setup.special == Special::Adrenaline;
    if (adrenaline) speedMul *= 1.3f;
    speedMul = std::min(speedMul, 1.7f);

    MovementEnv env;
    env.map = &m_map;
    env.platforms = &m_platformStates;
    env.jumpPads = &m_map.jumpPads();
    env.speedMultiplier = speedMul;
    const MoveOutput mo = stepMovement(f.move, f.input, env, dt);
    if (mo.events & MoveEvent::Jumped) emit({GameEvent::Type::Jump, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, 0.f});
    if (mo.events & MoveEvent::Landed)
        emit({GameEvent::Type::Land, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, mo.landSpeed});
    if (mo.events & MoveEvent::Dashed)
        emit({GameEvent::Type::Dash, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, f.move.dashDir});
    if (mo.events & MoveEvent::JumpPad)
        emit({GameEvent::Type::JumpPad, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, 0.f});
    if (boxOverlapsSolid(m_map, f.move.pos, kFighterHalf)) {
        // Should never happen; recover rather than leave a fighter stuck in a wall.
        if (!findFreeSpot(m_map, f.move.pos, kFighterHalf, 200.f)) f.move.pos = chooseSpawn(f);
        f.move.vel = {0.f, 0.f};
    }

    updateHazards(f);
    if (!f.alive) return;

    if (m_phase == MatchPhase::Playing) {
        updateWeapons(f, pressed);
        if ((pressed & Button::Grenade) && f.grenades > 0 && f.grenadeCooldown <= 0.f) throwGrenade(f);
        if ((pressed & Button::Ability) && f.specialCooldown <= 0.f && f.specialTimer <= 0.f) useSpecial(f);
    }

    // Healing
    const float now = time();
    if (f.health < ct.regenCap && now - f.lastDamageTime > ct.regenDelay)
        f.health = std::min(ct.regenCap, f.health + ct.regenRate * dt);
    if (f.regenPowerTimer > 0.f) {
        if (f.health < ct.maxHealth) f.health = std::min(ct.maxHealth, f.health + ct.regenPowerRate * dt);
        else if (f.shield < 50.f) f.shield = std::min(50.f, f.shield + ct.regenPowerRate * 0.5f * dt);
    }
    if (adrenaline) {
        const auto& def = abilityDef(Special::Adrenaline);
        f.health = std::min(ct.maxHealth, f.health + def.strength / std::max(0.1f, def.duration) * dt);
    }
    f.prevButtons = f.input.buttons;
}

// ---------------------------------------------------------------- weapons

void World::updateWeapons(Fighter& f, std::uint16_t pressed) {
    const float dt = kDt;
    const InputCmd& in = f.input;
    f.fireCooldown = std::max(-dt, f.fireCooldown - dt);
    f.bloomDeg = std::max(0.f, f.bloomDeg - weaponDef(f.current).bloomRecovery * dt);

    // Selection
    int desired = -1;
    if (in.weaponSlot >= 1 && in.weaponSlot <= kWeaponCount) {
        const int slot = in.weaponSlot - 1;
        if (f.weapons[static_cast<std::size_t>(slot)].owned && slot != static_cast<int>(f.current)) desired = slot;
    }
    if (pressed & (Button::NextWeapon | Button::PrevWeapon)) {
        const int step = (pressed & Button::NextWeapon) ? 1 : -1;
        int idx = static_cast<int>(f.current);
        for (int i = 0; i < kWeaponCount; ++i) {
            idx = (idx + step + kWeaponCount) % kWeaponCount;
            if (f.weapons[static_cast<std::size_t>(idx)].owned) break;
        }
        if (idx != static_cast<int>(f.current)) desired = idx;
    }
    if (desired >= 0) {
        f.current = static_cast<WeaponId>(desired);
        f.switchTimer = weaponDef(f.current).switchTime;
        f.reloadTimer = 0.f;
        emit({GameEvent::Type::WeaponSwitch, f.id, kNoFighter, static_cast<std::uint8_t>(desired), kNoFighter,
              f.move.pos, {}, 0.f});
    }
    if (f.switchTimer > 0.f) {
        f.switchTimer -= dt;
        return;
    }

    const WeaponDef& def = weaponDef(f.current);
    WeaponSlot& slot = f.weapons[static_cast<std::size_t>(f.current)];
    const bool infinite = def.maxReserve < 0 || (m_config.infiniteAmmoForHumans && !f.setup.isBot);
    auto startReload = [&]() {
        f.reloadTimer = def.reloadTime;
        emit({GameEvent::Type::Reload, f.id, kNoFighter, static_cast<std::uint8_t>(f.current), kNoFighter,
              f.move.pos, {}, 0.f});
    };

    if (f.reloadTimer > 0.f) {
        f.reloadTimer -= dt;
        if (f.reloadTimer <= 0.f) {
            f.reloadTimer = 0.f;
            const int need = def.magSize - slot.mag;
            const int take = infinite ? need : std::min(need, slot.reserve);
            slot.mag += take;
            if (!infinite) slot.reserve -= take;
        }
        return;
    }

    if ((pressed & Button::Reload) && slot.mag < def.magSize && (infinite || slot.reserve > 0)) {
        startReload();
        return;
    }

    const bool wantsFire = def.automatic ? in.held(Button::Fire) : ((pressed & Button::Fire) != 0);
    if (wantsFire && f.fireCooldown <= 0.f) {
        if (slot.mag <= 0) {
            if (infinite || slot.reserve > 0) {
                startReload();
            } else {
                emit({GameEvent::Type::DryFire, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, 0.f});
                f.fireCooldown = 0.35f;
                // Out of ammo entirely: drop back to the rifle.
                slot.owned = f.current == WeaponId::Rifle;
                f.current = WeaponId::Rifle;
                f.switchTimer = weaponDef(WeaponId::Rifle).switchTime;
            }
        } else {
            fireWeapon(f);
        }
    } else if (slot.mag <= 0 && (infinite || slot.reserve > 0) && !in.held(Button::Fire)) {
        startReload();
    }
}

void World::fireWeapon(Fighter& f) {
    const WeaponDef& def = weaponDef(f.current);
    WeaponSlot& slot = f.weapons[static_cast<std::size_t>(f.current)];
    const bool infiniteMag = m_config.infiniteAmmoForHumans && !f.setup.isBot;
    if (!infiniteMag) --slot.mag;

    const bool adrenaline = f.specialTimer > 0.f && f.setup.special == Special::Adrenaline;
    const float interval = def.fireInterval / (adrenaline ? 1.2f : 1.f);
    f.fireCooldown = interval + std::min(0.f, f.fireCooldown);
    f.spawnProtection = 0.f;
    if (f.setup.special == Special::Cloak && f.specialTimer > 0.f) f.revealTimer = abilityDef(Special::Cloak).strength;

    const float dmg = def.damage * damageMultiplier(f);
    const Vec2 dir = fromAngle(f.input.aim);
    Vec2 muzzle = f.eye() + dir * kMuzzleDistance;
    if (!lineOfSight(m_map, f.eye(), muzzle)) muzzle = f.eye();

    Vec2 beamEnd = muzzle;
    if (def.hitscan) {
        f.shotsFired += 1;
        beamEnd = fireHitscan(f, def, f.input.aim, dmg);
    } else {
        f.shotsFired += def.pellets;
        const float spread = (def.spreadDeg + f.bloomDeg) * kPi / 180.f;
        for (int i = 0; i < def.pellets; ++i) {
            float angle = f.input.aim;
            if (def.pellets > 1) {
                const float slotT = (static_cast<float>(i) + m_rng.uniform()) / static_cast<float>(def.pellets);
                angle += spread * (slotT - 0.5f);
            } else {
                angle += spread * (m_rng.uniform() - 0.5f);
            }
            Projectile p;
            p.id = m_nextProjectileId++;
            if (m_nextProjectileId == 0) m_nextProjectileId = 1;
            p.type = def.projectile;
            p.owner = f.id;
            p.team = f.setup.team;
            p.weapon = f.current;
            p.pos = muzzle;
            const float speedJitter = def.pellets > 1 ? m_rng.range(0.85f, 1.1f) : 1.f;
            p.vel = fromAngle(angle) * def.projectileSpeed * speedJitter;
            if (def.projectileGravity > 0.f) p.vel += f.move.vel * 0.35f;
            p.life = def.projectileLife;
            p.damage = dmg;
            p.gravity = def.projectileGravity;
            p.radius = def.explosionRadius;
            p.knockback = def.knockback;
            m_projectiles.push_back(p);
        }
    }

    GameEvent e;
    e.type = GameEvent::Type::Fire;
    e.a = f.id;
    e.c = static_cast<std::uint8_t>(f.current);
    e.pos = muzzle;
    e.value = f.input.aim;
    e.pos2 = beamEnd;
    emit(e);

    // Recoil: shotguns and rails shove the shooter (shotgun-jumping is intended).
    f.move.vel -= dir * def.selfRecoil;
    if (def.selfRecoil > 150.f && dir.y > 0.3f) {
        f.move.onGround = false;
        f.move.riding = -1;
    }
    f.bloomDeg = std::min(def.maxBloomDeg, f.bloomDeg + def.bloomPerShot);
}

Vec2 World::fireHitscan(Fighter& f, const WeaponDef& def, float angle, float damage) {
    const Vec2 from = f.eye();
    const Vec2 dir = fromAngle(angle);
    const RayHit wall = raycastTiles(m_map, from, from + dir * kRailRange);
    const Vec2 end = wall.hit ? wall.point : from + dir * kRailRange;

    struct Target { float t; std::uint8_t id; };
    std::vector<Target> targets;
    for (const auto& o : m_fighters) {
        if (!o.active || !o.alive || o.id == f.id || !isEnemy(f.id, o.id)) continue;
        float t = 0.f;
        if (segmentVsAabb(from, end, o.bounds(), t)) targets.push_back({t, o.id});
    }
    std::sort(targets.begin(), targets.end(), [](const Target& a, const Target& b) { return a.t < b.t; });
    bool hitAny = false;
    for (const auto& t : targets) {
        Fighter& victim = m_fighters[t.id];
        applyDamage(victim, f.id, damage, static_cast<std::uint8_t>(f.current), lerp(from, end, t.t), dir, def.knockback);
        hitAny = true;
        if (!def.pierce) break;
    }
    if (hitAny) ++f.shotsHit;
    for (auto& b : m_barrels) {
        if (!b.alive) continue;
        float t = 0.f;
        const Aabb box{b.pos - Vec2{kBarrelHalfW, kBarrelHalfH}, b.pos + Vec2{kBarrelHalfW, kBarrelHalfH}};
        if (segmentVsAabb(from, end, box, t)) damageBarrel(b, damage, f.id);
    }
    if (wall.hit)  // impact sparks where the beam meets the wall
        emit({GameEvent::Type::Hit, f.id, kNoFighter, 0, kNoFighter, end, wall.normal, 0.f});
    return end;
}

void World::throwGrenade(Fighter& f) {
    const CombatTuning& ct = tuning().combat;
    --f.grenades;
    f.grenadeCooldown = ct.grenadeCooldown;
    f.spawnProtection = 0.f;
    const Vec2 dir = fromAngle(f.input.aim);
    Projectile p;
    p.id = m_nextProjectileId++;
    if (m_nextProjectileId == 0) m_nextProjectileId = 1;
    p.type = ProjectileType::HandGrenade;
    p.owner = f.id;
    p.team = f.setup.team;
    p.weapon = WeaponId::Bouncer;
    p.pos = lineOfSight(m_map, f.eye(), f.eye() + dir * 18.f) ? f.eye() + dir * 18.f : f.eye();
    p.vel = dir * ct.grenadeSpeed + f.move.vel * 0.4f + Vec2{0.f, -120.f};
    p.life = ct.grenadeFuse;
    p.damage = ct.grenadeDamage * damageMultiplier(f);
    p.gravity = 1400.f;
    p.radius = ct.grenadeRadius;
    p.knockback = 850.f;
    m_projectiles.push_back(p);
    emit({GameEvent::Type::Grenade, f.id, kNoFighter, 0, kNoFighter, p.pos, {}, 0.f});
}

void World::useSpecial(Fighter& f) {
    const AbilityDef& def = abilityDef(f.setup.special);
    f.specialCooldown = def.cooldown;
    GameEvent e;
    e.type = GameEvent::Type::AbilityStart;
    e.a = f.id;
    e.c = static_cast<std::uint8_t>(f.setup.special);
    e.pos = f.move.pos;
    switch (f.setup.special) {
        case Special::Aegis:
        case Special::Cloak:
        case Special::Adrenaline:
            f.specialTimer = def.duration;
            f.revealTimer = 0.f;
            break;
        case Special::GravityWell: {
            Projectile p;
            p.id = m_nextProjectileId++;
            if (m_nextProjectileId == 0) m_nextProjectileId = 1;
            p.type = ProjectileType::GravityOrb;
            p.owner = f.id;
            p.team = f.setup.team;
            p.pos = f.eye();
            p.vel = fromAngle(f.input.aim) * 720.f;
            p.life = 0.45f;  // flight time before it deploys
            p.damage = 35.f * damageMultiplier(f);
            p.gravity = 300.f;
            p.radius = def.radius;
            p.knockback = 300.f;
            m_projectiles.push_back(p);
            break;
        }
        case Special::Scan: {
            int marked = 0;
            for (auto& o : m_fighters) {
                if (!o.active || !o.alive || !isEnemy(f.id, o.id)) continue;
                if (lengthSq(o.move.pos - f.move.pos) <= def.radius * def.radius) {
                    o.scannedTimer = def.duration;
                    ++marked;
                }
            }
            e.value = static_cast<float>(marked);
            break;
        }
        default: break;
    }
    f.spawnProtection = 0.f;
    emit(e);
}

// ---------------------------------------------------------------- damage

void World::applyDamage(Fighter& victim, std::uint8_t attacker, float amount, std::uint8_t cause, Vec2 hitPos,
                        Vec2 knockDir, float knockback) {
    if (!victim.active || !victim.alive || m_phase != MatchPhase::Playing) return;
    const CombatTuning& ct = tuning().combat;
    const bool self = attacker == victim.id;
    if (!self && attacker != kNoFighter && !isEnemy(attacker, victim.id)) return;  // no friendly fire

    float knockScale = 1.f;
    if (victim.specialTimer > 0.f && victim.setup.special == Special::Aegis) {
        amount *= abilityDef(Special::Aegis).strength;
        knockScale = 0.3f;
    }
    if (victim.move.dashTimer > 0.f) amount *= 0.5f;
    if (victim.scannedTimer > 0.f && !self) amount *= abilityDef(Special::Scan).strength;
    if (self) amount *= ct.selfDamageScale;

    victim.move.vel += knockDir * knockback * knockScale;
    if (knockDir.y < -0.2f && knockback * knockScale > 200.f) {
        victim.move.onGround = false;
        victim.move.riding = -1;
    }
    if (victim.spawnProtection > 0.f) return;
    if (amount <= 0.f) return;

    std::uint8_t flags = 0;
    if (victim.shield > 0.f) {
        const float absorbed = std::min(victim.shield, amount);
        victim.shield -= absorbed;
        amount -= absorbed;
        flags |= 1;
        if (victim.shield <= 0.f)
            emit({GameEvent::Type::ShieldBreak, victim.id, kNoFighter, 0, kNoFighter, victim.move.pos, {}, 0.f});
    }
    const float dealt = std::min(victim.health, amount) + ((flags & 1) ? 0.01f : 0.f);
    victim.health -= amount;
    victim.lastDamageTime = time();

    if (attacker != kNoFighter && !self && attacker < kMaxFighters) {
        Fighter& a = m_fighters[attacker];
        a.damageDealt += dealt;
        // assist bookkeeping
        auto* slot = &victim.damageLog[0];
        for (auto& rec : victim.damageLog) {
            if (rec.attacker == attacker) { slot = &rec; break; }
            if (rec.time < slot->time) slot = &rec;
        }
        if (slot->attacker != attacker || time() - slot->time > ct.assistWindow) {
            slot->attacker = attacker;
            slot->amount = 0.f;
        }
        slot->amount += dealt;
        slot->time = time();
    }

    const bool lethal = victim.health <= 0.f;
    if (lethal) flags |= 2;
    emit({GameEvent::Type::Hit, attacker, victim.id, flags, kNoFighter, hitPos, {}, std::max(dealt, 0.f)});
    if (lethal) killFighter(victim, attacker, cause);
}

void World::killFighter(Fighter& victim, std::uint8_t killer, std::uint8_t cause) {
    const CombatTuning& ct = tuning().combat;
    victim.alive = false;
    victim.health = 0.f;
    victim.respawnTimer = ct.respawnDelay;
    ++victim.deaths;
    const int victimStreak = victim.streak;
    victim.streak = 0;
    victim.specialTimer = 0.f;
    victim.overdriveTimer = victim.hasteTimer = victim.regenPowerTimer = 0.f;
    victim.move.vel = {0.f, 0.f};
    dropWeapon(victim);

    const bool validKiller = killer < kMaxFighters && killer != victim.id && m_fighters[killer].active &&
                             isEnemy(killer, victim.id);
    std::uint8_t assister = kNoFighter;
    int killerStreak = 0;
    if (validKiller) {
        Fighter& k = m_fighters[killer];
        ++k.kills;
        k.score += static_cast<int>(ct.killScore);
        ++k.streak;
        k.bestStreak = std::max(k.bestStreak, k.streak);
        killerStreak = k.streak;
        k.multiKill = (time() - k.lastKillTime <= 3.5f) ? k.multiKill + 1 : 1;
        k.lastKillTime = time();
        if (isTeamMode(m_config.mode)) ++m_teamScore[static_cast<int>(k.setup.team)];

        if (!m_firstBlood) {
            m_firstBlood = true;
            announce(Announce::FirstBlood, killer);
        }
        if (k.multiKill == 2) announce(Announce::DoubleKill, killer);
        else if (k.multiKill == 3) announce(Announce::TripleKill, killer);
        else if (k.multiKill >= 4) announce(Announce::MultiKill, killer);
        if (k.streak == 3) announce(Announce::KillingSpree, killer);
        else if (k.streak == 5) announce(Announce::Rampage, killer);
        else if (k.streak == 7) announce(Announce::Unstoppable, killer);
        else if (k.streak == 10) announce(Announce::Godlike, killer);
        if (victimStreak >= 3) announce(Announce::Shutdown, killer);

        float best = 0.f;
        for (const auto& rec : victim.damageLog) {
            if (rec.attacker == kNoFighter || rec.attacker == killer || rec.attacker >= kMaxFighters) continue;
            if (!m_fighters[rec.attacker].active || !isEnemy(rec.attacker, victim.id)) continue;
            if (time() - rec.time > ct.assistWindow || rec.amount < ct.assistMinDamage) continue;
            if (rec.amount > best) {
                best = rec.amount;
                assister = rec.attacker;
            }
        }
        if (assister != kNoFighter) {
            ++m_fighters[assister].assists;
            m_fighters[assister].score += static_cast<int>(ct.assistScore);
        }
    } else {
        // Suicide or environment with no credited enemy: frag penalty.
        --victim.kills;
        victim.score -= 50;
        if (cause < Cause::HandGrenade || cause == Cause::HandGrenade) cause = Cause::Suicide;
        killer = kNoFighter;
    }
    victim.damageLog = {};

    GameEvent e;
    e.type = GameEvent::Type::Kill;
    e.a = killer;
    e.b = victim.id;
    e.c = cause;
    e.d = assister;
    e.pos = victim.move.pos;
    e.value = static_cast<float>(killerStreak);
    emit(e);
}

void World::explode(Vec2 pos, float radius, float damage, float knockback, std::uint8_t owner, std::uint8_t cause,
                    std::uint8_t kind) {
    GameEvent e;
    e.type = GameEvent::Type::Explosion;
    e.a = owner;
    e.c = kind;
    e.pos = pos;
    e.value = radius;
    emit(e);

    for (auto& f : m_fighters) {
        if (!f.active || !f.alive) continue;
        const Aabb box = f.bounds();
        const Vec2 closest{std::clamp(pos.x, box.min.x, box.max.x), std::clamp(pos.y, box.min.y, box.max.y)};
        const float d = length(closest - pos);
        if (d > radius) continue;
        if (!lineOfSight(m_map, pos, f.move.pos) && !lineOfSight(m_map, pos, f.eye()) &&
            !lineOfSight(m_map, pos, f.move.pos + Vec2{0.f, kFighterHalf.y - 2.f}))
            continue;
        const float t = d / radius;
        Vec2 dir = normalizeOr(f.move.pos - pos, {0.f, -1.f});
        dir.y -= 0.35f;  // bias upward so explosions launch
        dir = normalizeOr(dir, {0.f, -1.f});
        const float dmg = damage * (1.f - 0.65f * t);
        const float impulse = knockback * (1.f - 0.5f * t);
        if (owner != kNoFighter && owner != f.id && !isEnemy(owner, f.id)) continue;  // teammates unaffected
        applyDamage(f, owner, dmg, cause, f.move.pos, dir, impulse);
    }
    for (auto& b : m_barrels) {
        if (!b.alive) continue;
        const float d = length(b.pos - pos);
        if (d <= radius + kBarrelHalfW) damageBarrel(b, damage * (1.f - 0.5f * std::min(1.f, d / radius)), owner);
    }
}

void World::damageBarrel(Barrel& b, float amount, std::uint8_t attacker) {
    if (!b.alive) return;
    b.health -= amount;
    if (attacker != kNoFighter) b.lastAttacker = attacker;
    if (b.health <= 0.f) {
        b.alive = false;  // before exploding so chain reactions terminate
        b.respawnTimer = tuning().combat.barrelRespawn;
        const auto& ct = tuning().combat;
        explode(b.pos, ct.barrelRadius, ct.barrelDamage, 950.f, b.lastAttacker, Cause::Barrel, 2);
    }
}

// ---------------------------------------------------------------- projectiles

void World::updateProjectiles() {
    const float dt = kDt;
    for (std::size_t i = 0; i < m_projectiles.size(); ++i) {
        Projectile& p = m_projectiles[i];
        if (!p.alive) continue;
        if (p.type == ProjectileType::GravityOrb && p.deployed) continue;  // handled by updateGravityWells
        p.age += dt;
        if (p.age >= p.life) {
            if (isExplosive(p.type)) {
                const std::uint8_t cause = p.type == ProjectileType::HandGrenade ? Cause::HandGrenade
                                                                                  : static_cast<std::uint8_t>(p.weapon);
                const Projectile copy = p;
                p.alive = false;
                explode(copy.pos, copy.radius, copy.damage, copy.knockback, copy.owner, cause,
                        copy.type == ProjectileType::Rocket ? 0 : 1);
            } else if (p.type == ProjectileType::GravityOrb) {
                p.deployed = true;
                p.vel = {0.f, 0.f};
                p.age = 0.f;
                p.life = abilityDef(Special::GravityWell).duration;
            } else {
                p.alive = false;
            }
            continue;
        }

        p.vel.y += p.gravity * dt;
        const Vec2 from = p.pos;
        const Vec2 to = p.pos + p.vel * dt;
        const RayHit wall = raycastTiles(m_map, from, to);
        float bestT = wall.hit ? wall.t : 2.f;

        const float pad = p.type == ProjectileType::Rocket ? 6.f : (p.type == ProjectileType::Pellet ? 2.f : 3.f);
        std::uint8_t hitFighter = kNoFighter;
        const bool hitsFighters = p.type != ProjectileType::HandGrenade;
        if (hitsFighters) {
            for (const auto& f : m_fighters) {
                if (!f.active || !f.alive || f.id == p.owner) continue;
                if (p.owner != kNoFighter && !isEnemy(p.owner, f.id)) continue;
                Aabb box = f.bounds();
                box.min -= Vec2{pad, pad};
                box.max += Vec2{pad, pad};
                float t = 0.f;
                if (segmentVsAabb(from, to, box, t) && t < bestT) {
                    bestT = t;
                    hitFighter = f.id;
                }
            }
        }
        int hitBarrel = -1;
        for (std::size_t b = 0; b < m_barrels.size(); ++b) {
            const Barrel& br = m_barrels[b];
            if (!br.alive) continue;
            const Aabb box{br.pos - Vec2{kBarrelHalfW, kBarrelHalfH}, br.pos + Vec2{kBarrelHalfW, kBarrelHalfH}};
            float t = 0.f;
            if (segmentVsAabb(from, to, box, t) && t < bestT) {
                bestT = t;
                hitBarrel = static_cast<int>(b);
                hitFighter = kNoFighter;
            }
        }

        if (bestT > 1.f) {
            p.pos = to;
            continue;
        }
        const Vec2 hitPos = lerp(from, to, std::max(0.f, bestT - 0.01f));
        const std::uint8_t cause =
            p.type == ProjectileType::HandGrenade ? Cause::HandGrenade : static_cast<std::uint8_t>(p.weapon);

        if (hitFighter != kNoFighter) {
            Fighter& victim = m_fighters[hitFighter];
            if (p.type == ProjectileType::Bullet || p.type == ProjectileType::Pellet) {
                if (p.owner < kMaxFighters) ++m_fighters[p.owner].shotsHit;
                applyDamage(victim, p.owner, p.damage, cause, hitPos, normalizeOr(p.vel), p.knockback);
                p.alive = false;
            } else if (p.type == ProjectileType::GravityOrb) {
                p.pos = hitPos;
                p.deployed = true;
                p.vel = {0.f, 0.f};
                p.age = 0.f;
                p.life = abilityDef(Special::GravityWell).duration;
            } else {  // rocket / launcher grenade: detonate on contact
                if (p.owner < kMaxFighters) ++m_fighters[p.owner].shotsHit;
                const Projectile copy = p;
                p.alive = false;
                explode(hitPos, copy.radius, copy.damage, copy.knockback, copy.owner, cause,
                        copy.type == ProjectileType::Rocket ? 0 : 1);
            }
            continue;
        }
        if (hitBarrel >= 0) {
            if (isExplosive(p.type)) {
                const Projectile copy = p;
                p.alive = false;
                explode(hitPos, copy.radius, copy.damage, copy.knockback, copy.owner, cause,
                        copy.type == ProjectileType::Rocket ? 0 : 1);
            } else if (p.type == ProjectileType::GravityOrb) {
                p.pos = hitPos;
                p.deployed = true;
                p.vel = {0.f, 0.f};
                p.age = 0.f;
                p.life = abilityDef(Special::GravityWell).duration;
            } else {
                damageBarrel(m_barrels[static_cast<std::size_t>(hitBarrel)], p.damage, p.owner);
                p.alive = false;
            }
            continue;
        }

        // Wall
        switch (p.type) {
            case ProjectileType::Bullet:
            case ProjectileType::Pellet:
                emit({GameEvent::Type::Hit, p.owner, kNoFighter, 0, kNoFighter, hitPos, wall.normal, 0.f});
                p.alive = false;
                break;
            case ProjectileType::Rocket: {
                const Projectile copy = p;
                p.alive = false;
                explode(hitPos + wall.normal * 4.f, copy.radius, copy.damage, copy.knockback, copy.owner, cause, 0);
                break;
            }
            case ProjectileType::GravityOrb:
                p.pos = hitPos + wall.normal * 6.f;
                p.deployed = true;
                p.vel = {0.f, 0.f};
                p.age = 0.f;
                p.life = abilityDef(Special::GravityWell).duration;
                break;
            case ProjectileType::Grenade:
            case ProjectileType::HandGrenade: {
                // Bounce: reflect the normal component with energy loss, damp the tangent.
                const Vec2 n = wall.normal;
                const float vn = dot(p.vel, n);
                Vec2 vt = p.vel - n * vn;
                p.vel = vt * 0.75f - n * vn * 0.5f;
                p.pos = hitPos + n * 1.5f;
                if (std::fabs(vn) > 160.f)
                    emit({GameEvent::Type::Bounce, p.owner, kNoFighter, 0, kNoFighter, p.pos, {}, std::fabs(vn)});
                if (lengthSq(p.vel) < 40.f * 40.f && n.y < -0.5f) p.vel = {0.f, 0.f};
                break;
            }
            default: p.alive = false; break;
        }
    }
    m_projectiles.erase(std::remove_if(m_projectiles.begin(), m_projectiles.end(),
                                       [](const Projectile& p) { return !p.alive; }),
                        m_projectiles.end());
    // Safety valve against runaway counts (e.g. 8 bots spamming scatter for hours).
    if (m_projectiles.size() > 1500) m_projectiles.erase(m_projectiles.begin(), m_projectiles.begin() + 300);
}

void World::updateGravityWells() {
    const float dt = kDt;
    const AbilityDef& def = abilityDef(Special::GravityWell);
    for (auto& p : m_projectiles) {
        if (!p.alive || p.type != ProjectileType::GravityOrb || !p.deployed) continue;
        p.age += dt;
        for (auto& f : m_fighters) {
            if (!f.active || !f.alive || f.id == p.owner) continue;
            if (p.owner != kNoFighter && !isEnemy(p.owner, f.id)) continue;
            const Vec2 delta = p.pos - f.move.pos;
            const float d = length(delta);
            if (d > def.radius || d < 1.f) continue;
            const float strength = def.strength * (1.f - 0.6f * d / def.radius);
            f.move.vel += delta / d * strength * dt;
            f.move.vel *= 0.985f;  // a little drag keeps victims from orbiting forever
            f.move.onGround = false;
            f.move.riding = -1;
        }
        if (p.age >= p.life) {
            const Projectile copy = p;
            p.alive = false;
            explode(copy.pos, copy.radius * 0.6f, copy.damage, copy.knockback, copy.owner, Cause::GravityWell, 3);
        }
    }
    m_projectiles.erase(std::remove_if(m_projectiles.begin(), m_projectiles.end(),
                                       [](const Projectile& p) { return !p.alive; }),
                        m_projectiles.end());
}

// ---------------------------------------------------------------- pickups, barrels, hazards

float World::pickupRespawnTime(PickupType t) {
    switch (t) {
        case PickupType::Health: return 15.f;
        case PickupType::Armor: return 25.f;
        case PickupType::Overdrive:
        case PickupType::Haste:
        case PickupType::Regen: return 45.f;
        default: return 20.f;
    }
}

bool World::canCollect(const Fighter& f, const PickupInstance& p) const {
    const CombatTuning& ct = tuning().combat;
    auto weaponNeeded = [&](WeaponId id) {
        const WeaponSlot& s = f.weapons[static_cast<std::size_t>(id)];
        const WeaponDef& def = weaponDef(id);
        return !s.owned || s.reserve < def.maxReserve || s.mag < def.magSize;
    };
    switch (p.type) {
        case PickupType::Health: return f.health < ct.maxHealth;
        case PickupType::Armor: return f.shield < ct.maxShield;
        case PickupType::WeaponScatter: return weaponNeeded(WeaponId::Scatter);
        case PickupType::WeaponRail: return weaponNeeded(WeaponId::Rail);
        case PickupType::WeaponRocket: return weaponNeeded(WeaponId::Rocket);
        case PickupType::WeaponBouncer: return weaponNeeded(WeaponId::Bouncer);
        default: return true;
    }
}

void World::collectPickup(Fighter& f, PickupInstance& p) {
    const CombatTuning& ct = tuning().combat;
    auto giveWeapon = [&](WeaponId id) {
        WeaponSlot& s = f.weapons[static_cast<std::size_t>(id)];
        const WeaponDef& def = weaponDef(id);
        const int ammo = p.ammo >= 0 ? p.ammo : def.pickupAmmo;
        if (!s.owned) {
            s.owned = true;
            s.mag = def.magSize;
            s.reserve = std::min(def.maxReserve, ammo);
            if (f.current == WeaponId::Rifle) {  // auto-equip new firepower
                f.current = id;
                f.switchTimer = def.switchTime;
                f.reloadTimer = 0.f;
            }
        } else {
            s.reserve = std::min(def.maxReserve, s.reserve + ammo);
            if (s.mag < def.magSize && f.current != id) s.mag = def.magSize;
        }
    };
    switch (p.type) {
        case PickupType::Health: f.health = std::min(ct.maxHealth, f.health + ct.healthPickupAmount); break;
        case PickupType::Armor: f.shield = std::min(ct.maxShield, f.shield + ct.armorPickupAmount); break;
        case PickupType::WeaponScatter: giveWeapon(WeaponId::Scatter); break;
        case PickupType::WeaponRail: giveWeapon(WeaponId::Rail); break;
        case PickupType::WeaponRocket: giveWeapon(WeaponId::Rocket); break;
        case PickupType::WeaponBouncer: giveWeapon(WeaponId::Bouncer); break;
        case PickupType::Overdrive: f.overdriveTimer = ct.overdriveDuration; break;  // refresh, never stack
        case PickupType::Haste: f.hasteTimer = ct.hasteDuration; break;
        case PickupType::Regen: f.regenPowerTimer = ct.regenPowerDuration; break;
        default: break;
    }
    emit({GameEvent::Type::Pickup, f.id, kNoFighter, static_cast<std::uint8_t>(p.type), kNoFighter, p.pos, {}, 0.f});
    p.active = false;
    if (p.temporary) p.timer = -1.f;  // removed below
    else p.timer = pickupRespawnTime(p.type);
}

void World::updatePickups() {
    const float dt = kDt;
    for (auto& p : m_pickups) {
        if (!p.active) {
            if (p.temporary) continue;
            p.timer -= dt;
            if (p.timer <= 0.f) {
                p.active = true;
                emit({GameEvent::Type::PickupSpawn, kNoFighter, kNoFighter, static_cast<std::uint8_t>(p.type),
                      kNoFighter, p.pos, {}, 0.f});
            }
            continue;
        }
        if (p.temporary) {
            p.timer -= dt;
            if (p.timer <= 0.f) {
                p.active = false;
                p.timer = -1.f;
                continue;
            }
        }
        if (p.falling) {
            const float next = p.pos.y + 190.f * dt;
            if (m_map.isSolidAt({p.pos.x, next + 14.f})) {
                p.falling = false;
            } else {
                p.pos.y = next;
            }
        }
        if (m_phase != MatchPhase::Playing) continue;
        for (auto& f : m_fighters) {
            if (!f.active || !f.alive) continue;
            const Vec2 d = f.move.pos - p.pos;
            if (std::fabs(d.x) < kFighterHalf.x + kPickupRadius && std::fabs(d.y) < kFighterHalf.y + kPickupRadius &&
                canCollect(f, p)) {
                collectPickup(f, p);
                break;
            }
        }
    }
    m_pickups.erase(std::remove_if(m_pickups.begin(), m_pickups.end(),
                                   [](const PickupInstance& p) { return p.temporary && !p.active && p.timer < 0.f; }),
                    m_pickups.end());

    if (m_phase == MatchPhase::Playing && m_config.supplyDrops && m_config.mode != GameMode::Training) {
        m_supplyTimer += dt;
        if (m_supplyTimer >= tuning().combat.supplyDropInterval) {
            m_supplyTimer = 0.f;
            spawnSupplyDrop();
        }
    }
}

void World::spawnSupplyDrop() {
    const auto spots = m_map.standablePositions();
    if (spots.empty()) return;
    const Vec2 land = spots[static_cast<std::size_t>(m_rng.rangeInt(0, static_cast<int>(spots.size()) - 1))];
    static const PickupType pool[] = {PickupType::Overdrive, PickupType::Haste, PickupType::Regen,
                                      PickupType::WeaponRocket, PickupType::WeaponRail};
    PickupInstance p;
    p.id = m_nextPickupId++;
    p.type = pool[m_rng.rangeInt(0, static_cast<int>(std::size(pool)) - 1)];
    p.temporary = true;
    p.active = true;
    p.falling = true;
    p.timer = 40.f;
    // Start high above the landing spot, but below any ceiling.
    Vec2 start = land;
    for (int i = 0; i < 24; ++i) {
        const Vec2 up = start - Vec2{0.f, 32.f};
        if (m_map.isSolidAt(up) || up.y < 40.f) break;
        start = up;
    }
    p.pos = start;
    m_pickups.push_back(p);
    emit({GameEvent::Type::SupplyDrop, kNoFighter, kNoFighter, static_cast<std::uint8_t>(p.type), kNoFighter,
          land + Vec2{0.f, kFighterHalf.y - 14.f}, {}, 0.f});
}

void World::dropWeapon(const Fighter& f) {
    if (f.current == WeaponId::Rifle) return;
    const WeaponSlot& s = f.weapons[static_cast<std::size_t>(f.current)];
    const int ammo = s.mag + s.reserve;
    if (ammo <= 0) return;
    PickupInstance p;
    p.id = m_nextPickupId++;
    switch (f.current) {
        case WeaponId::Scatter: p.type = PickupType::WeaponScatter; break;
        case WeaponId::Rail: p.type = PickupType::WeaponRail; break;
        case WeaponId::Rocket: p.type = PickupType::WeaponRocket; break;
        default: p.type = PickupType::WeaponBouncer; break;
    }
    p.temporary = true;
    p.active = true;
    p.falling = true;
    p.timer = 15.f;
    p.ammo = ammo;
    p.pos = f.move.pos;
    m_pickups.push_back(p);
}

void World::updateBarrels() {
    const float dt = kDt;
    for (auto& b : m_barrels) {
        if (b.alive) continue;
        b.respawnTimer -= dt;
        if (b.respawnTimer > 0.f) continue;
        bool blocked = false;
        for (const auto& f : m_fighters)
            if (f.active && f.alive && lengthSq(f.move.pos - b.pos) < 50.f * 50.f) blocked = true;
        if (blocked) continue;
        b.alive = true;
        b.health = tuning().combat.barrelHealth;
        b.lastAttacker = kNoFighter;
    }
}

void World::updateHazards(Fighter& f) {
    if (m_map.hazards().empty()) return;
    const Aabb me = f.bounds();
    for (const auto& h : m_map.hazards()) {
        const Aabb area{h.area.position, h.area.position + h.area.size};
        if (!me.overlaps(area)) continue;
        f.hazardTick += kDt;
        if (f.hazardTick >= 0.25f) {
            f.hazardTick = 0.f;
            // Credit whoever damaged the victim recently ("knocked into the acid").
            std::uint8_t credit = kNoFighter;
            float latest = time() - 4.f;
            for (const auto& rec : f.damageLog)
                if (rec.attacker != kNoFighter && rec.time > latest) { latest = rec.time; credit = rec.attacker; }
            applyDamage(f, credit, h.damagePerSecond * 0.25f, Cause::Hazard, f.move.pos, {0.f, -1.f}, 120.f);
        }
        return;
    }
    f.hazardTick = 0.f;
}

// ---------------------------------------------------------------- spawning & rules

Vec2 World::chooseSpawn(const Fighter& f) {
    const auto& spawns = m_map.spawns();
    float bestScore = -1.f;
    Vec2 best = spawns.empty() ? m_map.worldSize() * 0.5f : spawns.front().pos;
    const bool team = isTeamMode(m_config.mode);
    for (int pass = 0; pass < 2; ++pass) {
        for (const auto& s : spawns) {
            if (pass == 0 && team && s.team != Team::None && s.team != f.setup.team) continue;
            bool occupied = false;
            float nearestEnemy = 3000.f;
            for (const auto& o : m_fighters) {
                if (!o.active || !o.alive || o.id == f.id) continue;
                const float d = length(o.move.pos - s.pos);
                if (d < 60.f) occupied = true;
                if (isEnemy(f.id, o.id)) nearestEnemy = std::min(nearestEnemy, d);
            }
            if (occupied) continue;
            const float score = nearestEnemy + m_rng.range(0.f, 300.f);
            if (score > bestScore) {
                bestScore = score;
                best = s.pos;
            }
        }
        if (bestScore >= 0.f) break;
    }
    return best;
}

void World::spawnFighter(Fighter& f) {
    const CombatTuning& ct = tuning().combat;
    f.alive = true;
    f.health = ct.maxHealth;
    f.shield = 0.f;
    f.spawnProtection = ct.spawnProtection;
    f.lastDamageTime = -100.f;
    f.weapons = {};
    auto& rifle = f.weapons[static_cast<std::size_t>(WeaponId::Rifle)];
    rifle.owned = true;
    rifle.mag = weaponDef(WeaponId::Rifle).magSize;
    rifle.reserve = 0;
    f.current = WeaponId::Rifle;
    f.fireCooldown = 0.f;
    f.reloadTimer = 0.f;
    f.switchTimer = 0.f;
    f.bloomDeg = 0.f;
    f.grenades = static_cast<int>(ct.grenadesPerLife);
    f.grenadeRecharge = 0.f;
    f.specialTimer = 0.f;
    f.revealTimer = 0.f;
    f.scannedTimer = 0.f;
    f.damageLog = {};
    const float dashCd = f.move.dashCooldown;
    f.move = MoveState{};
    f.move.dashCooldown = dashCd;
    f.move.fuel = tuning().move.fuelMax;
    f.move.pos = chooseSpawn(f);
    findFreeSpot(m_map, f.move.pos, kFighterHalf, 200.f);
    f.move.prevButtons = f.input.buttons;  // no accidental jump on spawn
    f.prevButtons = f.input.buttons;
    emit({GameEvent::Type::Respawn, f.id, kNoFighter, 0, kNoFighter, f.move.pos, {}, 0.f});
}

void World::updateMatchRules() {
    m_playTime += kDt;
    if (m_config.timeLimit > 90.f && !m_oneMinuteAnnounced && timeLeft() <= 60.f) {
        m_oneMinuteAnnounced = true;
        announce(Announce::OneMinute);
    }
    bool end = m_config.timeLimit > 0.f && m_playTime >= m_config.timeLimit;
    if (m_config.scoreLimit > 0) {
        if (isTeamMode(m_config.mode)) {
            end |= m_teamScore[1] >= m_config.scoreLimit || m_teamScore[2] >= m_config.scoreLimit;
        } else {
            for (const auto& f : m_fighters) end |= f.active && f.kills >= m_config.scoreLimit;
        }
    }
    if (end) forceEnd();
}

void World::forceEnd() {
    if (m_phase == MatchPhase::Ended) return;
    m_phase = MatchPhase::Ended;
    m_phaseTimer = 0.f;
    if (isTeamMode(m_config.mode)) {
        m_winningTeam = m_teamScore[1] > m_teamScore[2] ? Team::Red
                       : m_teamScore[2] > m_teamScore[1] ? Team::Blue : Team::None;
    }
    const auto table = standings();
    if (!table.empty()) {
        const bool tie = table.size() > 1 && table[0].kills == table[1].kills && table[0].deaths == table[1].deaths &&
                         table[0].score == table[1].score;
        m_winner = tie ? kNoFighter : table[0].id;
    }
    announce(Announce::MatchOver, m_winner);
}

std::vector<Standing> World::standings() const {
    std::vector<Standing> out;
    for (const auto& f : m_fighters) {
        if (!f.active) continue;
        Standing s;
        s.id = f.id;
        s.name = f.setup.name;
        s.team = f.setup.team;
        s.isBot = f.setup.isBot;
        s.kills = f.kills;
        s.deaths = f.deaths;
        s.assists = f.assists;
        s.score = f.score;
        s.bestStreak = f.bestStreak;
        s.shotsFired = f.shotsFired;
        s.shotsHit = f.shotsHit;
        s.damage = f.damageDealt;
        out.push_back(s);
    }
    std::sort(out.begin(), out.end(), [](const Standing& a, const Standing& b) {
        if (a.kills != b.kills) return a.kills > b.kills;
        if (a.deaths != b.deaths) return a.deaths < b.deaths;
        return a.score > b.score;
    });
    return out;
}

// ---------------------------------------------------------------- snapshot

RosterEntry World::rosterEntry(std::uint8_t id) const {
    RosterEntry r;
    if (id >= kMaxFighters) return r;
    const Fighter& f = m_fighters[id];
    r.active = f.active;
    r.isBot = f.setup.isBot;
    r.name = f.setup.name;
    r.character = f.setup.character;
    r.special = f.setup.special;
    r.team = f.setup.team;
    return r;
}

void World::makeSnapshot(Snapshot& out) const {
    out.tick = m_tick;
    out.phase = m_phase;
    out.phaseTime = m_phase == MatchPhase::Warmup ? m_phaseTimer
                    : m_config.timeLimit > 0.f    ? timeLeft()
                                                  : m_playTime;
    out.teamScore[0] = 0;
    out.teamScore[1] = static_cast<std::int16_t>(m_teamScore[1]);
    out.teamScore[2] = static_cast<std::int16_t>(m_teamScore[2]);

    out.fighters.clear();
    for (const auto& f : m_fighters) {
        if (!f.active) continue;
        FighterSnap s;
        s.id = f.id;
        std::uint16_t fl = 0;
        if (f.alive) fl |= FighterFlag::Alive;
        if (f.move.onGround) fl |= FighterFlag::OnGround;
        if (f.move.thrusting) fl |= FighterFlag::Thrusting;
        if (f.move.facingLeft) fl |= FighterFlag::FacingLeft;
        if (f.cloaked()) fl |= FighterFlag::Cloaked;
        if (f.specialTimer > 0.f && f.setup.special == Special::Aegis) fl |= FighterFlag::Aegis;
        if (f.specialTimer > 0.f && f.setup.special == Special::Adrenaline) fl |= FighterFlag::Adrenaline;
        if (f.spawnProtection > 0.f) fl |= FighterFlag::SpawnProtected;
        if (f.reloadTimer > 0.f) fl |= FighterFlag::Reloading;
        if (f.switchTimer > 0.f) fl |= FighterFlag::Switching;
        if (f.move.dashTimer > 0.f) fl |= FighterFlag::Dashing;
        if (f.overdriveTimer > 0.f) fl |= FighterFlag::Overdrive;
        if (f.hasteTimer > 0.f) fl |= FighterFlag::Haste;
        if (f.scannedTimer > 0.f) fl |= FighterFlag::Revealed;
        if (f.regenPowerTimer > 0.f) fl |= FighterFlag::RegenPower;
        s.flags = fl;
        s.pos = f.move.pos;
        s.vel = f.move.vel;
        s.aim = f.input.aim;
        s.health = toByte(std::ceil(f.health));
        s.shield = toByte(std::ceil(f.shield));
        s.fuel = toByte(f.move.fuel / tuning().move.fuelMax * 100.f);
        s.weapon = f.current;
        std::uint8_t owned = 0;
        for (int i = 0; i < kWeaponCount; ++i)
            if (f.weapons[static_cast<std::size_t>(i)].owned) owned |= static_cast<std::uint8_t>(1 << i);
        s.ownedWeapons = owned;
        const WeaponSlot& slot = f.weapons[static_cast<std::size_t>(f.current)];
        const WeaponDef& def = weaponDef(f.current);
        s.mag = toByte(static_cast<float>(slot.mag));
        const bool infinite = def.maxReserve < 0 || (m_config.infiniteAmmoForHumans && !f.setup.isBot);
        s.reserve = infinite ? std::int16_t{-1} : static_cast<std::int16_t>(slot.reserve);
        s.grenades = static_cast<std::uint8_t>(std::max(0, f.grenades));
        if (f.reloadTimer > 0.f) s.actionProgress = toByte((1.f - f.reloadTimer / def.reloadTime) * 255.f);
        else if (f.switchTimer > 0.f) s.actionProgress = toByte((1.f - f.switchTimer / def.switchTime) * 255.f);
        s.dashCooldown = fraction255(f.move.dashCooldown, tuning().move.dashCooldown);
        s.specialCooldown = fraction255(f.specialCooldown, abilityDef(f.setup.special).cooldown);
        s.specialActive = toByte(f.specialTimer * 10.f);
        s.overdriveTime = toByte(std::ceil(f.overdriveTimer));
        s.hasteTime = toByte(std::ceil(f.hasteTimer));
        s.regenTime = toByte(std::ceil(f.regenPowerTimer));
        s.respawnTime = f.alive ? 0 : toByte(f.respawnTimer * 10.f);
        s.kills = static_cast<std::int16_t>(f.kills);
        s.deaths = static_cast<std::int16_t>(f.deaths);
        s.assists = static_cast<std::int16_t>(f.assists);
        s.score = static_cast<std::int16_t>(std::clamp(f.score, -32000, 32000));
        s.streak = static_cast<std::uint8_t>(std::min(255, f.streak));
        out.fighters.push_back(s);
    }

    out.projectiles.clear();
    for (const auto& p : m_projectiles) {
        ProjectileSnap s;
        s.id = p.id;
        s.type = p.type;
        s.owner = p.owner;
        s.state = p.deployed ? 1 : 0;
        s.pos = p.pos;
        s.vel = p.vel;
        out.projectiles.push_back(s);
    }

    out.pickups.clear();
    for (const auto& p : m_pickups) {
        PickupSnap s;
        s.id = p.id;
        s.type = p.type;
        s.active = p.active;
        s.temporary = p.temporary;
        s.pos = p.pos;
        out.pickups.push_back(s);
    }

    out.barrels.clear();
    for (const auto& b : m_barrels) out.barrels.push_back({b.pos, b.alive});
}

}  // namespace bzr::sim

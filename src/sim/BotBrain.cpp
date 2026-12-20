#include "sim/BotBrain.hpp"

#include "sim/Physics.hpp"
#include "sim/World.hpp"

#include <algorithm>
#include <cmath>

namespace bzr::sim {

BotBrain::Profile BotBrain::profileFor(BotDifficulty d) {
    switch (d) {
        case BotDifficulty::Easy: return {0.65f, 9.f, 4.f, 12.f, 0.f, false, false, 0.35f, 900.f};
        case BotDifficulty::Normal: return {0.38f, 5.f, 7.f, 9.f, 0.5f, true, false, 0.6f, 1100.f};
        case BotDifficulty::Hard: return {0.22f, 2.8f, 11.f, 7.f, 0.85f, true, true, 0.8f, 1300.f};
        case BotDifficulty::Insane: return {0.12f, 1.3f, 16.f, 5.f, 1.f, true, true, 0.95f, 1500.f};
        default: return profileFor(BotDifficulty::Normal);
    }
}

BotBrain::BotBrain(std::uint8_t id, BotDifficulty difficulty, std::uint32_t seed, bool passive)
    : m_id(id), m_difficulty(difficulty), m_profile(profileFor(difficulty)), m_rng(seed), m_passive(passive) {
    // Stagger expensive work so bots do not all repath on the same tick.
    m_repathTimer = m_rng.range(0.f, 0.5f);
    m_targetTimer = m_rng.range(0.f, 0.25f);
}

void BotBrain::pickTarget(const World& world, const Fighter& me) {
    float bestScore = 1e9f;
    std::uint8_t best = kNoFighter;
    for (const auto& o : world.fighters()) {
        if (!o.active || !o.alive || !world.isEnemy(me.id, o.id)) continue;
        const float d = length(o.move.pos - me.move.pos);
        if (d > m_profile.viewRange * 1.6f) continue;
        const bool revealed = o.scannedTimer > 0.f;
        if (o.cloaked() && d > 140.f && !revealed) continue;
        const bool visible = lineOfSight(world.map(), me.eye(), o.eye());
        float score = d;
        if (visible) score -= 450.f;
        if (revealed) score -= 200.f;
        if (o.id == m_target) score -= 150.f;  // stickiness avoids flip-flopping
        for (const auto& rec : me.damageLog)
            if (rec.attacker == o.id && world.time() - rec.time < 3.f) score -= 350.f;
        if (score < bestScore) {
            bestScore = score;
            best = o.id;
        }
    }
    if (best != m_target) {
        m_target = best;
        m_visibleTime = 0.f;
        m_lastSeenAge = 99.f;
    }
}

int BotBrain::chooseWeapon(const World& world, const Fighter& me, float distance) const {
    (void)world;
    int best = 0;
    float bestScore = -1e9f;
    for (int i = 0; i < kWeaponCount; ++i) {
        const WeaponSlot& s = me.weapons[static_cast<std::size_t>(i)];
        if (!s.owned) continue;
        const WeaponDef& def = weaponDef(static_cast<WeaponId>(i));
        if (s.mag + s.reserve <= 0 && def.maxReserve >= 0) continue;
        float score = -std::fabs(distance - def.botRange);
        if (i != 0) score += 120.f;  // power weapons are worth using
        if (def.explosionRadius > 0.f && distance < def.explosionRadius * 1.3f) score -= 2000.f;  // no suicide
        if (score > bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

void BotBrain::choosePath(const World& world, const Fighter& me, Vec2 goal) {
    const NavGrid& nav = world.nav();
    m_goalPos = goal;
    if (!nav.findPath(nav.cellOf(me.move.pos), nav.cellOf(goal), m_path)) m_path.clear();
    m_pathIndex = 0;
}

void BotBrain::chooseGoal(const World& world, const Fighter& me) {
    const CombatTuning& ct = tuning().combat;
    auto nearestPickup = [&](auto predicate, float maxDist) -> const PickupInstance* {
        const PickupInstance* best = nullptr;
        float bestD = maxDist;
        for (const auto& p : world.pickups()) {
            if (!p.active || !predicate(p.type)) continue;
            const float d = length(p.pos - me.move.pos);
            if (d < bestD) {
                bestD = d;
                best = &p;
            }
        }
        return best;
    };
    auto isWeapon = [](PickupType t) {
        return t == PickupType::WeaponScatter || t == PickupType::WeaponRail || t == PickupType::WeaponRocket ||
               t == PickupType::WeaponBouncer;
    };
    auto isPower = [](PickupType t) {
        return t == PickupType::Overdrive || t == PickupType::Haste || t == PickupType::Regen;
    };
    bool onlyRifle = true;
    for (int i = 1; i < kWeaponCount; ++i) onlyRifle &= !me.weapons[static_cast<std::size_t>(i)].owned;

    const PickupInstance* want = nullptr;
    if (me.health < 45.f) want = nearestPickup([](PickupType t) { return t == PickupType::Health; }, 1500.f);
    if (!want && onlyRifle) want = nearestPickup(isWeapon, 1100.f);
    if (!want && me.shield < ct.maxShield * 0.5f)
        want = nearestPickup([](PickupType t) { return t == PickupType::Armor; }, 650.f);
    if (!want) want = nearestPickup(isPower, 800.f);
    if (want && !(m_targetVisible && me.health >= 45.f && m_rng.chance(0.5f))) {
        m_goal = Goal::Pickup;
        choosePath(world, me, want->pos);
        return;
    }

    const Fighter* target = world.fighter(m_target);
    if (target && target->alive && m_lastSeenAge < 6.f) {
        const float d = length(target->move.pos - me.move.pos);
        const float range = weaponDef(me.current).botRange;
        if (m_targetVisible) {
            if (d > range * 1.25f) {
                m_goal = Goal::Target;
                choosePath(world, me, target->move.pos);
            } else if (d < range * 0.55f) {
                m_goal = Goal::Retreat;
                Vec2 away = me.move.pos + normalizeOr(me.move.pos - target->move.pos) * 220.f;
                away.x = std::clamp(away.x, 40.f, world.map().worldSize().x - 40.f);
                away.y = std::clamp(away.y, 40.f, world.map().worldSize().y - 40.f);
                choosePath(world, me, away);
            } else {
                m_goal = Goal::None;  // in range: hold and strafe
                m_path.clear();
            }
        } else {
            m_goal = Goal::LastSeen;
            choosePath(world, me, m_lastSeenPos);
        }
        return;
    }

    // Roam between interesting places.
    if (m_goal != Goal::Roam || m_roamTimer <= 0.f || m_pathIndex >= m_path.size()) {
        m_roamTimer = m_rng.range(6.f, 11.f);
        const auto& spots = world.map().pickups();
        const auto& spawns = world.map().spawns();
        Vec2 dest = me.move.pos;
        if (!spots.empty() && m_rng.chance(0.6f))
            dest = spots[static_cast<std::size_t>(m_rng.rangeInt(0, static_cast<int>(spots.size()) - 1))].pos;
        else if (!spawns.empty())
            dest = spawns[static_cast<std::size_t>(m_rng.rangeInt(0, static_cast<int>(spawns.size()) - 1))].pos;
        m_goal = Goal::Roam;
        choosePath(world, me, dest);
    }
}

InputCmd BotBrain::think(const World& world, float dt) {
    InputCmd cmd;
    cmd.seq = ++m_seq;
    const Fighter* mePtr = world.fighter(m_id);
    if (!mePtr || !mePtr->alive) {
        m_path.clear();
        m_target = kNoFighter;
        m_prevHealth = tuning().combat.maxHealth;
        cmd.aim = m_aim;
        return cmd;
    }
    const Fighter& me = *mePtr;
    const TileMap& map = world.map();

    // ---- damage awareness
    m_hurtTimer = std::max(0.f, m_hurtTimer - dt);
    if (me.health + me.shield < m_prevHealth - 0.5f) m_hurtTimer = 0.6f;
    m_prevHealth = me.health + me.shield;

    // ---- perception
    m_targetTimer -= dt;
    if (m_targetTimer <= 0.f) {
        m_targetTimer = 0.25f;
        pickTarget(world, me);
    }
    const Fighter* target = world.fighter(m_target);
    if (target && !target->alive) {
        target = nullptr;
        m_target = kNoFighter;
    }
    m_targetVisible = false;
    float targetDist = 1e9f;
    if (target) {
        targetDist = length(target->move.pos - me.move.pos);
        const bool hidden = target->cloaked() && targetDist > 140.f && target->scannedTimer <= 0.f;
        m_targetVisible = !hidden && targetDist < m_profile.viewRange && lineOfSight(map, me.eye(), target->eye());
        if (m_targetVisible) {
            m_visibleTime += dt;
            m_lastSeenAge = 0.f;
            m_lastSeenPos = target->move.pos;
        } else {
            m_visibleTime = 0.f;
            m_lastSeenAge += dt;
        }
    }

    // ---- weapon choice
    m_weaponTimer -= dt;
    if (m_weaponTimer <= 0.f) {
        m_weaponTimer = 0.5f;
        const int w = chooseWeapon(world, me, target ? targetDist : 500.f);
        m_wantSlot = static_cast<std::uint8_t>(w + 1);
    }
    cmd.weaponSlot = m_wantSlot;
    const WeaponDef& def = weaponDef(me.current);

    // ---- aim
    m_noiseTimer -= dt;
    if (m_noiseTimer <= 0.f) {
        m_noiseTimer = m_rng.range(0.25f, 0.55f);
        const float movingFactor = target ? std::min(1.5f, 0.6f + length(target->move.vel) / 400.f) : 1.f;
        m_aimNoise = (m_rng.uniform() * 2.f - 1.f) * m_profile.aimErrorDeg * movingFactor * kPi / 180.f;
    }
    float desired = m_aim;
    if (m_targetVisible && target) {
        Vec2 aimPoint = target->move.pos + Vec2{0.f, -4.f};
        if (!def.hitscan && def.projectileSpeed > 0.f) {
            const float t = targetDist / def.projectileSpeed;
            aimPoint += target->move.vel * t * m_profile.lead;
            if (def.projectileGravity > 0.f) aimPoint.y -= 0.5f * def.projectileGravity * t * t * 0.8f;
        }
        desired = angleOf(aimPoint - me.eye());
    } else if (m_lastSeenAge < 3.f) {
        desired = angleOf(m_lastSeenPos - me.eye());
    } else if (std::fabs(me.move.vel.x) > 30.f) {
        desired = me.move.vel.x > 0.f ? 0.f : kPi;
    }
    const float goalAim = desired + (m_targetVisible ? m_aimNoise : 0.f);
    const float diff = angleDiff(m_aim, goalAim);
    const float maxTurn = m_profile.turnRate * dt;
    m_aim += std::clamp(diff, -maxTurn, maxTurn);
    cmd.aim = m_aim;

    // ---- fire
    if (!m_passive && m_targetVisible && world.phase() == MatchPhase::Playing &&
        m_visibleTime >= m_profile.reaction && targetDist < std::max(def.botRange * 2.2f, 500.f)) {
        const float err = std::fabs(angleDiff(m_aim, desired)) * 180.f / kPi;
        const float cone = m_profile.fireConeDeg * (targetDist < 200.f ? 2.f : 1.f);
        if (err < cone) {
            if (def.automatic || !m_firedLastTick) cmd.buttons |= Button::Fire;
        }
    }
    m_firedLastTick = (cmd.buttons & Button::Fire) != 0;
    const WeaponSlot& slot = me.weapons[static_cast<std::size_t>(me.current)];
    if (!m_targetVisible && slot.mag < def.magSize * 0.4f) cmd.buttons |= Button::Reload;

    // ---- abilities, dash, grenades
    m_abilityTimer -= dt;
    if (!m_passive && m_profile.abilities && m_abilityTimer <= 0.f && me.specialCooldown <= 0.f && me.specialTimer <= 0.f) {
        m_abilityTimer = 0.4f;
        bool use = false;
        switch (me.setup.special) {
            case Special::Aegis: use = m_hurtTimer > 0.f && me.health < 60.f; break;
            case Special::Cloak: use = me.health < 40.f || (m_lastSeenAge > 2.f && m_lastSeenAge < 6.f); break;
            case Special::GravityWell: use = m_targetVisible && targetDist > 150.f && targetDist < 600.f; break;
            case Special::Scan: use = !m_targetVisible && m_lastSeenAge > 2.f; break;
            case Special::Adrenaline: use = me.health < 45.f || (m_targetVisible && m_rng.chance(0.1f)); break;
            default: break;
        }
        if (use) {
            cmd.buttons |= Button::Ability;
            if (me.setup.special == Special::GravityWell && target) cmd.aim = angleOf(target->move.pos - me.eye());
        }
    }
    if (!m_passive && m_hurtTimer > 0.f && me.move.dashCooldown <= 0.f && m_rng.chance(m_profile.strafeChance * 0.05f))
        cmd.buttons |= Button::Dash;
    if (!m_passive && m_profile.grenades && me.grenades > 0 && me.grenadeCooldown <= 0.f && target &&
        m_lastSeenAge < 2.5f && targetDist > 150.f && targetDist < 480.f && m_rng.chance(0.01f)) {
        cmd.buttons |= Button::Grenade;
        cmd.aim = angleOf(m_lastSeenPos - me.eye() + Vec2{0.f, -targetDist * 0.35f});
    }

    // ---- navigation
    m_roamTimer -= dt;
    m_repathTimer -= dt;
    if (m_repathTimer <= 0.f || (m_goal != Goal::None && m_pathIndex >= m_path.size())) {
        m_repathTimer = m_rng.range(0.45f, 0.85f);
        chooseGoal(world, me);
    }

    float moveX = 0.f;
    bool jump = false;
    bool down = false;
    if (m_unstickTimer > 0.f) {
        m_unstickTimer -= dt;
        moveX = m_unstickDir;
        jump = true;
    } else if (m_pathIndex < m_path.size()) {
        const NavGrid& nav = world.nav();
        // Advance past reached waypoints; skip ahead when the next one is in clear view.
        while (m_pathIndex < m_path.size()) {
            const Vec2 wp = nav.cellCenter(m_path[m_pathIndex]);
            const Vec2 d = wp - me.move.pos;
            if (std::fabs(d.x) < 12.f && std::fabs(d.y) < 22.f) ++m_pathIndex;
            else break;
        }
        if (m_pathIndex + 1 < m_path.size()) {
            const Vec2 next = nav.cellCenter(m_path[m_pathIndex + 1]);
            if (lineOfSight(map, me.move.pos + Vec2{0.f, -kFighterHalf.y + 3.f}, next) &&
                lineOfSight(map, me.move.pos + Vec2{0.f, kFighterHalf.y - 3.f}, next + Vec2{0.f, 8.f}) &&
                std::fabs(next.y - me.move.pos.y) < 40.f)
                ++m_pathIndex;
        }
        if (m_pathIndex < m_path.size()) {
            const Vec2 wp = nav.cellCenter(m_path[m_pathIndex]);
            const Vec2 d = wp - me.move.pos;
            if (std::fabs(d.x) > 5.f) moveX = sign(d.x);
            if (d.y < -14.f) jump = me.move.fuel > 4.f || me.move.onGround;
            if (d.y > 30.f) down = !me.move.onGround && std::fabs(d.x) < 40.f;
            // Hop over low obstacles directly ahead.
            if (moveX != 0.f && me.move.onGround &&
                map.isSolidAt(me.move.pos + Vec2{moveX * (kFighterHalf.x + 6.f), kFighterHalf.y - 6.f}))
                jump = true;
        }
    } else if (target && m_targetVisible) {
        // Hold the line: strafe and hop to be harder to hit.
        m_strafeTimer -= dt;
        if (m_strafeTimer <= 0.f) {
            m_strafeTimer = m_rng.range(0.5f, 1.3f);
            m_strafeDir = m_rng.chance(0.5f) ? -1.f : 1.f;
        }
        if (m_rng.chance(m_profile.strafeChance)) moveX = m_strafeDir;
        const Vec2 ahead = me.move.pos + Vec2{m_strafeDir * (kFighterHalf.x + 10.f), kFighterHalf.y + 8.f};
        if (me.move.onGround && !map.isSolidAt(ahead)) moveX = 0.f;  // don't strafe off ledges
        m_hopTimer -= dt;
        if (m_hopTimer <= 0.f) {
            m_hopTimer = m_rng.range(0.8f, 2.2f);
            if (m_rng.chance(m_profile.strafeChance * 0.6f)) jump = true;
        }
        if (me.move.fuel > 30.f && !me.move.onGround && me.move.vel.y > 150.f && m_rng.chance(0.5f)) jump = true;
    }

    // ---- stuck detection
    const bool tryingToMove = moveX != 0.f || jump;
    m_progressTimer += dt;
    if (lengthSq(me.move.pos - m_progressPos) > 14.f * 14.f) {
        m_progressPos = me.move.pos;
        m_progressTimer = 0.f;
    } else if (tryingToMove && m_progressTimer > 1.1f && m_unstickTimer <= 0.f) {
        m_progressTimer = 0.f;
        m_unstickTimer = m_rng.range(0.35f, 0.7f);
        m_unstickDir = m_rng.chance(0.5f) ? -1.f : 1.f;
        m_path.clear();
        m_repathTimer = m_unstickTimer + 0.05f;
    }

    cmd.moveX = static_cast<std::int8_t>(moveX * 100.f);
    // Jumps trigger on the press edge: release for a tick when grounded so held input re-jumps.
    if (jump && me.move.onGround && (me.move.prevButtons & Button::Jump)) jump = false;
    if (jump) cmd.buttons |= Button::Jump;
    if (down) cmd.buttons |= Button::Down;
    return cmd;
}

}  // namespace bzr::sim

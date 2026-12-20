#include "sim/Movement.hpp"

#include <cmath>

namespace bzr::sim {

Vec2 platformPosition(const PlatformDef& def, float time) {
    // Smooth ping-pong (eases in/out at both ends).
    const float u = time / def.period + def.phase;
    const float t = 0.5f - 0.5f * std::cos(u * kTau);
    return lerp(def.start, def.end, t);
}

void computePlatforms(const std::vector<PlatformDef>& defs, float time, float dt, std::vector<PlatformState>& out) {
    out.resize(defs.size());
    for (std::size_t i = 0; i < defs.size(); ++i) {
        const Vec2 now = platformPosition(defs[i], time);
        const Vec2 before = platformPosition(defs[i], time - dt);
        out[i].box = {now, now + defs[i].size};
        out[i].delta = now - before;
    }
}

MoveOutput stepMovement(MoveState& s, const InputCmd& in, const MovementEnv& env, float dt) {
    MoveOutput out;
    const MovementTuning& mt = tuning().move;
    const TileMap& map = *env.map;
    const Vec2 half = kFighterHalf;
    const std::uint16_t pressed = static_cast<std::uint16_t>(in.buttons & ~s.prevButtons);
    const bool jumpHeld = in.held(Button::Jump);
    const bool downHeld = in.held(Button::Down);
    const float dir = std::clamp(static_cast<float>(in.moveX) / 100.f, -1.f, 1.f);
    const float speed = mt.runSpeed * env.speedMultiplier;

    s.dashCooldown = std::max(0.f, s.dashCooldown - dt);
    s.padCooldown = std::max(0.f, s.padCooldown - dt);

    // ---- Ride moving platforms (carry before anything else).
    if (s.riding >= 0 && env.platforms && s.riding < static_cast<int>(env.platforms->size())) {
        const PlatformState& p = (*env.platforms)[static_cast<std::size_t>(s.riding)];
        Vec2 carry = p.delta / dt;
        moveBox(map, s.pos, carry, half, dt);
        const float feet = s.pos.y + half.y;
        const bool overX = s.pos.x + half.x > p.box.min.x && s.pos.x - half.x < p.box.max.x;
        if (overX && std::fabs(feet - p.box.min.y) < 3.f && !downHeld) {
            s.pos.y = p.box.min.y - half.y;
        } else {
            s.riding = -1;
        }
    } else {
        s.riding = -1;
    }

    const bool groundedNow = s.riding >= 0 || (s.vel.y >= 0.f && isGrounded(map, s.pos, half));
    if (groundedNow) {
        s.coyote = mt.coyoteTime;
        s.airDashUsed = false;
    } else {
        s.coyote = std::max(0.f, s.coyote - dt);
    }
    if (pressed & Button::Jump) s.jumpBuffer = mt.jumpBufferTime;
    else s.jumpBuffer = std::max(0.f, s.jumpBuffer - dt);

    // ---- Dash
    if ((pressed & Button::Dash) && s.dashCooldown <= 0.f && (groundedNow || !s.airDashUsed)) {
        s.dashDir = dir != 0.f ? sign(dir) : (s.facingLeft ? -1.f : 1.f);
        s.dashTimer = mt.dashTime;
        s.dashCooldown = mt.dashCooldown;
        if (!groundedNow) s.airDashUsed = true;
        s.jumping = false;
        out.events |= MoveEvent::Dashed;
    }

    s.thrusting = false;
    if (s.dashTimer > 0.f) {
        s.dashTimer -= dt;
        s.vel.x = s.dashDir * mt.dashSpeed;
        s.vel.y = 0.f;
        if (s.dashTimer <= 0.f) s.vel.x = s.dashDir * speed;
    } else {
        // ---- Horizontal control
        const float target = dir * speed;
        const float accel = groundedNow ? mt.groundAccel : mt.airAccel;
        const float friction = groundedNow ? mt.groundFriction : mt.airFriction;
        if (dir != 0.f) {
            if (std::fabs(s.vel.x) > std::fabs(target) && sign(s.vel.x) == sign(dir)) {
                s.vel.x = approach(s.vel.x, target, friction * dt);  // bleed off knockback / dash
            } else {
                const bool turning = sign(s.vel.x) != 0.f && sign(s.vel.x) != sign(dir);
                s.vel.x = approach(s.vel.x, target, (accel + (turning ? friction : 0.f)) * dt);
            }
        } else {
            s.vel.x = approach(s.vel.x, 0.f, friction * dt);
        }

        // ---- Jump (buffered + coyote time)
        if (s.jumpBuffer > 0.f && s.coyote > 0.f) {
            s.vel.y = -mt.jumpSpeed;
            if (s.riding >= 0 && env.platforms) {
                const auto& p = (*env.platforms)[static_cast<std::size_t>(s.riding)];
                s.vel.y += std::min(0.f, p.delta.y / dt);
            }
            s.jumpBuffer = 0.f;
            s.coyote = 0.f;
            s.riding = -1;
            s.sinceJump = 0.f;
            s.jetArmed = false;
            s.jumping = true;
            out.events |= MoveEvent::Jumped;
        } else if ((pressed & Button::Jump) && !groundedNow) {
            s.jetArmed = true;  // a fresh press in mid-air lights the jetpack immediately
        }

        // Variable jump height: releasing early cuts the ascent.
        if (s.jumping && !jumpHeld && s.vel.y < 0.f) {
            s.vel.y *= mt.jumpCutFactor;
            s.jumping = false;
        }
        s.sinceJump += dt;
        if (jumpHeld && !groundedNow && s.sinceJump >= mt.jetDelay) s.jetArmed = true;
        if (!jumpHeld) s.jetArmed = false;

        // ---- Jetpack
        const bool canThrust = s.fuel > (s.thrusting ? 0.f : mt.jetMinFuel);
        if (jumpHeld && s.jetArmed && s.riding < 0 && !(groundedNow && s.sinceJump > 0.05f) && canThrust) {
            s.thrusting = true;
            s.jumping = false;
            if (s.vel.y > -mt.jetMaxRise) s.vel.y = std::max(s.vel.y - mt.jetAccel * dt, -mt.jetMaxRise);
            s.fuel = std::max(0.f, s.fuel - mt.fuelDrain * dt);
            s.fuelRegenDelay = mt.fuelRegenDelay;
        }

        // ---- Gravity / fast fall
        if (s.riding < 0) {
            s.vel.y += mt.gravity * dt;
            if (downHeld && !groundedNow) s.vel.y += mt.fastFallAccel * dt;
            s.vel.y = std::min(s.vel.y, mt.maxFallSpeed);
        } else {
            s.vel.y = 0.f;
        }
    }

    // ---- Fuel regeneration
    if (!s.thrusting) {
        s.fuelRegenDelay -= dt;
        if (s.fuelRegenDelay <= 0.f)
            s.fuel = std::min(mt.fuelMax, s.fuel + (groundedNow ? mt.fuelRegenGround : mt.fuelRegenAir) * dt);
    }

    s.vel.x = std::clamp(s.vel.x, -mt.maxHorizontalSpeed, mt.maxHorizontalSpeed);
    if (!isFinite(s.vel)) s.vel = {0.f, 0.f};

    // ---- Integrate against the tile grid
    const float prevFeet = s.pos.y + half.y;
    const float vyBefore = s.vel.y;
    const MoveResult res = moveBoxSubstepped(map, s.pos, s.vel, half, dt);
    if (res.hitCeiling) s.jumping = false;

    // ---- One-way moving platforms (land from above only; hold Down to drop through)
    bool landedOnPlatform = false;
    if (env.platforms && s.riding < 0 && s.vel.y >= 0.f && !downHeld) {
        for (std::size_t i = 0; i < env.platforms->size(); ++i) {
            const PlatformState& p = (*env.platforms)[i];
            const float top = p.box.min.y;
            const float prevTop = top - p.delta.y;
            const float feet = s.pos.y + half.y;
            const bool overX = s.pos.x + half.x > p.box.min.x + 2.f && s.pos.x - half.x < p.box.max.x - 2.f;
            if (overX && prevFeet <= prevTop + 1.f && feet >= top) {
                Vec2 snapVel{0.f, (top - half.y - s.pos.y) / dt};
                moveBox(map, s.pos, snapVel, half, dt);
                s.vel.y = 0.f;
                s.riding = static_cast<std::int8_t>(i);
                landedOnPlatform = true;
                break;
            }
        }
    }

    // ---- Jump pads
    if (env.jumpPads && s.padCooldown <= 0.f) {
        const Aabb me = Aabb::fromCenter(s.pos, half);
        for (const auto& pad : *env.jumpPads) {
            const Aabb area{pad.area.position, pad.area.position + pad.area.size};
            if (me.overlaps(area) && s.vel.y > -200.f) {
                s.vel.y = -mt.jumpPadSpeed * pad.strength;
                s.padCooldown = 0.35f;
                s.riding = -1;
                s.jetArmed = false;
                s.jumping = false;
                out.events |= MoveEvent::JumpPad;
                break;
            }
        }
    }

    const bool groundedAfter = landedOnPlatform || s.riding >= 0 || res.hitFloor ||
                               (s.vel.y >= 0.f && isGrounded(map, s.pos, half));
    if (groundedAfter && !s.onGround && vyBefore > 120.f) {
        out.events |= MoveEvent::Landed;
        out.landSpeed = vyBefore;
    }
    if (groundedAfter) s.jumping = false;
    s.onGround = groundedAfter;
    s.facingLeft = std::cos(in.aim) < 0.f;
    s.prevButtons = in.buttons;
    return out;
}

}  // namespace bzr::sim

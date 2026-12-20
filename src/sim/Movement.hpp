#pragma once
// Character movement as a pure function of (state, input, environment).
// The server, solo games and client-side prediction all run exactly this code,
// which is what makes prediction + reconciliation converge.

#include "sim/Physics.hpp"
#include "sim/Tuning.hpp"

#include <vector>

namespace bzr::sim {

struct PlatformState {
    Aabb box;     // current position
    Vec2 delta;   // movement since the previous tick
};

struct MovementEnv {
    const TileMap* map = nullptr;
    const std::vector<PlatformState>* platforms = nullptr;
    const std::vector<JumpPad>* jumpPads = nullptr;
    float speedMultiplier = 1.f;
};

struct MoveState {
    Vec2 pos;
    Vec2 vel;
    bool onGround = false;
    bool thrusting = false;
    bool facingLeft = false;
    bool jetArmed = false;
    bool jumping = false;      // in a ground jump that can still be cut short
    bool airDashUsed = false;
    std::int8_t riding = -1;   // platform index or -1
    float coyote = 0.f;
    float jumpBuffer = 0.f;
    float sinceJump = 10.f;
    float fuel = 100.f;
    float fuelRegenDelay = 0.f;
    float dashTimer = 0.f;
    float dashCooldown = 0.f;
    float dashDir = 1.f;
    float padCooldown = 0.f;
    std::uint16_t prevButtons = 0;
};

namespace MoveEvent {
inline constexpr std::uint8_t Jumped = 1 << 0;
inline constexpr std::uint8_t Landed = 1 << 1;
inline constexpr std::uint8_t Dashed = 1 << 2;
inline constexpr std::uint8_t JumpPad = 1 << 3;
}  // namespace MoveEvent

struct MoveOutput {
    std::uint8_t events = 0;
    float landSpeed = 0.f;
};

MoveOutput stepMovement(MoveState& s, const InputCmd& in, const MovementEnv& env, float dt);

// Moving-platform position at a given simulation time (shared by server and client).
Vec2 platformPosition(const PlatformDef& def, float time);
void computePlatforms(const std::vector<PlatformDef>& defs, float time, float dt, std::vector<PlatformState>& out);

}  // namespace bzr::sim

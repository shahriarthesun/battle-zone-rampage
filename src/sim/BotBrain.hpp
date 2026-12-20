#pragma once
// Bot controller. Produces an InputCmd each tick from the world state, so bots
// obey exactly the same movement and weapon rules as human players.

#include "core/Rng.hpp"
#include "sim/Common.hpp"

#include <SFML/System/Vector2.hpp>

#include <vector>

namespace bzr::sim {

class World;
struct Fighter;

class BotBrain {
public:
    BotBrain(std::uint8_t id, BotDifficulty difficulty, std::uint32_t seed, bool passive);
    InputCmd think(const World& world, float dt);

    struct Profile {
        float reaction;      // seconds a target must be visible before firing
        float aimErrorDeg;   // aim noise amplitude
        float turnRate;      // radians per second
        float fireConeDeg;   // max aim error to pull the trigger
        float lead;          // 0..1 target leading for projectile weapons
        bool abilities;
        bool grenades;
        float strafeChance;
        float viewRange;
    };
    static Profile profileFor(BotDifficulty d);

private:
    enum class Goal { None, Target, Retreat, Pickup, Roam, LastSeen };

    void pickTarget(const World& world, const Fighter& me);
    void chooseGoal(const World& world, const Fighter& me);
    void choosePath(const World& world, const Fighter& me, Vec2 goal);
    [[nodiscard]] int chooseWeapon(const World& world, const Fighter& me, float distance) const;

    std::uint8_t m_id;
    BotDifficulty m_difficulty;
    Profile m_profile;
    Rng m_rng;
    bool m_passive;
    std::uint32_t m_seq = 0;

    // perception
    std::uint8_t m_target = kNoFighter;
    bool m_targetVisible = false;
    float m_visibleTime = 0.f;
    float m_lastSeenAge = 99.f;
    Vec2 m_lastSeenPos;
    float m_targetTimer = 0.f;
    float m_prevHealth = 100.f;
    float m_hurtTimer = 0.f;

    // aim
    float m_aim = 0.f;
    float m_aimNoise = 0.f;
    float m_noiseTimer = 0.f;

    // navigation
    Goal m_goal = Goal::None;
    Vec2 m_goalPos;
    std::vector<sf::Vector2i> m_path;
    std::size_t m_pathIndex = 0;
    float m_repathTimer = 0.f;
    float m_roamTimer = 0.f;
    Vec2 m_progressPos;
    float m_progressTimer = 0.f;
    float m_unstickTimer = 0.f;
    float m_unstickDir = 1.f;
    float m_strafeTimer = 0.f;
    float m_strafeDir = 1.f;
    float m_hopTimer = 0.f;

    // actions
    float m_weaponTimer = 0.f;
    std::uint8_t m_wantSlot = 0;
    bool m_firedLastTick = false;
    float m_abilityTimer = 0.f;
};

}  // namespace bzr::sim

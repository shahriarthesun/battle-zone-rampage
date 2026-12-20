#pragma once
// Draws a (possibly interpolated) snapshot: fighters with procedural
// animation, weapons, projectiles, pickups, barrels, platforms and all
// transient effects. Game events are turned into particles, sounds, camera
// trauma and floating damage numbers here.

#include "client/MapRenderer.hpp"
#include "client/Particles.hpp"
#include "sim/MapCatalog.hpp"
#include "sim/Snapshot.hpp"

#include <SFML/Graphics/Text.hpp>

#include <array>
#include <optional>
#include <utility>
#include <vector>

namespace sf {
class RenderTarget;
class Texture;
}  // namespace sf

namespace bzr {
struct Settings;
}

namespace bzr::client {

class WorldRenderer : private TileCollision {
public:
    void init(const sim::TileMap& map, const sim::MapInfo& info, const Settings& settings);
    void applySettings(const Settings& settings);
    void setRoster(const std::array<sim::RosterEntry, sim::kMaxFighters>& roster);

    void onEvent(const sim::GameEvent& e, const sim::Snapshot& latest, std::uint8_t localId);
    // Continuous emitters (jet flames, trails, status auras). `dt` is the frame time.
    void update(float dt, const sim::Snapshot& view, std::uint8_t localId, float simTime);
    void draw(sf::RenderTarget& target, const sf::View& view, const sim::Snapshot& snap, float simTime,
              std::uint8_t localId);
    void drawBackground(sf::RenderTarget& target, const sf::View& view) const { m_map.drawBackground(target, view); }

    float takeTrauma() { return std::exchange(m_trauma, 0.f); }
    Vec2 takeKick() { return std::exchange(m_kick, Vec2{}); }
    [[nodiscard]] const MapRenderer& mapRenderer() const { return m_map; }
    [[nodiscard]] Particles& particles() { return m_particles; }
    [[nodiscard]] Vec2 lastKnownPos(std::uint8_t id) const { return id < sim::kMaxFighters ? m_fx[id].lastPos : Vec2{}; }

private:
    [[nodiscard]] bool solidAt(Vec2 p) const override { return m_tiles && m_tiles->isSolidAt(p); }

    struct FighterFx {
        float recoil = 0.f;
        float hitFlash = 0.f;
        float squash = 0.f;     // >0 squashed (landing), <0 stretched
        float jetAcc = 0.f;     // particle emission accumulators
        float auraAcc = 0.f;
        float ghostAcc = 0.f;
        float bob = 0.f;
        Vec2 lastPos;
        bool wasAlive = false;
    };
    struct Beam {
        Vec2 a, b;
        float age = 0.f, life = 0.35f;
        sf::Color color;
        float width = 6.f;
    };
    struct Ring {
        Vec2 pos;
        float age = 0.f, life = 0.4f, r0 = 0.f, r1 = 100.f, thickness = 8.f;
        sf::Color color;
    };
    struct Flash {
        Vec2 pos;
        float age = 0.f, life = 0.15f, radius = 80.f;
        sf::Color color;
    };
    struct Ghost {
        Vec2 pos;
        int character = 0;
        bool facingLeft = false;
        float age = 0.f, life = 0.22f;
        sf::Color tint;
    };
    struct DamageNumber {
        std::uint8_t victim = sim::kNoFighter;
        Vec2 pos;
        float amount = 0.f;
        float age = 0.f;
        bool shield = false, lethal = false;
        std::optional<sf::Text> text;
    };
    struct Marker {  // supply drop beacons
        Vec2 pos;
        float age = 0.f, life = 4.f;
        sf::Color color;
    };

    void burstDeath(Vec2 pos, int character);
    void explosionFx(Vec2 pos, float radius, std::uint8_t kind);
    void addDamageNumber(std::uint8_t victim, Vec2 pos, float amount, bool shield, bool lethal);
    const sf::Texture& characterTexture(int character) const;
    void drawFighter(sf::VertexArray& shapes, sf::VertexArray& glow, sf::RenderTarget& target, const sim::FighterSnap& f,
                     bool isLocal, float simTime, std::uint8_t localId, const sim::Snapshot& snap);

    const sim::TileMap* m_tiles = nullptr;
    MapRenderer m_map;
    Particles m_particles;
    std::array<FighterFx, sim::kMaxFighters> m_fx{};
    std::array<sim::RosterEntry, sim::kMaxFighters> m_roster{};
    std::array<std::optional<sf::Text>, sim::kMaxFighters> m_names;
    std::array<const sf::Texture*, 7> m_charTex{};
    const sf::Texture* m_medkit = nullptr;
    std::vector<Beam> m_beams;
    std::vector<Ring> m_rings;
    std::vector<Flash> m_flashes;
    std::vector<Ghost> m_ghosts;
    std::vector<DamageNumber> m_numbers;
    std::vector<Marker> m_markers;
    std::optional<sf::Text> m_glyph;  // pickup glyphs
    sf::VertexArray m_shapes{sf::PrimitiveType::Triangles};
    sf::VertexArray m_glow{sf::PrimitiveType::Triangles};
    sf::VertexArray m_front{sf::PrimitiveType::Triangles};
    float m_trauma = 0.f;
    Vec2 m_kick;
    float m_time = 0.f;
    bool m_damageNumbers = true;
    float m_shakeScale = 1.f;
};

}  // namespace bzr::client

#pragma once
// Pooled particle system. Fixed capacity chosen by the quality setting;
// vertex arrays are reused every frame (no per-frame allocation).
// Two layers: alpha-blended (smoke, debris) and additive (sparks, fire, glow).

#include "core/MathUtil.hpp"
#include "core/Rng.hpp"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <vector>

namespace sf {
class RenderTarget;
class View;
}  // namespace sf

namespace bzr::client {

struct ParticleSpec {
    Vec2 pos;
    Vec2 vel;
    float life = 0.5f;
    float size0 = 4.f, size1 = 0.f;
    sf::Color color0 = sf::Color::White, color1 = sf::Color(255, 255, 255, 0);
    float drag = 0.f;       // per second
    float gravity = 0.f;
    bool additive = true;
    bool stretch = false;   // elongate along velocity (sparks, streaks)
    bool collide = false;   // stop on solid tiles (debris, shells)
};

class TileCollision {
public:
    virtual ~TileCollision() = default;
    [[nodiscard]] virtual bool solidAt(Vec2 p) const = 0;
};

class Particles {
public:
    void setQuality(int quality);  // 0 low, 1 medium, 2 high
    [[nodiscard]] float density() const { return m_density; }
    void setCollision(const TileCollision* c) { m_collision = c; }

    void emit(const ParticleSpec& spec);
    // Spawns `count` (scaled by quality) particles with randomised direction/speed/life.
    void burst(const ParticleSpec& base, int count, float speedMin, float speedMax, float angle = 0.f,
               float spread = kTau, float lifeJitter = 0.35f, float sizeJitter = 0.3f);

    void update(float dt);
    void draw(sf::RenderTarget& target, const sf::View& view, bool additiveLayer);
    void clear() { m_count = 0; }
    [[nodiscard]] std::size_t count() const { return m_count; }
    [[nodiscard]] Rng& rng() { return m_rng; }

private:
    struct P {
        Vec2 pos, vel;
        float age, life, size0, size1, drag, gravity;
        sf::Color c0, c1;
        bool additive, stretch, collide;
    };
    std::vector<P> m_pool;
    std::size_t m_count = 0;
    float m_density = 1.f;
    sf::VertexArray m_normal{sf::PrimitiveType::Triangles};
    sf::VertexArray m_additive{sf::PrimitiveType::Triangles};
    Rng m_rng{0xC0FFEEu};
    const TileCollision* m_collision = nullptr;
};

}  // namespace bzr::client

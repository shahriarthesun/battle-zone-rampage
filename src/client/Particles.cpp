#include "client/Particles.hpp"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/View.hpp>

namespace bzr::client {

void Particles::setQuality(int quality) {
    static constexpr std::size_t caps[] = {1200, 3500, 7000};
    static constexpr float dens[] = {0.35f, 0.7f, 1.f};
    quality = std::clamp(quality, 0, 2);
    m_pool.resize(caps[quality]);
    m_count = std::min(m_count, m_pool.size());
    m_density = dens[quality];
    m_normal.resize(0);
    m_additive.resize(0);
}

void Particles::emit(const ParticleSpec& s) {
    if (m_pool.empty()) setQuality(2);
    if (m_count >= m_pool.size()) {
        // Pool full: overwrite a random particle (keeps new effects visible).
        m_count = m_pool.size() - 1;
        m_pool[m_rng.rangeInt(0, static_cast<int>(m_count))] = m_pool[m_count];
    }
    P& p = m_pool[m_count++];
    p.pos = s.pos;
    p.vel = s.vel;
    p.age = 0.f;
    p.life = std::max(0.01f, s.life);
    p.size0 = s.size0;
    p.size1 = s.size1;
    p.drag = s.drag;
    p.gravity = s.gravity;
    p.c0 = s.color0;
    p.c1 = s.color1;
    p.additive = s.additive;
    p.stretch = s.stretch;
    p.collide = s.collide;
}

void Particles::burst(const ParticleSpec& base, int count, float speedMin, float speedMax, float angle, float spread,
                      float lifeJitter, float sizeJitter) {
    const int n = std::max(count > 0 ? 1 : 0, static_cast<int>(std::lround(static_cast<float>(count) * m_density)));
    ParticleSpec s = base;
    for (int i = 0; i < n; ++i) {
        const float a = angle + (m_rng.uniform() - 0.5f) * spread;
        const float sp = m_rng.range(speedMin, speedMax);
        s.vel = base.vel + fromAngle(a) * sp;
        s.life = base.life * (1.f + (m_rng.uniform() * 2.f - 1.f) * lifeJitter);
        const float sj = 1.f + (m_rng.uniform() * 2.f - 1.f) * sizeJitter;
        s.size0 = base.size0 * sj;
        s.size1 = base.size1 * sj;
        emit(s);
    }
}

void Particles::update(float dt) {
    for (std::size_t i = 0; i < m_count;) {
        P& p = m_pool[i];
        p.age += dt;
        if (p.age >= p.life) {
            p = m_pool[--m_count];
            continue;
        }
        p.vel.y += p.gravity * dt;
        if (p.drag > 0.f) p.vel *= std::max(0.f, 1.f - p.drag * dt);
        const Vec2 next = p.pos + p.vel * dt;
        if (p.collide && m_collision && m_collision->solidAt(next)) {
            // Cheap bounce: test axes separately.
            if (m_collision->solidAt({next.x, p.pos.y})) p.vel.x *= -0.35f;
            if (m_collision->solidAt({p.pos.x, next.y})) p.vel.y *= -0.3f;
            p.vel *= 0.7f;
        } else {
            p.pos = next;
        }
        ++i;
    }
}

void Particles::draw(sf::RenderTarget& target, const sf::View& view, bool additiveLayer) {
    sf::VertexArray& va = additiveLayer ? m_additive : m_normal;
    va.clear();  // keeps capacity
    const Vec2 c = view.getCenter();
    const Vec2 half = view.getSize() * 0.75f;  // generous: view may be rotated by shake
    for (std::size_t i = 0; i < m_count; ++i) {
        const P& p = m_pool[i];
        if (p.additive != additiveLayer) continue;
        if (std::fabs(p.pos.x - c.x) > half.x + 40.f || std::fabs(p.pos.y - c.y) > half.y + 40.f) continue;
        const float t = p.age / p.life;
        const float size = lerp(p.size0, p.size1, t) * 0.5f;
        if (size <= 0.05f) continue;
        const sf::Color col(static_cast<std::uint8_t>(lerp(p.c0.r, p.c1.r, t)),
                            static_cast<std::uint8_t>(lerp(p.c0.g, p.c1.g, t)),
                            static_cast<std::uint8_t>(lerp(p.c0.b, p.c1.b, t)),
                            static_cast<std::uint8_t>(lerp(p.c0.a, p.c1.a, t)));
        Vec2 ax{size, 0.f}, ay{0.f, size};
        if (p.stretch) {
            const float sp = length(p.vel);
            const Vec2 dir = sp > 1.f ? p.vel / sp : Vec2{1.f, 0.f};
            const float len = std::max(size, std::min(sp * 0.018f, 26.f));
            ax = dir * len;
            ay = Vec2{-dir.y, dir.x} * (size * 0.5f);
        }
        const Vec2 a = p.pos - ax - ay, b = p.pos + ax - ay, cc = p.pos + ax + ay, d = p.pos - ax + ay;
        va.append({a, col});
        va.append({b, col});
        va.append({cc, col});
        va.append({a, col});
        va.append({cc, col});
        va.append({d, col});
    }
    if (va.getVertexCount() == 0) return;
    sf::RenderStates states;
    if (additiveLayer) states.blendMode = sf::BlendAdd;
    target.draw(va, states);
}

}  // namespace bzr::client

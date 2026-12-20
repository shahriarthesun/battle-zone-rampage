#pragma once
// Smoothed follow camera with aim look-ahead, map clamping, recoil kick and
// trauma-based screen shake (shake^2 falloff, smooth noise, not random jitter).

#include "core/MathUtil.hpp"

#include <SFML/Graphics/View.hpp>

namespace bzr::client {

class Camera {
public:
    static constexpr float kVisibleHeight = 720.f;  // world units visible vertically at any resolution

    void setWindowSize(sf::Vector2u size);
    void snapTo(Vec2 target);
    void update(float dt, Vec2 target, Vec2 lookAhead, Vec2 worldSize);
    void addTrauma(float amount) { m_trauma = std::min(1.f, m_trauma + amount); }
    void kick(Vec2 direction, float amount);
    void setShakeScale(float s) { m_shakeScale = s; }

    [[nodiscard]] const sf::View& view() const { return m_view; }
    [[nodiscard]] Vec2 center() const { return m_center; }
    [[nodiscard]] Vec2 size() const { return m_size; }
    [[nodiscard]] float pixelsPerUnit() const { return m_pixelsPerUnit; }

private:
    void rebuild();

    Vec2 m_center;
    Vec2 m_size{1280.f, 720.f};
    Vec2 m_kick;
    Vec2 m_worldSize{1.f, 1.f};
    float m_trauma = 0.f;
    float m_time = 0.f;
    float m_shakeScale = 1.f;
    float m_pixelsPerUnit = 1.f;
    sf::View m_view;
};

}  // namespace bzr::client

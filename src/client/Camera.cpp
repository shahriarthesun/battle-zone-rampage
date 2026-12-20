#include "client/Camera.hpp"

#include <algorithm>
#include <cmath>

namespace bzr::client {

void Camera::setWindowSize(sf::Vector2u size) {
    const float w = static_cast<float>(std::max(1u, size.x));
    const float h = static_cast<float>(std::max(1u, size.y));
    m_pixelsPerUnit = h / kVisibleHeight;
    m_size = {kVisibleHeight * w / h, kVisibleHeight};
    rebuild();
}

void Camera::snapTo(Vec2 target) {
    m_center = target;
    m_kick = {};
    m_trauma = 0.f;
    rebuild();
}

void Camera::kick(Vec2 direction, float amount) {
    m_kick += normalizeOr(direction, {0.f, 0.f}) * amount;
    if (length(m_kick) > 24.f) m_kick = normalizeOr(m_kick, {}) * 24.f;
}

void Camera::update(float dt, Vec2 target, Vec2 lookAhead, Vec2 worldSize) {
    m_worldSize = worldSize;
    m_time += dt;
    const Vec2 goal = target + lookAhead;
    // Frame-rate independent exponential smoothing.
    m_center = lerp(m_center, goal, smoothFactor(9.f, dt));
    m_kick = lerp(m_kick, Vec2{}, smoothFactor(14.f, dt));
    m_trauma = std::max(0.f, m_trauma - dt * 1.4f);
    rebuild();
}

void Camera::rebuild() {
    Vec2 c = m_center + m_kick;
    // Clamp to the map (centre the map if it is smaller than the view).
    const Vec2 half = m_size * 0.5f;
    c.x = m_worldSize.x > m_size.x ? std::clamp(c.x, half.x, m_worldSize.x - half.x) : m_worldSize.x * 0.5f;
    c.y = m_worldSize.y > m_size.y ? std::clamp(c.y, half.y, m_worldSize.y - half.y) : m_worldSize.y * 0.5f;

    float angle = 0.f;
    const float shake = m_trauma * m_trauma * m_shakeScale;
    if (shake > 0.0001f) {
        auto noise = [&](float f, float p) {
            return std::sin(m_time * f + p) * 0.6f + std::sin(m_time * f * 2.13f + p * 1.7f) * 0.4f;
        };
        c.x += noise(47.f, 0.f) * 16.f * shake;
        c.y += noise(53.f, 3.f) * 16.f * shake;
        angle = noise(41.f, 7.f) * 1.6f * shake;
    }
    m_view.setSize(m_size);
    m_view.setCenter(c);
    m_view.setRotation(sf::degrees(angle));
}

}  // namespace bzr::client

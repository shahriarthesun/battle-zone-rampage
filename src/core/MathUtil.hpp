#pragma once
#include <SFML/System/Vector2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bzr {

using Vec2 = sf::Vector2f;

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kTau = 6.28318530717959f;

inline float length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float lengthSq(Vec2 v) { return v.x * v.x + v.y * v.y; }
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline Vec2 normalizeOr(Vec2 v, Vec2 fallback = {1.f, 0.f}) {
    const float l = length(v);
    return l > 1e-6f ? v / l : fallback;
}
inline Vec2 fromAngle(float radians) { return {std::cos(radians), std::sin(radians)}; }
inline float angleOf(Vec2 v) { return std::atan2(v.y, v.x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }
inline float clamp01(float v) { return std::clamp(v, 0.f, 1.f); }
inline float sign(float v) { return v > 0.f ? 1.f : (v < 0.f ? -1.f : 0.f); }

// Shortest signed difference between two angles, in (-pi, pi].
inline float angleDiff(float from, float to) {
    float d = std::fmod(to - from, kTau);
    if (d > kPi) d -= kTau;
    if (d <= -kPi) d += kTau;
    return d;
}
inline float lerpAngle(float a, float b, float t) { return a + angleDiff(a, b) * t; }

// Move `current` toward `target` by at most `maxDelta`.
inline float approach(float current, float target, float maxDelta) {
    if (current < target) return std::min(current + maxDelta, target);
    return std::max(current - maxDelta, target);
}

inline bool isFinite(Vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); }

// Frame-rate independent exponential smoothing factor.
inline float smoothFactor(float sharpness, float dt) { return 1.f - std::exp(-sharpness * dt); }

}  // namespace bzr

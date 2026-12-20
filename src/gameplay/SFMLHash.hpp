#pragma once
#include <SFML/System.hpp>
#include <functional>

namespace std {
    template <>
    struct hash<sf::Vector2i> {
        std::size_t operator()(const sf::Vector2i& v) const noexcept {
            return (std::hash<int>()(v.x) ^ (std::hash<int>()(v.y) << 1));
        }
    };

    template <>
    struct equal_to<sf::Vector2i> {
        bool operator()(const sf::Vector2i& lhs, const sf::Vector2i& rhs) const noexcept {
            return lhs.x == rhs.x && lhs.y == rhs.y;
        }
    };
}

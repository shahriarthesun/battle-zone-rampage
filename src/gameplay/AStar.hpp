#pragma once
#include <vector>
#include <queue>
#include <unordered_map>
#include <SFML/System.hpp>
#include "SFMLHash.hpp"


class AStar {
public:
    AStar(const std::vector<std::vector<bool>>& collisionMap, int tileSize);

    std::vector<sf::Vector2i> findPath(const sf::Vector2i& start, const sf::Vector2i& goal);

private:
    const std::vector<std::vector<bool>>& map;
    int tileSize;
    int width, height;

    bool isWalkable(int x, int y) const;
    float heuristic(const sf::Vector2i& a, const sf::Vector2i& b) const;
};
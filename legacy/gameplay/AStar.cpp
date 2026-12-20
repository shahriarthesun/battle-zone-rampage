#include "AStar.hpp"
#include <queue>
#include <cmath>
#include <unordered_map>
#include <functional>
#include <algorithm>
AStar::AStar(const std::vector<std::vector<bool>>& collisionMap, int tileSize)
    : map(collisionMap), tileSize(tileSize) {
    height = map.size();
    width = map[0].size();
}

bool AStar::isWalkable(int x, int y) const {
    return x >= 0 && y >= 0 && x < width && y < height && !map[y][x];
}

float AStar::heuristic(const sf::Vector2i& a, const sf::Vector2i& b) const {
    int dx = std::abs(a.x - b.x);
    int dy = std::abs(a.y - b.y);
    return (dx + dy) + (1.414f - 2.f) * std::min(dx, dy);
}


std::vector<sf::Vector2i> AStar::findPath(const sf::Vector2i& start, const sf::Vector2i& goal) {
   auto cmp = [](const std::pair<float, sf::Vector2i>& a, const std::pair<float, sf::Vector2i>& b) {
    return a.first > b.first;  // min-heap based on priority (lower float = higher priority)
};

std::priority_queue<
    std::pair<float, sf::Vector2i>,
    std::vector<std::pair<float, sf::Vector2i>>,
    decltype(cmp)
> frontier(cmp);

    frontier.emplace(0.0f, start);

    std::unordered_map<sf::Vector2i, sf::Vector2i> cameFrom;
    std::unordered_map<sf::Vector2i, float> costSoFar;

    auto hash = [](const sf::Vector2i& v) {
        return std::hash<int>()(v.x) ^ std::hash<int>()(v.y);
    };

    cameFrom[start] = start;
    costSoFar[start] = 0;

    while (!frontier.empty()) {
        auto current = frontier.top().second;
        frontier.pop();

        if (current == goal)
            break;

                    std::vector<sf::Vector2i> directions = {
                { 1,  0}, {-1,  0}, { 0,  1}, { 0, -1},  // cardinal
                { 1,  1}, {-1, -1}, { 1, -1}, {-1,  1}   // diagonals
            };

            for (const auto& dir : directions) {
                sf::Vector2i next = current + dir;

                if (!isWalkable(next.x, next.y)) continue;

                // Prevent diagonal corner cutting
                if (std::abs(dir.x) == 1 && std::abs(dir.y) == 1) {
                    sf::Vector2i neighbor1(current.x + dir.x, current.y);
                    sf::Vector2i neighbor2(current.x, current.y + dir.y);
                    if (!isWalkable(neighbor1.x, neighbor1.y) || !isWalkable(neighbor2.x, neighbor2.y))
                        continue;
                }

                float moveCost = (dir.x == 0 || dir.y == 0) ? 1.f : 1.414f;
                float newCost = costSoFar[current] + moveCost;

                if (!costSoFar.count(next) || newCost < costSoFar[next]) {
                    costSoFar[next] = newCost;
                    float priority = newCost + heuristic(next, goal);
                    frontier.emplace(priority, next);
                    cameFrom[next] = current;
                }
            }

    }

    std::vector<sf::Vector2i> path;
    sf::Vector2i current = goal;
    while (current != start) {
        path.push_back(current);
        current = cameFrom[current];
    }
    std::reverse(path.begin(), path.end());
    return path;
}

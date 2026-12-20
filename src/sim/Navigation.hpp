#pragma once
// Navigation grid + A* for bots.
//
// Fighters can fly (jetpack), so the graph is the 8-connected set of cells a
// fighter fits in. Moving upward costs more (fuel), and cells far from any
// floor cost a little extra so bots prefer walking routes.
//
// Compared with the original implementation this uses flat arrays with a
// generation counter (no per-search allocation or hashing), bounds the search,
// and returns an empty path for unreachable goals instead of looping forever.

#include "sim/TileMap.hpp"

#include <cstdint>
#include <vector>

namespace bzr::sim {

class NavGrid {
public:
    void build(const TileMap& map);

    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }
    [[nodiscard]] int tileSize() const { return m_tileSize; }
    [[nodiscard]] bool walkable(int x, int y) const {
        if (x < 0 || y < 0 || x >= m_width || y >= m_height) return false;
        return m_walkable[static_cast<std::size_t>(y * m_width + x)] != 0;
    }
    [[nodiscard]] sf::Vector2i cellOf(Vec2 p) const {
        return {static_cast<int>(std::floor(p.x / static_cast<float>(m_tileSize))),
                static_cast<int>(std::floor(p.y / static_cast<float>(m_tileSize)))};
    }
    [[nodiscard]] Vec2 cellCenter(sf::Vector2i c) const {
        const float ts = static_cast<float>(m_tileSize);
        return {static_cast<float>(c.x) * ts + ts * 0.5f, static_cast<float>(c.y) * ts + ts * 0.5f};
    }
    // Nearest walkable cell within `radius` cells (Chebyshev rings).
    [[nodiscard]] bool nearestWalkable(sf::Vector2i& cell, int radius = 4) const;

    // Returns true and fills `out` (start excluded, goal included) on success.
    bool findPath(sf::Vector2i start, sf::Vector2i goal, std::vector<sf::Vector2i>& out,
                  int maxExpansions = 12000) const;

    // Statistics for profiling/tests.
    [[nodiscard]] int lastExpansions() const { return m_lastExpansions; }

private:
    int m_width = 0;
    int m_height = 0;
    int m_tileSize = 32;
    std::vector<std::uint8_t> m_walkable;
    std::vector<std::uint8_t> m_supported;  // has a floor within 3 cells below

    // A* scratch (mutable: searches do not change the grid itself)
    mutable std::vector<float> m_g;
    mutable std::vector<int> m_parent;
    mutable std::vector<std::uint32_t> m_visitGen;
    mutable std::vector<std::uint32_t> m_closedGen;
    mutable std::uint32_t m_generation = 0;
    mutable std::vector<std::pair<float, int>> m_heap;
    mutable int m_lastExpansions = 0;
};

}  // namespace bzr::sim

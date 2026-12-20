#include "sim/Navigation.hpp"

#include <algorithm>
#include <cmath>

namespace bzr::sim {

void NavGrid::build(const TileMap& map) {
    m_width = map.width();
    m_height = map.height();
    m_tileSize = map.tileSize();
    const std::size_t n = static_cast<std::size_t>(m_width * m_height);
    m_walkable.assign(n, 0);
    m_supported.assign(n, 0);
    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            if (map.isSolid(x, y)) continue;
            // A fighter (46 px tall) fits if it has one more free cell above or below.
            const bool fits = !map.isSolid(x, y - 1) || !map.isSolid(x, y + 1);
            if (!fits) continue;
            const std::size_t i = static_cast<std::size_t>(y * m_width + x);
            m_walkable[i] = 1;
            for (int d = 1; d <= 3; ++d) {
                if (map.isSolid(x, y + d)) {
                    m_supported[i] = 1;
                    break;
                }
            }
        }
    }
    m_g.assign(n, 0.f);
    m_parent.assign(n, -1);
    m_visitGen.assign(n, 0);
    m_closedGen.assign(n, 0);
    m_generation = 0;
}

bool NavGrid::nearestWalkable(sf::Vector2i& cell, int radius) const {
    if (walkable(cell.x, cell.y)) return true;
    for (int r = 1; r <= radius; ++r) {
        for (int dy = -r; dy <= r; ++dy) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                if (walkable(cell.x + dx, cell.y + dy)) {
                    cell = {cell.x + dx, cell.y + dy};
                    return true;
                }
            }
        }
    }
    return false;
}

bool NavGrid::findPath(sf::Vector2i start, sf::Vector2i goal, std::vector<sf::Vector2i>& out,
                       int maxExpansions) const {
    out.clear();
    m_lastExpansions = 0;
    if (m_width == 0) return false;
    if (!nearestWalkable(start) || !nearestWalkable(goal)) return false;
    if (start == goal) {
        out.push_back(goal);
        return true;
    }

    if (++m_generation == 0) {  // wrapped: reset stamps
        std::fill(m_visitGen.begin(), m_visitGen.end(), 0u);
        std::fill(m_closedGen.begin(), m_closedGen.end(), 0u);
        m_generation = 1;
    }
    const std::uint32_t gen = m_generation;
    const auto index = [this](int x, int y) { return y * m_width + x; };
    const auto heuristic = [&](int x, int y) {
        const float dx = static_cast<float>(std::abs(x - goal.x));
        const float dy = static_cast<float>(std::abs(y - goal.y));
        return (dx + dy) + (1.41421f - 2.f) * std::min(dx, dy);
    };
    const auto cmp = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; };

    m_heap.clear();
    const int startIdx = index(start.x, start.y);
    const int goalIdx = index(goal.x, goal.y);
    m_g[static_cast<std::size_t>(startIdx)] = 0.f;
    m_parent[static_cast<std::size_t>(startIdx)] = -1;
    m_visitGen[static_cast<std::size_t>(startIdx)] = gen;
    m_heap.emplace_back(heuristic(start.x, start.y), startIdx);

    static constexpr int dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
    bool found = false;
    while (!m_heap.empty()) {
        std::pop_heap(m_heap.begin(), m_heap.end(), cmp);
        const int cur = m_heap.back().second;
        m_heap.pop_back();
        const auto ucur = static_cast<std::size_t>(cur);
        if (m_closedGen[ucur] == gen) continue;
        m_closedGen[ucur] = gen;
        if (cur == goalIdx) {
            found = true;
            break;
        }
        if (++m_lastExpansions > maxExpansions) break;

        const int cx = cur % m_width;
        const int cy = cur / m_width;
        for (const auto& d : dirs) {
            const int nx = cx + d[0];
            const int ny = cy + d[1];
            if (!walkable(nx, ny)) continue;
            const bool diagonal = d[0] != 0 && d[1] != 0;
            if (diagonal && (!walkable(cx + d[0], cy) || !walkable(cx, cy + d[1]))) continue;  // no corner cutting
            const int ni = index(nx, ny);
            const auto uni = static_cast<std::size_t>(ni);
            if (m_closedGen[uni] == gen) continue;
            float step = diagonal ? 1.41421f : 1.f;
            if (d[1] < 0) step += 0.45f;           // climbing burns fuel
            if (!m_supported[uni]) step += 0.25f;  // prefer routes near floors
            const float ng = m_g[ucur] + step;
            if (m_visitGen[uni] != gen || ng < m_g[uni]) {
                m_visitGen[uni] = gen;
                m_g[uni] = ng;
                m_parent[uni] = cur;
                m_heap.emplace_back(ng + heuristic(nx, ny), ni);
                std::push_heap(m_heap.begin(), m_heap.end(), cmp);
            }
        }
    }
    if (!found) return false;

    // Reconstruct (bounded by grid size, so a corrupt chain can never hang).
    int cur = goalIdx;
    const int limit = m_width * m_height;
    for (int guard = 0; cur != startIdx && cur >= 0 && guard < limit; ++guard) {
        out.push_back({cur % m_width, cur / m_width});
        cur = m_parent[static_cast<std::size_t>(cur)];
    }
    if (cur != startIdx) {
        out.clear();
        return false;
    }
    std::reverse(out.begin(), out.end());
    return true;
}

}  // namespace bzr::sim

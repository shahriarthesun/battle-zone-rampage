#include "sim/Physics.hpp"

#include <cmath>
#include <limits>

namespace bzr::sim {

namespace {
constexpr float kEps = 0.01f;

inline int cellOf(float v, float ts) { return static_cast<int>(std::floor(v / ts)); }

bool anySolidInColumn(const TileMap& map, int tx, int ty0, int ty1) {
    for (int ty = ty0; ty <= ty1; ++ty)
        if (map.isSolid(tx, ty)) return true;
    return false;
}

bool anySolidInRow(const TileMap& map, int ty, int tx0, int tx1) {
    for (int tx = tx0; tx <= tx1; ++tx)
        if (map.isSolid(tx, ty)) return true;
    return false;
}
}  // namespace

bool boxOverlapsSolid(const TileMap& map, Vec2 center, Vec2 half) {
    const float ts = static_cast<float>(map.tileSize());
    const int x0 = cellOf(center.x - half.x + kEps, ts);
    const int x1 = cellOf(center.x + half.x - kEps, ts);
    const int y0 = cellOf(center.y - half.y + kEps, ts);
    const int y1 = cellOf(center.y + half.y - kEps, ts);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (map.isSolid(x, y)) return true;
    return false;
}

MoveResult moveBox(const TileMap& map, Vec2& c, Vec2& vel, Vec2 half, float dt) {
    MoveResult r;
    const float ts = static_cast<float>(map.tileSize());

    // ---- X axis
    const float dx = vel.x * dt;
    if (dx != 0.f) {
        const int y0 = cellOf(c.y - half.y + kEps, ts);
        const int y1 = cellOf(c.y + half.y - kEps, ts);
        if (dx > 0.f) {
            const float edge = c.x + half.x;
            const int start = cellOf(edge + kEps, ts);
            const int end = cellOf(edge + dx - kEps, ts);
            float newEdge = edge + dx;
            for (int tx = start; tx <= end; ++tx) {
                if (anySolidInColumn(map, tx, y0, y1)) {
                    newEdge = static_cast<float>(tx) * ts;
                    vel.x = 0.f;
                    r.hitRight = true;
                    break;
                }
            }
            c.x = std::max(c.x, newEdge - half.x);
        } else {
            const float edge = c.x - half.x;
            const int start = cellOf(edge - kEps, ts);
            const int end = cellOf(edge + dx + kEps, ts);
            float newEdge = edge + dx;
            for (int tx = start; tx >= end; --tx) {
                if (anySolidInColumn(map, tx, y0, y1)) {
                    newEdge = static_cast<float>(tx + 1) * ts;
                    vel.x = 0.f;
                    r.hitLeft = true;
                    break;
                }
            }
            c.x = std::min(c.x, newEdge + half.x);
        }
    }

    // ---- Y axis
    const float dy = vel.y * dt;
    if (dy != 0.f) {
        const int x0 = cellOf(c.x - half.x + kEps, ts);
        const int x1 = cellOf(c.x + half.x - kEps, ts);
        if (dy > 0.f) {
            const float edge = c.y + half.y;
            const int start = cellOf(edge + kEps, ts);
            const int end = cellOf(edge + dy - kEps, ts);
            float newEdge = edge + dy;
            for (int ty = start; ty <= end; ++ty) {
                if (anySolidInRow(map, ty, x0, x1)) {
                    newEdge = static_cast<float>(ty) * ts;
                    vel.y = 0.f;
                    r.hitFloor = true;
                    break;
                }
            }
            c.y = std::max(c.y, newEdge - half.y);
        } else {
            const float edge = c.y - half.y;
            const int start = cellOf(edge - kEps, ts);
            const int end = cellOf(edge + dy + kEps, ts);
            float newEdge = edge + dy;
            for (int ty = start; ty >= end; --ty) {
                if (anySolidInRow(map, ty, x0, x1)) {
                    newEdge = static_cast<float>(ty + 1) * ts;
                    vel.y = 0.f;
                    r.hitCeiling = true;
                    break;
                }
            }
            c.y = std::min(c.y, newEdge + half.y);
        }
    }
    return r;
}

MoveResult moveBoxSubstepped(const TileMap& map, Vec2& center, Vec2& vel, Vec2 half, float dt) {
    const float maxStep = static_cast<float>(map.tileSize()) * 0.45f;
    const float dist = std::max(std::fabs(vel.x), std::fabs(vel.y)) * dt;
    const int steps = std::max(1, static_cast<int>(std::ceil(dist / maxStep)));
    const float sub = dt / static_cast<float>(steps);
    MoveResult total;
    for (int i = 0; i < steps; ++i) {
        const MoveResult r = moveBox(map, center, vel, half, sub);
        total.hitLeft |= r.hitLeft;
        total.hitRight |= r.hitRight;
        total.hitCeiling |= r.hitCeiling;
        total.hitFloor |= r.hitFloor;
    }
    return total;
}

bool isGrounded(const TileMap& map, Vec2 center, Vec2 half) {
    const float ts = static_cast<float>(map.tileSize());
    const int x0 = cellOf(center.x - half.x + kEps, ts);
    const int x1 = cellOf(center.x + half.x - kEps, ts);
    const int y = cellOf(center.y + half.y + 1.0f, ts);
    return anySolidInRow(map, y, x0, x1);
}

RayHit raycastTiles(const TileMap& map, Vec2 from, Vec2 to) {
    RayHit hit;
    const float ts = static_cast<float>(map.tileSize());
    const Vec2 d = to - from;
    int x = cellOf(from.x, ts);
    int y = cellOf(from.y, ts);
    if (map.isSolid(x, y)) {
        hit.hit = true;
        hit.t = 0.f;
        hit.point = from;
        hit.normal = -normalizeOr(d);
        return hit;
    }
    const int endX = cellOf(to.x, ts);
    const int endY = cellOf(to.y, ts);
    const int stepX = d.x > 0.f ? 1 : (d.x < 0.f ? -1 : 0);
    const int stepY = d.y > 0.f ? 1 : (d.y < 0.f ? -1 : 0);
    constexpr float inf = std::numeric_limits<float>::infinity();
    const float tDeltaX = stepX != 0 ? ts / std::fabs(d.x) : inf;
    const float tDeltaY = stepY != 0 ? ts / std::fabs(d.y) : inf;
    float tMaxX = stepX > 0 ? ((static_cast<float>(x + 1) * ts - from.x) / d.x)
                 : stepX < 0 ? ((static_cast<float>(x) * ts - from.x) / d.x) : inf;
    float tMaxY = stepY > 0 ? ((static_cast<float>(y + 1) * ts - from.y) / d.y)
                 : stepY < 0 ? ((static_cast<float>(y) * ts - from.y) / d.y) : inf;

    // Bounded by the number of cells crossed (+ safety margin).
    const int maxIter = std::abs(endX - x) + std::abs(endY - y) + 4;
    for (int i = 0; i < maxIter; ++i) {
        if (x == endX && y == endY) break;
        float t;
        Vec2 normal;
        if (tMaxX < tMaxY) {
            t = tMaxX;
            x += stepX;
            tMaxX += tDeltaX;
            normal = {static_cast<float>(-stepX), 0.f};
        } else {
            t = tMaxY;
            y += stepY;
            tMaxY += tDeltaY;
            normal = {0.f, static_cast<float>(-stepY)};
        }
        if (t > 1.f) break;
        if (map.isSolid(x, y)) {
            hit.hit = true;
            hit.t = std::max(0.f, t);
            hit.point = from + d * hit.t;
            hit.normal = normal;
            return hit;
        }
    }
    hit.point = to;
    return hit;
}

bool segmentVsAabb(Vec2 from, Vec2 to, const Aabb& box, float& tEnter, Vec2* normal) {
    const Vec2 d = to - from;
    float tMin = 0.f;
    float tMax = 1.f;
    Vec2 n{0.f, 0.f};
    for (int axis = 0; axis < 2; ++axis) {
        const float o = axis == 0 ? from.x : from.y;
        const float dir = axis == 0 ? d.x : d.y;
        const float bmin = axis == 0 ? box.min.x : box.min.y;
        const float bmax = axis == 0 ? box.max.x : box.max.y;
        if (std::fabs(dir) < 1e-8f) {
            if (o < bmin || o > bmax) return false;
            continue;
        }
        float t1 = (bmin - o) / dir;
        float t2 = (bmax - o) / dir;
        float sideSign = -1.f;
        if (t1 > t2) {
            std::swap(t1, t2);
            sideSign = 1.f;
        }
        if (t1 > tMin) {
            tMin = t1;
            n = axis == 0 ? Vec2{sideSign, 0.f} : Vec2{0.f, sideSign};
        }
        tMax = std::min(tMax, t2);
        if (tMin > tMax) return false;
    }
    tEnter = tMin;
    if (normal) *normal = n;
    return true;
}

bool findFreeSpot(const TileMap& map, Vec2& center, Vec2 half, float maxRadius) {
    if (!boxOverlapsSolid(map, center, half)) return true;
    const float step = 4.f;
    for (float r = step; r <= maxRadius; r += step) {
        // Prefer pushing upward first (most common case: sunk into the floor).
        const Vec2 dirs[] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}, {-0.7f, -0.7f}, {0.7f, -0.7f}, {-0.7f, 0.7f}, {0.7f, 0.7f}};
        for (const Vec2& dir : dirs) {
            const Vec2 candidate = center + dir * r;
            if (!boxOverlapsSolid(map, candidate, half)) {
                center = candidate;
                return true;
            }
        }
    }
    return false;
}

}  // namespace bzr::sim

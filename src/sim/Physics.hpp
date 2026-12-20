#pragma once
// Grid physics: swept axis-separated AABB movement, DDA ray casts and
// segment/box tests. Every query touches only the cells it overlaps, so cost
// is independent of how many solid tiles the map has.

#include "sim/TileMap.hpp"

namespace bzr::sim {

struct Aabb {
    Vec2 min;
    Vec2 max;
    static Aabb fromCenter(Vec2 c, Vec2 half) { return {c - half, c + half}; }
    [[nodiscard]] bool overlaps(const Aabb& o) const {
        return min.x < o.max.x && max.x > o.min.x && min.y < o.max.y && max.y > o.min.y;
    }
    [[nodiscard]] bool contains(Vec2 p) const { return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y; }
    [[nodiscard]] Vec2 center() const { return (min + max) * 0.5f; }
};

struct MoveResult {
    bool hitLeft = false;
    bool hitRight = false;
    bool hitCeiling = false;
    bool hitFloor = false;
};

[[nodiscard]] bool boxOverlapsSolid(const TileMap& map, Vec2 center, Vec2 half);

// Moves a box by vel*dt, stopping at solid tiles (velocity on the blocked
// axis is zeroed). Displacement per call must stay below one tile; callers
// sub-step if needed (moveBoxSubstepped does this for you).
MoveResult moveBox(const TileMap& map, Vec2& center, Vec2& vel, Vec2 half, float dt);
MoveResult moveBoxSubstepped(const TileMap& map, Vec2& center, Vec2& vel, Vec2 half, float dt);

// True if the box is resting on solid ground (probe 1px below).
[[nodiscard]] bool isGrounded(const TileMap& map, Vec2 center, Vec2 half);

struct RayHit {
    bool hit = false;
    float t = 1.f;  // fraction of the segment travelled
    Vec2 point;
    Vec2 normal;
};

[[nodiscard]] RayHit raycastTiles(const TileMap& map, Vec2 from, Vec2 to);
[[nodiscard]] inline bool lineOfSight(const TileMap& map, Vec2 a, Vec2 b) { return !raycastTiles(map, a, b).hit; }

// Segment vs box; returns entry fraction in [0,1] when the segment hits.
[[nodiscard]] bool segmentVsAabb(Vec2 from, Vec2 to, const Aabb& box, float& tEnter, Vec2* normal = nullptr);

// Finds the nearest free position for a box (spiral search). Returns false if
// none is found within maxRadius; `center` is left unchanged in that case.
bool findFreeSpot(const TileMap& map, Vec2& center, Vec2 half, float maxRadius = 160.f);

}  // namespace bzr::sim

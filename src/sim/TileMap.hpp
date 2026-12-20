#pragma once
// Tiled (JSON export) map: tile layers for rendering, a solid grid for
// collision, and gameplay entities (spawns, pickups, jump pads, ...).
// Pure data: rendering lives in client/MapRenderer.

#include "sim/Common.hpp"

#include <SFML/Graphics/Rect.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace bzr::sim {

inline constexpr std::uint32_t kGidFlipH = 0x80000000u;
inline constexpr std::uint32_t kGidFlipV = 0x40000000u;
inline constexpr std::uint32_t kGidFlipD = 0x20000000u;
inline constexpr std::uint32_t kGidMask = 0x1FFFFFFFu;

struct TileLayer {
    std::string name;
    bool visible = true;
    float opacity = 1.f;
    std::vector<std::uint32_t> gids;  // width*height, raw (with flip flags)
};

struct Tileset {
    std::uint32_t firstGid = 1;
    int columns = 1;
    int tileWidth = 32;
    int tileHeight = 32;
    int tileCount = 0;
    std::string image;  // as written in the map file
};

struct SpawnPoint {
    Vec2 pos;  // fighter centre
    Team team = Team::None;
};

struct PickupSpot {
    Vec2 pos;  // item centre
    PickupType type = PickupType::Health;
};

struct JumpPad {
    sf::FloatRect area;
    float strength = 1.f;  // multiplier on move.jumpPadSpeed
};

struct PlatformDef {
    Vec2 start;   // top-left at phase 0
    Vec2 end;     // top-left at phase 0.5
    Vec2 size;
    float period = 6.f;
    float phase = 0.f;  // 0..1
};

struct HazardZone {
    sf::FloatRect area;
    float damagePerSecond = 25.f;
};

class TileMap {
public:
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    // Builds a map from an ASCII grid ('#' solid, '.' empty). Used by tests.
    void loadFromAscii(const std::vector<std::string>& rows, int tileSize = 32);

    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }
    [[nodiscard]] int tileSize() const { return m_tileSize; }
    [[nodiscard]] Vec2 worldSize() const {
        return {static_cast<float>(m_width * m_tileSize), static_cast<float>(m_height * m_tileSize)};
    }
    [[nodiscard]] const std::string& name() const { return m_name; }
    void setName(std::string n) { m_name = std::move(n); }

    // Out-of-bounds counts as solid, which keeps everything inside the map.
    [[nodiscard]] bool isSolid(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= m_width || ty >= m_height) return true;
        return m_solid[static_cast<std::size_t>(ty * m_width + tx)] != 0;
    }
    [[nodiscard]] bool isSolidAt(Vec2 p) const {
        return isSolid(static_cast<int>(std::floor(p.x / static_cast<float>(m_tileSize))),
                       static_cast<int>(std::floor(p.y / static_cast<float>(m_tileSize))));
    }
    [[nodiscard]] const std::vector<std::uint8_t>& solidGrid() const { return m_solid; }
    [[nodiscard]] int solidCount() const;

    [[nodiscard]] const std::vector<TileLayer>& layers() const { return m_layers; }
    [[nodiscard]] const std::vector<Tileset>& tilesets() const { return m_tilesets; }
    [[nodiscard]] const Tileset* tilesetFor(std::uint32_t gid) const;

    [[nodiscard]] const std::vector<SpawnPoint>& spawns() const { return m_spawns; }
    [[nodiscard]] const std::vector<PickupSpot>& pickups() const { return m_pickups; }
    [[nodiscard]] const std::vector<JumpPad>& jumpPads() const { return m_jumpPads; }
    [[nodiscard]] const std::vector<Vec2>& barrels() const { return m_barrels; }
    [[nodiscard]] const std::vector<PlatformDef>& platforms() const { return m_platforms; }
    [[nodiscard]] const std::vector<HazardZone>& hazards() const { return m_hazards; }

    // Cells where a fighter can stand: two free cells with solid ground below.
    [[nodiscard]] std::vector<Vec2> standablePositions() const;

private:
    void generateMissingEntities();

    std::string m_name;
    int m_width = 0;
    int m_height = 0;
    int m_tileSize = 32;
    std::vector<std::uint8_t> m_solid;
    std::vector<TileLayer> m_layers;
    std::vector<Tileset> m_tilesets;
    std::vector<SpawnPoint> m_spawns;
    std::vector<PickupSpot> m_pickups;
    std::vector<JumpPad> m_jumpPads;
    std::vector<Vec2> m_barrels;
    std::vector<PlatformDef> m_platforms;
    std::vector<HazardZone> m_hazards;
};

PickupType pickupTypeFromName(const std::string& name, bool* ok = nullptr);

}  // namespace bzr::sim

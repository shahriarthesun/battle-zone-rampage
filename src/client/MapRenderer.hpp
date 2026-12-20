#pragma once
// Static tile geometry baked once into 16x16-tile chunks (one vertex array
// each); only chunks overlapping the view are drawn. Also draws the parallax
// backdrop and animated map features (jump pads, hazards).

#include "core/MathUtil.hpp"
#include "sim/TileMap.hpp"

#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <memory>
#include <string>
#include <vector>

namespace sf {
class RenderTarget;
class View;
}  // namespace sf

namespace bzr::client {

class MapRenderer {
public:
    void build(const sim::TileMap& map, const std::string& tilesetPath, const std::string& backgroundPath);
    void drawBackground(sf::RenderTarget& target, const sf::View& worldView) const;
    void drawTiles(sf::RenderTarget& target, const sf::View& view) const;
    void drawFeatures(sf::RenderTarget& target, const sf::View& view, float time) const;
    // Minimap image (1 pixel per tile), built from the collision grid.
    [[nodiscard]] const sf::Texture* minimap() const { return m_minimap.get(); }

private:
    struct Chunk {
        sf::FloatRect bounds;
        sf::VertexArray va{sf::PrimitiveType::Triangles};
    };
    const sim::TileMap* m_map = nullptr;
    const sf::Texture* m_tileset = nullptr;
    const sf::Texture* m_background = nullptr;
    std::vector<Chunk> m_chunks;
    std::unique_ptr<sf::Texture> m_minimap;
    Vec2 m_worldSize;
    sf::Color m_skyTop{28, 64, 128};
    sf::Color m_skyArt{110, 190, 235};  // colour of the backdrop art's top row
};

}  // namespace bzr::client

#ifndef MAPLOADER_HPP
#define MAPLOADER_HPP

#include <SFML/Graphics.hpp>
#include <tileson.hpp>

class MapLoader : public sf::Drawable {
public:MapLoader();
bool load(const std::string& mapFilePath, const std::string& tilesetImagePath, const std::string& backgroundImagePath);
    const std::vector<std::vector<bool>>& getCollisionMap() const;
    // MapLoader.hpp (add this to public section)
    const std::vector<sf::FloatRect>& getSolidTiles() const;
    std::vector<sf::FloatRect> m_preciseCollisionShapes;
std::vector<sf::ConvexShape> m_precisePolygons;

const std::vector<sf::FloatRect>& getPreciseRectCollisions() const;
const std::vector<sf::ConvexShape>& getPrecisePolygonCollisions() const;


private:
    virtual void draw(sf::RenderTarget& target, sf::RenderStates states) const override;
    std::vector<std::vector<bool>> m_collisionMap;
    sf::VertexArray m_vertices;
    sf::Texture m_tilesetTexture;
    std::vector<sf::FloatRect> m_solidTiles;
    std::vector<std::vector<bool>> collisionMap; 
    sf::Texture m_backgroundTexture;
    sf::Sprite m_backgroundSprite;


};

#endif // MAPLOADER_HPP
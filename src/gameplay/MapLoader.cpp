#include "MapLoader.hpp"
#include <iostream>
#include <fstream>
#include <algorithm>
#include "AStar.hpp"


bool MapLoader::load(const std::string& mapFilePath, const std::string& tilesetImagePath, const std::string& backgroundImagePath) {
    
    tson::Tileson parser;

    std::ifstream testFile(mapFilePath);
    if (!testFile) {
        std::cerr << "File not found at: " << mapFilePath << std::endl;
        return false;
    }
    std::unique_ptr<tson::Map> map = parser.parse(mapFilePath);
    

    if (map->getStatus() != tson::ParseStatus::OK) {
        std::cerr << "Failed to load TMX map!\n";
        return false;
    }
       if (!m_backgroundTexture.loadFromFile(backgroundImagePath)) {
    std::cerr << "Failed to load background image from: " << backgroundImagePath << "\n";
} else {
    m_backgroundSprite.setTexture(m_backgroundTexture,true);
    m_backgroundSprite.setPosition(sf::Vector2f(0.f, 0.f));

    sf::Vector2u textureSize = m_backgroundTexture.getSize();
    float scaleX = (map->getSize().x * map->getTileSize().x) / static_cast<float>(textureSize.x);
    float scaleY = (map->getSize().y * map->getTileSize().y) / static_cast<float>(textureSize.y);
    m_backgroundSprite.setScale(sf::Vector2f(scaleX, scaleY));
}

    if (!m_tilesetTexture.loadFromFile(tilesetImagePath)) {
        std::cerr << "Failed to load tileset image!\n";
        return false;
    }
    int width = map->getSize().x;
    int height = map->getSize().y;
    m_collisionMap = std::vector<std::vector<bool>>(height, std::vector<bool>(width, false));

// Iterate through all layers
for (const auto& layer : map->getLayers()) {
    if (layer.getType() == tson::LayerType::TileLayer) {
        const auto& data = layer.getData();  // Vector of tile GIDs
        int index = 0;

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                uint32_t tileId = data[index++];
                if (tileId == 0) continue;

                                tson::Tileset* tileset = map->getTilesetByGid(tileId);
                if (!tileset) continue;

                int localId = tileId - tileset->getFirstgid();
                tson::Tile* tile = tileset->getTile(localId); // ✅ Correct: get tile by localId from tileset
                if (tile && tile->getProperties().hasProperty("collidable") &&
                    tile->getProperties().getProperty("collidable")->getValue<bool>()) {
                    m_collisionMap[y][x] = true;
                }
            }
        }
    }
}





    int tileSize = map->getTileSize().x;
    int mapWidth = map->getSize().x;
    int mapHeight = map->getSize().y;

    m_vertices.setPrimitiveType(sf::PrimitiveType::Triangles);
    m_vertices.resize(mapWidth * mapHeight * 6);

    auto layer = map->getLayer("Tile Layer 1");
    if (!layer || layer->getType() != tson::LayerType::TileLayer) {
        std::cerr << "No valid tile layer found!\n";
        return false;
    }

    int index = 0;
    for (int y = 0; y < mapHeight; ++y) {
        for (int x = 0; x < mapWidth; ++x) {
            tson::Tile* tile = layer->getTileData(x, y);
            if (!tile) continue;

            int gid = tile->getGid();
            tson::Tileset* tileset = map->getTilesetByGid(gid);
            if (!tileset) continue;

            int localId = gid - tileset->getFirstgid();
            int columns = tileset->getColumns();
            tson::Vector2i tileSizeVec = tileset->getTileSize();
            int tu = localId % columns;
            int tv = localId / columns;

            sf::Vector2f texCoords(tu * tileSizeVec.x, tv * tileSizeVec.y);
            sf::Vector2f worldPos(x * tileSize, y * tileSize);

            // First triangle
            m_vertices[index + 0].position = worldPos;
            m_vertices[index + 0].texCoords = texCoords;
            m_vertices[index + 1].position = { worldPos.x + tileSize, worldPos.y };
            m_vertices[index + 1].texCoords = { texCoords.x + tileSizeVec.x, texCoords.y };
            m_vertices[index + 2].position = { worldPos.x + tileSize, worldPos.y + tileSize };
            m_vertices[index + 2].texCoords = { texCoords.x + tileSizeVec.x, texCoords.y + tileSizeVec.y };

            // Second triangle
            m_vertices[index + 3].position = worldPos;
            m_vertices[index + 3].texCoords = texCoords;
            m_vertices[index + 4].position = { worldPos.x + tileSize, worldPos.y + tileSize };
            m_vertices[index + 4].texCoords = { texCoords.x + tileSizeVec.x, texCoords.y + tileSizeVec.y };
            m_vertices[index + 5].position = { worldPos.x, worldPos.y + tileSize };
            m_vertices[index + 5].texCoords = { texCoords.x, texCoords.y + tileSizeVec.y };

            index += 6;

            // Collision property check
            tson::Tile* tilesetTile = tileset->getTile(localId);
            bool isCollidable = false;

// 1. Check the tile itself (from the layer)
auto tileProps = tile->getProperties();
if (tileProps.hasProperty("collidable") && tileProps.getProperty("collidable")->getValue<bool>()) {
    isCollidable = true;
}

// 2. Check the tileset tile definition (fallback)
if (!isCollidable) {
    if (tson::Tile* tilesetTile = tileset->getTile(localId)) {
        auto props = tilesetTile->getProperties();
        if (props.hasProperty("collidable") && props.getProperty("collidable")->getValue<bool>()) {
            isCollidable = true;
        }
    }
}

// Final collision tile registration
if (isCollidable) {
    m_solidTiles.emplace_back(
        sf::Vector2f(worldPos.x, worldPos.y),
        sf::Vector2f(static_cast<float>(tileSize), static_cast<float>(tileSize))
    );
}

        }
    }

if (auto* collisionLayer = map->getLayer("collisions"); collisionLayer && collisionLayer->getType() == tson::LayerType::ObjectGroup) {
    for (const auto& obj : collisionLayer->getObjects()) {
        if (obj.getObjectType() == tson::ObjectType::Rectangle) {
            sf::FloatRect rect(sf::Vector2f( obj.getPosition().x, obj.getPosition().y),sf::Vector2f( obj.getSize().x, obj.getSize().y));
            m_preciseCollisionShapes.push_back(rect);
        }
        else if (obj.getObjectType() == tson::ObjectType::Polygon) {
    const auto& points = obj.getPolygons();
    sf::ConvexShape shape;
    shape.setPointCount(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        shape.setPoint(i, sf::Vector2f(points[i].x + obj.getPosition().x, points[i].y + obj.getPosition().y));
    }
    shape.setPosition(sf::Vector2f(0, 0)); // already absolute
    shape.setFillColor(sf::Color(255, 0, 0, 150)); // <- Add this line
    m_precisePolygons.push_back(shape);
}

    }
    // std::cout << "Loaded " << m_preciseCollisionShapes.size() << " rectangles and " << m_precisePolygons.size() << " polygons from 'Collisions' layer.\n";
}


    return true;
    
}

void MapLoader::draw(sf::RenderTarget& target, sf::RenderStates states) const {
    target.draw(m_backgroundSprite,states);
    states.texture = &m_tilesetTexture;
    target.draw(m_vertices, states);

    // Optional: reset texture so shapes don't use it
    states.texture = nullptr;

    // Draw precise polygons
    for (const auto& poly : m_precisePolygons)
        target.draw(poly, states);

    // Optional: draw precise rectangles as semi-transparent overlays
    for (const auto& rect : m_preciseCollisionShapes) {
        sf::RectangleShape shape;
        shape.setPosition(sf::Vector2( rect.position.x, rect.position.y));
        shape.setSize(sf::Vector2f(rect.size.x, rect.size.y));
        shape.setFillColor(sf::Color(0, 255, 0, 100)); // translucent green
        target.draw(shape, states);
    }
}

const std::vector<std::vector<bool>>& MapLoader::getCollisionMap() const {
    return m_collisionMap;
}
// MapLoader.cpp (add at the bottom)
const std::vector<sf::FloatRect>& MapLoader::getSolidTiles() const {
    return m_solidTiles;
}
const std::vector<sf::FloatRect>& MapLoader::getPreciseRectCollisions() const {
    return m_preciseCollisionShapes;
}

const std::vector<sf::ConvexShape>& MapLoader::getPrecisePolygonCollisions() const {
    return m_precisePolygons;
}
MapLoader::MapLoader():m_backgroundSprite(m_backgroundTexture) {
    m_backgroundSprite.setTexture(m_backgroundTexture,true);
    // Leave sprite setup to the load() function
}



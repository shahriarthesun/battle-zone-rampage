#pragma once
#include <SFML/Graphics.hpp>

class Bullet {
private:
    static sf::Texture bulletTexture;  
    sf::Vector2f velocity;
    float speed;
    

public:
    Bullet(sf::Vector2f position, sf::Vector2f direction); // For normal use

Bullet(sf::Vector2f position, sf::Vector2f velocity, bool isRawVelocity);
        sf::Sprite sprite;
        
       bool checkCollisionInterpolated(const std::vector<sf::FloatRect>& solidTiles);
    int bulletID = -1;

    void update(float dt);
    void draw(sf::RenderWindow& window);

    sf::Vector2f getPosition() const;
    sf::Vector2f lastPosition;
    const sf::FloatRect getBounds() const;
    static bool loadTexture(const std::string& path); // Load texture once
};
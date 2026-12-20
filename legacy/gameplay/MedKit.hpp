#pragma once
#include <SFML/Graphics.hpp>

class MedKit {
public:
    MedKit(const sf::Vector2f& position);
    
    void draw(sf::RenderWindow& window) const;
    sf::FloatRect getBounds() const;
    bool isCollected() const;
    void collect();
    
private:
    sf::Sprite sprite;
    sf::Texture texture;
    bool collected = false;
};
#include "MedKit.hpp"
#include <iostream>
#include <SFML/Graphics.hpp>
MedKit::MedKit(const sf::Vector2f& position):sprite(texture) {
    // Load texture (relative path)
    if (!texture.loadFromFile("assets\\sprites\\effects\\Firstaid.png")) {
        std::cerr << "Failed to load medkit texture!\n";
    }
    sprite.setTexture(texture,true);
    sprite.setPosition(position);
    sprite.setOrigin({texture.getSize().x / 2.f, texture.getSize().y / 2.f}); // Center origin
}

void MedKit::draw(sf::RenderWindow& window) const {
    if (!collected) {
        window.draw(sprite);
    }
}

sf::FloatRect MedKit::getBounds() const {
    return sprite.getGlobalBounds();
}

bool MedKit::isCollected() const {
    return collected;
}

void MedKit::collect() {
    collected = true;
}
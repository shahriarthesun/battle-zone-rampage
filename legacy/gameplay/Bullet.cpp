#include "Bullet.hpp"
#include <cmath>
#include <iostream>
#include <SFML/Graphics/Rect.hpp>
#include <algorithm>

// Define the static texture
sf::Texture Bullet::bulletTexture;

bool Bullet::loadTexture(const std::string& path) {
    return bulletTexture.loadFromFile(path);
}
Bullet::Bullet(sf::Vector2f position, sf::Vector2f direction)
: sprite(bulletTexture), speed(600.0f), lastPosition(position) {
    sprite.setTexture(bulletTexture, true);
    sprite.setPosition(position);

    float scaleX = 12.f / bulletTexture.getSize().x;
    float scaleY = 12.f / bulletTexture.getSize().y;
    sprite.setScale(sf::Vector2f(scaleX, scaleY));

    sf::FloatRect bounds = sprite.getLocalBounds();
sprite.setOrigin({bounds.size.x / 2.f, bounds.size.y / 2.f});


    float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
    if (length != 0)
        direction /= length;

    velocity = direction * speed;

    // // 🔁 Rotate the sprite toward direction
    float angle = std::atan2(direction.y, direction.x) * 180.f / 3.14159265f;
    sprite.setRotation(sf::degrees(angle));
}

// New constructor: Multiplayer-safe (takes raw velocity)
Bullet::Bullet(sf::Vector2f position, sf::Vector2f velocity, bool isRawVelocity)
    : sprite(bulletTexture), speed(600.0f), lastPosition(position)
{
    sprite.setTexture(bulletTexture, true);
    sprite.setPosition(position);

    float scaleX = 12.f / bulletTexture.getSize().x;
    float scaleY = 12.f / bulletTexture.getSize().y;
    sprite.setScale(sf::Vector2(scaleX, scaleY));

    sf::FloatRect bounds = sprite.getLocalBounds();
   sprite.setOrigin({bounds.size.x / 2.f, bounds.size.y / 2.f});


    // Use raw velocity directly
    if (isRawVelocity){
        this->velocity = velocity;
    }
    else {
        // Normalize and apply speed
        float length = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        if (length != 0)
            velocity /= length;
        this->velocity = velocity * speed;
    }
}



void Bullet::update(float dt) {
    lastPosition = sprite.getPosition();
    sprite.move(velocity * dt);
}

void Bullet::draw(sf::RenderWindow& window) {
    window.draw(sprite);
}

sf::Vector2f Bullet::getPosition() const {
    return sprite.getPosition();
}

const sf::FloatRect Bullet::getBounds() const {
    return sprite.getGlobalBounds();
}

bool Bullet::checkCollisionInterpolated(const std::vector<sf::FloatRect>& solidTiles) {
    sf::Vector2f currentPos = sprite.getPosition();

    sf::FloatRect bulletLineBounds({std::min(lastPosition.x, currentPos.x),std::min(lastPosition.y, currentPos.y)},
        {std::abs(lastPosition.x - currentPos.x),
        std::abs(lastPosition.y - currentPos.y)} );

    bulletLineBounds.size.x = std::max(bulletLineBounds.size.x, 1.f);  // Ensure non-zero size
    bulletLineBounds.size.y = std::max(bulletLineBounds.size.y, 1.f);

    for (const auto& tile : solidTiles) {
        if (bulletLineBounds.findIntersection(tile)) {
            return true;
        }
    }
    return false;
}

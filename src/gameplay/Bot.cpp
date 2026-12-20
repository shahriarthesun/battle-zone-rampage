#include "Bot.hpp"
#include <random>
#include <iostream>
#include <algorithm>
#include <cmath>
#include "SoundManager.hpp"


// Constructor with texture
Bot::Bot(const sf::Texture& texture, sf::Vector2f scale, float moveSpeed, AStar* pathfinder)
    : sprite(texture), scale(scale), speed(moveSpeed), pathfinder(pathfinder), pathIndex(0) {
 
    sprite.setTexture(texture,true);
    sprite.setScale(scale);
    sprite.setOrigin(sf::Vector2f(sprite.getLocalBounds().size.x / 2.f, sprite.getLocalBounds().size.y/2.f));

    }

// Constructor with A* pathfinder


void Bot::update(float dt, const sf::Vector2f& playerPos, const std::vector<sf::FloatRect>& solidTiles,float currentTime) {
    updateHealth(currentTime);

    if (!isAlive) return;
    
    if (!pathfinder) return;

    // ---- PATHFINDING ----
    sf::Vector2i botTile(static_cast<int>(sprite.getPosition().x / 32), static_cast<int>(sprite.getPosition().y / 32));
    sf::Vector2i playerTile(static_cast<int>(playerPos.x / 32), static_cast<int>(playerPos.y / 32));

    pathRecomputeTimer += dt;
    bool shouldRecompute = currentPath.empty() || playerTile != currentPath.back();

    if (shouldRecompute && pathRecomputeTimer >= pathRecomputeCooldown) {
        currentPath = pathfinder->findPath(botTile, playerTile);
        pathIndex = 0;
        pathRecomputeTimer = 0.f;
    }

    if (pathIndex < currentPath.size()) {
        sf::Vector2f nextTilePos(currentPath[pathIndex].x * 32.f + 16.f, currentPath[pathIndex].y * 32.f + 16.f);
        sf::Vector2f direction = nextTilePos - sprite.getPosition();
        float distance = std::sqrt(direction.x * direction.x + direction.y * direction.y);

        if (distance < 2.f) {
            pathIndex++;
        } else {
            direction /= distance;
            sf::Vector2f movement = direction * speed * dt;

            // Move X
            sprite.move(sf::Vector2f(movement.x, 0.f));
            bool collidedX = false;
            for (const auto& solid : solidTiles) {
                if (sprite.getGlobalBounds().findIntersection(solid)) {
                    sprite.move(sf::Vector2f(-movement.x, 0.f));
                    collidedX = true;
                    break;
                }
            }

            // Move Y
            sprite.move(sf::Vector2f(0.f, movement.y));
            bool collidedY = false;
            for (const auto& solid : solidTiles) {
                if (sprite.getGlobalBounds().findIntersection(solid)) {
                    sprite.move(sf::Vector2f(0.f, -movement.y));
                    collidedY = true;
                    break;
                }
            }

            if (collidedX && collidedY) {
                pathIndex = currentPath.size();
                pathRecomputeTimer = pathRecomputeCooldown;
            }
        }
    }

    // ---- SHOOTING ----
    timeSinceLastShot += dt;
    shootAt({playerPos.x,playerPos.y-25.f});

    // ---- BULLET LOGIC ----
    for (auto it = bullets.begin(); it != bullets.end();) {
        it->update(dt);

        bool destroyed = false;

        // Bullet hits wall
        for (const auto& solid : solidTiles) {
            if (it->getBounds().findIntersection(solid)) {
                it = bullets.erase(it);
                destroyed = true;
                break;
            }
        }

        // Bullet hits player (you'll check this in game.cpp, not here)

        if (!destroyed) ++it;
    }

}
std::vector<Bullet>& Bot::getBullets() {
    return bullets;
}


void Bot::spawn(const std::vector<sf::FloatRect>& solidTiles,const sf::Vector2f& playerPos,const std::vector<Bot>& otherBots) {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> distX(0.f, 3200.f - sprite.getGlobalBounds().size.x);
    std::uniform_real_distribution<float> distY(0.f, 2240.f - sprite.getGlobalBounds().size.y);

    const int maxAttempts = 100;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        sf::Vector2f pos(distX(gen), distY(gen));
        sprite.setPosition(pos);
        sf::FloatRect bounds = sprite.getGlobalBounds();

        bool invalid = false;

        for (const auto& tile : solidTiles) {
            if (tile.findIntersection(bounds)) {
                invalid = true;
                break;
            }
        }

        if (!invalid) {
            sf::FloatRect playerBounds(sf::Vector2f(playerPos.x, playerPos.y),sf::Vector2f(sprite.getGlobalBounds().size.x,sprite.getGlobalBounds().size.y));
            if (playerBounds.findIntersection(bounds)) {
                invalid = true;
            }
        }

        if (!invalid) {
            for (const auto& other : otherBots) {
                if (&other != this && other.getBounds().findIntersection(bounds)) {
                    invalid = true;
                    break;
                }
            }
        }

        if (!invalid) {
            // std::cout << "Bot spawned at: " << pos.x << ", " << pos.y << "\n";
            return;
        }
    }

    std::cerr << "Bot spawn failed after max attempts — placed at (0,0)\n";
    sprite.setPosition({0.f, 0.f});
}
void Bot::setSoundManager(SoundManager* sm) {
    soundManager = sm;
}


void Bot::draw(sf::RenderWindow& window) const {
    window.draw(sprite);
}

void Bot::drawBullets(sf::RenderWindow& window) {
    for (auto& bullet : bullets)
        bullet.draw(window);
}

void Bot::shootAt(const sf::Vector2f& targetPosition) {
    if (timeSinceLastShot < shootCooldown)
        return;

    sf::Vector2f botPos = sprite.getPosition();
    sf::Vector2f direction = targetPosition - botPos;

    bullets.emplace_back(botPos, direction);
    // if (soundManager) soundManager->playSound("botShoot");

    timeSinceLastShot = 0.f;
}

sf::FloatRect Bot::getBounds() const {
    return sprite.getGlobalBounds();
}

sf::Vector2f Bot::getPosition() const {
    return sprite.getPosition();
}

bool Bot::isInPlayerView(const sf::View& view) const {
    sf::Vector2f viewTopLeft = view.getCenter() - view.getSize() / 2.f;
    sf::FloatRect viewBounds(viewTopLeft, view.getSize());
    auto intersection = viewBounds.findIntersection(sprite.getGlobalBounds());
    return intersection.has_value();
}
void Bot::takeDamage(float currentTime) {
    if (!isAlive) return;

    health--;
    if (soundManager) soundManager->playSound("botHit");

    lastDamageTime = currentTime;

    if (health <= 0) {
        isAlive = false;
            if (soundManager) soundManager->playSound("botDie");

        // std::cout << "Bot died!\n";
    }
}

void Bot::updateHealth(float currentTime) {
    if (!isAlive) return;

    if (currentTime - lastDamageTime >= 15.f && health < 3) {
        health++;
        lastDamageTime = currentTime; // reset clock
        // std::cout << "Bot healed to: " << health << "\n";
    }
}

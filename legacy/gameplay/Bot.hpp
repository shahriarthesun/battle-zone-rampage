#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include "Bullet.hpp"
#include "AStar.hpp"
class SoundManager; // forward declaration

class Bot {
public:
    Bot(const sf::Texture& texture, sf::Vector2f scale, float moveSpeed, AStar* pathfinder);
//  For pathfinding bots

    void update(float dt, const sf::Vector2f& playerPosition, const sf::View& playerView);
    void update(float dt, const sf::Vector2f& playerPos, const std::vector<sf::FloatRect>& solidTiles ,float currentTime);

    void spawn(const std::vector<sf::FloatRect>& solidTiles,
               const sf::Vector2f& playerPos,
               const std::vector<Bot>& otherBots);

    void draw(sf::RenderWindow& window) const;
    void drawBullets(sf::RenderWindow& window);

    void shootAt(const sf::Vector2f& targetPosition);

    sf::FloatRect getBounds() const;
    sf::Vector2f getPosition() const;
    bool isInPlayerView(const sf::View& view) const;
    std::vector<Bullet>& getBullets();  // non-const so we can erase
    float lastDamageTime = 0.f;
    bool isAlive = true;

    void takeDamage(float currentTime);  // New method
    bool checkAlive() const { return isAlive; }
    void updateHealth(float currentTime);  // For regeneration
void setSoundManager(SoundManager* sm);

private:
SoundManager* soundManager = nullptr;

    sf::Sprite sprite;
    sf::Vector2f scale;
    float speed;
    float shootCooldown = 0.5f;
    float timeSinceLastShot = 0.f;
    float pathRecomputeTimer = 0.f;
    float pathRecomputeCooldown = 0.5f; // Recalculate every 0.5s on failure

    std::vector<Bullet> bullets;

    AStar* pathfinder = nullptr;
    std::vector<sf::Vector2i> currentPath;
    int pathIndex = 0;
    int health = 3;

};

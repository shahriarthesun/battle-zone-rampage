#include <algorithm>
#include <SFML/Network.hpp>
#include "Player.hpp"
#include <iostream>
#include <random>
#include "Bot.hpp"
#include "NetworkTypes.hpp"
#include "SoundManager.hpp"


Player::Player(const std::vector<sf::FloatRect>& solidTiles) 
    : speed(200.0f), jumpStrength(500.0f), onGround(false), sprite(texture) {
            this->solidTiles = solidTiles; // ✅ store the tiles

        // sprite.setTexture(playerTexture, true);
    loadTexture();
    // std::cout << "HI this is a demo\n";
    
    sprite.setTexture(texture, true);
    sprite.setOrigin(sf::Vector2f(sprite.getLocalBounds().size.x / 2.f, sprite.getLocalBounds().size.y));


    // Random generator
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> distX(0.f, 4160.f - sprite.getGlobalBounds().size.x);
    std::uniform_real_distribution<float> distY(0.f, 2240.f - sprite.getGlobalBounds().size.y);

    const int maxAttempts = 100;
    bool placed = false;

    for (int i = 0; i < maxAttempts; ++i) {
        sf::Vector2f candidatePos(distX(gen), distY(gen));
        sprite.setPosition(candidatePos);
        sf::FloatRect playerBounds = sprite.getGlobalBounds();

        // Check if this position intersects any solid tile
        bool intersects = false;
        for (const auto& tile : solidTiles) {
            if (tile.findIntersection(playerBounds)) {
                intersects = true;
                break;
            }
        }

        if (!intersects) {
            placed = true;
            // std::cout << "Player spawned at valid position: " 
                    //   << candidatePos.x << ", " << candidatePos.y << "\n";
            break;
        }
    }

    if (!placed) {
        std::cerr << "Warning: Could not find valid spawn position. Defaulting to (0,0)\n";
        sprite.setPosition(sf::Vector2f(0.f, 0.f));
    }
}

Player::Player(const std::vector<sf::FloatRect>& solidTiles, const std::string& texturePath)
    : speed(200.0f), jumpStrength(500.0f), onGround(false), sprite(texture) {
    
    this->solidTiles = solidTiles;

    if (!texture.loadFromFile(texturePath)) {
        std::cerr << "Error: Failed to load player texture from: " << texturePath << "\n";
    } else {
        sprite.setTexture(texture, true);
    }

    sprite.setOrigin(sf::Vector2f(sprite.getLocalBounds().size.x/ 2.f, sprite.getLocalBounds().size.y));

    // spawn at valid location
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> distX(0.f, 4160.f - sprite.getGlobalBounds().size.x);
    std::uniform_real_distribution<float> distY(0.f, 2240.f - sprite.getGlobalBounds().size.y);

    const int maxAttempts = 100;
    bool placed = false;

    for (int i = 0; i < maxAttempts; ++i) {
        sf::Vector2f candidatePos(distX(gen), distY(gen));
        sprite.setPosition(candidatePos);
        sf::FloatRect playerBounds = sprite.getGlobalBounds();

        bool intersects = false;
        for (const auto& tile : solidTiles) {
            if (tile.findIntersection(playerBounds)) {
                intersects = true;
                break;
            }
        }

        if (!intersects) {
            placed = true;
            break;
        }
    }

    if (!placed) {
        std::cerr << "Warning: Could not find valid spawn position. Defaulting to (0,0)\n";
        sprite.setPosition(sf::Vector2f(0.f, 0.f));
    }
}

void Player::loadTexture() {
if (!texture.loadFromFile("assets\\sprites\\player\\player.png")) {
    std::cerr << "Error: Failed to load player texture!" << std::endl;
}
 else {
        // std::cout << "Loaded texture: " << texture.getSize().x << "x" << texture.getSize().y << std::endl;
    }
}

void Player::handleInput(sf::RenderWindow&window) {
    velocity.x = 0; 

    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::A) || sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Left)) {
        velocity.x -= speed;
    }

    
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::D) || sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Right)) {
        velocity.x += speed;
    }
     if (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Space) || sf::Mouse::isButtonPressed(sf::Mouse::Button::Left)) {
       sf::Vector2i mousePixel = sf::Mouse::getPosition(window);
    sf::Vector2f mouseWorld = window.mapPixelToCoords(mousePixel);

    shoot(mouseWorld);
    
    }

    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::W)) {
        isFlying=true;
    }
    else{
        isFlying=false;
    }
}

void Player::applyGravity(float dt) {
    const float gravity = 981.0f;
   if (isFlying) {
        // Apply upward thrust counteracting gravity
        velocity.y -= jetpackPower * dt;
        // std::cout << "Flying! Velocity.y = " << velocity.y << std::endl;
        // Optional: clamp upward speed to prevent infinite acceleration
        if (velocity.y < -400.f) {
            velocity.y = -400.f;
        }
    } else {
        // Apply gravity normally
        velocity.y += gravity * dt;
    }

    float groundLevel = 2240.f;
    float playerBottom = sprite.getPosition().y + sprite.getGlobalBounds().size.y;

    if (playerBottom >= groundLevel) {
        if (velocity.y > 0) { // Only snap if falling
            velocity.y = 0;
            onGround = true;
            sprite.setPosition(sf::Vector2f(sprite.getPosition().x, groundLevel));
        }
    } else {
        onGround = false; // In air
    }
}

void Player::update(float dt, sf::RenderWindow& window, const std::vector<sf::FloatRect>& solidTiles,const std::vector<sf::ConvexShape>& precisePolygons) {
    handleInput(window);      // Sets velocity.x based on input
    applyGravity(dt);         // Modifies velocity.y

    // Predict movement
   sf::Vector2f movement = velocity * dt;

// X-axis collision
sf::FloatRect nextX = sprite.getGlobalBounds();
nextX.position.x += movement.x;

for (const auto& tile : solidTiles) {
    if (tile.findIntersection(nextX)) {
        movement.x = 0;
        break;
    }
}

// Polygon collision check (after tile check)
for (const auto& poly : precisePolygons) {
    if (checkAABBvsPolygon(nextX, poly)) {
        movement.x = 0;
        break;
    }
}


// move X
sprite.move(sf::Vector2f(movement.x, 0));

// Y-axis collision
sf::FloatRect nextY = sprite.getGlobalBounds();
nextY.position.y += movement.y;
for (const auto& tile : solidTiles) {
    if (tile.findIntersection(nextY)) {
        movement.y = 0;
        velocity.y = 0;
        break;
    }
}

// Polygon collision check (after tile check)
for (const auto& poly : precisePolygons) {
    if (checkAABBvsPolygon(nextY, poly)) {
        movement.y = 0;
        velocity.y = 0;
        break;
    }
}

// move Y
sprite.move(sf::Vector2f(0, movement.y));


    // Clamp position
    const float windowWidth = 4160.0f;
    const float windowHeight = 2240.0f;

    sf::Vector2f position = sprite.getPosition();
    float playerWidth = sprite.getGlobalBounds().size.x;
    float playerHeight = sprite.getGlobalBounds().size.y;

    if (position.x < 0) {
        position.x = 0;
    } else if (position.x + playerWidth > windowWidth) {
        position.x = windowWidth - playerWidth;
    }

    if (position.y < 0) {
        position.y = 0;
        velocity.y = 0;
    } else if (position.y + playerHeight > windowHeight) {
        position.y = windowHeight - playerHeight;
        velocity.y = 0;
        onGround = true;
    }

    sprite.setPosition(position);
    float currentTime = healthClock.getElapsedTime().asSeconds();  // Use a clock you define in Player

    if (currentTime - lastDamageTime >= 15.f && health < 6) {
        health++;
        lastDamageTime = currentTime;
        // std::cout << "Player healed to: " << health << "\n";
    }
}

void Player::draw(sf::RenderWindow& window) {
    window.draw(sprite);
}
void Player::shoot(sf::Vector2f targetPosition) {
    if (fireClock.getElapsedTime().asSeconds() >= fireCooldown) {
        sf::Vector2f playerCenter = sprite.getPosition();
        playerCenter.x += sprite.getGlobalBounds().size.x / 2;
        playerCenter.y -= sprite.getGlobalBounds().size.y / 2;

        sf::Vector2f direction = targetPosition - playerCenter;

        float magnitude = std::sqrt(direction.x * direction.x + direction.y * direction.y);
        if (magnitude != 0.f)
            direction /= magnitude;
        else
            direction = {500.f, 0.f};  

        bullets.emplace_back(playerCenter, direction);
        if (soundManager) soundManager->playSound("playerShoot");

        newlyFiredBullets.push_back(bullets.back()); // Track for multiplayer

        fireClock.restart();
    }
    
}


void Player::updateBullets(float dt,std::vector<Bot>& bots, const std::vector<sf::FloatRect>& solidTiles, const sf::Vector2f& playerPos) {
    float currentTime = bulletClock.getElapsedTime().asSeconds();  

    for (auto it = bullets.begin(); it != bullets.end();) {
        it->update(dt);
        bool destroyed = false;

        // Check if it hits a bot
        for (auto& bot : bots) {
            if (bot.checkAlive() && it->getBounds().findIntersection(bot.getBounds())) {
                bot.takeDamage(currentTime);
                destroyed = true;

                // If bot died, respawn it
                if (!bot.checkAlive()) {
                    bot.spawn(solidTiles, playerPos, bots);
                }

                break; // Don't check other bots
            }
        }

        // Check wall collision
        if (!destroyed) {
    if (it->checkCollisionInterpolated(solidTiles)) {
        destroyed = true;
    }
}

        // Check out of bounds
        if (!destroyed) {
            sf::Vector2f pos = it->getPosition();
            if (pos.x < 0 || pos.x > 4160 || pos.y < 0 || pos.y > 2240) {
                destroyed = true;
            }
        }

        if (destroyed)
            it = bullets.erase(it);
        else
            ++it;
    }
}

void Player::drawBullets(sf::RenderWindow& window) {
    for (auto& bullet : bullets) {
        bullet.draw(window);
    }
}

const std::vector<Bullet>& Player::getBullets() const {
    return bullets;
}
sf::Vector2f Player::getPosition() const {
    return sprite.getPosition();
}

void Player::respawn(const std::vector<sf::FloatRect>& solidTiles) {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> distX(0.f, 4160.f - sprite.getGlobalBounds().size.x);
    std::uniform_real_distribution<float> distY(0.f, 2240.f - sprite.getGlobalBounds().size.y);

    const int maxAttempts = 100;
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        sf::Vector2f pos(distX(gen), distY(gen));
        sprite.setPosition(pos);
        
        bool valid = true;
        for (const auto& tile : solidTiles) {
            if (sprite.getGlobalBounds().findIntersection(tile)) {
                valid = false;
                break;
            }
        }

        if (valid) {
            health = 6; 
            return;
        }
    }

    std::cerr << "Player respawn failed after max attempts — placed at (0,0)\n";
    sprite.setPosition({0.f, 0.f});
    health = 6; // Reset even if fallback used
}


sf::FloatRect Player::getBounds() const {
    return sprite.getGlobalBounds();
}
void Player::takeDamage(float currentTime, const std::vector<sf::FloatRect>& solidTiles) {
    health--;
    lastDamageTime = currentTime;
    if (soundManager) soundManager->playSound("playerHit");
if (health <= 0 && soundManager) soundManager->playSound("playerDie");

    if (health <= 0) {
        // std::cout << "Player died\n";
        // respawn(solidTiles);
        
    }
}


void Player::updateHealth(float currentTime) {
    if (currentTime - lastDamageTime >= 15.f && health < 6) {
        health++;
        lastDamageTime = currentTime;
        // std::cout << "Player healed to: " << health << "\n";
    }
}
bool Player::checkAABBvsPolygon(const sf::FloatRect& aabb, const sf::ConvexShape& polygon) {
    // Step 1: Quick reject using bounding boxes
    if (!aabb.findIntersection(polygon.getGlobalBounds()))
        return false;

    // Step 2: Check if any corner of AABB is inside the polygon
    std::vector<sf::Vector2f> aabbCorners = {
        {aabb.position.x, aabb.position.y},
        {aabb.position.x + aabb.size.x, aabb.position.y},
        {aabb.position.x, aabb.position.y + aabb.size.y},
        {aabb.position.x + aabb.size.x, aabb.position.y + aabb.size.y}
    };

    for (const auto& corner : aabbCorners) {
        if (pointInConvexPolygon(corner, polygon))
            return true;
    }

    return false;
}
bool Player::pointInConvexPolygon(const sf::Vector2f& point, const sf::ConvexShape& polygon) {
    int count = polygon.getPointCount();
    for (int i = 0; i < count; ++i) {
        sf::Vector2f a = polygon.getTransform().transformPoint(polygon.getPoint(i));
        sf::Vector2f b = polygon.getTransform().transformPoint(polygon.getPoint((i + 1) % count));

        sf::Vector2f edge = b - a;
        sf::Vector2f toPoint = point - a;

        float cross = edge.x * toPoint.y - edge.y * toPoint.x;
        if (cross < 0)
            return false;
    }
    return true;
}

// sf::Texture Player::playerTexture;

// bool Player::loadTexture(const std::string& path) {
//     return playerTexture.loadFromFile(path);
// }

void Player::serialize(sf::Packet& packet) const {
PlayerState state;
    state.position = sprite.getPosition();
    state.health = health;
    state.isAlive = isAlive;
    // (optionally copy lastHitTime, respawnTime if you track them)
    state.serialize(packet);
}

bool Player::deserialize(sf::Packet& packet) {
    PlayerState state;
    if (!state.deserialize(packet))
        return false;
    sprite.setPosition(state.position);
    health = state.health;
    isAlive = state.isAlive;
    // (optionally copy lastHitTime, respawnTime if you track them)
    return true;
}


void Player::updateFromState(const PlayerState& state) {
    sprite.setPosition(state.position);
     health = state.health;
    isAlive = state.isAlive;
}


const std::vector<Bullet>& Player::getNewlyFiredBullets() const {
    return newlyFiredBullets;
}

void Player::clearNewlyFiredBullets() {
    newlyFiredBullets.clear();
}

void Player::setPosition(const sf::Vector2f& pos) {
    sprite.setPosition(pos);
}
void Player::setSoundManager(SoundManager* sm) {
    soundManager = sm;
}
void Player::collectMedKit() {
    health = 6; // Reset to full health
}
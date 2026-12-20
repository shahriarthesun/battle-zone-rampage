#pragma once
#include "Bullet.hpp"
#include <vector>
#include <SFML/Graphics.hpp>
#include "Bot.hpp"
#include "NetworkTypes.hpp"
#include "SoundManager.hpp"

class Player {
public:
    Player(const std::vector<sf::FloatRect>& solidTiles);
    Player(const std::vector<sf::FloatRect>& solidTiles, const std::string& texturePath);
    SoundManager* soundManager = nullptr;
    void collectMedKit();
    void handleInput(sf::RenderWindow&window);              
   void update(float dt, sf::RenderWindow& window, const std::vector<sf::FloatRect>& solidTiles,const std::vector<sf::ConvexShape>& precisePolygons);     
    void draw( sf :: RenderWindow & window);
    void applyGravity(float dt);      
    void shoot(sf::Vector2f targetPosition);
    void updateBullets(float dt, std::vector<Bot>& bots, const std::vector<sf::FloatRect>& solidTiles, const sf::Vector2f& playerPos);
    void drawBullets(sf::RenderWindow& window);
    const std::vector<Bullet>& getBullets() const;
    sf::Vector2f getPosition() const;
    void respawn(const std::vector<sf::FloatRect>& solidTiles);
    sf::FloatRect getBounds() const;
bool checkAABBvsPolygon(const sf::FloatRect& aabb, const sf::ConvexShape& polygon);
float lastDamageTime = 0.f;
void setSoundManager(SoundManager* sm);

void takeDamage(float currentTime, const std::vector<sf::FloatRect>& solidTiles);
void updateHealth(float currentTime);
sf::Clock bulletClock;
sf::Clock healthClock;
int health=6 ;
bool isAlive = true;
bool pointInConvexPolygon(const sf::Vector2f& point, const sf::ConvexShape& polygon);
// static sf::Texture playerTexture; 
// static bool loadTexture(const std::string& path);
const float healthRegenInterval = 15.f; // 15 seconds to regen 1 HP

void updateFromState(const PlayerState& state);
void serialize(sf::Packet& packet) const;
bool deserialize(sf::Packet& packet);
const std::vector<Bullet>& getNewlyFiredBullets() const;
void clearNewlyFiredBullets();
void setPosition(const sf::Vector2f& pos);
private:
      std::vector<sf::FloatRect> solidTiles;
    std::vector<Bullet> newlyFiredBullets;

    sf::Texture texture;              
    sf::Sprite sprite; 
    sf::Vector2f velocity;    
    float speed;
    float jumpStrength;   
    bool onGround;     
    float jetpackPower = 400.0f;
    bool isFlying=false;
    std::vector<Bullet> bullets;
    sf::Clock fireClock;
    float fireCooldown = 0.125f; 
    void loadTexture();             
    

};


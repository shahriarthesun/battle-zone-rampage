#pragma once
#include <SFML/Network.hpp>
#include <iostream>
enum class PacketType {
    AssignClientID,
    ClientPositionUpdate,
    AllPlayerStates,
    ClientJoined,
    ClientLeft,
    BulletFired ,
    BulletDestroyed,
    ClientSetName,
    GameOver  ,
    GameStart  
};

struct PlayerState {
    sf::Vector2f position;
    int health = 3;     // Player health
    bool isAlive = true; // Is player alive
    float lastHitTime = 0.f;
    float respawnTime = -1.f; 
    int kills = 0;
    int deaths = 0;
    std::string name;
    int textureID = 1;

    
    void serialize(sf::Packet& packet) const {
        packet << position.x << position.y << health << isAlive << lastHitTime << respawnTime << kills << deaths << name << textureID;
    }

    bool deserialize(sf::Packet& packet) {
        if (!(packet >> position.x >> position.y >> health >> isAlive >> lastHitTime >> respawnTime >> kills >> deaths >> name >> textureID)) {
            std::cout<<"failed to deserialize"<<std::endl;
            return false;
        }
        return true;
    }
};

struct BulletState {
    sf::Vector2f position;
    sf::Vector2f lastPosition; // 👈 NEW

    sf::Vector2f velocity;

    int shooterID;
    int bulletID=-1; 

    void serialize(sf::Packet& packet) const {
        packet << position.x << position.y << lastPosition.x << lastPosition.y
               << velocity.x << velocity.y 
               << shooterID << bulletID;
    }

    bool deserialize(sf::Packet& packet) {
        if(!(packet >> position.x >> position.y >> lastPosition.x >> lastPosition.y
                     >> velocity.x >> velocity.y 
                     >> shooterID >> bulletID)){
            return false;
        }
        return true;
    }
};


#pragma once
#include <SFML/Network.hpp>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <shared_mutex>
#include "NetworkTypes.hpp"
#include "MapLoader.hpp"  // Add this line
#include <iostream>
#include <atomic>

class Server {
public:
    Server(unsigned short port, int killLimit);
    void run();
    std::chrono::steady_clock::time_point lastBroadcast = std::chrono::steady_clock::now();
    void sendPacketToClient(sf::Packet& packet, int clientID);
    bool checkBulletCollision(const BulletState& bullet);
    std::map<int, BulletState> activeBullets;
void updateBullets(float dt) ;
void bulletUpdateLoop();
bool checkBulletCollisionSegment(const sf::Vector2f& from, const sf::Vector2f& to);
void checkBulletPlayerCollisions();
sf::Vector2f getRandomSpawnPoint();
std::unordered_map<int, float> lastHitTimes; // track for healing
mutable std::shared_mutex playerStatesMutex;
std::mutex clientsMutex;
int killLimit = 20; 
    bool gameOver = false;
  void stop();          // Add this
    void startGame();
    std::atomic<bool> running{true};
    std::atomic<bool> gameStarted{false};
private:
    sf::TcpListener listener;
    std::unordered_map<int, sf::TcpSocket*> clients;  // 🔁 Fix here
    std::unordered_map<int, PlayerState> playerStates;
    int nextClientID = 1;
    private:
    MapLoader m_mapLoader;                   // Add this line
    std::vector<sf::FloatRect> m_solidTiles; // Add this line
    
    void handleClient(sf::TcpSocket* client, int clientID);
    void broadcastPacket(sf::Packet& packet, int excludeID = -1);
};

#pragma once
#include <SFML/Network.hpp>
#include <map>
#include "Bullet.hpp"

#include "NetworkTypes.hpp"
#include "Player.hpp"
#include <mutex>
class Client {
public:
    int selectedTextureID = 1;  // ✅ add this field to class

    bool connect(const std::string& ip, unsigned short port);
    void run();
    void startMultiplayerGameLoop();

    PlayerState& getLocalPlayer();
    const std::map<int, PlayerState>& getOtherPlayers() const;
    std::map<int, std::vector<Bullet>> otherPlayersBullets;
int nextBulletID = 0;  // Add bullet counter
    std::map<int, Bullet> activeBullets;

mutable std::mutex stateMutex; // Protect access to player data
    PlayerState localPlayerState;

void setPlayerName(const std::string& name);
bool inGameOverScreen = false;

private:
    sf::TcpSocket socket;
    int clientID = -1;
    std::unique_ptr<Player> localPlayer;

    std::map<int, PlayerState> otherPlayers;

    void handleServer();
};

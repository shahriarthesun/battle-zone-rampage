#include "Client.hpp"
#include <iostream>
#include <thread>
#include <SFML/Graphics.hpp>
#include "MapLoader.hpp"
#include "Player.hpp"
#include <mutex>
bool Client::connect(const std::string& ip, unsigned short port) {
    auto resolved = sf::IpAddress::resolve(ip);
    if (!resolved.has_value()) {
        std::cerr << "[CLIENT] Invalid IP or hostname: " << ip << "\n";
        return false;
    }

    if (socket.connect(resolved.value(), port) != sf::Socket::Status::Done) {
        std::cerr << "[CLIENT] Failed to connect to server.\n";
        return false;
    }

    std::cout << "[CLIENT] Connected to server.\n";

    sf::Packet packet;
    if (socket.receive(packet) != sf::Socket::Status::Done) {
        std::cerr << "[CLIENT] Failed to receive ID packet from server.\n";
        return false;
    }

    int typeInt, id;
    packet >> typeInt >> id;
    if (static_cast<PacketType>(typeInt) != PacketType::AssignClientID) {
        std::cerr << "[CLIENT] Received unexpected packet type.\n";
        return false;
    }

    clientID = id;
    std::cout << "[CLIENT] Assigned ID: " << clientID << std::endl;

// Send name to server
sf::Packet namePacket;
namePacket << static_cast<int>(PacketType::ClientSetName) << localPlayerState.name;
if (socket.send(namePacket) != sf::Socket::Status::Done) {
    std::cerr << "[CLIENT] Failed to send name to server.\n";
}

sf::Packet texturePacket;
texturePacket << static_cast<int>(PacketType::ClientSetName) << localPlayerState.textureID;

if (socket.send(texturePacket) != sf::Socket::Status::Done) {
    std::cerr << "[CLIENT] Failed to send texture ID to server.\n";
}

    return true;
}

void Client::setPlayerName(const std::string& name) {
    localPlayerState.name = name;
}


void Client::handleServer() {
    while (true) {
        sf::Packet packet;
        sf::Socket::Status status;

        while (socket.receive(packet) == sf::Socket::Status::Done) {
            int typeInt;
         if (!(packet >> typeInt)) {
                std::cerr << "[CLIENT] Malformed packet (type missing).\n";
                continue;
            }
            PacketType type = static_cast<PacketType>(typeInt);


            if (type == PacketType::AllPlayerStates) {
                std::uint32_t count;
                packet >> count;
                // std::cout << "[CLIENT] Received player states: " << count << "\n";

                    std::lock_guard<std::mutex> lock(stateMutex);

                otherPlayers.clear();

                    for (std::uint32_t i = 0; i < count; ++i) {
                        
                    int id;
                    PlayerState state;

                    if (!(packet >> id)) {
                        std::cerr << "[CLIENT] Malformed packet (ID missing).\n";
                        break;
                    }

                    if (!state.deserialize(packet)) {
                        std::cerr << "[CLIENT] Malformed state packet.\n";
                        break;
                    }
                                   
                
                       if (id == clientID) {
            localPlayerState = state; // Server's state overrides local
        } else {
            otherPlayers[id] = state;
        }
                }
                 if (!packet.endOfPacket()) {
                        std::cerr << "[CLIENT] Malformed or incomplete packet received (ID only).\n";
                        break;
                    }

            } 
else if (type == PacketType::BulletFired) {
    BulletState bState;
    if (bState.deserialize(packet)) {
Bullet b(bState.position, bState.velocity, true);  // ✅ proper motion for other players' bullets

        b.bulletID = bState.bulletID;  
        bool exists = false;
        for (const auto& bullet : otherPlayersBullets[bState.shooterID]) {
            if (bullet.bulletID == bState.bulletID) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            otherPlayersBullets[bState.shooterID].push_back(b);
        }
    }
}


            
else if (type == PacketType::BulletDestroyed) {
    int destroyedBulletID;
    if (packet >> destroyedBulletID) {
        activeBullets.erase(destroyedBulletID);
        // std::cout << "[CLIENT] Bullet destroyed: ID = " << destroyedBulletID << "\n";

        for (auto& [playerID, bullets] : otherPlayersBullets) {
            bullets.erase(std::remove_if(bullets.begin(), bullets.end(),
                [destroyedBulletID](const Bullet& b) {
                    return b.bulletID == destroyedBulletID;
                }), bullets.end());
        }
    }
}
            
            else if (type == PacketType::GameOver) {
    std::cout << "[CLIENT] Game over received from server.\n";
    inGameOverScreen = true;
}

            
            else if (type == PacketType::ClientJoined) {
                int newID;
                packet >> newID;
                std::cout << "[CLIENT] Player " << newID << " joined.\n";
            } 
            
            else if (type == PacketType::ClientLeft) {
                int leftID;
                packet >> leftID;

                std::cout << "[CLIENT] Player " << leftID << " left.\n";
                otherPlayers.erase(leftID);
            }
                    packet.clear();
        } 

            if (status == sf::Socket::Status::Disconnected) {
            std::cerr << "[CLIENT] Disconnected from server.\n";
            break;
        } else if (status == sf::Socket::Status::Error) {
            std::cerr << "[CLIENT] Socket error occurred.\n";
            break;
        }
    }
     
}

PlayerState& Client::getLocalPlayer() {
    return localPlayerState;
}

const std::map<int, PlayerState>& Client::getOtherPlayers() const {
    return otherPlayers;
}

void Client::run() {
    std::thread(&Client::handleServer, this).detach();
    startMultiplayerGameLoop(); 
}



void Client::startMultiplayerGameLoop() {
    sf::RenderWindow window(sf::VideoMode({1067, 600}), "GAME-BZR Multiplayer");
    sf::View view(sf::Vector2f(0.f, 0.f), sf::Vector2f(1067.f, 600.f));
    window.setFramerateLimit(60);
    window.setView(view);

    const std::string playerTextures[4] = {
    "assets/sprites/player/player1s.png",
    "assets/sprites/player/player2s.png",
    "assets/sprites/player/player3s.png",
    "assets/sprites/player/player4s.png"
};



    MapLoader mapLoader;
    if (!mapLoader.load("assets\\maps\\mapu.json",
                        "assets\\maps\\mapspng1.png",
                        "assets\\background\\static.png")) {
        std::cerr << "Failed to load the map!" << std::endl;
        return;
    }
        auto solidTiles = mapLoader.getSolidTiles();
         
int textureID = std::clamp(localPlayerState.textureID, 1, 4);
std::string texturePath = playerTextures[textureID - 1];
localPlayer = std::make_unique<Player>(solidTiles, texturePath);


if (!Bullet::loadTexture("assets\\sprites\\weapons\\bullet1.png")) {
    std::cerr << "[CLIENT] Failed to load bullet texture!\n";
    return;
}



    std::vector<Bullet> myBullets;
    sf::Clock shootCooldown;

    sf::Clock frameClock;
    while (window.isOpen()) {
        while (const std::optional event = window.pollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                window.close();
            }
        }

        float dt = frameClock.restart().asSeconds();
        
{
    std::lock_guard<std::mutex> lock(stateMutex);
    localPlayer->updateFromState(localPlayerState); // update from state
}
localPlayer->update(dt, window, solidTiles,mapLoader.getPrecisePolygonCollisions()
);
const float SHOOT_COOLDOWN = 0.3f;

if (sf::Keyboard::isKeyPressed(sf::Keyboard::Scan::Space) && shootCooldown.getElapsedTime().asSeconds() > SHOOT_COOLDOWN ) {
sf::Vector2f playerPos = localPlayer->getPosition();
sf::FloatRect bounds = localPlayer->getBounds();
sf::Vector2f startPos = {
    playerPos.x + bounds.size.x / 2.f,
    playerPos.y - bounds.size.y * 0.25f
};
    sf::Vector2f mouseWorld = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    sf::Vector2f dir = mouseWorld - startPos;
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    if (length != 0) dir /= length;

    int bulletID = nextBulletID++;
    Bullet newBullet(startPos, dir * 600.f, true);
    newBullet.bulletID = bulletID;  

    
    activeBullets.emplace(bulletID, std::move(newBullet));

    sf::Packet bulletPacket;
    bulletPacket << static_cast<int>(PacketType::BulletFired);
BulletState state;
state.position = startPos;
state.lastPosition = startPos; // 👈 Important for collision check
state.velocity = dir * 600.f;  // Or any bullet speed you use
state.shooterID = clientID;
state.bulletID = bulletID;    state.serialize(bulletPacket);
    if (socket.send(bulletPacket) != sf::Socket::Status::Done) {
        std::cerr << "[CLIENT] Failed to send bullet to server.\n";
    }
    shootCooldown.restart();
}



        sf::Packet out;
        out << static_cast<int>(PacketType::ClientPositionUpdate);
        localPlayer->serialize(out);
    if (socket.send(out) != sf::Socket::Status::Done) {
        std::cerr << "[CLIENT] Failed to send position update to server.\n";
    }

        sf::Vector2f playerPos = localPlayer->getPosition();
        sf::Vector2f viewSize = view.getSize();
        sf::Vector2f halfSize = viewSize / 2.f;
        float mapWidth = 4160.f, mapHeight = 2240.f;
        sf::Vector2f clampedCenter = {
            std::clamp(playerPos.x, halfSize.x, mapWidth - halfSize.x),
            std::clamp(playerPos.y, halfSize.y, mapHeight - halfSize.y)
        };
        view.setCenter(clampedCenter);
        window.setView(view);

        window.clear();


        if (inGameOverScreen) {
    window.setView(window.getDefaultView());

    // Load font
    sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "[CLIENT] Failed to load font!\n";
        return;
    }

    // Build leaderboard vector
    std::vector<std::pair<std::string, PlayerState>> ranked;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        ranked.emplace_back(localPlayerState.name, localPlayerState);
        for (const auto& [id, state] : otherPlayers)
            ranked.emplace_back(state.name, state);
    }

    // Sort by kills descending
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return a.second.kills > b.second.kills;
    });

    // Draw heading
    sf::Text title(font, "Game Over - Leaderboard", 36);
    title.setFillColor(sf::Color::White);
    title.setOutlineColor(sf::Color::Black);
    title.setOutlineThickness(2.f);
    title.setPosition({300.f, 50.f});
    window.draw(title);

    // Draw each entry
    float y = 120.f;
    int rank = 1;
    for (const auto& [name, state] : ranked) {
        std::string line = std::to_string(rank) + ". " + name + " - Kills: " +
                           std::to_string(state.kills) + ", Deaths: " + std::to_string(state.deaths);
        sf::Text entry(font, line, 24);
        entry.setFillColor(sf::Color::White);
        entry.setOutlineColor(sf::Color::Black);
        entry.setOutlineThickness(1.f);
        entry.setPosition({200.f, y});
        window.draw(entry);
        y += 40.f;
        rank++;
    }

    window.display();
    continue; // Skip the rest of the game loop
}


        window.draw(mapLoader);

        if (!localPlayerState.isAlive) { // 👈 only show when dead
    float timeLeft = localPlayerState.respawnTime -
        std::chrono::duration<float>(std::chrono::steady_clock::now().time_since_epoch()).count();
    int secondsLeft = static_cast<int>(std::ceil(timeLeft));
    if (secondsLeft < 0) secondsLeft = 0;

    sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "[CLIENT] Failed to load font!\n";
        return;
    }

    std::string msg = "You died. Respawning in " + std::to_string(secondsLeft);
    sf::Text respawnText(font, sf::String(msg), 40);
    respawnText.setFillColor(sf::Color::Red);
    respawnText.setOutlineColor(sf::Color::Black);
    respawnText.setOutlineThickness(2.f);

    sf::FloatRect bounds = respawnText.getLocalBounds();
    respawnText.setOrigin({bounds.size.x / 2.f, bounds.size.y / 2.f});
    respawnText.setPosition(window.getView().getCenter());

    window.draw(respawnText);
}



if (localPlayerState.isAlive) {
    localPlayer->draw(window);
    sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "[CLIENT] Failed to load font!\n";
        return;
    }


    sf::Text localNameText(font, sf::String(localPlayerState.name), 16);
    localNameText.setFillColor(sf::Color::White);
    localNameText.setOutlineColor(sf::Color::Black);
    localNameText.setOutlineThickness(2.f);

    sf::Vector2f pos = localPlayer->getPosition();
    localNameText.setPosition({pos.x-20.f, pos.y - 50.f});

    window.draw(localNameText);
}

        for (auto it = activeBullets.begin(); it != activeBullets.end(); ) {
            it->second.update(dt);
            it->second.draw(window);
            sf::Vector2f pos = it->second.getPosition();
++it;

        }

        for (auto& [shooterID, bullets] : otherPlayersBullets) {
    for (auto it = bullets.begin(); it != bullets.end(); ) {
        it->update(dt);  
        auto pos = it->getPosition();
        if (pos.x > 4260 || pos.x < -100 || 
            pos.y > 2300 || pos.y < -100) {
            it = bullets.erase(it);
        } else {
            it->draw(window);
            ++it;
        }
    }
}

std::map<int, PlayerState> otherPlayersCopy;
{
    std::lock_guard<std::mutex> lock(stateMutex);
    otherPlayersCopy = otherPlayers;
}        
        for (const auto& [id, state] : otherPlayersCopy) {
             if (!state.isAlive)
        continue;
        int textureID = std::clamp(state.textureID, 1, 4);
        std::string path = playerTextures[textureID - 1];
        Player temp(solidTiles, path); // ✅ Use their selected texture


        temp.updateFromState(state);
        temp.draw(window);

            sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "[CLIENT] Failed to load font!\n";
        return;
    }

          std::string name = state.name.empty() ? "Player" + std::to_string(id) : state.name;

    sf::Text nameText(font, sf::String(name), 16);  // Same style as respawn text
    nameText.setFillColor(sf::Color::White);
    nameText.setOutlineColor(sf::Color::Black);
    nameText.setOutlineThickness(2.f);

    sf::Vector2f pos = temp.getPosition();
    nameText.setPosition({pos.x, pos.y - 20.f});  // 20px above sprite

    window.draw(nameText);
    }

    // 🖼️ Draw kill/death stats in top-left (below respawn message logic)
sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "[CLIENT] Failed to load font!\n";
        return;
    }


std::string stats = "Kills: " + std::to_string(localPlayerState.kills) +
                    "  Deaths: " + std::to_string(localPlayerState.deaths);

sf::Text statsText(font, sf::String(stats), 24);  // Smaller font size than respawn
statsText.setFillColor(sf::Color::White);
statsText.setOutlineColor(sf::Color::Black);
statsText.setOutlineThickness(2.f);
statsText.setPosition(window.mapPixelToCoords({10, 10}));  // View-relative position

window.draw(statsText);

window.setView(window.getDefaultView()); // Switch to screen-space for HUD

const float barWidth = 200.f;
const float barHeight = 20.f;
const float hpRatio = std::max(0.f, localPlayerState.health / 3.f);  // Assuming max HP is 3

sf::RectangleShape backBar;
backBar.setSize({barWidth, barHeight});
backBar.setFillColor(sf::Color(50, 50, 50));  // Dark gray
backBar.setPosition({window.getSize().x - barWidth - 20.f, 20.f});  // top-right with padding

sf::RectangleShape hpBar;
hpBar.setSize({barWidth * hpRatio, barHeight});
hpBar.setFillColor(sf::Color::Red);
hpBar.setPosition(backBar.getPosition());

window.draw(backBar);
window.draw(hpBar);
window.setView(view);
        window.display();
    }
}

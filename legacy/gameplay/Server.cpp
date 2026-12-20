#include "Server.hpp"
#include <iostream>
#include "algorithm"
#include <random> 
#include <sfml/Network.hpp>
#include <chrono>
Server::Server(unsigned short port,  int killLimit):m_mapLoader(), killLimit(killLimit) {
    if (!m_mapLoader.load(
        "assets\\maps\\mapu.json", 
        "assets\\maps\\mapspng1.png",
        "assets\\background\\static.jpg"
    )) {
        std::cerr << "[SERVER] Failed to load map!\n";
        exit(1);
    }
    m_solidTiles = m_mapLoader.getSolidTiles();
    std::ofstream tileDebug("tile_positions.txt");
for (const auto& tile : m_solidTiles) {
    tileDebug << "Tile at (" << tile.position.x << ", " << tile.position.y 
              << ") size (" << tile.size.x << ", " << tile.size.y << ")\n";
}
// std::cout << "[SERVER] Wrote tile positions to tile_positions.txt\n";f
    // std::cout << "[SERVER] Loaded " << m_solidTiles.size() << " solid tiles.\n";

if (listener.listen(port) != sf::Socket::Status::Done) {
    std::cerr << "Server failed to bind to port " << port << "\n";
}
    std::cout << "[SERVER] Listening on port " << port << std::endl;
}

void Server::run() {
    listener.setBlocking(false);
if (listener.listen(53000) != sf::Socket::Status::Done) {
    std::cerr << "[SERVER ERROR] Failed to bind to port 53000\n";
    return; // Exit early or handle appropriately
}


    std::thread([this]() {
        while (true) {
            checkBulletPlayerCollisions();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }).detach();

    std::thread(&Server::bulletUpdateLoop, this).detach();
    
    while (true) {
        auto* client = new sf::TcpSocket;
        if (listener.accept(*client) == sf::Socket::Status::Done) {
            client->setBlocking(false);
            int clientID = nextClientID++;
            clients[clientID] = client;
            playerStates[clientID] = {sf::Vector2( 0.f,0.f)};

            sf::Packet idPacket;
            idPacket << static_cast<int>(PacketType::AssignClientID) << clientID;
                if (client->send(idPacket) != sf::Socket::Status::Done) {
                    std::cerr << "Failed to send ID to client.\n";
                }

            sf::Packet joinPacket;
            joinPacket << static_cast<int>(PacketType::ClientJoined) << clientID;
            broadcastPacket(joinPacket, clientID);

            std::cout << "[SERVER] Client " << clientID << " connected." << std::endl;

            std::thread(&Server::handleClient, this, client, clientID).detach();
        } else {
            delete client;
        }

    }
}

void Server::handleClient(sf::TcpSocket* client, int clientID) {
    using namespace std::chrono;
auto now = steady_clock::now();
static constexpr auto broadcastInterval = milliseconds(50); 

bool shouldBroadcast = (now - lastBroadcast) >= broadcastInterval;

    while (true) {
        sf::Packet packet;
        sf::Socket::Status status = client->receive(packet);

        if (status == sf::Socket::Status::Done) {
            int typeInt;
            if (!(packet >> typeInt)) {
                    std::cerr << "[SERVER] Malformed packet received (type missing).\n";
                    continue;
                }

            
            PacketType type = static_cast<PacketType>(typeInt);

            if (type == PacketType::ClientPositionUpdate) {
                PlayerState state;
                if (state.deserialize(packet)) {
        std::lock_guard lock(playerStatesMutex);  // ✅ Lock before writing
        playerStates[clientID].position = state.position;
    }
                if (shouldBroadcast) {
                    sf::Packet out;
                    out << static_cast<int>(PacketType::AllPlayerStates);
                    std::shared_lock lock(playerStatesMutex);
                    out << static_cast<std::uint32_t>(playerStates.size());
                    for (const auto& [id, st] : playerStates) {
                        out << id;
                        st.serialize(out);
                    }
                    broadcastPacket(out);
                    lastBroadcast = now;
                }
            }

            else if (type == PacketType::ClientSetName) {
            std::string name;
            if (packet >> name) {
                std::lock_guard<std::shared_mutex> lock(playerStatesMutex);
                playerStates[clientID].name = name;
                std::cout << "[SERVER] Player " << clientID << " set name to: " << name << "\n";
            }

               sf::Packet next;
    if (client->receive(next) == sf::Socket::Status::Done) {
        int tid;
        next >> tid;
        if (tid >= 1 && tid <= 4) {
            playerStates[clientID].textureID = tid;
        }
    }
}




                else if (type == PacketType::BulletFired) {
                BulletState bState;

                if (bState.deserialize(packet)) {
                    // std::cout << "[SERVER] Received bullet at (" << bState.position.x << ", " << bState.position.y << ")\n"; 
                    activeBullets[bState.bulletID] = bState;

                    sf::Packet bulletPacket;
                    bulletPacket << static_cast<int>(PacketType::BulletFired);
                    bState.serialize(bulletPacket);
                    broadcastPacket(bulletPacket, clientID);
                }

            }

        }



        else if (status == sf::Socket::Status::Disconnected) {
            std::cout << "[SERVER] Client " << clientID << " disconnected (Disconnected).\n";
            break;
        }
        else if (status == sf::Socket::Status::Error) {
            std::cout << "[SERVER] Client " << clientID << " disconnected (Error).\n";
            break;
        }

        // sf::sleep(sf::milliseconds(10));
    }

    playerStates.erase(clientID);

    clients.erase(clientID);

    sf::Packet leavePacket;
    leavePacket << static_cast<int>(PacketType::ClientLeft) << clientID;
    broadcastPacket(leavePacket, clientID);

    client->disconnect();
    delete client;
}


void Server::broadcastPacket(sf::Packet& packet, int excludeID) {
        std::lock_guard<std::mutex> lock(clientsMutex);

    for (const auto& [id, client] : clients) {
        if (id == excludeID) continue;
        if (client->send(packet) != sf::Socket::Status::Done) {
            std::cerr << "[SERVER] Failed to send packet to client " << id << "\n";
        }
    }
}

void Server::sendPacketToClient(sf::Packet& packet, int clientID) {
    if (clients.find(clientID) != clients.end()) {
        sf::Socket::Status status = clients[clientID]->send(packet);
        if (status != sf::Socket::Status::Done) {
            std::cerr << "[SERVER] Failed to send packet to client " << clientID << "\n";
        }   
    }
}

void Server::updateBullets(float dt) {
    const float maxStep = 4.0f; // sub-step every 4 pixels

    for (auto it = activeBullets.begin(); it != activeBullets.end(); ) {
        auto& bullet = it->second;
        sf::Vector2f start = bullet.position;
        sf::Vector2f end = start + bullet.velocity * dt;

        sf::Vector2f delta = end - start;
        float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);

        // Skip if no movement
        if (distance == 0.f) {
            ++it;
            continue;
        }

        sf::Vector2f unit = delta / distance;
        bool destroyed = false;

        // Sub-step to avoid tunneling
        for (float moved = 0.f; moved < distance; moved += maxStep) {
            sf::Vector2f stepPos = start + unit * moved;
            sf::FloatRect bulletRect({stepPos.x - 3, stepPos.y - 3}, {6, 6});

            for (const auto& tile : m_solidTiles) {
                if (tile.findIntersection(bulletRect)) {
                    sf::Packet packet;
                    packet << static_cast<int>(PacketType::BulletDestroyed) << it->first;
                    broadcastPacket(packet);
                    it = activeBullets.erase(it);
                    destroyed = true;
                    goto NextBullet;
                }
            }
        }
        bullet.lastPosition = bullet.position;

        // Final move
        bullet.position = end;

        // Bounds check
        if (!destroyed && (bullet.position.x < -100 || bullet.position.x > 4060 ||
                           bullet.position.y < -100 || bullet.position.y > 2300)) {
            sf::Packet packet;
            packet << static_cast<int>(PacketType::BulletDestroyed) << it->first;
            broadcastPacket(packet);
            it = activeBullets.erase(it);
            destroyed = true;
        }

    NextBullet:
        if (!destroyed)
            ++it;
    }
}


void Server::bulletUpdateLoop() {
    sf::Clock clock;

    while (true) {
        float dt = std::min(clock.restart().asSeconds(), 0.05f); // max 50ms
        updateBullets(dt);

        sf::sleep(sf::milliseconds(1));  // Small sleep to avoid CPU overload
    }
}


bool Server::checkBulletCollisionSegment(const sf::Vector2f& from, const sf::Vector2f& to) {
    sf::Vector2f direction = to - from;
    float distance = std::sqrt(direction.x * direction.x + direction.y * direction.y);

    // Avoid division by zero
    if (distance == 0)
        return false;

    sf::Vector2f unit = direction / distance;

    // Sample every 0.5 pixels (higher precision)
    const float stepSize = 0.5f;

    for (float d = 0.f; d <= distance; d += stepSize) {
        sf::Vector2f sample = from + unit * d;
        sf::FloatRect bulletRect({sample.x - 3, sample.y - 3}, {6, 6}); // assuming bullet is 6x6

        for (const auto& tile : m_solidTiles) {
            if (tile.findIntersection(bulletRect)) {
                return true;
            }
        }
    }

    return false;
}

void Server::checkBulletPlayerCollisions() {
    std::unique_lock lock(playerStatesMutex);
    // Get current time in seconds
    auto now = std::chrono::steady_clock::now();
    float currentTime = std::chrono::duration<float>(now.time_since_epoch()).count();
    bool stateChanged = false;

    for (auto it = activeBullets.begin(); it != activeBullets.end(); ) {
    BulletState& bullet = it->second;
    bool bulletDestroyed = false;

    for (auto& [id, player] : playerStates) {
        if (!player.isAlive || bullet.shooterID == id)
            continue;

        sf::Vector2f from = bullet.lastPosition;
        sf::Vector2f to = bullet.position;
        sf::Vector2f dir = to - from;
        float distance = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        if (distance == 0.f) continue;

        sf::Vector2f unit = dir / distance;
        const float stepSize = 2.f;

        for (float d = 0.f; d <= distance; d += stepSize) {
            sf::Vector2f sample = from + unit * d;
            sf::FloatRect bulletRect({sample.x - 3, sample.y - 3}, {6.f, 6.f});
            sf::FloatRect playerRect({
                player.position.x - 39.f / 2.f,
                player.position.y - 55.f
            }, {
                39.f, 55.f
            });

            if (bulletRect.findIntersection(playerRect)) {
                player.health--;
                lastHitTimes[id] = currentTime;
                std::cout << "[SERVER] Player " << id << " hit! Health: " << player.health << "\n";

                sf::Packet destroyPacket;
                destroyPacket << static_cast<int>(PacketType::BulletDestroyed) << bullet.bulletID;
                broadcastPacket(destroyPacket);
                it = activeBullets.erase(it); // ✅ safely erase, no ++it needed
                bulletDestroyed = true;
                stateChanged = true;

                if (player.health <= 0 && player.respawnTime < 0.f) {
                    std::cout << "[SERVER] Player " << id << " died.\n";
                    player.isAlive = false;
                    player.respawnTime = currentTime + 5.f;
                    player.deaths++;
                    playerStates[bullet.shooterID].kills++;
                    if (!gameOver && playerStates[bullet.shooterID].kills >= killLimit) {
                        std::cout << "[SERVER] Player " << bullet.shooterID << " reached " << killLimit << " kills! Game Over.\n";
                        sf::Packet gameOverPacket;
                        gameOverPacket << static_cast<int>(PacketType::GameOver);
                        broadcastPacket(gameOverPacket);
                        gameOver = true;
                    }
                }
                break; // ✅ break inner loop
            }
        }

        if (bulletDestroyed) break;
    }

    if (!bulletDestroyed)
        ++it; // ✅ only advance when not erased
}


    // Healing after 10s
    for (auto& [id, player] : playerStates) {
        if (!player.isAlive || player.health >= 3) continue;

        float lastHit = lastHitTimes[id];
        if (currentTime - lastHit >= 10.f) {
            player.health++;
            lastHitTimes[id] = currentTime;
            std::cout << "[SERVER] Player " << id << " healed to " << player.health << "\n";

            // Sync healing
            sf::Packet updatePacket;
            updatePacket << static_cast<int>(PacketType::AllPlayerStates)
                         << static_cast<uint32_t>(playerStates.size());
            for (auto& [pid, p] : playerStates){
                updatePacket << pid;
                 p.serialize(updatePacket);
            }
            broadcastPacket(updatePacket);
        }
    }
    for (auto& [id, player] : playerStates) {
    if (!player.isAlive && player.respawnTime > 0.f && currentTime >= player.respawnTime) {
        std::cout << "[SERVER] Respawning player " << id << "...\n";
        player.position = getRandomSpawnPoint();
        player.health = 3;
        player.isAlive = true;
        player.respawnTime = -1.f; // Reset timer
        stateChanged = true;
    }
}

    if (stateChanged) {
        sf::Packet updatePacket;
        updatePacket << static_cast<int>(PacketType::AllPlayerStates)
                    << static_cast<uint32_t>(playerStates.size());
        for (auto& [pid, p] : playerStates) {
            updatePacket << pid;
            p.serialize(updatePacket);
        }
        broadcastPacket(updatePacket);
    }
}
sf::Vector2f Server::getRandomSpawnPoint() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_real_distribution<float> distX(0.f, 4160.f);
    static std::uniform_real_distribution<float> distY(0.f, 2240.f);

    for (int attempts = 0; attempts < 1000; ++attempts) {
        sf::Vector2f pos = { distX(gen), distY(gen) };
        sf::FloatRect playerRect({pos.x - 30.f, pos.y - 28.5f}, {60, 57}); 

        bool collides = false;
        for (const auto& tile : m_solidTiles) {
            if (tile.findIntersection(playerRect)) {
                collides = true;
                break;
            }
        }

        if (!collides) {
            return pos; // ✅ Valid, open space
        }
    }

    std::cerr << "[SERVER] Warning: could not find open respawn spot after 100 tries!\n";
    return {150.f, 150.f}; // fallback safe zone
}

void Server::stop() {
    running = false;
    listener.close();  // Close the listener to unblock accept()
}

void Server::startGame() {
    gameStarted = true;

    // Broadcast game start to all connected clients
    for (auto& [id, client] : clients) {
        sf::Packet packet;
        packet << static_cast<int>(PacketType::GameStart);
client->send(packet);  // ✅ Right: use pointer to call method
    }
}

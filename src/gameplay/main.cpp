
#include <SFML/Graphics.hpp>
#include "Client.hpp"
#include "Server.hpp"
#include "NetworkTypes.hpp"
#include <iostream>
#include "Player.hpp"
#include "MapLoader.hpp"
#include <algorithm>
#include "Bot.hpp"
#include <SFML/Graphics/Rect.hpp>
#include "AStar.hpp"
#include <random>
#include <SFML/Network/IpAddress.hpp>
#include <thread>
#include <sstream>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Text.hpp>
#include <iomanip>
#include <TGUI/TGUI.hpp>
#include "MainMenuScreen.hpp"
#include "SoloSetupScreen.hpp"
#include "MultiplayerModeScreen.hpp"
#include "HostSetupScreen.hpp"
#include "ClientSetupScreen.hpp"
#include "ClientConnectScreen.hpp"
#include "SettingsScreen.hpp"
#include "AboutScreen.hpp"
#include "WaitingScreen.hpp"
#include "MedKit.hpp"
bool runSinglePlayer(int selectedPlayer, int matchMinutes ,MainMenuScreen& mainMenu)
 {
    sf::Font font;
    if (!font.openFromFile("assets\\fonts\\arial.ttf")) {
        std::cerr << "Failed to load font!\n";
        return false;
    }

    const std::string playerTextures[4] = {
        "assets/sprites/player/player1s.png",
        "assets/sprites/player/player2s.png",
        "assets/sprites/player/player3s.png",
        "assets/sprites/player/player4s.png"
    };

    SoundManager soundManager;
    soundManager.loadSounds();

    std::cout << "Choose your player (1-4): ";
    
    if (selectedPlayer < 1 || selectedPlayer > 4) selectedPlayer = 1;

    std::cout << "Enter match duration (minutes, between 3 and 20): ";
    int minutes=matchMinutes;
    
    if (minutes < 3) minutes = 3;
    if (minutes > 20) minutes = 20;
    int matchTimerSeconds = minutes * 60;

    sf::Clock matchClock;
    bool timerStarted = true;

    sf::RenderWindow window(sf::VideoMode({1067, 600}), "GAME-BZR");
    sf::View view(sf::Vector2f(0.f, 0.f), sf::Vector2f(1067.f, 600.f));
    window.setView(view);
    window.setFramerateLimit(60);
    
    bool isPaused = false;
    sf::Text pauseMenu(font, sf::String(
        "GAME PAUSED\n\n"
        "[R] Resume\n"
        "[N] New Game\n"
        "[Q] Quit"), 40);
    pauseMenu.setFillColor(sf::Color::White);
    pauseMenu.setPosition({ 300.f, 150.f });

    int kills = 0;
    int deaths = 0;
    bool playerDead = false;
    sf::Clock deathClock;
    const float respawnDelay = 5.f;
    sf::Text respawnText(font, sf::String(""), 40);
    sf::Text statsText(font, sf::String("Kills: 0 Deaths: 0"), 20);
    statsText.setFillColor(sf::Color::White);
    statsText.setPosition({10.f, 10.f});
    sf::Text timerText(font, sf::String("Time Left: 00:00"), 24);
    timerText.setFillColor(sf::Color::White);
    timerText.setPosition(sf::Vector2(460.f, 15.f));

    MapLoader mapLoader;
    if (!mapLoader.load("assets\\maps\\mapu.json",
                        "assets\\maps\\mapspng1.png",
                        "assets\\background\\static.png")) {
        std::cerr << "Failed to load the map!" << std::endl;
        return false;
    }

    const auto& solidTiles = mapLoader.getSolidTiles();

    std::vector<MedKit> medKits;                         // Stores active medkits
sf::Clock medKitSpawnClock;                          // Controls spawn timing
const float medKitSpawnInterval = 10.0f;             // Spawn every 10 seconds
const int maxMedKits = 3;
    const int tileSize = 32;
    AStar pathfinder(mapLoader.getCollisionMap(), tileSize);

    Player player(solidTiles, playerTextures[selectedPlayer - 1]);
    player.setSoundManager(&soundManager);

    sf::Texture botTexture1, botTexture2, botTexture3;
    if (!botTexture1.loadFromFile("assets\\sprites\\bots\\enemyt01.png") ||
        !botTexture2.loadFromFile("assets\\sprites\\bots\\enemyt02.png") ||
        !botTexture3.loadFromFile("assets\\sprites\\bots\\enemyt03.png")) {
        std::cerr << "Failed to load one or more bot textures!" << std::endl;
        return false;
    }

    std::vector<sf::Texture*> botTextures = { &botTexture1, &botTexture2, &botTexture3 };
    std::vector<Bot> bots;
    for (int i = 0; i < 2; ++i) {
        sf::Texture* selectedTexture = botTextures[i % botTextures.size()];
        bots.emplace_back(*selectedTexture, sf::Vector2f(1.0f, 1.0f), 25.0f, &pathfinder);
    }
    for (int i = 0; i < bots.size(); ++i)
        bots[i].spawn(solidTiles, player.getPosition(), bots);

    sf::Clock frameClock, gameClock;
    if (!Bullet::loadTexture("assets\\sprites\\weapons\\bullet.png")) {
        std::cerr << "Failed to load bullet texture!" << std::endl;
        return false;
    }

    sf::Time totalPausedTime;
    sf::Clock pauseClock;

    sf::Clock botSpawnClock;
    float nextSpawnTime = 5.f + static_cast<float>(std::rand() % 6);

    sf::RectangleShape endMatchPopup(sf::Vector2f(400, 200));
endMatchPopup.setFillColor(sf::Color(70, 70, 70));
endMatchPopup.setOutlineThickness(2);
endMatchPopup.setOutlineColor(sf::Color::White);
endMatchPopup.setPosition({window.getSize().x/2 - 200, window.getSize().y/2 - 100});

sf::Text endMatchText( font,"Match Ended!", 35);
endMatchText.setPosition({window.getSize().x/2 - 100, window.getSize().y/2 - 80});
endMatchText.setFillColor(sf::Color::White);

sf::Text newGameText( font,"New Game [N]", 24);
newGameText.setPosition({window.getSize().x/2 - 100, window.getSize().y/2 - 20});
newGameText.setFillColor(sf::Color::White);

sf::Text menuText(font,"Main Menu [M]",  24);
menuText.setPosition({window.getSize().x/2 - 100, window.getSize().y/2 + 20});
menuText.setFillColor(sf::Color::White);

bool matchEnded = false;

    while (window.isOpen()) {
        window.setView(view);

        while (const std::optional<sf::Event> event = window.pollEvent()) {
    // Handle window close event
    if (event->is<sf::Event::Closed>()) {
        window.close();
    }

    // Handle key pressed events
    else if (const auto* keyEvent = event->getIf<sf::Event::KeyPressed>()) {
        auto key = keyEvent->scancode;

        if (key == sf::Keyboard::Scancode::Escape) {
            isPaused = !isPaused;
            if (isPaused) {
                pauseClock.restart();
            } else {
                totalPausedTime += pauseClock.getElapsedTime();
            }
        }

        if (isPaused) {
            if (key == sf::Keyboard::Scancode::R) {
                isPaused = false;
                totalPausedTime += pauseClock.getElapsedTime();
            } else if (key == sf::Keyboard::Scancode::N) {
                window.close();
    runSinglePlayer(selectedPlayer, matchMinutes,mainMenu);
            } else if (key == sf::Keyboard::Scancode::Q) {
                window.close();
                return true;
            }
        }
    }

    if (matchEnded) {
    if (const auto* keyEvent = event->getIf<sf::Event::KeyPressed>()) {
        auto key = keyEvent->scancode;
        if (key == sf::Keyboard::Scancode::N) {
            window.close();
            return runSinglePlayer(selectedPlayer, matchMinutes, mainMenu);
        }
        else if (key == sf::Keyboard::Scancode::M) {
            window.close();
            return true; // Return to main menu
        }
    }
}
}

        if (isPaused) {
            window.clear();
            window.setView(window.getDefaultView());
            window.draw(pauseMenu);
            window.display();
            continue;
        }

        float dt = frameClock.restart().asSeconds();
        float currentTime = gameClock.getElapsedTime().asSeconds() - totalPausedTime.asSeconds();

        if (playerDead) {
            if (deathClock.getElapsedTime().asSeconds() >= respawnDelay) {
                sf::Vector2f centerPos(window.getSize().x / 2.f, window.getSize().y / 2.f);
                player.setPosition(centerPos);
                player.respawn(solidTiles);
                playerDead = false;
                view.setCenter(centerPos);
                window.setView(view);
            }
        }

        if (matchClock.getElapsedTime().asSeconds() - totalPausedTime.asSeconds() >= matchTimerSeconds) {
            matchEnded = true;
        }
        
        
        if (!playerDead) {
            player.updateHealth(currentTime);
        }
        if (medKitSpawnClock.getElapsedTime().asSeconds() >= medKitSpawnInterval && 
    medKits.size() < maxMedKits) {
    
    // Random position generator
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<float> distX(0.f, 4160.f - 64.f);
    std::uniform_real_distribution<float> distY(0.f, 2240.f - 64.f);
    
    // Try to find a valid spawn location
    for (int attempts = 0; attempts < 100; attempts++) {
        sf::Vector2f pos(distX(gen), distY(gen));
        bool valid = true;
        
        // Check collision with solid tiles
        for (const auto& tile : solidTiles) {
            if (tile.contains(pos)) {
                valid = false;
                break;
            }
        }
        
        // Spawn if position is valid
        if (valid) {
            medKits.emplace_back(pos);  // MedKit auto-loads its texture
            medKitSpawnClock.restart();
            break;
        }
    }
}

// --- Medkit Collision Check ---
if (!playerDead) {
    for (auto& medKit : medKits) {
        if (!medKit.isCollected() && 
            player.getBounds().findIntersection(medKit.getBounds())) {
            player.collectMedKit();  // Restores health
            medKit.collect();        // Marks as collected
        }
    }
    
    // Remove collected medkits
    medKits.erase(
        std::remove_if(
            medKits.begin(), 
            medKits.end(), 
            [](const MedKit& m) { return m.isCollected(); }
        ), 
        medKits.end()
    );
}
        for (auto& bot : bots)
            if (bot.checkAlive()) bot.updateHealth(currentTime);

        if (!playerDead) {
            player.update(dt, window, solidTiles, mapLoader.getPrecisePolygonCollisions());
            player.updateBullets(dt, bots, solidTiles, player.getPosition());
        }

        for (auto& bot : bots) {
            static std::vector<bool> botAlreadyCounted;
            if (botAlreadyCounted.size() < bots.size()) {
                botAlreadyCounted.resize(bots.size(), false);
            }
            int index = &bot - &bots[0];
            if (!bot.checkAlive() && !botAlreadyCounted[index]) {
                kills++;
                botAlreadyCounted[index] = true;
            } else if (bot.checkAlive()) {
                botAlreadyCounted[index] = false;
            }
        }

        for (auto& bot : bots)
            if (bot.checkAlive()) bot.update(dt, player.getPosition(), solidTiles, currentTime);

        if (botSpawnClock.getElapsedTime().asSeconds() >= nextSpawnTime - totalPausedTime.asSeconds()) {
            int aliveBotCount = std::count_if(bots.begin(), bots.end(), [](const Bot& b) {
                return b.checkAlive();
            });
            if (aliveBotCount < 4) {
                static int textureIndex = 0;
                sf::Texture* selectedTexture = botTextures[textureIndex % botTextures.size()];
                textureIndex++;
                bots.emplace_back(*selectedTexture, sf::Vector2f(1.0f, 1.0f), 100.f, &pathfinder);
                bots.back().setSoundManager(&soundManager);
                bots.back().spawn(solidTiles, player.getPosition(), bots);
            }
            botSpawnClock.restart();
            nextSpawnTime = 5.f + static_cast<float>(std::rand() % 5);
        }

        for (auto& bot : bots) {
            auto& bullets = bot.getBullets();
            for (auto it = bullets.begin(); it != bullets.end();) {
                if (it->getBounds().findIntersection(player.getBounds())) {
                    it = bullets.erase(it);
                    if (!playerDead) {
                        player.takeDamage(currentTime, solidTiles);
                        if (player.health <= 0) {
                            deaths++;
                            playerDead = true;
                            deathClock.restart();
                            player.setPosition(sf::Vector2f(-1000.f, -1000.f));
                        }
                    }
                } else ++it;
            }
        }

        sf::Vector2f playerPos = player.getPosition();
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
        window.draw(mapLoader);
        for (const auto& medKit : medKits) {
    medKit.draw(window);
}
        if (!playerDead) {
            player.draw(window);
            window.setView(window.getDefaultView());
            window.setView(view);
            player.drawBullets(window);
        }
        for (auto& bot : bots)
            if (bot.checkAlive()) {
                bot.draw(window);
                bot.drawBullets(window);
            }

        window.setView(window.getDefaultView());
        float healthPercent = static_cast<float>(player.health) / 6.f;
        sf::Vector2f barSize(100.f, 12.f);
        sf::Vector2f screenSize = window.mapPixelToCoords(sf::Vector2i(window.getSize()), window.getDefaultView());
        sf::Vector2f barPosition(screenSize.x - barSize.x - 20.f, 20.f);
        sf::RectangleShape healthBarBg(barSize);
        healthBarBg.setFillColor(sf::Color(50, 50, 50));
        healthBarBg.setPosition(barPosition);
        sf::RectangleShape healthBar(sf::Vector2f(barSize.x * healthPercent, barSize.y));
        healthBar.setFillColor(sf::Color::Green);
        healthBar.setPosition(barPosition);
        window.draw(healthBarBg);
        window.draw(healthBar);

        std::ostringstream statsStream;
        statsStream << "Kills: " << kills << " Deaths: " << deaths;
        statsText.setString(statsStream.str());
        window.draw(statsText);

        int timeLeft = matchTimerSeconds - static_cast<int>(matchClock.getElapsedTime().asSeconds() - totalPausedTime.asSeconds());
        int minutesLeft = timeLeft / 60;
        int secondsLeft = timeLeft % 60;
        std::ostringstream oss;
        oss << "Time Left: " << std::setw(2) << std::setfill('0') << minutesLeft << ":"
            << std::setw(2) << std::setfill('0') << secondsLeft;
        timerText.setString(oss.str());
        window.draw(timerText);

        if (playerDead) {
            int secondsLeft = static_cast<int>(respawnDelay - deathClock.getElapsedTime().asSeconds() + 1);
            if (secondsLeft < 0) secondsLeft = 0;
            respawnText.setString("Respawning in " + std::to_string(secondsLeft) + "...");
            respawnText.setCharacterSize(60);
            respawnText.setFillColor(sf::Color::Blue);
            respawnText.setPosition(sf::Vector2f(300.f, 200.f));
            window.draw(respawnText);
        }

        if (matchEnded) {
    window.setView(window.getDefaultView());
    window.draw(endMatchPopup);
    window.draw(endMatchText);
    window.draw(newGameText);
    window.draw(menuText);
}


        window.display();
    }
    return false;
}




int main() {
    
    sf::RenderWindow window(sf::VideoMode({1067, 600}), "Battle Zone Rampage");
    window.setFramerateLimit(60);
    tgui::Gui gui(window);

    SoundManager soundManager;
    soundManager.loadSounds();

    std::string clientName;
    int clientCharacterID;

    std::unique_ptr<MainMenuScreen> mainMenu;
    std::unique_ptr<SoloSetupScreen> soloSetup;
    std::unique_ptr<MultiplayerModeScreen> multiplayerMode;
    std::unique_ptr<HostSetupScreen> hostScreen;
    std::unique_ptr<ClientSetupScreen> clientSetup;
    std::unique_ptr<ClientConnectScreen> clientConnect;
    std::unique_ptr<SettingsScreen> settingsScreen;
    std::unique_ptr<AboutScreen> aboutScreen;
    std::unique_ptr<WaitingScreen> waitingScreen;

    // Shared pointer to keep server alive across threads
    std::shared_ptr<Server> serverPtr;

    mainMenu = std::make_unique<MainMenuScreen>(gui);

    hostScreen = std::make_unique<HostSetupScreen>(gui, // will set later
        [&]() { // Back button
        hostScreen->hide();
        multiplayerMode->show();
    },
        
        [&](int killLimit) {
            hostScreen->hide();

            serverPtr = std::make_shared<Server>(53000, killLimit);

            waitingScreen = std::make_unique<WaitingScreen>(gui,
                [&]() { // Cancel
                    waitingScreen->hide();
                    if (serverPtr) serverPtr->stop(); // Gracefully stop
                    multiplayerMode->show();
                },
                [&]() { // Start Game
                    waitingScreen->hide();
                    if (serverPtr) serverPtr->startGame();

                    // Host joins own server as a client
                    Client hostClient;
                    hostClient.setPlayerName(clientName);
                    hostClient.selectedTextureID = clientCharacterID;
                    hostClient.localPlayerState.textureID = clientCharacterID;
                    if (hostClient.connect("127.0.0.1", 53000)) {
                        hostClient.run();
                    }
                },
                 [&]() {waitingScreen->hide();
        clientSetup->show();
    }
);

auto ipOpt = sf::IpAddress::getLocalAddress(); // optional<sf::IpAddress>
std::string ipStr = ipOpt.has_value() ? ipOpt->toString() : "Unknown IP";
waitingScreen->setStatusText("Server IP: " + ipStr);
            waitingScreen->show();

            // Run server in separate thread
            std::thread([serverPtr]() {
                serverPtr->run();
            }).detach();
        }
    );

    clientConnect = std::make_unique<ClientConnectScreen>(gui,
         [&]() { // Back button
        clientConnect->hide();
        clientSetup->show();
    },
        [&](const std::string& ip) {
            clientConnect->hide();
            Client client;
            client.setPlayerName(clientName);
            client.selectedTextureID = clientCharacterID;
            client.localPlayerState.textureID = clientCharacterID;
            if (client.connect(ip, 53000)) {
                client.run();
            } else {
                std::cerr << "Failed to connect.\n";
                clientConnect->show();
            }
        }
    );

    clientSetup = std::make_unique<ClientSetupScreen>(gui,
       [&]() { // Back button
        clientSetup->hide();
        multiplayerMode->show();
    },
        [&](const std::string& name, int characterID) {
            clientName = name;
            clientCharacterID = characterID;
            clientSetup->hide();
            clientConnect->show();
        }
    );

    multiplayerMode = std::make_unique<MultiplayerModeScreen>(gui,
        [&]() { multiplayerMode->hide(); mainMenu->show(); },
        [&]() { multiplayerMode->hide(); hostScreen->show(); },
        [&]() { multiplayerMode->hide(); clientSetup->show(); }
    );

    hostScreen->onBack = [&]() { hostScreen->hide(); multiplayerMode->show(); };
    clientSetup->onBack = [&]() { clientSetup->hide(); multiplayerMode->show(); };
    clientConnect->onBack = [&]() { clientConnect->hide(); clientSetup->show(); };

    soloSetup = std::make_unique<SoloSetupScreen>(gui,
        [&]() { soloSetup->hide(); mainMenu->show(); },
        [&](int playerID, int minutes) {
            soloSetup->hide();
            runSinglePlayer(playerID, minutes,*mainMenu);
             mainMenu->show();
        }
    );

    settingsScreen = std::make_unique<SettingsScreen>(gui,
        [&]() { settingsScreen->hide(); mainMenu->show(); },
        [&](bool soundEnabled) { soundManager.soundEnabled = soundEnabled; }
    );

    aboutScreen = std::make_unique<AboutScreen>(gui,
        [&]() { aboutScreen->hide(); mainMenu->show(); }
    );

    mainMenu->setCallbacks(
        [&]() { mainMenu->hide(); soloSetup->show(); },
        [&]() { mainMenu->hide(); multiplayerMode->show(); },
        [&]() { mainMenu->hide(); settingsScreen->show(); },
        [&]() { mainMenu->hide(); aboutScreen->show(); }
    );

    mainMenu->show();

    while (window.isOpen()) {
        while (const std::optional<sf::Event> event = window.pollEvent()) {
            gui.handleEvent(*event);
            if (event->is<sf::Event::Closed>()) {
                window.close();
            }
        }
        

        window.clear();
        mainMenu->drawBackground(window);
        aboutScreen->drawBackground(window);
        soloSetup->drawBackground(window);
        multiplayerMode->drawBackground(window);
        hostScreen->drawBackground(window);
        clientSetup->drawBackground(window);
         clientConnect->drawBackground(window);
         settingsScreen->drawBackground(window);
                 gui.draw();
        window.display();
    }

    return 0;
}

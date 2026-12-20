#include "SoundManager.hpp"
#include <iostream>
#include <algorithm>

const size_t MAX_ACTIVE_SOUNDS = 30;  // Prevent too many simultaneous sounds

void SoundManager::loadSounds() {
    std::map<std::string, std::string> soundFiles = {
        {"playerShoot", "assets\\audio\\sfx\\playershoot.wav"},
        {"botShoot", "assets\\audio\\sfx\\botshoot.wav"},
        {"playerHit", "assets\\audio\\sfx\\playerhit.wav"},
        {"botHit", "assets\\audio\\sfx\\bothit.wav"},
        {"playerDie", "assets\\audio\\sfx\\playerdie.wav"},
        {"botDie", "assets\\audio\\sfx\\botdie.wav"}
    };

    for (const auto& [name, path] : soundFiles) {
        if (!soundBuffers[name].loadFromFile(path)) {
            std::cerr << "Failed to load sound: " << path << "\n";
        }
    }
}

void SoundManager::playSound(const std::string& soundName) {
    if (!soundEnabled) return;

    // Cleanup stopped sounds first
    activeSounds.erase(
        std::remove_if(activeSounds.begin(), activeSounds.end(),
        [](const sf::Sound& s) { 
            return s.getStatus() == sf::Sound::Status::Stopped; 
        }),
        activeSounds.end()
    );

    // Limit active sounds to prevent overflow
    if (activeSounds.size() >= MAX_ACTIVE_SOUNDS) {
        return;
    }

    auto it = soundBuffers.find(soundName);
    if (it != soundBuffers.end()) {
        activeSounds.emplace_back(it->second);
        try {
            activeSounds.back().play();
        } catch (const std::exception& e) {
            std::cerr << "Sound playback error: " << e.what() << "\n";
            activeSounds.pop_back();  // Remove failed sound
        }
    }
}
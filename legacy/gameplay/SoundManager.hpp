#pragma once
#include <SFML/Audio.hpp>
#include <map>
#include <string>

class SoundManager {
public:
    bool soundEnabled = true;

    void loadSounds();
    void playSound(const std::string& soundName);
    
private:
    std::map<std::string, sf::SoundBuffer> soundBuffers;
    std::vector<sf::Sound> activeSounds; // prevent sounds from stopping
};

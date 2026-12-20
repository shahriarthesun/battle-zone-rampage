#pragma once
// Resource cache. Everything is loaded once (on first use or during the
// loading screen) and lives until shutdown, so references stay valid.

#include <SFML/Audio/SoundBuffer.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace bzr::client {

class Assets {
public:
    // Finds the directory containing "assets/" (working dir, exe dir, or parents).
    static std::filesystem::path locateRoot(const std::filesystem::path& exeDir);

    void setRoot(std::filesystem::path root) { m_root = std::move(root); }
    [[nodiscard]] const std::filesystem::path& root() const { return m_root; }
    [[nodiscard]] std::string path(const std::string& relative) const;

    // Missing textures resolve to a visible checkerboard instead of crashing.
    const sf::Texture& texture(const std::string& relative, bool smooth = false);
    const sf::Font& font();  // UI/HUD font (Tuffy, public domain)
    // Returns nullptr when the file is missing (audio is optional).
    const sf::SoundBuffer* sound(const std::string& relative);

private:
    std::filesystem::path m_root;
    std::map<std::string, std::unique_ptr<sf::Texture>> m_textures;
    std::map<std::string, std::unique_ptr<sf::SoundBuffer>> m_sounds;
    std::unique_ptr<sf::Font> m_font;
    std::unique_ptr<sf::Texture> m_missing;
};

Assets& assets();

}  // namespace bzr::client

#include "client/Assets.hpp"

#include "core/Log.hpp"

#include <SFML/Graphics/Image.hpp>

namespace bzr::client {

namespace fs = std::filesystem;

Assets& assets() {
    static Assets instance;
    return instance;
}

fs::path Assets::locateRoot(const fs::path& exeDir) {
    std::error_code ec;
    const fs::path candidates[] = {fs::current_path(ec), exeDir};
    for (fs::path dir : candidates) {
        for (int depth = 0; depth < 4 && !dir.empty(); ++depth) {
            if (fs::exists(dir / "assets" / "maps", ec)) return dir;
            if (!dir.has_parent_path() || dir.parent_path() == dir) break;
            dir = dir.parent_path();
        }
    }
    return fs::current_path(ec);
}

std::string Assets::path(const std::string& relative) const { return (m_root / relative).string(); }

const sf::Texture& Assets::texture(const std::string& relative, bool smooth) {
    if (auto it = m_textures.find(relative); it != m_textures.end()) return *it->second;
    auto tex = std::make_unique<sf::Texture>();
    if (!tex->loadFromFile(path(relative))) {
        log::warn("Missing texture: ", relative);
        if (!m_missing) {
            sf::Image img({16, 16}, sf::Color::Magenta);
            for (unsigned y = 0; y < 16; ++y)
                for (unsigned x = 0; x < 16; ++x)
                    if (((x / 4) + (y / 4)) % 2) img.setPixel({x, y}, sf::Color::Black);
            m_missing = std::make_unique<sf::Texture>(img);
        }
        return *m_missing;
    }
    tex->setSmooth(smooth);
    return *m_textures.emplace(relative, std::move(tex)).first->second;
}

const sf::Font& Assets::font() {
    if (!m_font) {
        m_font = std::make_unique<sf::Font>();
        if (!m_font->openFromFile(path("assets/fonts/tuffy.ttf"))) log::error("Missing font assets/fonts/tuffy.ttf");
        m_font->setSmooth(true);
    }
    return *m_font;
}

const sf::SoundBuffer* Assets::sound(const std::string& relative) {
    if (auto it = m_sounds.find(relative); it != m_sounds.end()) return it->second.get();
    auto buf = std::make_unique<sf::SoundBuffer>();
    if (!buf->loadFromFile(path(relative))) {
        log::warn("Missing sound: ", relative);
        m_sounds.emplace(relative, nullptr);
        return nullptr;
    }
    return m_sounds.emplace(relative, std::move(buf)).first->second.get();
}

}  // namespace bzr::client

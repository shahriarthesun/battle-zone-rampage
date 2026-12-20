#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>
#include <TGUI/Widget.hpp>
class MultiplayerSetupScreen {
public:
    MultiplayerSetupScreen(tgui::Gui& gui,
        std::function<void(bool isHost, int killLimit, const std::string& ip, const std::string& playerName, int characterID)> onStart);

    void show();
    void hide();
void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;
private:
    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    std::function<void(bool, int, std::string, std::string, int)> onStart;
};

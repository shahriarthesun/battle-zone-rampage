#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>
class ClientSetupScreen {
public:
    ClientSetupScreen(tgui::Gui& gui,
                     std::function<void()> onBack,
                     std::function<void(const std::string&, int)> onPlayerInfoEntered);
    void show();
    void hide();
    std::function<void()> onBack;

void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;
private:
    void buildUI();

    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    std::function<void(const std::string&, int)> onPlayerInfoEntered;
};
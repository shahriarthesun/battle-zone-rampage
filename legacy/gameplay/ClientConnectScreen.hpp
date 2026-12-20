#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class ClientConnectScreen {
public:
    ClientConnectScreen(tgui::Gui& gui,
                       std::function<void()> onBack,
                       std::function<void(const std::string&)> onConnect);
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
    std::function<void(const std::string&)> onConnect;
};
#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class HostSetupScreen {
public:
    HostSetupScreen(tgui::Gui& gui,
                   std::function<void()> onBack,
                   std::function<void(int)> onStart);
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
    std::function<void(int)> onStart;
};
#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class AboutScreen {
public:
    AboutScreen(tgui::Gui& gui, std::function<void()> onBack);
    void show();
    void hide();
    void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;
private:
    void buildUI();

    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    std::function<void()> onBack;
};
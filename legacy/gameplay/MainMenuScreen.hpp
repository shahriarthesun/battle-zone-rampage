#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class MainMenuScreen {
public:
    MainMenuScreen(tgui::Gui& gui);

    void show();
    void hide();
    void setCallbacks(std::function<void()> onSolo, std::function<void()> onMulti,
                      std::function<void()> onSettings, std::function<void()> onAbout);
    void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;

private:
    tgui::Panel::Ptr panel;
    std::function<void()> onSoloClicked, onMultiClicked, onSettingsClicked, onAboutClicked;
};

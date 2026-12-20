#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class SettingsScreen {
public:
    SettingsScreen(tgui::Gui& gui,
                  std::function<void()> onBack,
                  std::function<void(bool)> onSoundToggle);
    void show();
    void hide();
    void setSoundEnabled(bool enabled);
void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;
private:
    void buildUI();

    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    std::function<void()> onBack;
    std::function<void(bool)> onSoundToggle;
    tgui::CheckBox::Ptr soundCheckbox;
};
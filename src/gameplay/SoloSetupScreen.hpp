#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>

class SoloSetupScreen {
public:
    SoloSetupScreen(tgui::Gui& gui, 
                   std::function<void()> onBack,
                   std::function<void(int, int)> onStart);
    void show();
    void hide();
void drawBackground(sf::RenderTarget& target);
    sf::Texture backgroundTexture;
    sf::Sprite backgroundSprite;
private:
    void buildUI();

    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    tgui::ComboBox::Ptr playerComboBox;
    tgui::Slider::Ptr timeSlider;
    std::function<void()> onBack;
    std::function<void(int, int)> onStartCallback;
};
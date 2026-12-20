#pragma once
#include <TGUI/TGUI.hpp>
#include <functional>
#include <TGUI/Backend/SFML-Graphics.hpp>
class WaitingScreen {
public:
    WaitingScreen(tgui::Gui& gui,
                std::function<void()> onCancel,
                std::function<void()> onStart,std::function<void()> onJoinYourself = nullptr);
    void show();
    void hide();
    void setStatusText(const std::string& text);
    void setPlayerCount(int count);
        
private:
    tgui::Gui& gui;
    tgui::Panel::Ptr panel;
    tgui::Label::Ptr statusLabel;
    tgui::Label::Ptr playerCountLabel;
    tgui::Button::Ptr startBtn;
    std::function<void()> onCancel;
    std::function<void()> onStart;
        std::function<void()> onJoinYourself;  // Add this

};
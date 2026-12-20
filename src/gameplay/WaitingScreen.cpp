#include "WaitingScreen.hpp"

WaitingScreen::WaitingScreen(tgui::Gui& gui,
                           std::function<void()> onCancel,
                           std::function<void()> onStart,std::function<void()> onJoinYourself)
    : gui(gui), onCancel(onCancel), onStart(onStart),onJoinYourself(onJoinYourself) {
    panel = tgui::Panel::create({"100%", "100%"});

    auto title = tgui::Label::create("Waiting for Players");
    title->setPosition({"50%", "15%"});
    title->setTextSize(30);
    title->setOrigin(0.5f, 0);
    panel->add(title);

    statusLabel = tgui::Label::create("");
    statusLabel->setPosition({"50%", "30%"});
    statusLabel->setOrigin(0.5f, 0);
    panel->add(statusLabel);

    playerCountLabel = tgui::Label::create("Players: 0");
    playerCountLabel->setPosition({"50%", "40%"});
    playerCountLabel->setOrigin(0.5f, 0);
    panel->add(playerCountLabel);


     if (onJoinYourself) {
        auto joinYourselfBtn = tgui::Button::create("Join Yourself");
        joinYourselfBtn->setPosition({"50%", "80%"});  // Positioned above other buttons
        joinYourselfBtn->setSize({200, 40});
        joinYourselfBtn->getRenderer()->setTextColor(sf::Color::Black);
        joinYourselfBtn->setOrigin(0.5f, 0);
        joinYourselfBtn->onPress(onJoinYourself);
        panel->add(joinYourselfBtn);
    }


    auto cancelBtn = tgui::Button::create("Cancel");
    cancelBtn->setPosition({"35%", "70%"});
    cancelBtn->setSize({150, 40});
    cancelBtn->onPress(onCancel);
    panel->add(cancelBtn);

    startBtn = tgui::Button::create("Start Game");
    startBtn->setPosition({"65%", "70%"});
    startBtn->setSize({150, 40});
    startBtn->setEnabled(false);
    startBtn->onPress(onStart);
    panel->add(startBtn);

        startBtn,cancelBtn,playerCountLabel,title->getRenderer()->setTextColor(sf::Color::Black);

    gui.add(panel);
    
    panel->setVisible(false);
}


void WaitingScreen::show() { panel->setVisible(true); }
void WaitingScreen::hide() { panel->setVisible(false); }
void WaitingScreen::setStatusText(const std::string& text) { statusLabel->setText(text); }
void WaitingScreen::setPlayerCount(int count) {
    playerCountLabel->setText("Players: " + std::to_string(count));
    startBtn->setEnabled(count > 0);
}
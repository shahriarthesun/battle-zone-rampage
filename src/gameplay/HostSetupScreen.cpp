#include "HostSetupScreen.hpp"

HostSetupScreen::HostSetupScreen(tgui::Gui& gui,
                               std::function<void()> onBack,
                               std::function<void(int)> onStart)
    : gui(gui), onBack(onBack), onStart(onStart),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void HostSetupScreen::buildUI() {
    panel = tgui::Panel::create({"100%", "100%"});
    gui.add(panel);
    if (!backgroundTexture.loadFromFile("assets\\background\\gmbg.jpg")) {
        std::cerr << "Failed to load menu background!\n";
    } else {
        backgroundSprite.setTexture(backgroundTexture,true);
        backgroundSprite.setScale({
            1067.f / backgroundTexture.getSize().x,
            600.f / backgroundTexture.getSize().y
        });
    }
    panel->getRenderer()->setBackgroundColor(tgui::Color::Transparent);
    auto title = tgui::Label::create("Host Setup");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    auto killLimitLabel = tgui::Label::create("Kill Limit:");
    killLimitLabel->setPosition({"30%", "30%"});
    killLimitLabel->setTextSize(24);
    panel->add(killLimitLabel);

    auto killLimitBox = tgui::EditBox::create();
    killLimitBox->setPosition({"50%", "30%"});
    killLimitBox->setSize({150, 30});
    killLimitBox->setInputValidator(tgui::EditBox::Validator::UInt);
    killLimitBox->setText("10");
    panel->add(killLimitBox);

    
    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"30%", "70%"});
    backButton->setSize({150, 40});
    backButton->onPress(onBack);
    panel->add(backButton);

    // Start button
    auto startButton = tgui::Button::create("Start Server");
    startButton->setPosition({"55%", "70%"});
    startButton->setSize({150, 40});
    startButton->onPress([=] {
        try {
    int killLimit = std::stoi(killLimitBox->getText().toStdString());
    if (killLimit < 1) killLimit = 10; // default min
    onStart(killLimit);
} catch (...) {
    onStart(10); // default value on error
}

    });
    panel->add(startButton);

    
}

void HostSetupScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void HostSetupScreen::hide() {
    panel->setVisible(false);
}
void HostSetupScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
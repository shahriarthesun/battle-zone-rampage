#include "AboutScreen.hpp"

AboutScreen::AboutScreen(tgui::Gui& gui, std::function<void()> onBack)
    : gui(gui), onBack(onBack),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void AboutScreen::buildUI() {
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
    auto title = tgui::Label::create("About");
    title->getRenderer()->setTextColor(tgui::Color::Black);
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    auto aboutText = tgui::Label::create("Battle Zone Rampage\n\n"
                                       "Version 1.0\n"
                                       "Created by Humaira,Brento,Tamim,Thesun\n"
                                       "© 2023 All Rights Reserved");
    aboutText->setPosition({"50%", "30%"});
    aboutText->setTextSize(20);
    aboutText->getRenderer()->setTextColor(tgui::Color::Black);
    aboutText->setOrigin(0.5f, 0);
    panel->add(aboutText);

    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"50%", "80%"});
    backButton->setSize({150, 40});
    backButton->setOrigin(0.5f, 0);
    backButton->onPress(onBack);
    panel->add(backButton);
}

void AboutScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void AboutScreen::hide() {
    panel->setVisible(false);
}
void AboutScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
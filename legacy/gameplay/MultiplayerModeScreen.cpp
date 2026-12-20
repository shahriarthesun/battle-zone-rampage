#include "MultiplayerModeScreen.hpp"

MultiplayerModeScreen::MultiplayerModeScreen(tgui::Gui& gui,
                                           std::function<void()> onBack,
                                           std::function<void()> onHostSelected,
                                           std::function<void()> onClientSelected)
    : gui(gui), onBack(onBack), onHostSelected(onHostSelected), onClientSelected(onClientSelected),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void MultiplayerModeScreen::buildUI() {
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
    auto title = tgui::Label::create("Multiplayer Mode");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    // Host button
    auto hostButton = tgui::Button::create("Host Game");
    hostButton->setPosition({"50%", "30%"});
    hostButton->setSize({300, 50});
    hostButton->setOrigin(0.5f, 0);
    hostButton->onPress(onHostSelected);
    panel->add(hostButton);

    // Client button
    auto clientButton = tgui::Button::create("Join Game");
    clientButton->setPosition({"50%", "40%"});
    clientButton->setSize({300, 50});
    clientButton->setOrigin(0.5f, 0);
    clientButton->onPress(onClientSelected);
    panel->add(clientButton);

    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"50%", "80%"});
    backButton->setSize({150, 40});
    backButton->setOrigin(0.5f, 0);
    backButton->onPress(onBack);
    panel->add(backButton);
}

void MultiplayerModeScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void MultiplayerModeScreen::hide() {
    panel->setVisible(false);
}
void MultiplayerModeScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
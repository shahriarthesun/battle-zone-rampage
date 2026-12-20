#include "ClientConnectScreen.hpp"

ClientConnectScreen::ClientConnectScreen(tgui::Gui& gui,
                                       std::function<void()> onBack,
                                       std::function<void(const std::string&)> onConnect)
    : gui(gui), onBack(onBack), onConnect(onConnect),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void ClientConnectScreen::buildUI() {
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
    auto title = tgui::Label::create("Connect to Server");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    // IP address
    auto ipLabel = tgui::Label::create("Server IP:");
    ipLabel->setPosition({"30%", "30%"});
    ipLabel->setTextSize(24);
    panel->add(ipLabel);

    auto ipBox = tgui::EditBox::create();
    ipBox->setPosition({"50%", "30%"});
    ipBox->setSize({200, 30});
    ipBox->setDefaultText("127.0.0.1");
    panel->add(ipBox);

    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"30%", "70%"});
    backButton->setSize({150, 40});
    backButton->onPress(onBack);
    panel->add(backButton);

    // Connect button
    auto connectButton = tgui::Button::create("Connect");
    connectButton->setPosition({"55%", "70%"});
    connectButton->setSize({150, 40});
    connectButton->onPress([=] {
        std::string ip = ipBox->getText().toStdString();
        if (ip.empty()) ip = "127.0.0.1";
        onConnect(ip);
    });
    panel->add(connectButton);
}

void ClientConnectScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void ClientConnectScreen::hide() {
    panel->setVisible(false);
}
void ClientConnectScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
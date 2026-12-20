#include "ClientSetupScreen.hpp"

ClientSetupScreen::ClientSetupScreen(tgui::Gui& gui,
                                   std::function<void()> onBack,
                                   std::function<void(const std::string&, int)> onPlayerInfoEntered)
    : gui(gui), onBack(onBack), onPlayerInfoEntered(onPlayerInfoEntered),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void ClientSetupScreen::buildUI() {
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
    auto title = tgui::Label::create("Player Setup");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    // Player name
    auto nameLabel = tgui::Label::create("Your Name:");
    nameLabel->setPosition({"30%", "30%"});
    nameLabel->setOrigin(0.5f, 0);
    nameLabel->setTextSize(24);
    panel->add(nameLabel);

    auto nameBox = tgui::EditBox::create();
    nameBox->setPosition({"50%", "30%"});
    nameBox->setSize({200, 30});
    nameBox->setDefaultText("Player");
    panel->add(nameBox);

    // Player selection
    auto playerLabel = tgui::Label::create("Choose Character:");
    playerLabel->setPosition({"30%", "40%"});
    playerLabel->setTextSize(24);
    panel->add(playerLabel);

    auto playerComboBox = tgui::ComboBox::create();
    playerComboBox->setPosition({"50%", "40%"});
    playerComboBox->setSize({200, 30});
    playerComboBox->addItem("Player 1", "1");
    playerComboBox->addItem("Player 2", "2");
    playerComboBox->addItem("Player 3", "3");
    playerComboBox->addItem("Player 4", "4");
    playerComboBox->setSelectedItemByIndex(0);
    panel->add(playerComboBox);

    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"30%", "70%"});
    backButton->setSize({150, 40});
    backButton->onPress(onBack);
    panel->add(backButton);

    // Next button
    auto nextButton = tgui::Button::create("Next");
    nextButton->setPosition({"55%", "70%"});
    nextButton->setSize({150, 40});
    nextButton->onPress([=] {
        std::string playerName = nameBox->getText().toStdString();
        if (playerName.empty()) playerName = "Player";
        int characterID = std::stoi(playerComboBox->getSelectedItemId().toStdString());
        onPlayerInfoEntered(playerName, characterID);
    });
    panel->add(nextButton);
}

void ClientSetupScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void ClientSetupScreen::hide() {
    panel->setVisible(false);
}
void ClientSetupScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
#include "SoloSetupScreen.hpp"
#include <SFML/Graphics/Text.hpp>

SoloSetupScreen::SoloSetupScreen(tgui::Gui& gui, 
                                std::function<void()> onBack,
                                std::function<void(int, int)> onStart)
    : gui(gui), onBack(onBack), onStartCallback(onStart),backgroundSprite(backgroundTexture){
    buildUI();
    panel->setVisible(false);
}

void SoloSetupScreen::buildUI() {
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
    auto title = tgui::Label::create("Solo Setup");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    // Player selection
    auto playerLabel = tgui::Label::create("Choose Player:");
    playerLabel->setPosition({"20%", "25%"});
    playerLabel->setTextSize(24);
    panel->add(playerLabel);

    playerComboBox = tgui::ComboBox::create();
    playerComboBox->setPosition({"40%", "25%"});
    playerComboBox->setSize({200, 30});
    playerComboBox->addItem("Player 1", "1");
    playerComboBox->addItem("Player 2", "2");
    playerComboBox->addItem("Player 3", "3");
    playerComboBox->addItem("Player 4", "4");
    playerComboBox->setSelectedItemByIndex(0);
    panel->add(playerComboBox);

    // Match time slider
    auto timeLabel = tgui::Label::create("Match Time: 5 min");
    timeLabel->setPosition({"20%", "35%"});
    timeLabel->setTextSize(24);
    panel->add(timeLabel);

    timeSlider = tgui::Slider::create(3, 20);
    timeSlider->setPosition({"40%", "35%"});
    timeSlider->setSize({200, 20});
    timeSlider->setValue(5);
    panel->add(timeSlider);

    timeSlider->onValueChange([=](float val) {
        int minutes = static_cast<int>(val);
        timeLabel->setText("Match Time: " + std::to_string(minutes) + " min");
    });

    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"30%", "70%"});
    backButton->setSize({150, 40});
    backButton->onPress(onBack);
    panel->add(backButton);

    // Start button
    auto startButton = tgui::Button::create("Start Game");
    startButton->setPosition({"55%", "70%"});
    startButton->setSize({150, 40});
    startButton->onPress([=] {
        int playerID = std::stoi(playerComboBox->getSelectedItemId().toStdString());
        int minutes = static_cast<int>(timeSlider->getValue());
        onStartCallback(playerID, minutes);
    });
    panel->add(startButton);
}

void SoloSetupScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void SoloSetupScreen::hide() {
    panel->setVisible(false);
}
void SoloSetupScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
#include "SettingsScreen.hpp"

SettingsScreen::SettingsScreen(tgui::Gui& gui,
                             std::function<void()> onBack,
                             std::function<void(bool)> onSoundToggle)
    : gui(gui), onBack(onBack), onSoundToggle(onSoundToggle),backgroundSprite(backgroundTexture) {
    buildUI();
    panel->setVisible(false);
}

void SettingsScreen::buildUI() {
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

    auto title = tgui::Label::create("Settings");
    title->setTextSize(40);
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    // Sound toggle
    soundCheckbox = tgui::CheckBox::create("Enable Sound");
    soundCheckbox->setPosition({"40%", "30%"});
    soundCheckbox->setSize({25, 25});
    soundCheckbox->setChecked(true);
    soundCheckbox->onChange([=](bool checked) {
        onSoundToggle(checked);
    });
    panel->add(soundCheckbox);

    // Back button
    auto backButton = tgui::Button::create("Back");
    backButton->setPosition({"50%", "80%"});
    backButton->setSize({150, 40});
    backButton->setOrigin(0.5f, 0);
    backButton->onPress(onBack);
    panel->add(backButton);
}

void SettingsScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void SettingsScreen::hide() {
    panel->setVisible(false);
}

void SettingsScreen::setSoundEnabled(bool enabled) {
    soundCheckbox->setChecked(enabled);
}
void SettingsScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
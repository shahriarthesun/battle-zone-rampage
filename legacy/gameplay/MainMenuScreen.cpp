#include "MainMenuScreen.hpp"

MainMenuScreen::MainMenuScreen(tgui::Gui& gui):backgroundSprite(backgroundTexture) {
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
    auto title = tgui::Label::create("BATTLE ZONE RAMPAGE");
    title->setTextSize(36);
    title->setHorizontalAlignment(tgui::HorizontalAlignment::Center);         // ✅
    title->setPosition({"50%", "10%"});
    title->setOrigin(0.5f, 0);
    panel->add(title);

    auto soloButton = tgui::Button::create("Solo Play");
    soloButton->setSize({"40%", "8%"});
    soloButton->setPosition({"30%", "25%"});
    panel->add(soloButton);

    auto multiButton = tgui::Button::create("Multiplayer");
    multiButton->setSize({"40%", "8%"});
    multiButton->setPosition({"30%", "35%"});
    panel->add(multiButton);

    auto settingsButton = tgui::Button::create("Settings");
    settingsButton->setSize({"40%", "8%"});
    settingsButton->setPosition({"30%", "45%"});
    panel->add(settingsButton);

    auto aboutButton = tgui::Button::create("About");
    aboutButton->setSize({"40%", "8%"});
    aboutButton->setPosition({"30%", "55%"});
    panel->add(aboutButton);

    // Callbacks
    soloButton->onClick([=] {
        if (onSoloClicked) onSoloClicked();
    });

    multiButton->onClick([=] {
        if (onMultiClicked) onMultiClicked();
    });

    settingsButton->onClick([=] {
        if (onSettingsClicked) onSettingsClicked();
    });

    aboutButton->onClick([=] {
        if (onAboutClicked) onAboutClicked();
    });

    panel->setVisible(false); // start hidden
}

void MainMenuScreen::setCallbacks(std::function<void()> onSolo, std::function<void()> onMulti,
                                  std::function<void()> onSettings, std::function<void()> onAbout) {
    onSoloClicked = onSolo;
    onMultiClicked = onMulti;
    onSettingsClicked = onSettings;
    onAboutClicked = onAbout;
}

void MainMenuScreen::show() {
    panel->setVisible(true);
}

void MainMenuScreen::hide() {
    panel->setVisible(false);
}
void MainMenuScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
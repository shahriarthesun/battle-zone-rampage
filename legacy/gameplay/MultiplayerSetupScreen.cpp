#include "MultiplayerSetupScreen.hpp"
#include <TGUI/TGUI.hpp>


MultiplayerSetupScreen::MultiplayerSetupScreen(tgui::Gui& gui,
    std::function<void(bool isHost, int killLimit, const std::string& ip, const std::string& playerName, int characterID)> onStart)
    : gui(gui), onStart(onStart),backgroundSprite(backgroundTexture)
{
    panel = tgui::Panel::create({"100%", "100%"});

    auto modeLabel = tgui::Label::create("Multiplayer Mode:");
    modeLabel->setPosition({"10%", "5%"});
    panel->add(modeLabel);
// Create radio button group
auto radioGroup = tgui::RadioButtonGroup::create();
radioGroup->setPosition({"10%", "10%"});
panel->add(radioGroup);

// Host radio
auto hostRadio = tgui::RadioButton::create();
hostRadio->setText("Host");
radioGroup->add(hostRadio);

// Client radio
auto clientRadio = tgui::RadioButton::create();
clientRadio->setText("Join");
radioGroup->add(clientRadio);

// Optional default selection
hostRadio->setChecked(true);


    auto killLimitBox = tgui::EditBox::create();
    killLimitBox->setPosition({"10%", "22%"});
    killLimitBox->setSize({"40%", "8%"});
    killLimitBox->setDefaultText("Kill Limit (for Host)");
    panel->add(killLimitBox);

    auto ipBox = tgui::EditBox::create();
    ipBox->setPosition({"10%", "32%"});
    ipBox->setSize({"40%", "8%"});
    ipBox->setDefaultText("Server IP (for Client)");
    panel->add(ipBox);

    auto nameBox = tgui::EditBox::create();
    nameBox->setPosition({"10%", "42%"});
    nameBox->setSize({"40%", "8%"});
    nameBox->setDefaultText("Your Name");
    panel->add(nameBox);

    auto characterBox = tgui::EditBox::create();
    characterBox->setPosition({"10%", "52%"});
    characterBox->setSize({"40%", "8%"});
    characterBox->setDefaultText("Character (1–4)");
    panel->add(characterBox);

    auto startButton = tgui::Button::create("Start Multiplayer");
    startButton->setPosition({"10%", "65%"});
    startButton->setSize({"30%", "8%"});
    panel->add(startButton);

    startButton->onPress([=] {
    bool isHost = radioGroup->getCheckedRadioButton() == hostRadio;
        int killLimit = std::stoi(killLimitBox->getText().toStdString());
std::string ip = ipBox->getText().toStdString();
std::string name = nameBox->getText().toStdString();
int characterID = std::stoi(characterBox->getText().toStdString());


        if (characterID < 1 || characterID > 4) characterID = 1;
        if (isHost && killLimit <= 0) killLimit = 10;

        hide(); // Hide UI
        onStart(isHost, killLimit, ip, name, characterID);
    });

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
    panel->setVisible(false);
}

void MultiplayerSetupScreen::show() {
    panel->setVisible(true);
    panel->moveToFront();
}

void MultiplayerSetupScreen::hide() {
    panel->setVisible(false);
}

void MultiplayerSetupScreen::drawBackground(sf::RenderTarget& target) {
    target.draw(backgroundSprite);
}
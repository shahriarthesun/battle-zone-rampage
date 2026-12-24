#pragma once
// Application shell: one window, one TGUI Gui, a small screen state machine,
// and the glue between menus, local matches, the LAN server and the client.

#include "app/Profile.hpp"
#include "client/GameSession.hpp"
#include "client/Input.hpp"
#include "client/Particles.hpp"
#include "core/Settings.hpp"
#include "net/NetClient.hpp"
#include "net/Server.hpp"
#include "ui/Style.hpp"

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/Text.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

namespace bzr {

class App {
public:
    int run(int argc, char** argv);

private:
    enum class Screen { MainMenu, Solo, Multiplayer, Lobby, Settings, Profile, About, Playing, Results };

    // lifecycle
    void createWindow();
    void updateUiView();
    void processEvents();
    void update(float dt);
    void render(float dt);
    void saveSettings();
    void takeScreenshot();

    // navigation
    void setScreen(Screen s);
    void rebuildScreen();
    void buildMainMenu();
    void buildSolo(bool training);
    void buildMultiplayer();
    void buildLobby();
    void buildSettings();
    void buildProfile();
    void buildAbout();
    void buildResults();
    void buildPause();
    void showPause(bool show);
    void showToast(const tgui::String& text, tgui::Color color = ui::color::Accent);
    tgui::Group::Ptr newScreenGroup();
    tgui::Panel::Ptr buildLoadout(tgui::Container::Ptr parent, float x, float y, float w);

    // matches
    void startSolo(const client::LocalMatchSetup& setup);
    void hostGame();
    // Joins room `code`: searches the LAN by code, or connects straight to
    // `address` when one is given (networks that block broadcasts).
    void joinGame(std::uint32_t code, const std::string& address = {});
    void setMpStatus(const std::string& text, tgui::Color color);
    std::uint32_t m_roomCode = 0;  // the room we host or joined
    void leaveNetwork(const std::string& reason = "");
    void updateNetwork();
    void finishMatch(bool completed);
    void drawLoading(const std::string& what);

    // presentation
    void drawMenuBackground(float dt);

    // Scripted smoke run (--smoke / --smoke-net): visits every screen, plays a match
    // with the local fighter on autopilot, saves screenshots and frame-time statistics.
    struct Smoke {
        bool enabled = false;
        bool network = false;
        float matchSeconds = 25.f;
        int mapIndex = 0;                         // --map N
        sim::GameMode mode = sim::GameMode::FreeForAll;  // --mode ffa|tdm|duel|training
        bool uncapped = false;                    // --uncapped: no V-Sync / FPS cap (frame-cost measurement)
        float t = 0.f;
        float resultsT = 0.f;
        int probe = 0;  // sub-steps of the join-by-code check
        int stage = 0;
        std::vector<float> frameTimes;
        std::string pendingShot;
    } m_smoke;
    void updateSmoke(float dt);
    void reportSmoke();

    Settings m_settings;
    Profile m_profile;
    client::Input m_input;
    std::filesystem::path m_root;
    std::string m_settingsPath, m_profilePath;

    std::unique_ptr<sf::RenderWindow> m_window;
    std::unique_ptr<tgui::Gui> m_gui;
    tgui::Vector2f m_uiSize{1280.f, 720.f};
    Screen m_screen = Screen::MainMenu;
    Screen m_settingsReturn = Screen::MainMenu;
    bool m_settingsFromPause = false;
    tgui::Group::Ptr m_group;
    tgui::Group::Ptr m_pauseGroup;
    tgui::Label::Ptr m_toast;
    float m_toastTimer = 0.f;
    bool m_quit = false;
    bool m_soloTraining = false;

    std::unique_ptr<client::GameSession> m_session;
    std::unique_ptr<net::Server> m_server;
    std::unique_ptr<net::NetClient> m_net;
    std::uint32_t m_lobbyVersion = 0;
    std::string m_netStatus;
    bool m_connecting = false;

    client::LocalMatchSetup m_lastSolo;
    bool m_lastWasSolo = true;
    client::MatchResults m_results;
    XpAward m_award;

    // lobby widgets (valid while the lobby screen is shown)
    tgui::ListView::Ptr m_lobbyList;
    tgui::Label::Ptr m_lobbyInfo;
    tgui::Label::Ptr m_lobbyCode;
    tgui::Button::Ptr m_lobbyStart;
    std::function<void()> m_lobbySync;
    // multiplayer screen status label
    tgui::Label::Ptr m_mpStatus;
    // settings rebinding refresh
    std::function<void()> m_refreshBindings;

    // menu background
    client::Particles m_menuParticles;
    float m_time = 0.f;
    std::optional<sf::Text> m_logo, m_logoSub;
    float m_fpsSmoothed = 0.f;
};

}  // namespace bzr

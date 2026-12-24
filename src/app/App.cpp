#include "app/App.hpp"

#include "client/Assets.hpp"
#include "client/Audio.hpp"
#include "client/Draw.hpp"
#include "core/Log.hpp"
#include "sim/MapCatalog.hpp"
#include "sim/Tuning.hpp"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Window/Event.hpp>

#include <chrono>
#include <ctime>
#include <thread>

namespace bzr {

using namespace bzr::sim;
using client::assets;
using client::audio;
using client::Sfx;
namespace fs = std::filesystem;

int App::run(int argc, char** argv) {
    // Locate the game folder (assets/) and work from there so relative paths are stable.
    fs::path exeDir;
    if (argc > 0 && argv[0]) {
        std::error_code ec;
        exeDir = fs::absolute(fs::path(argv[0]), ec).parent_path();
    }
    m_root = client::Assets::locateRoot(exeDir);
    std::error_code ec;
    fs::current_path(m_root, ec);
    assets().setRoot(m_root);
    log::init((m_root / "bzr.log").string());
    log::info("Battle Zone Rampage starting in ", m_root.string());

    std::string tuningError;
    if (fs::exists("assets/config/gameplay.json", ec)) {
        if (mutableTuning().loadOverrides("assets/config/gameplay.json", &tuningError))
            log::info("Loaded gameplay overrides from assets/config/gameplay.json");
        else
            log::warn("gameplay.json ignored: ", tuningError);
    }

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--smoke" || a == "--smoke-net") {
            m_smoke.enabled = true;
            m_smoke.network = a == "--smoke-net";
            if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) m_smoke.matchSeconds = std::stof(argv[++i]);
        } else if (a == "--map" && i + 1 < argc) {
            m_smoke.mapIndex = std::max(0, std::atoi(argv[++i]));
        } else if (a == "--mode" && i + 1 < argc) {
            const std::string m = argv[++i];
            m_smoke.mode = m == "tdm" ? GameMode::TeamDeathmatch
                         : m == "duel" ? GameMode::Duel
                         : m == "training" ? GameMode::Training : GameMode::FreeForAll;
        } else if (a == "--uncapped") {
            m_smoke.uncapped = true;
        }
    }

    m_settingsPath = (m_root / "settings.cfg").string();
    m_profilePath = (m_root / "profile.json").string();
    if (!m_settings.load(m_settingsPath)) log::info("No settings file yet; using defaults");
    m_settings.clampValues();
    if (m_smoke.enabled && m_smoke.uncapped) {  // never saved: smoke runs skip settings persistence
        m_settings.vsync = false;
        m_settings.fpsLimit = 0;
    }
    m_input.load(m_settings);
    m_profile.load(m_profilePath);

    audio().loadAll();
    audio().setVolumes(m_settings.masterVolume, m_settings.musicVolume, m_settings.sfxVolume, m_settings.uiVolume);

    createWindow();
    m_gui = std::make_unique<tgui::Gui>(*m_window);
    m_gui->setFont(tgui::Font(assets().path("assets/fonts/tuffy.ttf")));
    ui::installTheme();
    updateUiView();

    m_menuParticles.setQuality(m_settings.particleQuality);
    m_logo.emplace(assets().font(), "BATTLE ZONE RAMPAGE", 64);
    m_logoSub.emplace(assets().font(), "2D ARENA COMBAT  -  SOLO  -  LAN", 18);

    setScreen(Screen::MainMenu);
    audio().playMusic("assets/audio/music/menu.ogg", 2.f);

    sf::Clock clock;
    while (m_window->isOpen() && !m_quit) {
        const float dt = std::min(clock.restart().asSeconds(), 0.25f);
        processEvents();
        if (m_quit) break;
        update(dt);
        if (m_smoke.enabled) updateSmoke(dt);
        render(dt);
    }
    if (m_smoke.enabled) reportSmoke();

    if (m_session) finishMatch(false);
    leaveNetwork();
    if (!m_smoke.enabled) {
        saveSettings();
        m_profile.save(m_profilePath);
    }
    audio().shutdown();
    // Widgets must die before the Gui (and its backend): drop every reference we hold.
    m_lobbySync = nullptr;
    m_refreshBindings = nullptr;
    m_lobbyList.reset();
    m_lobbyInfo.reset();
    m_lobbyCode.reset();
    m_lobbyStart.reset();
    m_mpStatus.reset();
    m_toast.reset();
    m_pauseGroup.reset();
    m_group.reset();
    m_gui->removeAllWidgets();
    m_gui.reset();
    if (m_window) m_window->close();
    log::info("Clean shutdown");
    return 0;
}

// ---------------------------------------------------------------- window

void App::createWindow() {
    const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    sf::ContextSettings ctx;
    ctx.antiAliasingLevel = 0;
    const bool fullscreen = m_settings.fullscreen;
    sf::VideoMode mode = fullscreen ? desktop
                                    : sf::VideoMode({static_cast<unsigned>(m_settings.resolutionW), static_cast<unsigned>(m_settings.resolutionH)});
    if (!fullscreen) {
        mode.size.x = std::min(mode.size.x, desktop.size.x);
        mode.size.y = std::min(mode.size.y, desktop.size.y);
    }
    if (!m_window) m_window = std::make_unique<sf::RenderWindow>();
    m_window->create(mode, "Battle Zone Rampage", sf::Style::Default, fullscreen ? sf::State::Fullscreen : sf::State::Windowed, ctx);
    m_window->setVerticalSyncEnabled(m_settings.vsync);
    m_window->setFramerateLimit(m_settings.vsync ? 0u : static_cast<unsigned>(std::max(0, m_settings.fpsLimit)));
    m_window->setKeyRepeatEnabled(false);
    sf::Image icon;
    if (icon.loadFromFile(assets().path("assets/sprites/player/Player1S.png"))) m_window->setIcon(icon);
    if (m_gui) m_gui->setWindow(*m_window);
    log::info("Window ", mode.size.x, "x", mode.size.y, fullscreen ? " fullscreen" : " windowed", m_settings.vsync ? " vsync" : "",
              " fps limit ", m_settings.fpsLimit);
}

void App::updateUiView() {
    const sf::Vector2u size = m_window->getSize();
    const float h = 720.f;
    const float w = std::max(960.f, h * static_cast<float>(size.x) / static_cast<float>(std::max(1u, size.y)));
    m_uiSize = {w, h};
    m_gui->setAbsoluteViewport({0.f, 0.f, static_cast<float>(size.x), static_cast<float>(size.y)});
    m_gui->setAbsoluteView({0.f, 0.f, w, h});
}

void App::saveSettings() {
    if (m_smoke.enabled) return;
    m_input.save(m_settings);
    if (!m_settings.save(m_settingsPath)) log::warn("Could not save settings to ", m_settingsPath);
}

void App::takeScreenshot() {
    sf::Texture tex(m_window->getSize());
    tex.update(*m_window);
    const sf::Image img = tex.copyToImage();
    std::error_code ec;
    fs::create_directories("screenshots", ec);
    const auto t = std::time(nullptr);
    char name[64];
    std::strftime(name, sizeof name, "screenshots/bzr_%Y%m%d_%H%M%S.png", std::localtime(&t));
    if (img.saveToFile(name)) {
        log::info("Saved ", name);
        showToast(tgui::String("Screenshot saved: ") + name, ui::color::Cyan);
    }
}

// ---------------------------------------------------------------- loop

void App::processEvents() {
    while (const std::optional event = m_window->pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            m_quit = true;
            return;
        }
        if (const auto* r = event->getIf<sf::Event::Resized>()) {
            (void)r;
            updateUiView();
            if (m_screen != Screen::Playing) rebuildScreen();
            else if (m_pauseGroup && m_pauseGroup->isVisible()) buildPause();
        }
        if (const auto* k = event->getIf<sf::Event::KeyPressed>()) {
            if (k->code == sf::Keyboard::Key::F12) {
                takeScreenshot();
                continue;
            }
        }

        const bool playing = m_screen == Screen::Playing && m_session;
        const bool paused = playing && m_session->paused();
        if (playing && !paused && !m_input.capturing()) {
            if (const auto* k = event->getIf<sf::Event::KeyPressed>(); k && k->code == sf::Keyboard::Key::Escape) {
                showPause(true);
                continue;
            }
            if (event->is<sf::Event::FocusLost>() && !m_session->isNetwork()) {
                showPause(true);
            }
            m_input.handleEvent(*event);
            m_session->handleEvent(*event, m_input);
            continue;
        }
        if (m_input.capturing()) {
            if (m_input.handleEvent(*event)) {
                if (m_refreshBindings) m_refreshBindings();
                continue;
            }
            if (event->is<sf::Event::MouseButtonPressed>() || event->is<sf::Event::KeyPressed>()) continue;
        }
        if (paused) {
            if (const auto* k = event->getIf<sf::Event::KeyPressed>(); k && k->code == sf::Keyboard::Key::Escape && !m_settingsFromPause) {
                showPause(false);
                continue;
            }
        }
        if (playing) m_input.handleEvent(*event);  // keep focus state current
        m_gui->handleEvent(*event);
    }
}

void App::update(float dt) {
    m_time += dt;
    m_fpsSmoothed = lerp(m_fpsSmoothed, dt > 0.f ? 1.f / dt : 0.f, 0.05f);
    updateNetwork();
    if (m_screen == Screen::Lobby && m_lobbySync) m_lobbySync();

    if (m_session) {
        m_session->update(dt, *m_window, m_input);
        if (m_session->ended()) finishMatch(true);
    }
    const bool hideCursor = m_screen == Screen::Playing && m_session && !m_session->paused() && m_window->hasFocus();
    m_window->setMouseCursorVisible(!hideCursor);

    if (m_toast) {
        m_toastTimer -= dt;
        if (m_toastTimer <= 0.f) {
            m_gui->remove(m_toast);
            m_toast.reset();
        }
    }
    audio().update(dt);
}

void App::render(float dt) {
    m_window->clear(sf::Color(8, 12, 20));
    if (m_session && (m_screen == Screen::Playing)) {
        m_session->render(*m_window);
    } else {
        drawMenuBackground(dt);
    }
    m_window->setView(m_window->getDefaultView());
    m_gui->draw();
    if (!m_smoke.pendingShot.empty()) {
        sf::Texture tex(m_window->getSize());
        tex.update(*m_window);
        std::error_code ec;
        fs::create_directories("screenshots", ec);
        const std::string path = "screenshots/smoke_" + m_smoke.pendingShot + ".png";
        if (tex.copyToImage().saveToFile(path)) log::info("[smoke] saved ", path);
        m_smoke.pendingShot.clear();
    }
    m_window->display();
}

void App::drawLoading(const std::string& what) {
    m_window->clear(sf::Color(8, 12, 20));
    drawMenuBackground(0.f);
    m_window->setView(m_window->getDefaultView());
    const sf::Vector2f size(m_window->getSize());
    sf::RectangleShape dim(size);
    dim.setFillColor(sf::Color(0, 0, 0, 170));
    m_window->draw(dim);
    sf::Text t(assets().font(), what, static_cast<unsigned>(28.f * size.y / 720.f));
    t.setFillColor(sf::Color(255, 220, 140));
    const auto b = t.getLocalBounds();
    t.setOrigin(b.position + b.size * 0.5f);
    t.setPosition(size * 0.5f);
    m_window->draw(t);
    m_window->display();
}

// ---------------------------------------------------------------- menu backdrop

void App::drawMenuBackground(float dt) {
    const sf::Vector2f size(m_window->getSize());
    m_window->setView(m_window->getDefaultView());
    const sf::Texture& bg = assets().texture("assets/background/gmbg.jpg", true);
    sf::Sprite s(bg);
    const sf::Vector2f ts(bg.getSize());
    // Slow "Ken Burns" drift.
    const float zoom = 1.08f + 0.04f * std::sin(m_time * 0.07f);
    const float scale = std::max(size.x / ts.x, size.y / ts.y) * zoom;
    s.setScale({scale, scale});
    s.setOrigin(ts * 0.5f);
    s.setPosition(size * 0.5f + sf::Vector2f(std::sin(m_time * 0.05f) * size.x * 0.02f, std::cos(m_time * 0.043f) * size.y * 0.015f));
    s.setColor(sf::Color(150, 155, 170));
    m_window->draw(s);

    sf::VertexArray va(sf::PrimitiveType::Triangles);
    // Left-to-right dark gradient for panel legibility, plus a vignette at the bottom.
    client::draw::quad4(va, {0.f, 0.f}, {size.x * 0.75f, 0.f}, {size.x * 0.75f, size.y}, {0.f, size.y}, sf::Color(6, 10, 20, 235),
                        sf::Color(6, 10, 20, 40), sf::Color(6, 10, 20, 40), sf::Color(6, 10, 20, 235));
    client::draw::quad4(va, {0.f, size.y * 0.6f}, {size.x, size.y * 0.6f}, size, {0.f, size.y}, sf::Color(0, 0, 0, 0), sf::Color(0, 0, 0, 0),
                        sf::Color(0, 0, 0, 200), sf::Color(0, 0, 0, 200));
    m_window->draw(va);

    // Rising embers.
    if (dt > 0.f) {
        auto& rng = m_menuParticles.rng();
        if (rng.chance(std::min(1.f, dt * 40.f))) {
            client::ParticleSpec p;
            p.pos = {rng.range(0.f, size.x), size.y + 10.f};
            p.vel = {rng.range(-20.f, 20.f), rng.range(-90.f, -40.f)};
            p.life = rng.range(4.f, 9.f);
            p.size0 = rng.range(2.f, 5.f);
            p.size1 = 0.f;
            p.color0 = rng.chance(0.5f) ? sf::Color(255, 180, 80, 200) : sf::Color(120, 210, 255, 170);
            p.color1 = sf::Color(255, 90, 30, 0);
            m_menuParticles.emit(p);
        }
        m_menuParticles.update(dt);
    }
    sf::View v(sf::FloatRect({0.f, 0.f}, size));
    m_menuParticles.draw(*m_window, v, true);

    if (m_screen == Screen::MainMenu && m_logo) {
        const float k = size.y / 720.f;
        const float x = (m_uiSize.x * 0.5f + 40.f) / m_uiSize.x * size.x;
        m_logo->setCharacterSize(static_cast<unsigned>(58.f * k));
        m_logo->setStyle(sf::Text::Bold);
        const auto b = m_logo->getLocalBounds();
        const float maxW = size.x - x - 30.f * k;
        const float fit = b.size.x > maxW ? maxW / b.size.x : 1.f;
        m_logo->setScale({fit, fit});
        m_logo->setOrigin({b.position.x, b.position.y});
        // Glow pass
        for (int i = 3; i >= 1; --i) {
            m_logo->setFillColor(sf::Color(255, 150, 40, static_cast<std::uint8_t>(30 / i)));
            m_logo->setOutlineColor(sf::Color(255, 120, 30, static_cast<std::uint8_t>(40 / i)));
            m_logo->setOutlineThickness(static_cast<float>(i) * 4.f * k);
            m_logo->setPosition({x, 150.f * k});
            m_window->draw(*m_logo);
        }
        m_logo->setOutlineThickness(3.f * k);
        m_logo->setOutlineColor(sf::Color(40, 20, 10, 220));
        m_logo->setFillColor(sf::Color(255, 214, 120));
        m_window->draw(*m_logo);
        m_logoSub->setCharacterSize(static_cast<unsigned>(17.f * k));
        m_logoSub->setFillColor(sf::Color(200, 215, 235, 220));
        m_logoSub->setLetterSpacing(2.f);
        m_logoSub->setPosition({x + 4.f * k, 150.f * k + b.size.y * fit + 26.f * k});
        m_window->draw(*m_logoSub);
    }
}

// ---------------------------------------------------------------- matches

void App::startSolo(const client::LocalMatchSetup& setup) {
    drawLoading("Loading " + mapInfo(setup.mapIndex).name + "...");
    std::string err;
    auto session = client::GameSession::createLocal(setup, m_settings, &err);
    if (!session) {
        log::error("Cannot start match: ", err);
        showToast("Could not load the map: " + err, ui::color::Bad);
        return;
    }
    m_lastSolo = setup;
    m_lastWasSolo = true;
    m_session = std::move(session);
    m_input.clearLatched();
    setScreen(Screen::Playing);
    audio().playMusic("assets/audio/music/battle.ogg", 1.5f);
}

void App::hostGame() {
    leaveNetwork();
    net::LobbySettings ls;
    ls.mode = static_cast<GameMode>(std::clamp(m_settings.hostMode, 0, 2));
    ls.mapIndex = static_cast<std::uint8_t>(std::clamp(m_settings.hostMap, 0, static_cast<int>(mapCatalog().size()) - 1));
    ls.scoreLimit = static_cast<std::uint16_t>(m_settings.hostScoreLimit);
    ls.timeLimitMinutes = static_cast<std::uint8_t>(m_settings.hostMinutes);
    ls.botCount = static_cast<std::uint8_t>(m_settings.hostBots);
    ls.botDifficulty = static_cast<BotDifficulty>(std::clamp(m_settings.hostDifficulty, 0, 3));
    m_server = std::make_unique<net::Server>();
    std::string err;
    const std::uint32_t code = net::generateRoomCode();
    if (!m_server->start(net::kDefaultPort, ls, &err, code)) {
        m_server.reset();
        log::error("Could not host: ", err);
        setMpStatus("Could not host: " + err, ui::color::Bad);
        audio().play(Sfx::UiError);
        return;
    }
    joinGame(code, "127.0.0.1");  // the host plays through its own server over loopback
}

void App::setMpStatus(const std::string& text, tgui::Color color) {
    m_netStatus = text;
    if (m_mpStatus) {
        m_mpStatus->setText(text);
        m_mpStatus->getRenderer()->setTextColor(color);
    }
}

void App::joinGame(std::uint32_t code, const std::string& address) {
    if (!m_net) m_net = std::make_unique<net::NetClient>();
    m_roomCode = code;
    net::HelloMsg hello;
    hello.tuningHash = tuning().hash();
    hello.name = net::sanitizeName(m_settings.playerName);
    hello.character = static_cast<std::uint8_t>(m_settings.character);
    hello.special = static_cast<std::uint8_t>(m_settings.special);
    hello.roomCode = code;
    m_connecting = true;
    if (!address.empty()) {
        m_net->connect(address, net::kDefaultPort, hello);
        setMpStatus("Connecting to " + address + "...", ui::color::Cyan);
    } else {
        m_net->joinRoom(code, hello);
        setMpStatus("Searching your network for room " + net::formatRoomCode(code) + "...", ui::color::Cyan);
    }
}

void App::leaveNetwork(const std::string& reason) {
    if (m_net) {
        m_net->disconnect();
        m_net.reset();
    }
    if (m_server) {
        m_server->stop();
        m_server.reset();
    }
    m_connecting = false;
    m_lobbyVersion = 0;
    if (!reason.empty()) m_netStatus = reason;
}

void App::updateNetwork() {
    if (!m_net) return;
    m_net->update();
    const auto state = m_net->state();

    if (state == net::NetClient::State::Failed || state == net::NetClient::State::Closed) {
        const std::string why = m_net->error().empty() ? std::string("Disconnected") : m_net->error();
        log::warn("Network: ", why);
        const bool wasPlaying = m_screen == Screen::Playing && m_session && m_session->isNetwork();
        if (wasPlaying) {
            m_session.reset();
            audio().playMusic("assets/audio/music/menu.ogg", 1.5f);
        }
        leaveNetwork(why);
        if (m_screen != Screen::Multiplayer) setScreen(Screen::Multiplayer);
        if (m_mpStatus) {
            m_mpStatus->setText(why);
            m_mpStatus->getRenderer()->setTextColor(ui::color::Bad);
        }
        audio().play(Sfx::UiError);
        return;
    }
    if (m_connecting && state == net::NetClient::State::Connecting && m_server == nullptr) {
        const std::string text = "Room found - connecting to " + m_net->hostAddress() + "...";
        if (m_netStatus != text) setMpStatus(text, ui::color::Cyan);
    }
    if (state == net::NetClient::State::Connected && m_connecting) {
        m_connecting = false;
        setScreen(Screen::Lobby);
    }
    if (auto start = m_net->takeMatchStart()) {
        if (m_session) m_session.reset();
        drawLoading("Loading " + mapInfo(start->settings.mapIndex).name + "...");
        std::string err;
        m_session = client::GameSession::createNetwork(*m_net, *start, m_settings, &err);
        if (!m_session) {
            leaveNetwork("Could not load the map: " + err);
            setScreen(Screen::Multiplayer);
            return;
        }
        m_lastWasSolo = false;
        m_input.clearLatched();
        setScreen(Screen::Playing);
        audio().playMusic("assets/audio/music/battle.ogg", 1.5f);
    }
}

void App::finishMatch(bool completed) {
    if (!m_session) return;
    m_results = m_session->results();
    m_results.completed = completed && m_results.completed;
    m_award = m_profile.record(m_results);
    if (!m_smoke.enabled) m_profile.save(m_profilePath);  // automated runs never touch the player's profile
    for (const auto& id : m_award.newAchievements) log::info("Achievement unlocked: ", id);
    m_session.reset();
    audio().setJetpack(0.f);
    audio().playMusic("assets/audio/music/menu.ogg", 2.f);
    if (completed) {
        const bool lost = !m_results.won && m_results.mode != GameMode::Training;
        audio().play(lost ? Sfx::Defeat : Sfx::Victory, 0.9f, 0.f);
        setScreen(Screen::Results);
    } else if (m_net) {
        leaveNetwork();
        setScreen(Screen::Multiplayer);
    } else {
        setScreen(Screen::MainMenu);
    }
}

}  // namespace bzr

namespace bzr {

// ---------------------------------------------------------------- smoke automation

void App::updateSmoke(float dt) {
    Smoke& s = m_smoke;
    s.t += dt;
    auto next = [&](float after) {
        if (s.t < after) return false;
        s.t = 0.f;
        ++s.stage;
        return true;
    };
    // Frames that saved a screenshot (PNG encoding) are not representative: skip the next one.
    static bool skip = false;
    if (m_screen == Screen::Playing && m_session && !skip) s.frameTimes.push_back(dt);
    skip = false;
    struct SkipIfShot {
        Smoke& s;
        ~SkipIfShot() { skip = !s.pendingShot.empty(); }
    } skipIfShot{s};
    switch (s.stage) {
        case 0: if (next(1.0f)) s.pendingShot = "01_main_menu"; break;
        case 1: if (next(0.3f)) { m_soloTraining = false; setScreen(Screen::Solo); } break;
        case 2: if (next(0.6f)) s.pendingShot = "02_solo"; break;
        case 3: if (next(0.3f)) setScreen(Screen::Multiplayer); break;
        case 4:  // screenshot, then search for a room nobody hosts and capture the error
            if (s.probe == 0 && s.t >= 0.6f) { s.pendingShot = "03_multiplayer"; s.probe = 1; s.t = 0.f; }
            else if (s.probe == 1 && s.t >= 0.3f) { joinGame(100000); s.probe = 2; s.t = 0.f; }
            else if (s.probe == 2 && !m_net) { s.probe = 3; s.t = 0.f; }
            else if (s.probe == 2 && s.t > 8.f) { log::error("[smoke] room search never finished"); s.probe = 3; }
            else if (s.probe == 3 && s.t >= 0.5f) { s.pendingShot = "03b_join_not_found"; s.probe = 4; s.t = 0.f; }
            else if (s.probe == 4 && s.t >= 0.3f) { s.t = 0.f; ++s.stage; }
            break;
        case 5: if (next(0.3f)) { m_settingsReturn = Screen::MainMenu; setScreen(Screen::Settings); } break;
        case 6: if (next(0.6f)) s.pendingShot = "04_settings"; break;
        case 7: if (next(0.3f)) setScreen(Screen::Profile); break;
        case 8: if (next(0.6f)) s.pendingShot = "05_profile"; break;
        case 9: if (next(0.3f)) setScreen(Screen::About); break;
        case 10: if (next(0.6f)) s.pendingShot = "06_about"; break;
        case 11:
            if (next(0.3f)) {
                if (s.network) {
                    m_settings.hostBots = 3;
                    m_settings.hostMode = 0;
                    m_settings.hostMap = s.mapIndex;
                    hostGame();
                } else {
                    client::LocalMatchSetup setup;
                    setup.mapIndex = std::min(s.mapIndex, static_cast<int>(mapCatalog().size()) - 1);
                    setup.player.name = "Smoke";
                    setup.config.mode = s.mode;
                    const bool teams = s.mode == GameMode::TeamDeathmatch;
                    if (teams) setup.player.team = Team::Red;
                    const int botCount = s.mode == GameMode::Duel ? 1 : 7;
                    setup.config.timeLimit = 0.f;
                    setup.config.scoreLimit = 0;
                    setup.config.seed = 77;
                    for (int i = 0; i < botCount; ++i) {
                        FighterSetup b;
                        b.isBot = true;
                        if (teams) b.team = i % 2 == 0 ? Team::Blue : Team::Red;
                        b.name = "Bot " + std::to_string(i + 1);
                        b.character = static_cast<std::uint8_t>(4 + i % 3);
                        b.special = static_cast<Special>(i % kSpecialCount);
                        b.difficulty = BotDifficulty::Hard;
                        setup.bots.push_back(b);
                    }
                    startSolo(setup);
                    if (m_session) m_session->setAutopilot(true);
                }
            }
            break;
        case 12:
            if (s.network) {
                if (m_screen == Screen::Lobby && s.t > 1.0f) {
                    s.pendingShot = "07_lobby";
                    if (m_server) m_server->requestStartMatch();
                    s.t = 0.f;
                    ++s.stage;
                } else if (s.t > 10.f) {
                    log::error("[smoke] never reached the lobby");
                    m_quit = true;
                }
            } else {
                s.t = 0.f;
                ++s.stage;
            }
            break;
        case 13:
            if (m_screen == Screen::Playing && m_session) {
                const float at[] = {4.f, s.matchSeconds * 0.5f, s.matchSeconds - 1.f};
                static int shot = 0;
                if (shot < 3 && s.t > at[shot]) {
                    s.pendingShot = std::string(s.network ? "net_" : "") + "match_" + std::to_string(shot + 1);
                    ++shot;
                }
                if (s.t > s.matchSeconds) {
                    s.t = 0.f;
                    ++s.stage;
                    if (s.network) finishMatch(false);
                    else m_session->forceEnd();
                }
            } else if (s.t > 15.f) {
                log::error("[smoke] match never started");
                m_quit = true;
            }
            break;
        case 14:
            if (s.network) {
                s.stage = 99;
            } else if (m_screen != Screen::Results) {
                if (s.t > 10.f) {
                    log::error("[smoke] results never shown");
                    s.stage = 99;
                } else {
                    s.resultsT = 0.f;
                }
            } else if ((s.resultsT += dt) > 0.8f) {  // let the screen's fade-in finish
                s.pendingShot = "08_results";
                s.t = 0.f;
                ++s.stage;
            }
            break;
        case 15: if (next(0.5f)) s.stage = 99; break;
        default: if (s.t > 0.3f) m_quit = true; break;
    }
}

void App::reportSmoke() {
    auto& ft = m_smoke.frameTimes;
    if (ft.size() < 10) {
        log::warn("[smoke] not enough frames measured (", ft.size(), ")");
        return;
    }
    // Ignore the first second (loading, shader warm-up).
    std::vector<float> v(ft.begin() + std::min<std::size_t>(ft.size() / 10, 120), ft.end());
    std::sort(v.begin(), v.end());
    double sum = 0.0;
    for (float x : v) sum += x;
    const double avg = sum / static_cast<double>(v.size());
    const float p99 = v[static_cast<std::size_t>(static_cast<double>(v.size() - 1) * 0.99)];
    log::info("[smoke] frames=", v.size(), " avg_ms=", avg * 1000.0, " avg_fps=", 1.0 / avg, " p99_ms=", p99 * 1000.f,
              " max_ms=", v.back() * 1000.f, " fps_limit=", m_settings.fpsLimit, " vsync=", m_settings.vsync);
}

}  // namespace bzr

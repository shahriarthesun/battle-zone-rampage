// All menu screens (TGUI). Layout is in a fixed 720-unit-tall logical space;
// the width follows the window aspect ratio (see App::updateUiView).

#include "app/App.hpp"

#include "client/Assets.hpp"
#include "client/Audio.hpp"
#include "core/Log.hpp"
#include "sim/MapCatalog.hpp"
#include "sim/Tuning.hpp"

#include <SFML/Network/IpAddress.hpp>

#include <cstdio>

namespace bzr {

using namespace bzr::sim;
using namespace bzr::ui;
using client::assets;
using client::audio;
using client::Sfx;

namespace {
const char* kCharacterNames[4] = {"Nova", "Ember", "Atlas", "Iris"};
const char* kCharacterFiles[4] = {"assets/sprites/player/Player1S.png", "assets/sprites/player/Player2S.png",
                                  "assets/sprites/player/Player3S.png", "assets/sprites/player/Player4S.png"};

const std::vector<int> kTimeChoices = {3, 5, 8, 10, 15, 0};
const std::vector<int> kScoreChoices = {10, 15, 20, 25, 30, 50, 0};

std::vector<tgui::String> timeItems() {
    std::vector<tgui::String> v;
    for (int t : kTimeChoices) v.emplace_back(t == 0 ? tgui::String("No limit") : tgui::String(std::to_string(t) + " minutes"));
    return v;
}
std::vector<tgui::String> scoreItems() {
    std::vector<tgui::String> v;
    for (int s : kScoreChoices) v.emplace_back(s == 0 ? tgui::String("No limit") : tgui::String(std::to_string(s) + " kills"));
    return v;
}
std::size_t indexOf(const std::vector<int>& v, int value, std::size_t fallback) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i] == value) return i;
    return fallback;
}
std::vector<tgui::String> mapItems() {
    std::vector<tgui::String> v;
    for (const auto& m : mapCatalog()) v.emplace_back(m.name);
    return v;
}
std::vector<tgui::String> difficultyItems() {
    std::vector<tgui::String> v;
    for (int i = 0; i < static_cast<int>(BotDifficulty::Count); ++i) v.emplace_back(difficultyName(static_cast<BotDifficulty>(i)));
    return v;
}
std::vector<tgui::String> specialItems() {
    std::vector<tgui::String> v;
    for (int i = 0; i < kSpecialCount; ++i) v.emplace_back(abilityDef(static_cast<Special>(i)).name);
    return v;
}
tgui::String fmt(const char* f, double a) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, a);
    return buf;
}
}  // namespace

// ---------------------------------------------------------------- infrastructure

tgui::Group::Ptr App::newScreenGroup() {
    if (m_group) m_gui->remove(m_group);
    m_group = tgui::Group::create({m_uiSize.x, m_uiSize.y});
    m_gui->add(m_group);
    m_group->showWithEffect(tgui::ShowEffectType::Fade, std::chrono::milliseconds(160));
    return m_group;
}

void App::setScreen(Screen s) {
    if (s != Screen::Settings) m_settingsFromPause = false;
    m_screen = s;
    rebuildScreen();
}

void App::rebuildScreen() {
    m_lobbyList.reset();
    m_lobbyInfo.reset();
    m_lobbyCode.reset();
    m_lobbyStart.reset();
    m_lobbySync = nullptr;
    m_mpStatus.reset();
    m_refreshBindings = nullptr;
    m_input.cancelCapture();
    if (m_pauseGroup) {
        m_gui->remove(m_pauseGroup);
        m_pauseGroup.reset();
    }
    switch (m_screen) {
        case Screen::MainMenu: buildMainMenu(); break;
        case Screen::Solo: buildSolo(m_soloTraining); break;
        case Screen::Multiplayer: buildMultiplayer(); break;
        case Screen::Lobby: buildLobby(); break;
        case Screen::Settings: buildSettings(); break;
        case Screen::Profile: buildProfile(); break;
        case Screen::About: buildAbout(); break;
        case Screen::Results: buildResults(); break;
        case Screen::Playing:
            if (m_group) m_gui->remove(m_group);
            m_group.reset();
            break;
    }
}

void App::showToast(const tgui::String& text, tgui::Color c) {
    if (m_toast) m_gui->remove(m_toast);
    m_toast = label(text, 16, c);
    m_toast->getRenderer()->setBackgroundColor({8, 12, 20, 230});
    m_toast->getRenderer()->setBorders({1});
    m_toast->getRenderer()->setBorderColor(c);
    m_toast->getRenderer()->setPadding({12, 8, 12, 8});
    m_toast->setAutoSize(true);
    m_toast->setPosition({"(&.width - width) / 2", 20.f});
    m_gui->add(m_toast);
    m_toastTimer = 3.5f;
}

// Name, character and special ability: shared by the solo and multiplayer screens.
tgui::Panel::Ptr App::buildLoadout(tgui::Container::Ptr parent, float x, float y, float w) {
    auto p = panel(color::PanelLight, 8.f);
    p->setPosition({x, y});
    p->setSize({w, 330.f});
    parent->add(p);
    auto head = label("YOUR FIGHTER", 15, color::Accent);
    head->setPosition({16.f, 12.f});
    p->add(head);
    Column col(p, 16.f, 40.f, w - 32.f);
    auto name = col.row("Name", edit(m_settings.playerName, 16), 32.f, 0.3f);
    auto* nameRaw = name.get();
    name->onTextChange([this, nameRaw] {
        const std::string n = nameRaw->getText().toStdString();
        if (!n.empty()) m_settings.playerName = net::sanitizeName(n);
    });

    // Character cards
    const float cw = (w - 32.f - 3 * 8.f) / 4.f;
    std::vector<tgui::Panel::Ptr> cards;
    const float cy = col.y();
    for (int i = 0; i < 4; ++i) {
        auto card = panel(i == m_settings.character ? tgui::Color(255, 196, 64, 70) : tgui::Color(255, 255, 255, 12), 6.f);
        card->getRenderer()->setBorderColor(i == m_settings.character ? color::Accent : tgui::Color(255, 255, 255, 30));
        card->getRenderer()->setBorders({2});
        card->setPosition({16.f + static_cast<float>(i) * (cw + 8.f), cy});
        card->setSize({cw, 100.f});
        auto pic = tgui::Picture::create(tgui::Texture(assets().path(kCharacterFiles[i])));
        pic->getRenderer()->setTexture(tgui::Texture(assets().path(kCharacterFiles[i])));
        const auto ts = pic->getSize();
        const float scale = std::min((cw - 10.f) / ts.x, 70.f / ts.y);
        pic->setSize({ts.x * scale, ts.y * scale});
        pic->setPosition({(cw - ts.x * scale) * 0.5f, 6.f});
        pic->setIgnoreMouseEvents(true);
        card->add(pic);
        auto nm = label(kCharacterNames[i], 13, color::Text);
        nm->setPosition({"(&.width - width) / 2", 78.f});
        nm->setIgnoreMouseEvents(true);
        card->add(nm);
        p->add(card);
        cards.push_back(card);
    }
    for (int i = 0; i < 4; ++i) {
        std::vector<tgui::Panel*> raw;
        for (auto& c : cards) raw.push_back(c.get());
        cards[static_cast<std::size_t>(i)]->onClick([this, i, raw] {
            m_settings.character = i;
            audio().play(Sfx::UiClick, 0.8f);
            for (int j = 0; j < 4; ++j) {
                raw[static_cast<std::size_t>(j)]->getRenderer()->setBackgroundColor(j == i ? tgui::Color(255, 196, 64, 70) : tgui::Color(255, 255, 255, 12));
                raw[static_cast<std::size_t>(j)]->getRenderer()->setBorderColor(j == i ? color::Accent : tgui::Color(255, 255, 255, 30));
            }
        });
        cards[static_cast<std::size_t>(i)]->onMouseEnter([] { audio().play(Sfx::UiHover, 0.4f); });
    }
    col.skip(110.f);
    auto special = col.row("Special", combo(specialItems(), static_cast<std::size_t>(m_settings.special)), 32.f, 0.3f);
    auto desc = label(abilityDef(static_cast<Special>(m_settings.special)).description, 14, color::Muted);
    desc->setPosition({16.f, col.y()});
    desc->setSize({w - 32.f, 60.f});
    p->add(desc);
    auto* descRaw = desc.get();
    auto* specialRaw = special.get();
    special->onItemSelect([this, descRaw, specialRaw] {
        m_settings.special = std::clamp(specialRaw->getSelectedItemIndex(), 0, kSpecialCount - 1);
        descRaw->setText(abilityDef(static_cast<Special>(m_settings.special)).description);
    });
    return p;
}

// ---------------------------------------------------------------- main menu

void App::buildMainMenu() {
    auto g = newScreenGroup();
    const float H = m_uiSize.y;
    auto side = panel({8, 12, 22, 215}, 0.f);
    side->getRenderer()->setBorders({0, 0, 1, 0});
    side->setPosition({0.f, 0.f});
    side->setSize({380.f, H});
    g->add(side);
    auto bar = accentBar();
    bar->setPosition({0.f, 0.f});
    bar->setSize({4.f, H});
    g->add(bar);

    auto brand = title("BZR", 46);
    brand->getRenderer()->setTextColor(color::Accent);
    brand->setPosition({44.f, 54.f});
    g->add(brand);
    auto tag = label("BATTLE ZONE RAMPAGE", 14, color::Muted);
    tag->setPosition({48.f, 112.f});
    g->add(tag);

    struct Entry { const char* text; ButtonKind kind; std::function<void()> fn; };
    const std::vector<Entry> entries = {
        {"PLAY SOLO", ButtonKind::Primary, [this] { m_soloTraining = false; setScreen(Screen::Solo); }},
        {"MULTIPLAYER (LAN)", ButtonKind::Normal, [this] { setScreen(Screen::Multiplayer); }},
        {"TRAINING RANGE", ButtonKind::Normal, [this] { m_soloTraining = true; setScreen(Screen::Solo); }},
        {"PROFILE & ACHIEVEMENTS", ButtonKind::Normal, [this] { setScreen(Screen::Profile); }},
        {"SETTINGS", ButtonKind::Normal, [this] { m_settingsReturn = Screen::MainMenu; setScreen(Screen::Settings); }},
        {"ABOUT & CREDITS", ButtonKind::Normal, [this] { setScreen(Screen::About); }},
        {"QUIT", ButtonKind::Ghost, [this] { m_quit = true; }},
    };
    float y = 175.f;
    for (const auto& e : entries) {
        auto b = button(e.text, e.kind, 18);
        b->setPosition({44.f, y});
        b->setSize({296.f, e.kind == ButtonKind::Primary ? 56.f : 46.f});
        b->onPress(e.fn);
        g->add(b);
        y += (e.kind == ButtonKind::Primary ? 56.f : 46.f) + 12.f;
    }

    // Player card
    auto card = panel(color::Panel, 10.f);
    card->setPosition({m_uiSize.x - 420.f, H - 176.f});
    card->setSize({390.f, 146.f});
    g->add(card);
    auto pic = tgui::Picture::create(tgui::Texture(assets().path(kCharacterFiles[std::clamp(m_settings.character, 0, 3)])));
    const auto ts = pic->getSize();
    pic->setSize({ts.x * 1.8f, ts.y * 1.8f});
    pic->setPosition({16.f, (146.f - ts.y * 1.8f) * 0.5f});
    card->add(pic);
    auto pname = label(m_settings.playerName, 22, color::Text);
    pname->getRenderer()->setTextStyle(tgui::TextStyle::Bold);
    pname->setPosition({130.f, 18.f});
    card->add(pname);
    auto lvl = label("LEVEL " + std::to_string(m_profile.level()), 15, color::Accent);
    lvl->setPosition({130.f, 50.f});
    card->add(lvl);
    auto xp = tgui::ProgressBar::create();
    xp->setMinimum(0);
    xp->setMaximum(static_cast<unsigned>(m_profile.xpForNextLevel()));
    xp->setValue(static_cast<unsigned>(m_profile.xpIntoLevel()));
    xp->setText(std::to_string(m_profile.xpIntoLevel()) + " / " + std::to_string(m_profile.xpForNextLevel()) + " XP");
    xp->setTextSize(12);
    xp->setPosition({130.f, 76.f});
    xp->setSize({240.f, 18.f});
    card->add(xp);
    auto ach = label(std::to_string(m_profile.unlockedCount()) + "/" + std::to_string(achievementList().size()) + " achievements   " +
                         std::to_string(m_profile.stat("wins")) + " wins",
                     13, color::Muted);
    ach->setPosition({130.f, 106.f});
    card->add(ach);

    auto ver = label("v2.0  -  F12 screenshot  -  SFML 3.0 / TGUI 1.10", 12, {130, 140, 160});
    ver->setPosition({44.f, H - 30.f});
    g->add(ver);
}

// ---------------------------------------------------------------- solo / training

void App::buildSolo(bool training) {
    auto g = newScreenGroup();
    const float W = 940.f, Hh = 560.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title(training ? "TRAINING RANGE" : "SOLO MATCH", 30);
    t->setPosition({28.f, 20.f});
    root->add(t);
    auto sub = label(training ? "Practice against passive target bots. Infinite ammo, no score, no XP."
                              : "Fight bots offline. Everything here is remembered for next time.",
                     14, color::Muted);
    sub->setPosition({30.f, 62.f});
    root->add(sub);

    buildLoadout(root, 28.f, 100.f, 420.f);

    // Match settings column
    auto mp = panel(color::PanelLight, 8.f);
    mp->setPosition({468.f, 100.f});
    mp->setSize({W - 496.f, 330.f});
    root->add(mp);
    auto head = label("MATCH", 15, color::Accent);
    head->setPosition({16.f, 12.f});
    mp->add(head);
    Column col(mp, 16.f, 40.f, W - 496.f - 32.f);

    const std::vector<tgui::String> modes = {"Free-for-All", "Team Deathmatch", "Duel (1v1)"};
    tgui::ComboBox::Ptr mode;
    if (!training) mode = col.row("Mode", combo(modes, static_cast<std::size_t>(std::clamp(m_settings.soloMode, 0, 2))));
    auto map = col.row("Map", combo(mapItems(), static_cast<std::size_t>(std::clamp(m_settings.soloMap, 0, static_cast<int>(mapCatalog().size()) - 1))));
    auto mapDesc = label(mapInfo(m_settings.soloMap).description, 13, color::Muted);
    mapDesc->setPosition({col.x(), col.y() - 4.f});
    mapDesc->setSize({col.width(), 36.f});
    mp->add(mapDesc);
    col.skip(36.f);
    auto bots = col.row("Bots", slider(1.f, 7.f, static_cast<float>(std::clamp(m_settings.soloBots, 1, 7))), 22.f);
    auto botsLabel = label(std::to_string(std::clamp(m_settings.soloBots, 1, 7)), 15, color::Text);
    botsLabel->setPosition({col.x() + col.width() * 0.42f - 30.f, col.y() - 30.f});
    mp->add(botsLabel);
    tgui::ComboBox::Ptr diff, time, score;
    if (!training) {
        diff = col.row("Difficulty", combo(difficultyItems(), static_cast<std::size_t>(std::clamp(m_settings.soloDifficulty, 0, 3))));
        time = col.row("Time limit", combo(timeItems(), indexOf(kTimeChoices, m_settings.soloMinutes, 1)));
        score = col.row("Score limit", combo(scoreItems(), indexOf(kScoreChoices, m_settings.soloScoreLimit, 2)));
    }
    auto* botsRaw = bots.get();
    auto* botsLabelRaw = botsLabel.get();
    bots->onValueChange([this, botsRaw, botsLabelRaw] {
        m_settings.soloBots = static_cast<int>(botsRaw->getValue());
        botsLabelRaw->setText(std::to_string(m_settings.soloBots));
    });
    auto* mapRaw = map.get();
    auto* mapDescRaw = mapDesc.get();
    map->onItemSelect([this, mapRaw, mapDescRaw] {
        m_settings.soloMap = std::max(0, mapRaw->getSelectedItemIndex());
        mapDescRaw->setText(mapInfo(m_settings.soloMap).description);
    });
    if (mode) {
        auto* modeRaw = mode.get();
        mode->onItemSelect([this, modeRaw, botsRaw] {
            m_settings.soloMode = std::max(0, modeRaw->getSelectedItemIndex());
            botsRaw->setEnabled(m_settings.soloMode != 2);
        });
        bots->setEnabled(m_settings.soloMode != 2);
    }
    if (diff) {
        auto* d = diff.get();
        diff->onItemSelect([this, d] { m_settings.soloDifficulty = std::max(0, d->getSelectedItemIndex()); });
        auto* tm = time.get();
        time->onItemSelect([this, tm] { m_settings.soloMinutes = kTimeChoices[static_cast<std::size_t>(std::max(0, tm->getSelectedItemIndex()))]; });
        auto* sc = score.get();
        score->onItemSelect([this, sc] { m_settings.soloScoreLimit = kScoreChoices[static_cast<std::size_t>(std::max(0, sc->getSelectedItemIndex()))]; });
    }

    // Controls reminder
    auto hint = label("Move A/D  -  Jump/Jetpack W or Space  -  Dash Shift  -  Fire LMB  -  Special RMB  -  Grenade G  -  Weapons 1-5 / wheel",
                      13, color::Muted);
    hint->setPosition({30.f, 446.f});
    hint->setSize({W - 60.f, 40.f});
    root->add(hint);

    auto back = button("BACK", ButtonKind::Ghost);
    back->setPosition({28.f, Hh - 70.f});
    back->setSize({160.f, 48.f});
    back->onPress([this] {
        saveSettings();
        setScreen(Screen::MainMenu);
    });
    root->add(back);
    auto start = button(training ? "START TRAINING" : "START MATCH", ButtonKind::Primary, 20);
    start->setPosition({W - 288.f, Hh - 74.f});
    start->setSize({260.f, 54.f});
    start->onPress([this, training] {
        saveSettings();
        client::LocalMatchSetup s;
        s.mapIndex = m_settings.soloMap;
        s.player.name = m_settings.playerName;
        s.player.character = static_cast<std::uint8_t>(m_settings.character);
        s.player.special = static_cast<Special>(m_settings.special);
        static const char* botNames[] = {"Viper", "Rook", "Jinx", "Talon", "Echo", "Brick", "Wraith", "Nyx"};
        if (training) {
            s.config.mode = GameMode::Training;
            s.config.timeLimit = 0.f;
            s.config.scoreLimit = 0;
            s.config.warmupTime = 1.f;
            s.config.infiniteAmmoForHumans = true;
            for (int i = 0; i < std::clamp(m_settings.soloBots, 1, 7); ++i) {
                FighterSetup b;
                b.isBot = true;
                b.passiveBot = true;
                b.name = std::string("Dummy ") + std::to_string(i + 1);
                b.character = static_cast<std::uint8_t>(4 + i % 3);
                b.difficulty = BotDifficulty::Normal;
                s.bots.push_back(b);
            }
        } else {
            s.config.mode = static_cast<GameMode>(std::clamp(m_settings.soloMode, 0, 2));
            s.config.timeLimit = static_cast<float>(m_settings.soloMinutes) * 60.f;
            s.config.scoreLimit = m_settings.soloScoreLimit;
            const int count = s.config.mode == GameMode::Duel ? 1 : std::clamp(m_settings.soloBots, 1, 7);
            int red = 1, blue = 0;
            if (s.config.mode == GameMode::TeamDeathmatch) s.player.team = Team::Red;
            for (int i = 0; i < count; ++i) {
                FighterSetup b;
                b.isBot = true;
                b.name = botNames[i % 8];
                b.character = static_cast<std::uint8_t>(4 + i % 3);
                b.special = static_cast<Special>((i * 3 + 1) % kSpecialCount);
                b.difficulty = static_cast<BotDifficulty>(std::clamp(m_settings.soloDifficulty, 0, 3));
                if (s.config.mode == GameMode::TeamDeathmatch) {
                    b.team = blue < red ? Team::Blue : Team::Red;
                    (b.team == Team::Red ? red : blue)++;
                }
                s.bots.push_back(b);
            }
        }
        s.config.seed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        startSolo(s);
    });
    root->add(start);
}

// ---------------------------------------------------------------- multiplayer

void App::buildMultiplayer() {
    auto g = newScreenGroup();
    const float W = 980.f, Hh = 590.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title("MULTIPLAYER  -  ROOMS", 30);
    t->setPosition({28.f, 20.f});
    root->add(t);
    auto sub = label("Host a room and share its 6-digit code. Friends on the same Wi-Fi join with the code (up to 4 players).", 14, color::Muted);
    sub->setPosition({30.f, 62.f});
    root->add(sub);

    buildLoadout(root, 28.f, 100.f, 400.f);

    // Host panel
    const float hx = 448.f, hw = W - hx - 28.f;
    auto hp = panel(color::PanelLight, 8.f);
    hp->setPosition({hx, 100.f});
    hp->setSize({hw, 340.f});
    root->add(hp);
    auto hh = label("HOST A GAME", 15, color::Accent);
    hh->setPosition({16.f, 12.f});
    hp->add(hh);
    Column col(hp, 16.f, 40.f, hw - 32.f);
    auto mode = col.row("Mode", combo({"Free-for-All", "Team Deathmatch (2v2)", "Duel (1v1)"}, static_cast<std::size_t>(std::clamp(m_settings.hostMode, 0, 2))), 30.f);
    auto map = col.row("Map", combo(mapItems(), static_cast<std::size_t>(std::clamp(m_settings.hostMap, 0, static_cast<int>(mapCatalog().size()) - 1))), 30.f);
    auto time = col.row("Time limit", combo(timeItems(), indexOf(kTimeChoices, m_settings.hostMinutes, 2)), 30.f);
    auto score = col.row("Score limit", combo(scoreItems(), indexOf(kScoreChoices, m_settings.hostScoreLimit, 2)), 30.f);
    auto bots = col.row("Bots", combo({"None", "1", "2", "3", "4"}, static_cast<std::size_t>(std::clamp(m_settings.hostBots, 0, 4))), 30.f);
    auto diff = col.row("Bot difficulty", combo(difficultyItems(), static_cast<std::size_t>(std::clamp(m_settings.hostDifficulty, 0, 3))), 30.f);
    auto* modeRaw = mode.get();
    mode->onItemSelect([this, modeRaw] { m_settings.hostMode = std::max(0, modeRaw->getSelectedItemIndex()); });
    auto* mapRaw = map.get();
    map->onItemSelect([this, mapRaw] { m_settings.hostMap = std::max(0, mapRaw->getSelectedItemIndex()); });
    auto* timeRaw = time.get();
    time->onItemSelect([this, timeRaw] { m_settings.hostMinutes = kTimeChoices[static_cast<std::size_t>(std::max(0, timeRaw->getSelectedItemIndex()))]; });
    auto* scoreRaw = score.get();
    score->onItemSelect([this, scoreRaw] { m_settings.hostScoreLimit = kScoreChoices[static_cast<std::size_t>(std::max(0, scoreRaw->getSelectedItemIndex()))]; });
    auto* botsRaw = bots.get();
    bots->onItemSelect([this, botsRaw] { m_settings.hostBots = std::max(0, botsRaw->getSelectedItemIndex()); });
    auto* diffRaw = diff.get();
    diff->onItemSelect([this, diffRaw] { m_settings.hostDifficulty = std::max(0, diffRaw->getSelectedItemIndex()); });
    auto host = button("HOST GAME", ButtonKind::Primary, 18);
    host->setPosition({hw - 216.f, col.y() + 4.f});
    host->setSize({200.f, 44.f});
    host->onPress([this] {
        saveSettings();
        hostGame();
    });
    hp->add(host);
    auto ipl = label("You get a room code to share", 13, color::Cyan);
    ipl->setPosition({16.f, col.y() + 18.f});
    hp->add(ipl);

    // Join panel
    auto jp = panel(color::PanelLight, 8.f);
    jp->setPosition({hx, 452.f});
    jp->setSize({hw, 126.f});
    root->add(jp);
    auto jh = label("JOIN A GAME", 15, color::Accent);
    jh->setPosition({16.f, 12.f});
    jp->add(jh);
    auto code = edit(m_settings.lastRoomCode, 7);
    code->setDefaultText("Room code");
    code->setInputValidator("[0-9]{0,6}");
    code->setTextSize(20);
    code->setPosition({16.f, 40.f});
    code->setSize({140.f, 36.f});
    jp->add(code);
    auto addr = edit(m_settings.joinAddress, 64);
    addr->setDefaultText("Host IP (optional)");
    addr->setPosition({164.f, 40.f});
    addr->setSize({hw - 164.f - 156.f, 36.f});
    addr->setToolTip(tgui::Label::create("Only needed if the room is not found by code\n(some networks block LAN broadcasts)."));
    jp->add(addr);
    auto join = button("JOIN", ButtonKind::Primary, 18);
    join->setPosition({hw - 148.f, 40.f});
    join->setSize({132.f, 36.f});
    auto* codeRaw = code.get();
    auto* addrRaw = addr.get();
    auto doJoin = [this, codeRaw, addrRaw] {
        const std::string text = codeRaw->getText().trim().toStdString();
        const auto parsed = net::parseRoomCode(text);
        if (!parsed) {
            setMpStatus("Enter the 6-digit room code shown in the host's lobby.", color::Bad);
            audio().play(Sfx::UiError);
            codeRaw->setFocused(true);
            return;
        }
        const std::string ip = addrRaw->getText().trim().toStdString();
        m_settings.lastRoomCode = text;
        m_settings.joinAddress = ip;
        saveSettings();
        leaveNetwork();
        joinGame(*parsed, ip);
    };
    join->onPress(doJoin);
    code->onReturnKeyPress(doJoin);
    addr->onReturnKeyPress(doJoin);
    jp->add(join);

    m_mpStatus = label(m_netStatus, 13, m_netStatus.empty() ? color::Muted : color::Bad);
    m_mpStatus->setPosition({16.f, 82.f});
    m_mpStatus->setSize({hw - 32.f, 40.f});
    jp->add(m_mpStatus);
    if (m_connecting) m_mpStatus->getRenderer()->setTextColor(color::Cyan);

    auto back = button("BACK", ButtonKind::Ghost);
    back->setPosition({28.f, Hh - 70.f});
    back->setSize({160.f, 48.f});
    back->onPress([this] {
        leaveNetwork();
        m_netStatus.clear();
        saveSettings();
        setScreen(Screen::MainMenu);
    });
    root->add(back);
}

// ---------------------------------------------------------------- lobby

void App::buildLobby() {
    auto g = newScreenGroup();
    const float W = 980.f, Hh = 590.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title("LOBBY", 30);
    t->setPosition({28.f, 20.f});
    root->add(t);
    m_lobbyCode = label("ROOM CODE  " + net::formatRoomCode(m_roomCode), 30, color::Accent);
    m_lobbyCode->setPosition({W - 28.f - 360.f, 22.f});
    m_lobbyCode->setSize({360.f, 44.f});
    m_lobbyCode->setHorizontalAlignment(tgui::HorizontalAlignment::Right);
    root->add(m_lobbyCode);
    m_lobbyInfo = label("", 14, color::Muted);
    m_lobbyInfo->setPosition({30.f, 62.f});
    m_lobbyInfo->setSize({W - 60.f, 22.f});
    root->add(m_lobbyInfo);

    m_lobbyList = tgui::ListView::create();
    m_lobbyList->setPosition({28.f, 100.f});
    m_lobbyList->setSize({560.f, 300.f});
    m_lobbyList->addColumn("PLAYER", 250.f);
    m_lobbyList->addColumn("TEAM", 110.f);
    m_lobbyList->addColumn("PING", 80.f);
    m_lobbyList->addColumn("ROLE", 100.f);
    m_lobbyList->setItemHeight(32);
    m_lobbyList->setHeaderHeight(30.f);
    m_lobbyList->setTextSize(16);
    root->add(m_lobbyList);

    const bool isHost = m_server != nullptr;
    const float sx = 608.f, sw = W - sx - 28.f;
    auto sp = panel(color::PanelLight, 8.f);
    sp->setPosition({sx, 100.f});
    sp->setSize({sw, 300.f});
    root->add(sp);
    auto sh = label(isHost ? "MATCH SETTINGS (host)" : "MATCH SETTINGS", 15, color::Accent);
    sh->setPosition({16.f, 12.f});
    sp->add(sh);
    Column col(sp, 16.f, 42.f, sw - 32.f);
    const net::LobbySettings& cur = m_net ? m_net->lobby().settings : net::LobbySettings{};
    auto mode = col.row("Mode", combo({"Free-for-All", "Team Deathmatch", "Duel (1v1)"}, static_cast<std::size_t>(std::min<int>(static_cast<int>(cur.mode), 2))), 30.f, 0.38f);
    auto map = col.row("Map", combo(mapItems(), cur.mapIndex), 30.f, 0.38f);
    auto time = col.row("Time", combo(timeItems(), indexOf(kTimeChoices, cur.timeLimitMinutes, 2)), 30.f, 0.38f);
    auto score = col.row("Score", combo(scoreItems(), indexOf(kScoreChoices, cur.scoreLimit, 2)), 30.f, 0.38f);
    auto bots = col.row("Bots", combo({"None", "1", "2", "3", "4"}, std::min<std::size_t>(cur.botCount, 4)), 30.f, 0.38f);
    auto diff = col.row("Bot skill", combo(difficultyItems(), static_cast<std::size_t>(cur.botDifficulty)), 30.f, 0.38f);
    std::vector<tgui::ComboBox*> combos = {mode.get(), map.get(), time.get(), score.get(), bots.get(), diff.get()};
    for (auto* c : combos) c->setEnabled(isHost);
    auto apply = [this, combos] {
        if (!m_server) return;
        net::LobbySettings ls;
        ls.mode = static_cast<GameMode>(std::max(0, combos[0]->getSelectedItemIndex()));
        ls.mapIndex = static_cast<std::uint8_t>(std::max(0, combos[1]->getSelectedItemIndex()));
        ls.timeLimitMinutes = static_cast<std::uint8_t>(kTimeChoices[static_cast<std::size_t>(std::max(0, combos[2]->getSelectedItemIndex()))]);
        ls.scoreLimit = static_cast<std::uint16_t>(kScoreChoices[static_cast<std::size_t>(std::max(0, combos[3]->getSelectedItemIndex()))]);
        ls.botCount = static_cast<std::uint8_t>(std::max(0, combos[4]->getSelectedItemIndex()));
        ls.botDifficulty = static_cast<BotDifficulty>(std::max(0, combos[5]->getSelectedItemIndex()));
        m_server->setSettings(ls);
        m_settings.hostMode = static_cast<int>(ls.mode);
        m_settings.hostMap = ls.mapIndex;
        m_settings.hostMinutes = ls.timeLimitMinutes;
        m_settings.hostScoreLimit = ls.scoreLimit;
        m_settings.hostBots = ls.botCount;
        m_settings.hostDifficulty = static_cast<int>(ls.botDifficulty);
    };
    if (isHost)
        for (auto* c : combos) c->onItemSelect(apply);

    // Team selection (team mode only)
    auto red = button("JOIN RED", ButtonKind::Normal, 15);
    auto blue = button("JOIN BLUE", ButtonKind::Normal, 15);
    red->getRenderer()->setBorderColor({255, 84, 84, 160});
    blue->getRenderer()->setBorderColor({80, 160, 255, 160});
    red->setPosition({28.f, 412.f});
    red->setSize({180.f, 40.f});
    blue->setPosition({218.f, 412.f});
    blue->setSize({180.f, 40.f});
    red->onPress([this] { if (m_net) m_net->requestTeam(Team::Red); });
    blue->onPress([this] { if (m_net) m_net->requestTeam(Team::Blue); });
    root->add(red);
    root->add(blue);

    auto tip = label(isHost ? "Friends on the same Wi-Fi enter the room code to join. Start when everyone is in; empty slots are filled by bots."
                            : "Waiting for the host to start the match...",
                     14, color::Muted);
    tip->setPosition({30.f, 470.f});
    tip->setSize({W - 60.f, 40.f});
    root->add(tip);

    auto leave = button("LEAVE", ButtonKind::Danger);
    leave->setPosition({28.f, Hh - 70.f});
    leave->setSize({160.f, 48.f});
    leave->onPress([this] {
        leaveNetwork();
        m_netStatus.clear();
        setScreen(Screen::Multiplayer);
    });
    root->add(leave);
    m_lobbyStart = button("START MATCH", ButtonKind::Primary, 20);
    m_lobbyStart->setPosition({W - 288.f, Hh - 74.f});
    m_lobbyStart->setSize({260.f, 54.f});
    m_lobbyStart->setVisible(isHost);
    m_lobbyStart->onPress([this] {
        if (m_server) m_server->requestStartMatch();
    });
    root->add(m_lobbyStart);

    auto* redRaw = red.get();
    auto* blueRaw = blue.get();
    m_lobbyVersion = 0;
    m_lobbySync = [this, combos, redRaw, blueRaw, isHost] {
        if (!m_net || !m_lobbyList) return;
        if (m_net->lobbyVersion() == m_lobbyVersion) return;
        m_lobbyVersion = m_net->lobbyVersion();
        const auto& lobby = m_net->lobby();
        m_lobbyList->removeAllItems();
        for (const auto& p : lobby.players) {
            const char* team = p.team == Team::Red ? "Red" : p.team == Team::Blue ? "Blue" : "-";
            std::string role = p.isHost ? "Host" : "";
            if (p.clientId == m_net->clientId()) role += role.empty() ? "You" : " (you)";
            m_lobbyList->addItem({tgui::String(p.name), team, std::to_string(p.ping) + " ms", tgui::String(role)});
        }
        const bool teams = lobby.settings.mode == GameMode::TeamDeathmatch;
        redRaw->setVisible(teams);
        blueRaw->setVisible(teams);
        if (!isHost) {
            combos[0]->setSelectedItemByIndex(std::min<std::size_t>(static_cast<std::size_t>(lobby.settings.mode), 2));
            combos[1]->setSelectedItemByIndex(lobby.settings.mapIndex);
            combos[2]->setSelectedItemByIndex(indexOf(kTimeChoices, lobby.settings.timeLimitMinutes, 2));
            combos[3]->setSelectedItemByIndex(indexOf(kScoreChoices, lobby.settings.scoreLimit, 2));
            combos[4]->setSelectedItemByIndex(std::min<std::size_t>(lobby.settings.botCount, 4));
            combos[5]->setSelectedItemByIndex(static_cast<std::size_t>(lobby.settings.botDifficulty));
        }
        std::string info = std::to_string(lobby.players.size()) + "/4 players  -  " + modeName(lobby.settings.mode) + " on " +
                           mapInfo(lobby.settings.mapIndex).name;
        if (lobby.inMatch) info += "  -  match in progress (you will join it)";
        if (m_server) info += "  -  share the room code with players on your Wi-Fi";
        m_lobbyInfo->setText(info);
    };
}

// ---------------------------------------------------------------- settings

void App::buildSettings() {
    auto g = newScreenGroup();
    const float W = 900.f, Hh = 600.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title("SETTINGS", 30);
    t->setPosition({28.f, 20.f});
    root->add(t);

    auto tabs = tgui::Tabs::create();
    tabs->add("Video", false);
    tabs->add("Audio", false);
    tabs->add("Controls", false);
    tabs->add("Gameplay", false);
    tabs->setPosition({28.f, 72.f});
    tabs->setSize({W - 56.f, 36.f});
    tabs->setTextSize(16);
    root->add(tabs);

    auto content = tgui::Group::create({W - 56.f, Hh - 210.f});
    content->setPosition({28.f, 120.f});
    root->add(content);
    auto* contentRaw = content.get();

    auto buildVideo = [this, contentRaw] {
        contentRaw->removeAllWidgets();
        auto c = std::static_pointer_cast<tgui::Container>(contentRaw->shared_from_this());
        Column col(c, 0.f, 10.f, 560.f);
        // Resolutions: common 16:9 sizes up to the desktop.
        const auto desk = sf::VideoMode::getDesktopMode().size;
        std::vector<std::pair<int, int>> res = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
        std::vector<tgui::String> items;
        std::vector<std::pair<int, int>> valid;
        std::size_t sel = 0;
        for (auto [w, h] : res) {
            if (static_cast<unsigned>(w) > desk.x || static_cast<unsigned>(h) > desk.y) continue;
            if (w == m_settings.resolutionW && h == m_settings.resolutionH) sel = valid.size();
            valid.emplace_back(w, h);
            items.emplace_back(std::to_string(w) + " x " + std::to_string(h));
        }
        if (valid.empty()) {
            valid.emplace_back(1280, 720);
            items.emplace_back("1280 x 720");
        }
        auto resBox = col.row("Window size", combo(items, sel));
        auto full = col.row("Display", combo({"Windowed", "Fullscreen (desktop resolution)"}, m_settings.fullscreen ? 1 : 0));
        auto vsync = col.row("V-Sync", combo({"Off", "On"}, m_settings.vsync ? 1 : 0));
        const std::vector<int> fps = {60, 120, 144, 165, 240, 0};
        std::vector<tgui::String> fpsItems;
        for (int f : fps) fpsItems.emplace_back(f == 0 ? tgui::String("Unlimited") : tgui::String(std::to_string(f) + " FPS"));
        auto limit = col.row("Frame limit", combo(fpsItems, indexOf(fps, m_settings.fpsLimit, 1)));
        auto note = label("The simulation always runs at a fixed 120 Hz; rendering is interpolated at any frame rate.", 13, color::Muted);
        note->setPosition({0.f, col.y()});
        note->setSize({820.f, 24.f});
        contentRaw->add(note);
        auto apply = button("APPLY", ButtonKind::Normal, 16);
        apply->setPosition({0.f, col.y() + 40.f});
        apply->setSize({180.f, 40.f});
        auto* r = resBox.get();
        auto* f = full.get();
        auto* v = vsync.get();
        auto* l = limit.get();
        apply->onPress([this, r, f, v, l, valid, fps] {
            const auto idx = static_cast<std::size_t>(std::max(0, r->getSelectedItemIndex()));
            m_settings.resolutionW = valid[std::min(idx, valid.size() - 1)].first;
            m_settings.resolutionH = valid[std::min(idx, valid.size() - 1)].second;
            m_settings.fullscreen = f->getSelectedItemIndex() == 1;
            m_settings.vsync = v->getSelectedItemIndex() == 1;
            m_settings.fpsLimit = fps[static_cast<std::size_t>(std::max(0, l->getSelectedItemIndex()))];
            saveSettings();
            createWindow();
            updateUiView();
            rebuildScreen();
        });
        contentRaw->add(apply);
    };

    auto buildAudio = [this, contentRaw] {
        contentRaw->removeAllWidgets();
        auto c = std::static_pointer_cast<tgui::Container>(contentRaw->shared_from_this());
        Column col(c, 0.f, 16.f, 560.f);
        struct V { const char* name; int* value; };
        const V vols[] = {{"Master volume", &m_settings.masterVolume}, {"Music", &m_settings.musicVolume},
                          {"Effects", &m_settings.sfxVolume}, {"Interface", &m_settings.uiVolume}};
        for (const auto& v : vols) {
            auto s = col.row(v.name, slider(0.f, 100.f, static_cast<float>(*v.value), 1.f), 22.f, 0.35f);
            col.skip(14.f);
            auto val = label(std::to_string(*v.value) + "%", 15, color::Text);
            val->setPosition({580.f, s->getPosition().y - 2.f});
            contentRaw->add(val);
            auto* sRaw = s.get();
            auto* valRaw = val.get();
            int* target = v.value;
            s->onValueChange([this, sRaw, valRaw, target] {
                *target = static_cast<int>(sRaw->getValue());
                valRaw->setText(std::to_string(*target) + "%");
                audio().setVolumes(m_settings.masterVolume, m_settings.musicVolume, m_settings.sfxVolume, m_settings.uiVolume);
            });
        }
        auto credit = label("Music and sound effects are original, generated procedurally for this project (CC0).", 13, color::Muted);
        credit->setPosition({0.f, col.y() + 10.f});
        credit->setSize({820.f, 24.f});
        contentRaw->add(credit);
    };

    auto buildControls = [this, contentRaw] {
        contentRaw->removeAllWidgets();
        auto scroll = tgui::ScrollablePanel::create({contentRaw->getSize().x, contentRaw->getSize().y});
        scroll->getHorizontalScrollbar()->setPolicy(tgui::Scrollbar::Policy::Never);
        contentRaw->add(scroll);
        auto hint = label("Click a binding, then press a key or mouse button. Backspace clears, Esc cancels.", 13, color::Muted);
        hint->setPosition({0.f, 0.f});
        hint->setSize({800.f, 22.f});
        scroll->add(hint);
        std::vector<std::pair<tgui::Button*, tgui::Button*>> buttons;
        float y = 30.f;
        for (int i = 0; i < client::kActionCount; ++i) {
            const auto a = static_cast<client::Action>(i);
            auto name = label(client::actionName(a), 15, color::Text);
            name->setPosition({0.f, y + 6.f});
            scroll->add(name);
            auto p = button("", ButtonKind::Normal, 14);
            p->setPosition({300.f, y});
            p->setSize({220.f, 32.f});
            auto s2 = button("", ButtonKind::Normal, 14);
            s2->setPosition({530.f, y});
            s2->setSize({220.f, 32.f});
            p->onPress([this, a, raw = p.get()] {
                m_input.beginCapture(a, false);
                raw->setText("Press a key...");
            });
            s2->onPress([this, a, raw = s2.get()] {
                m_input.beginCapture(a, true);
                raw->setText("Press a key...");
            });
            scroll->add(p);
            scroll->add(s2);
            buttons.emplace_back(p.get(), s2.get());
            y += 38.f;
        }
        auto reset = button("RESET TO DEFAULTS", ButtonKind::Ghost, 14);
        reset->setPosition({0.f, y + 8.f});
        reset->setSize({220.f, 34.f});
        scroll->add(reset);
        auto pad = label("Gamepad (Xbox layout): left stick move, right stick aim, RT fire, A jump, B dash, X reload, Y special,\n"
                         "LB grenade, RB next weapon, stick down to drop. Start/Back are not used in matches.",
                         13, color::Muted);
        pad->setPosition({0.f, y + 52.f});
        pad->setSize({800.f, 44.f});
        scroll->add(pad);
        m_refreshBindings = [this, buttons] {
            for (int i = 0; i < client::kActionCount; ++i) {
                const auto& b = m_input.binding(static_cast<client::Action>(i));
                buttons[static_cast<std::size_t>(i)].first->setText(client::bindingName(b.primary));
                buttons[static_cast<std::size_t>(i)].second->setText(client::bindingName(b.secondary));
            }
            saveSettings();
        };
        reset->onPress([this] {
            m_input.resetDefaults();
            if (m_refreshBindings) m_refreshBindings();
        });
        m_refreshBindings();
    };

    auto buildGameplay = [this, contentRaw] {
        contentRaw->removeAllWidgets();
        auto c = std::static_pointer_cast<tgui::Container>(contentRaw->shared_from_this());
        Column col(c, 0.f, 10.f, 560.f);
        auto quality = col.row("Particle quality", combo({"Low", "Medium", "High"}, static_cast<std::size_t>(m_settings.particleQuality)));
        auto* q = quality.get();
        quality->onItemSelect([this, q] { m_settings.particleQuality = std::max(0, q->getSelectedItemIndex()); });
        auto shake = col.row("Screen shake", slider(0.f, 150.f, static_cast<float>(m_settings.screenShake), 5.f), 22.f);
        col.skip(10.f);
        auto* sh = shake.get();
        shake->onValueChange([this, sh] { m_settings.screenShake = static_cast<int>(sh->getValue()); });
        struct C { const char* text; bool* value; };
        const C checks[] = {{"Show FPS counter", &m_settings.showFps},
                            {"Show ping / bandwidth", &m_settings.showPing},
                            {"Floating damage numbers", &m_settings.showDamageNumbers},
                            {"Minimap", &m_settings.showMinimap}};
        for (const auto& ch : checks) {
            auto cb = check(ch.text, *ch.value);
            cb->setPosition({0.f, col.y()});
            cb->setSize({22.f, 22.f});
            contentRaw->add(cb);
            col.skip(34.f);
            bool* target = ch.value;
            auto* raw = cb.get();
            cb->onChange([target, raw] { *target = raw->isChecked(); });
        }
        auto assist = check("Gamepad aim assist (light)", m_settings.aimAssistGamepad != 0);
        assist->setPosition({0.f, col.y()});
        assist->setSize({22.f, 22.f});
        contentRaw->add(assist);
        auto* ar = assist.get();
        assist->onChange([this, ar] { m_settings.aimAssistGamepad = ar->isChecked() ? 1 : 0; });
    };

    auto* tabsRaw = tabs.get();
    tabs->onTabSelect([tabsRaw, buildVideo, buildAudio, buildControls, buildGameplay, this] {
        m_input.cancelCapture();
        m_refreshBindings = nullptr;
        const int i = tabsRaw->getSelectedIndex();
        if (i == 0) buildVideo();
        else if (i == 1) buildAudio();
        else if (i == 2) buildControls();
        else buildGameplay();
    });
    tabs->select(0);

    auto back = button("SAVE & BACK", ButtonKind::Primary, 18);
    back->setPosition({W - 248.f, Hh - 70.f});
    back->setSize({220.f, 48.f});
    back->onPress([this] {
        m_input.cancelCapture();
        saveSettings();
        m_menuParticles.setQuality(m_settings.particleQuality);
        if (m_settingsFromPause && m_session) {
            m_session->applySettings(m_settings);
            m_screen = Screen::Playing;
            m_settingsFromPause = false;
            if (m_group) m_gui->remove(m_group);
            m_group.reset();
            showPause(true);
            return;
        }
        setScreen(m_settingsReturn);
    });
    root->add(back);
}

// ---------------------------------------------------------------- profile

void App::buildProfile() {
    auto g = newScreenGroup();
    const float W = 1000.f, Hh = 620.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title(m_settings.playerName, 30);
    t->setPosition({28.f, 20.f});
    root->add(t);
    auto lvl = label("LEVEL " + std::to_string(m_profile.level()) + "   -   " + std::to_string(m_profile.xp()) + " XP total", 16, color::Accent);
    lvl->setPosition({30.f, 64.f});
    root->add(lvl);
    auto xp = tgui::ProgressBar::create();
    xp->setMaximum(static_cast<unsigned>(m_profile.xpForNextLevel()));
    xp->setValue(static_cast<unsigned>(m_profile.xpIntoLevel()));
    xp->setText(std::to_string(m_profile.xpIntoLevel()) + " / " + std::to_string(m_profile.xpForNextLevel()) + " XP to level " +
                std::to_string(m_profile.level() + 1));
    xp->setTextSize(12);
    xp->setPosition({30.f, 92.f});
    xp->setSize({300.f, 18.f});
    root->add(xp);

    // Lifetime statistics
    const int kills = m_profile.stat("kills"), deaths = m_profile.stat("deaths");
    const int fired = m_profile.stat("shotsFired"), hit = m_profile.stat("shotsHit");
    const int secs = m_profile.stat("playSeconds");
    const std::vector<std::pair<std::string, std::string>> stats = {
        {"Matches", std::to_string(m_profile.stat("matches"))},
        {"Wins", std::to_string(m_profile.stat("wins"))},
        {"Kills", std::to_string(kills)},
        {"Deaths", std::to_string(deaths)},
        {"K/D ratio", fmt("%.2f", deaths > 0 ? static_cast<double>(kills) / deaths : static_cast<double>(kills)).toStdString()},
        {"Assists", std::to_string(m_profile.stat("assists"))},
        {"Accuracy", fired > 0 ? fmt("%.1f%%", 100.0 * hit / fired).toStdString() : std::string("-")},
        {"Best streak", std::to_string(m_profile.stat("bestStreak"))},
        {"Damage dealt", std::to_string(m_profile.stat("damage"))},
        {"Time played", std::to_string(secs / 3600) + "h " + std::to_string((secs / 60) % 60) + "m"},
    };
    float y = 130.f;
    for (const auto& [k, v] : stats) {
        auto kl = label(k, 15, color::Muted);
        kl->setPosition({30.f, y});
        root->add(kl);
        auto vl = label(v, 15, color::Text);
        vl->setPosition({200.f, y});
        root->add(vl);
        y += 30.f;
    }

    auto tabs = tgui::Tabs::create();
    tabs->add("Achievements", false);
    tabs->add("Match history", false);
    tabs->setPosition({360.f, 64.f});
    tabs->setSize({W - 388.f, 34.f});
    root->add(tabs);
    auto list = tgui::ListView::create();
    list->setPosition({360.f, 106.f});
    list->setSize({W - 388.f, Hh - 196.f});
    list->setItemHeight(30);
    list->setTextSize(14);
    root->add(list);
    auto* listRaw = list.get();
    auto* tabsRaw = tabs.get();
    tabs->onTabSelect([this, listRaw, tabsRaw] {
        listRaw->removeAllItems();
        listRaw->removeAllColumns();
        if (tabsRaw->getSelectedIndex() == 0) {
            listRaw->addColumn("", 34.f);
            listRaw->addColumn("ACHIEVEMENT", 170.f);
            listRaw->addColumn("HOW TO UNLOCK", 400.f);
            for (const auto& a : achievementList())
                listRaw->addItem({m_profile.unlocked(a.id) ? "*" : "", a.name, a.description});
        } else {
            listRaw->addColumn("DATE", 140.f);
            listRaw->addColumn("MODE", 140.f);
            listRaw->addColumn("MAP", 140.f);
            listRaw->addColumn("K / D / A", 90.f);
            listRaw->addColumn("RESULT", 70.f);
            listRaw->addColumn("XP", 60.f);
            for (const auto& h : m_profile.history()) {
                std::string res = h.won ? "Win" : (h.place > 0 ? "#" + std::to_string(h.place) : "-");
                listRaw->addItem({h.when, h.mode + (h.online ? " (LAN)" : ""), h.map,
                                  std::to_string(h.kills) + " / " + std::to_string(h.deaths) + " / " + std::to_string(h.assists), res,
                                  std::to_string(h.xp)});
            }
            if (m_profile.history().empty()) listRaw->addItem({"No matches yet", "", "", "", "", ""});
        }
    });
    tabs->select(0);

    auto back = button("BACK", ButtonKind::Ghost);
    back->setPosition({28.f, Hh - 70.f});
    back->setSize({160.f, 48.f});
    back->onPress([this] { setScreen(Screen::MainMenu); });
    root->add(back);
}

// ---------------------------------------------------------------- about

void App::buildAbout() {
    auto g = newScreenGroup();
    const float W = 980.f, Hh = 620.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    auto t = title("ABOUT & CREDITS", 30);
    t->setPosition({28.f, 20.f});
    root->add(t);
    auto text = label(
        "BATTLE ZONE RAMPAGE is a 2D arena shooter with jetpacks, five weapons, grenades and special abilities.\n"
        "Play solo against bots, train on the range, or fight up to three friends over the local network.\n\n"
        "HOW TO PLAY\n"
        "  Move A / D   -   Jump W or Space (hold in the air for the jetpack)   -   Drop through platforms S\n"
        "  Fire: left mouse   -   Special ability: right mouse / E   -   Dash: Shift   -   Grenade: G\n"
        "  Weapons: 1-5 or mouse wheel   -   Reload: R   -   Scoreboard: Tab   -   Pause: Esc   -   Screenshot: F12\n"
        "  Pick up weapons, armor, health and power-ups. Jump pads launch you; barrels explode; acid hurts.\n\n"
        "SPECIALS\n"
        "  Aegis: damage shield  -  Cloak: near-invisibility  -  Gravity Well: pulls enemies together\n"
        "  Scan: reveals enemies through walls  -  Adrenaline: faster movement and fire rate\n\n"
        "CREDITS\n"
        "  Game design, code and audio: the BZR team (C++20, SFML 3.0, TGUI 1.10).\n"
        "  Character, tileset and background art: original BZR project art (assets/).\n"
        "  Font: Tuffy by Thatcher Ulrich (public domain).\n"
        "  Music and sound effects: generated procedurally by tools/gen_audio.py (CC0).\n"
        "  Libraries: SFML (zlib licence), TGUI (zlib licence).",
        15, color::Text);
    text->setPosition({30.f, 72.f});
    text->setSize({W - 60.f, Hh - 160.f});
    root->add(text);
    auto back = button("BACK", ButtonKind::Ghost);
    back->setPosition({28.f, Hh - 70.f});
    back->setSize({160.f, 48.f});
    back->onPress([this] { setScreen(Screen::MainMenu); });
    root->add(back);
}

// ---------------------------------------------------------------- results

void App::buildResults() {
    auto g = newScreenGroup();
    const float W = 1000.f, Hh = 620.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    g->add(root);
    const auto& r = m_results;
    std::string head = "MATCH OVER";
    tgui::Color headColor = color::Text;
    const bool teamDraw = isTeamMode(r.mode) ? r.winningTeam == Team::None : r.winner == kNoFighter;
    if (r.mode == GameMode::Training) head = "TRAINING COMPLETE";
    else if (teamDraw) head = "DRAW";
    else if (r.won) {
        head = "VICTORY";
        headColor = color::Accent;
    } else {
        head = "DEFEAT";
        headColor = color::Bad;
    }
    auto t = title(head, 40);
    t->getRenderer()->setTextColor(headColor);
    t->setPosition({28.f, 16.f});
    root->add(t);
    std::string sub = std::string(modeName(r.mode)) + "  -  " + r.mapName;
    if (teamDraw) sub += isTeamMode(r.mode) ? "  -  Teams tied" : "  -  No winner";
    else if (isTeamMode(r.mode)) sub += r.winningTeam == Team::Red ? "  -  Red team wins" : "  -  Blue team wins";
    else if (r.winner != kNoFighter)
        for (const auto& s : r.standings)
            if (s.id == r.winner) sub += "  -  " + s.name + " wins";
    auto subl = label(sub, 15, color::Muted);
    subl->setPosition({30.f, 72.f});
    root->add(subl);

    auto list = tgui::ListView::create();
    list->setPosition({28.f, 108.f});
    list->setSize({600.f, 330.f});
    list->addColumn("#", 34.f);
    list->addColumn("PLAYER", 200.f);
    list->addColumn("K", 50.f);
    list->addColumn("D", 50.f);
    list->addColumn("A", 50.f);
    list->addColumn("SCORE", 70.f);
    list->addColumn("ACC", 70.f);
    list->setItemHeight(30);
    list->setTextSize(15);
    int place = 1;
    for (const auto& s : r.standings) {
        std::string name = s.name;
        if (s.team == Team::Red) name = "[R] " + name;
        if (s.team == Team::Blue) name = "[B] " + name;
        if (s.id == r.localId) name += "  (you)";
        const std::string acc = s.shotsFired > 0 ? fmt("%.0f%%", 100.0 * s.shotsHit / s.shotsFired).toStdString() : std::string("-");
        list->addItem({std::to_string(place++), name, std::to_string(s.kills), std::to_string(s.deaths), std::to_string(s.assists),
                       std::to_string(s.score), acc});
    }
    root->add(list);

    // XP and achievements
    auto xpPanel = panel(color::PanelLight, 8.f);
    xpPanel->setPosition({648.f, 108.f});
    xpPanel->setSize({W - 676.f, 330.f});
    root->add(xpPanel);
    auto xh = label(r.mode == GameMode::Training ? "NO XP IN TRAINING" : "+" + std::to_string(m_award.total) + " XP", 22, color::Accent);
    xh->getRenderer()->setTextStyle(tgui::TextStyle::Bold);
    xh->setPosition({16.f, 12.f});
    xpPanel->add(xh);
    float y = 50.f;
    for (const auto& [what, amount] : m_award.breakdown) {
        if (y > 230.f) break;
        auto l1 = label(what, 14, color::Muted);
        l1->setPosition({16.f, y});
        xpPanel->add(l1);
        auto l2 = label("+" + std::to_string(amount), 14, color::Text);
        l2->setPosition({W - 676.f - 70.f, y});
        xpPanel->add(l2);
        y += 22.f;
    }
    for (const auto& id : m_award.newAchievements) {
        for (const auto& a : achievementList())
            if (id == a.id) {
                auto al = label(std::string("UNLOCKED: ") + a.name, 14, color::Good);
                al->setPosition({16.f, y});
                xpPanel->add(al);
                y += 22.f;
            }
    }
    auto lv = label(m_award.levelAfter > m_award.levelBefore ? "LEVEL UP!  Level " + std::to_string(m_award.levelAfter)
                                                             : "Level " + std::to_string(m_profile.level()),
                    16, m_award.levelAfter > m_award.levelBefore ? color::Good : color::Text);
    lv->setPosition({16.f, 262.f});
    xpPanel->add(lv);
    auto bar = tgui::ProgressBar::create();
    bar->setMaximum(static_cast<unsigned>(m_profile.xpForNextLevel()));
    bar->setValue(static_cast<unsigned>(m_profile.xpIntoLevel()));
    bar->setPosition({16.f, 292.f});
    bar->setSize({W - 676.f - 32.f, 16.f});
    xpPanel->add(bar);

    // Your numbers
    const std::string mine = "Kills " + std::to_string(r.kills) + "   Deaths " + std::to_string(r.deaths) + "   Assists " +
                             std::to_string(r.assists) + "   Best streak " + std::to_string(r.bestStreak) + "   Damage " +
                             std::to_string(static_cast<int>(r.damage));
    auto ml = label(mine, 15, color::Text);
    ml->setPosition({30.f, 452.f});
    root->add(ml);

    auto menu = button("MAIN MENU", ButtonKind::Ghost);
    menu->setPosition({28.f, Hh - 70.f});
    menu->setSize({180.f, 48.f});
    menu->onPress([this] {
        leaveNetwork();
        m_netStatus.clear();
        setScreen(Screen::MainMenu);
    });
    root->add(menu);
    auto again = button(m_lastWasSolo ? "PLAY AGAIN" : "BACK TO LOBBY", ButtonKind::Primary, 20);
    again->setPosition({W - 288.f, Hh - 74.f});
    again->setSize({260.f, 54.f});
    again->onPress([this] {
        if (m_lastWasSolo) {
            auto s = m_lastSolo;
            s.config.seed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
            startSolo(s);
        } else if (m_net) {
            setScreen(Screen::Lobby);
        } else {
            setScreen(Screen::Multiplayer);
        }
    });
    root->add(again);
}

// ---------------------------------------------------------------- pause

void App::buildPause() {
    if (m_pauseGroup) m_gui->remove(m_pauseGroup);
    m_pauseGroup = tgui::Group::create({m_uiSize.x, m_uiSize.y});
    m_gui->add(m_pauseGroup);
    const float W = 380.f, Hh = 360.f;
    auto root = panel(color::Panel, 12.f);
    root->setPosition({(m_uiSize.x - W) * 0.5f, (m_uiSize.y - Hh) * 0.5f});
    root->setSize({W, Hh});
    m_pauseGroup->add(root);
    const bool online = m_session && m_session->isNetwork();
    auto t = title(online ? "MENU" : "PAUSED", 30);
    t->setPosition({"(&.width - width) / 2", 22.f});
    root->add(t);
    if (online) {
        auto note = label("The match keeps running while this menu is open.", 13, color::Muted);
        note->setPosition({"(&.width - width) / 2", 68.f});
        root->add(note);
    }
    struct E { const char* text; ButtonKind kind; std::function<void()> fn; };
    const std::vector<E> entries = {
        {"RESUME", ButtonKind::Primary, [this] { showPause(false); }},
        {"SETTINGS", ButtonKind::Normal, [this] {
             m_settingsFromPause = true;
             m_settingsReturn = Screen::Playing;
             if (m_pauseGroup) m_pauseGroup->setVisible(false);
             m_screen = Screen::Settings;
             buildSettings();
         }},
        {online ? "LEAVE MATCH" : "QUIT TO MENU", ButtonKind::Danger, [this] { finishMatch(false); }},
    };
    float y = 104.f;
    for (const auto& e : entries) {
        auto b = button(e.text, e.kind, 18);
        b->setPosition({40.f, y});
        b->setSize({W - 80.f, 50.f});
        b->onPress(e.fn);
        root->add(b);
        y += 64.f;
    }
}

void App::showPause(bool show) {
    if (!m_session) return;
    if (show) {
        m_session->setPaused(true);
        m_input.clearLatched();
        buildPause();
    } else {
        m_session->setPaused(false);
        m_input.clearLatched();
        if (m_pauseGroup) {
            m_gui->remove(m_pauseGroup);
            m_pauseGroup.reset();
        }
    }
}

}  // namespace bzr

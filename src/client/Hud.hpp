#pragma once
// Heads-up display, drawn in screen space and scaled with the window height.

#include "core/MathUtil.hpp"
#include "sim/Snapshot.hpp"

#include <SFML/Graphics/Text.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <array>
#include <deque>
#include <optional>
#include <string>

namespace sf {
class RenderTarget;
class Texture;
}  // namespace sf

namespace bzr::client {

class Input;

// A text object that only re-lays out its glyphs when the string changes.
struct Label {
    std::optional<sf::Text> text;
    std::string last;
    sf::Text& get(unsigned size);
    sf::Text& set(const std::string& s, unsigned size);
};

class Hud {
public:
    struct MatchInfo {
        sim::GameMode mode = sim::GameMode::FreeForAll;
        int scoreLimit = 20;
        float timeLimit = 300.f;
        std::string mapName;
        Vec2 worldSize{1.f, 1.f};
        const sf::Texture* minimap = nullptr;
    };
    struct Frame {
        const sim::Snapshot* snap = nullptr;   // latest authoritative snapshot (numbers)
        const sim::Snapshot* view = nullptr;   // interpolated snapshot (positions)
        std::uint8_t localId = sim::kNoFighter;
        const std::array<sim::RosterEntry, sim::kMaxFighters>* roster = nullptr;
        Vec2 crosshair;                        // screen pixels
        bool showScoreboard = false;
        bool showFps = true, showPing = true, showMinimap = true;
        float fps = 0.f;
        int ping = -1;                         // -1 = local game
        std::string netInfo;
        bool paused = false;
    };

    void init(const MatchInfo& info, const Input& input);
    void onEvent(const sim::GameEvent& e, const sim::Snapshot& latest, std::uint8_t localId,
                 const std::array<sim::RosterEntry, sim::kMaxFighters>& roster, Vec2 localPos);
    void update(float dt);
    void draw(sf::RenderTarget& target, const Frame& frame);
    void drawScoreboard(sf::RenderTarget& target, const Frame& frame, float scale);
    void showMessage(const std::string& text, sf::Color color, float seconds = 2.5f, bool big = false);

private:
    struct FeedEntry {
        std::uint8_t killer, victim, cause, assister;
        float age = 0.f;
        std::optional<sf::Text> a, mid, b;
    };
    struct Announcement {
        std::string text;
        sf::Color color;
        float age = 0.f, life = 2.2f;
        bool big = true;
    };
    struct DamageDir {
        float angle = 0.f;
        float age = 0.f;
        float strength = 1.f;
    };
    struct Toast {
        std::string text;
        sf::Color color;
        float age = 0.f;
    };

    void drawVitals(sf::RenderTarget& t, const sim::FighterSnap& me, float s, Vec2 screen);
    void drawWeapon(sf::RenderTarget& t, const sim::FighterSnap& me, float s, Vec2 screen);
    void drawAbilities(sf::RenderTarget& t, const sim::FighterSnap& me, float s, Vec2 screen, std::uint8_t localId,
                       const std::array<sim::RosterEntry, sim::kMaxFighters>& roster);
    void drawTop(sf::RenderTarget& t, const Frame& f, float s, Vec2 screen);
    void drawFeed(sf::RenderTarget& t, const Frame& f, float s, Vec2 screen);
    void drawMinimap(sf::RenderTarget& t, const Frame& f, float s);
    void drawCrosshair(sf::RenderTarget& t, const Frame& f, const sim::FighterSnap* me, float s);
    void drawCenter(sf::RenderTarget& t, const Frame& f, const sim::FighterSnap* me, float s, Vec2 screen);
    sf::Text& text(Label& l, const std::string& s, unsigned size, sf::Color color, Vec2 pos, float originX = 0.f,
                   float originY = 0.f);

    MatchInfo m_info;
    std::array<std::string, 6> m_keyNames;  // dash, special, grenade, reload, scoreboard, jump
    std::deque<FeedEntry> m_feed;
    std::deque<Announcement> m_announce;
    std::deque<Toast> m_toasts;
    std::array<DamageDir, 8> m_damageDirs{};
    std::array<float, sim::kMaxFighters> m_lastFired{};
    float m_hitMarker = 0.f;
    bool m_hitLethal = false;
    float m_time = 0.f;
    float m_lowHealthBeat = 0.f;
    int m_lastCountdown = -1;
    float m_killedByTimer = 0.f;
    std::uint8_t m_killedBy = sim::kNoFighter;
    sf::VertexArray m_va{sf::PrimitiveType::Triangles};

    // Labels (cached text objects)
    Label m_lHealth, m_lShield, m_lAmmo, m_lReserve, m_lWeapon, m_lTimer, m_lScoreA, m_lScoreB, m_lLimit, m_lFps,
        m_lPing, m_lCenter, m_lSub, m_lRespawn, m_lAnnounce, m_lAnnounceSmall, m_lToast, m_lPaused;
    std::array<Label, 3> m_lAbility, m_lAbilityKey;
    std::array<Label, 5> m_lSlot;
    std::array<Label, 3> m_lPower;
    std::array<Label, 12> m_lBoard;
    std::array<std::array<Label, 6>, sim::kMaxFighters> m_lRows;
};

}  // namespace bzr::client

#pragma once
// One match as seen by the player. Two back-ends share all presentation code:
//  * Local:   owns a sim::World and steps it at 120 Hz (solo vs bots, training).
//  * Network: authoritative server; the local fighter's movement is predicted
//             with the shared movement code and reconciled against acked
//             snapshots, remote entities are interpolated ~100 ms in the past.
// Rendering always works from snapshots, so both paths look identical.

#include "client/Camera.hpp"
#include "client/Hud.hpp"
#include "client/WorldRenderer.hpp"
#include "net/Protocol.hpp"
#include "sim/Movement.hpp"
#include "sim/World.hpp"

#include <SFML/Window/Event.hpp>

#include <deque>
#include <memory>
#include <string>

namespace sf {
class RenderWindow;
}

namespace bzr {
struct Settings;
}
namespace bzr::net {
class NetClient;
}

namespace bzr::client {

class Input;

struct LocalMatchSetup {
    sim::MatchConfig config;
    int mapIndex = 0;
    sim::FighterSetup player;
    std::vector<sim::FighterSetup> bots;
};

// Per-match facts for results, progression and achievements.
struct MatchResults {
    sim::GameMode mode = sim::GameMode::FreeForAll;
    int mapIndex = 0;
    std::string mapName;
    bool online = false;
    bool completed = false;  // played to the end (not quit)
    std::uint8_t localId = sim::kNoFighter;
    std::uint8_t winner = sim::kNoFighter;
    sim::Team winningTeam = sim::Team::None;
    bool won = false;
    std::vector<sim::Standing> standings;
    float duration = 0.f;
    // local player's feats
    int kills = 0, deaths = 0, assists = 0, bestStreak = 0, score = 0;
    int railKills = 0, rocketKills = 0, grenadeKills = 0, barrelKills = 0, singularityKills = 0, scatterKills = 0;
    int bestMulti = 0;  // 2 double, 3 triple, 4 multi
    int pickups = 0, powerups = 0, jumpPads = 0;
    bool firstBlood = false;
    int hardestBot = -1;  // highest sim::BotDifficulty among bots (solo), -1 = none
    float damage = 0.f;
    int shotsFired = 0, shotsHit = 0;
};

class GameSession {
public:
    static std::unique_ptr<GameSession> createLocal(const LocalMatchSetup& setup, const Settings& settings, std::string* error);
    static std::unique_ptr<GameSession> createNetwork(net::NetClient& net, const net::MatchStartMsg& start,
                                                      const Settings& settings, std::string* error);
    ~GameSession();

    void handleEvent(const sf::Event& e, Input& input);
    void update(float dt, sf::RenderWindow& window, Input& input);
    void render(sf::RenderWindow& window);
    void applySettings(const Settings& settings);

    void setPaused(bool p);
    [[nodiscard]] bool paused() const { return m_paused; }
    [[nodiscard]] bool isNetwork() const { return m_net != nullptr; }
    [[nodiscard]] bool ended() const { return m_ended; }
    [[nodiscard]] MatchResults results() const;
    [[nodiscard]] float fps() const { return m_fps; }
    [[nodiscard]] sim::GameMode mode() const { return m_mode; }

    // Automation hooks (smoke tests): let a bot drive the local fighter, end the match now.
    void setAutopilot(bool on);
    void forceEnd();

private:
    GameSession() = default;
    bool loadMap(int mapIndex, std::string* error);
    void initPresentation(const Settings& settings);
    void processEvent(const sim::GameEvent& e);
    void stepLocal(sf::RenderWindow& window, Input& input);
    void updateNetwork(float dt, sf::RenderWindow& window, Input& input);
    void reconcile(const net::SnapshotMsg& msg);
    void predictTick(const sim::InputCmd& cmd, std::uint32_t tickForPlatforms);
    void buildViewSnapshot();
    [[nodiscard]] float aimAssist(Vec2 origin, float aim) const;
    void refreshRoster();
    [[nodiscard]] Vec2 localRenderPos() const;

    // Common
    sim::GameMode m_mode = sim::GameMode::FreeForAll;
    int m_mapIndex = 0;
    std::string m_mapName;
    int m_scoreLimit = 20;
    float m_timeLimit = 300.f;
    std::unique_ptr<sim::TileMap> m_map;
    std::uint8_t m_localId = sim::kNoFighter;
    std::array<sim::RosterEntry, sim::kMaxFighters> m_roster{};
    WorldRenderer m_renderer;
    Hud m_hud;
    Hud::MatchInfo m_hudInfo;
    bool m_hudReady = false;
    Camera m_camera;
    sim::Snapshot m_prev, m_cur;  // the two most recent snapshots (local) / latest received (network)
    sim::Snapshot m_view;         // interpolated snapshot used for drawing
    float m_viewTime = 0.f;       // simulation time of m_view
    float m_accumulator = 0.f;
    bool m_paused = false;
    bool m_ended = false;
    float m_endTimer = 0.f;
    bool m_showScoreboard = false;
    float m_fps = 0.f, m_fpsTimer = 0.f;
    int m_fpsFrames = 0;
    float m_elapsed = 0.f;
    bool m_gamepadAim = false;
    bool m_aimAssist = true;
    bool m_showFps = true, m_showPing = true, m_showMinimap = true;
    MatchResults m_stats;
    sf::Vector2u m_lastWindowSize;

    // Local
    std::unique_ptr<sim::World> m_world;
    float m_rosterTimer = 0.f;

    // Network
    net::NetClient* m_net = nullptr;
    std::deque<sim::Snapshot> m_buffer;   // received snapshots, ascending tick
    double m_renderTick = 0.0;
    bool m_renderTickValid = false;
    std::uint32_t m_inputSeq = 0;
    std::deque<sim::InputCmd> m_history;  // unacknowledged inputs
    sim::MoveState m_pred;
    bool m_predValid = false;
    Vec2 m_predSmooth;
    std::uint32_t m_lastServerTick = 0;
    float m_sinceSnapshot = 0.f;
    std::vector<sim::PlatformState> m_platforms;
    std::uint16_t m_predFlags = 0;
    std::uint32_t m_rosterVersion = 0;
    float m_netAccumulator = 0.f;
};

}  // namespace bzr::client

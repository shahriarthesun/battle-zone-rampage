#include "client/GameSession.hpp"

#include "client/Assets.hpp"
#include "client/Audio.hpp"
#include "client/Input.hpp"
#include "core/Log.hpp"
#include "core/Settings.hpp"
#include "net/NetClient.hpp"
#include "sim/MapCatalog.hpp"
#include "sim/Tuning.hpp"

#include <SFML/Graphics/RenderWindow.hpp>

namespace bzr::client {

using namespace bzr::sim;

namespace {
constexpr double kInterpDelayTicks = 12.0;  // 100 ms: ~3 snapshot intervals of jitter buffer

void interpolate(const Snapshot& a, const Snapshot& b, float t, Snapshot& out) {
    out = b;  // reuses capacity
    for (auto& f : out.fighters) {
        const FighterSnap* fa = a.fighter(f.id);
        if (!fa || fa->has(FighterFlag::Alive) != f.has(FighterFlag::Alive)) continue;
        if (lengthSq(f.pos - fa->pos) > 250.f * 250.f) continue;  // teleport (respawn): don't smear
        f.pos = lerp(fa->pos, f.pos, t);
        f.vel = lerp(fa->vel, f.vel, t);
        f.aim = lerpAngle(fa->aim, f.aim, t);
    }
    // Projectiles: both lists are in spawn order; match by id with a moving cursor.
    std::size_t j = 0;
    for (auto& p : out.projectiles) {
        while (j < a.projectiles.size() && a.projectiles[j].id < p.id) ++j;
        if (j < a.projectiles.size() && a.projectiles[j].id == p.id && lengthSq(p.pos - a.projectiles[j].pos) < 400.f * 400.f)
            p.pos = lerp(a.projectiles[j].pos, p.pos, t);
    }
    out.phaseTime = lerp(a.phaseTime, b.phaseTime, t);
}
}  // namespace

GameSession::~GameSession() { audio().setJetpack(0.f); }

bool GameSession::loadMap(int mapIndex, std::string* error) {
    const MapInfo& info = mapInfo(mapIndex);
    m_mapIndex = mapIndex;
    m_mapName = info.name;
    m_map = std::make_unique<TileMap>();
    if (!m_map->loadFromFile(assets().path(info.file), error)) return false;
    m_map->setName(info.name);
    return true;
}

void GameSession::initPresentation(const Settings& settings) {
    const MapInfo& info = mapInfo(m_mapIndex);
    m_renderer.init(*m_map, info, settings);
    applySettings(settings);
    const int hardest = m_stats.hardestBot;
    const bool online = m_stats.online;
    m_stats = MatchResults{};
    m_stats.hardestBot = hardest;
    m_stats.online = online;
    m_stats.mode = m_mode;
    m_stats.mapIndex = m_mapIndex;
    m_stats.mapName = m_mapName;
    m_stats.localId = m_localId;
    m_platforms.reserve(m_map->platforms().size());
}

void GameSession::applySettings(const Settings& s) {
    m_renderer.applySettings(s);
    m_camera.setShakeScale(static_cast<float>(s.screenShake) / 100.f);
    m_showFps = s.showFps;
    m_showPing = s.showPing;
    m_showMinimap = s.showMinimap;
    m_aimAssist = s.aimAssistGamepad != 0;
}

std::unique_ptr<GameSession> GameSession::createLocal(const LocalMatchSetup& setup, const Settings& settings, std::string* error) {
    std::unique_ptr<GameSession> s(new GameSession());
    if (!s->loadMap(setup.mapIndex, error)) return nullptr;
    s->m_mode = setup.config.mode;
    s->m_scoreLimit = setup.config.scoreLimit;
    s->m_timeLimit = setup.config.timeLimit;
    s->m_world = std::make_unique<World>(*s->m_map, setup.config);
    s->m_localId = s->m_world->addFighter(setup.player);
    for (const auto& b : setup.bots) {
        s->m_world->addFighter(b);
        s->m_stats.hardestBot = std::max(s->m_stats.hardestBot, static_cast<int>(b.difficulty));
    }
    s->refreshRoster();
    s->initPresentation(settings);
    s->m_world->makeSnapshot(s->m_cur);
    s->m_prev = s->m_cur;
    s->m_view = s->m_cur;
    s->m_hudInfo = {s->m_mode, s->m_scoreLimit, s->m_timeLimit, s->m_mapName, s->m_map->worldSize(),
                    s->m_renderer.mapRenderer().minimap()};
    if (const Fighter* me = s->m_world->fighter(s->m_localId)) s->m_camera.snapTo(me->move.pos);
    log::info("Local match: ", modeName(s->m_mode), " on ", s->m_mapName, " with ", setup.bots.size(), " bots");
    return s;
}

std::unique_ptr<GameSession> GameSession::createNetwork(net::NetClient& net, const net::MatchStartMsg& start,
                                                        const Settings& settings, std::string* error) {
    std::unique_ptr<GameSession> s(new GameSession());
    if (!s->loadMap(start.settings.mapIndex, error)) return nullptr;
    s->m_net = &net;
    s->m_mode = start.settings.mode;
    s->m_scoreLimit = start.settings.scoreLimit;
    s->m_timeLimit = static_cast<float>(start.settings.timeLimitMinutes) * 60.f;
    s->m_localId = start.yourFighter;
    s->m_stats.online = true;
    s->m_roster = net.roster();
    s->m_rosterVersion = net.rosterVersion();
    s->m_renderer.setRoster(s->m_roster);
    s->initPresentation(settings);
    s->m_hudInfo = {s->m_mode, s->m_scoreLimit, s->m_timeLimit, s->m_mapName, s->m_map->worldSize(),
                    s->m_renderer.mapRenderer().minimap()};
    s->m_camera.snapTo(s->m_map->worldSize() * 0.5f);
    log::info("Network match: ", modeName(s->m_mode), " on ", s->m_mapName, ", fighter ", int(s->m_localId));
    return s;
}

void GameSession::refreshRoster() {
    if (!m_world) return;
    for (std::uint8_t i = 0; i < kMaxFighters; ++i) m_roster[i] = m_world->rosterEntry(i);
    m_renderer.setRoster(m_roster);
}

void GameSession::setAutopilot(bool on) {
    if (m_world) m_world->setBotControl(m_localId, on, BotDifficulty::Hard);
}

void GameSession::forceEnd() {
    if (m_world) m_world->forceEnd();
}

void GameSession::setPaused(bool p) {
    m_paused = p;
    if (p) audio().setJetpack(0.f);
}

void GameSession::handleEvent(const sf::Event& e, Input& input) {
    (void)input;
    if (const auto* r = e.getIf<sf::Event::Resized>()) m_camera.setWindowSize(r->size);
}

Vec2 GameSession::localRenderPos() const {
    if (const FighterSnap* me = m_view.fighter(m_localId)) return me->pos;
    return m_camera.center();
}

float GameSession::aimAssist(Vec2 origin, float aim) const {
    if (!m_aimAssist) return 0.f;
    float best = 0.f, bestAbs = 0.14f;
    for (const auto& f : m_view.fighters) {
        if (f.id == m_localId || !f.has(FighterFlag::Alive) || f.has(FighterFlag::Cloaked)) continue;
        if (f.id < kMaxFighters && m_localId < kMaxFighters && m_roster[f.id].team != Team::None &&
            m_roster[f.id].team == m_roster[m_localId].team)
            continue;
        const Vec2 d = f.pos - origin;
        if (lengthSq(d) > 700.f * 700.f) continue;
        const float diff = angleDiff(aim, angleOf(d));
        if (std::fabs(diff) < bestAbs) {
            bestAbs = std::fabs(diff);
            best = diff;
        }
    }
    return best * 0.4f;
}

void GameSession::processEvent(const GameEvent& e) {
    const Snapshot& latest = m_cur;
    m_renderer.onEvent(e, latest, m_localId);
    m_hud.onEvent(e, latest, m_localId, m_roster, localRenderPos());
    // Local feats (for achievements / profile).
    if (e.type == GameEvent::Type::Kill && e.a == m_localId && e.b != m_localId) {
        switch (e.c) {
            case static_cast<std::uint8_t>(WeaponId::Rail): ++m_stats.railKills; break;
            case static_cast<std::uint8_t>(WeaponId::Rocket): ++m_stats.rocketKills; break;
            case static_cast<std::uint8_t>(WeaponId::Scatter): ++m_stats.scatterKills; break;
            case Cause::HandGrenade: ++m_stats.grenadeKills; break;
            case Cause::Barrel: ++m_stats.barrelKills; break;
            case Cause::GravityWell: ++m_stats.singularityKills; break;
            default: break;
        }
    } else if (e.type == GameEvent::Type::Announcement && e.a == m_localId) {
        if (e.c == Announce::DoubleKill) m_stats.bestMulti = std::max(m_stats.bestMulti, 2);
        if (e.c == Announce::TripleKill) m_stats.bestMulti = std::max(m_stats.bestMulti, 3);
        if (e.c == Announce::MultiKill) m_stats.bestMulti = std::max(m_stats.bestMulti, 4);
        if (e.c == Announce::FirstBlood) m_stats.firstBlood = true;
    } else if (e.type == GameEvent::Type::Pickup && e.a == m_localId) {
        ++m_stats.pickups;
        if (e.c >= static_cast<std::uint8_t>(PickupType::Overdrive)) ++m_stats.powerups;
    } else if (e.type == GameEvent::Type::JumpPad && e.a == m_localId) {
        ++m_stats.jumpPads;
    }
    if (e.type == GameEvent::Type::Respawn && e.a == m_localId) m_predValid = false;
}

// ---------------------------------------------------------------- update

void GameSession::update(float dt, sf::RenderWindow& window, Input& input) {
    if (window.getSize() != m_lastWindowSize) {
        m_lastWindowSize = window.getSize();
        m_camera.setWindowSize(m_lastWindowSize);
    }
    if (!m_hudReady) {
        m_hud.init(m_hudInfo, input);  // needs the player's real key bindings
        m_hudReady = true;
    }
    m_gamepadAim = input.usingGamepad();
    m_elapsed += dt;
    ++m_fpsFrames;
    m_fpsTimer += dt;
    if (m_fpsTimer >= 0.5f) {
        m_fps = static_cast<float>(m_fpsFrames) / m_fpsTimer;
        m_fpsFrames = 0;
        m_fpsTimer = 0.f;
    }
    m_showScoreboard = !m_paused && input.down(Action::Scoreboard);

    if (m_world) {
        if (!m_paused) {
            m_accumulator += std::min(dt, 0.25f);
            while (m_accumulator >= kDt) {
                m_accumulator -= kDt;
                stepLocal(window, input);
            }
        }
        const float alpha = m_paused ? 1.f : static_cast<float>(m_accumulator / kDt);
        interpolate(m_prev, m_cur, alpha, m_view);
        m_viewTime = (static_cast<float>(m_prev.tick) + alpha) * kDt;
        m_rosterTimer += dt;
        if (m_rosterTimer > 1.f) {
            m_rosterTimer = 0.f;
            refreshRoster();
        }
        if (m_world->phase() == MatchPhase::Ended) {
            m_endTimer += dt;
            if (m_endTimer > 4.f && !m_ended) {
                m_ended = true;
                m_stats.completed = true;
            }
        }
    } else {
        updateNetwork(dt, window, input);
    }

    // Camera: follow the local fighter; when dead, watch the killer for a moment.
    Vec2 target = m_camera.center();
    Vec2 look{};
    const FighterSnap* me = m_view.fighter(m_localId);
    if (me && me->has(FighterFlag::Alive)) {
        target = me->pos;
        if (!m_paused) {
            if (input.usingGamepad()) look = fromAngle(input.lastAim()) * 110.f;
            else {
                look = (input.mouseWorld() - me->pos) * 0.22f;
                if (length(look) > 170.f) look = normalizeOr(look) * 170.f;
            }
        }
    } else if (me) {
        target = m_renderer.lastKnownPos(m_localId);
    }
    m_camera.addTrauma(m_renderer.takeTrauma());
    const Vec2 kick = m_renderer.takeKick();
    if (length(kick) > 0.f) m_camera.kick(kick, length(kick));
    m_camera.update(dt, target, look, m_map->worldSize());

    if (me) audio().setListener(me->pos);
    const bool jet = me && me->has(FighterFlag::Thrusting) && !m_paused;
    audio().setJetpack(jet ? 0.55f : 0.f);

    m_renderer.update(m_paused && m_world ? 0.f : dt, m_view, m_localId, m_viewTime);
    m_hud.update(dt);
}

void GameSession::stepLocal(sf::RenderWindow& window, Input& input) {
    const Fighter* me = m_world->fighter(m_localId);
    const Vec2 origin = me ? me->move.pos : m_camera.center();
    InputCmd cmd = input.sample(window, m_camera.view(), origin, 0.f);
    if (input.usingGamepad()) cmd.aim += aimAssist(origin, cmd.aim);
    m_world->setInput(m_localId, cmd);
    m_world->step();
    std::swap(m_prev, m_cur);
    m_world->makeSnapshot(m_cur);
    for (const auto& e : m_world->events()) processEvent(e);
    m_world->clearEvents();
}

// ---------------------------------------------------------------- network

void GameSession::predictTick(const InputCmd& cmd, std::uint32_t tick) {
    computePlatforms(m_map->platforms(), static_cast<float>(tick) * kDt, kDt, m_platforms);
    MovementEnv env;
    env.map = m_map.get();
    env.platforms = &m_platforms;
    env.jumpPads = &m_map->jumpPads();
    float speed = 1.f;
    if (m_predFlags & FighterFlag::Haste) speed *= tuning().move.hasteMultiplier;
    if (m_predFlags & FighterFlag::Adrenaline) speed *= 1.3f;
    env.speedMultiplier = std::min(speed, 1.7f);
    stepMovement(m_pred, cmd, env, kDt);
}

void GameSession::reconcile(const net::SnapshotMsg& msg) {
    while (!m_history.empty() && m_history.front().seq <= msg.ackSeq) m_history.pop_front();
    const FighterSnap* fs = msg.snapshot.fighter(m_localId);
    if (!fs || !fs->has(FighterFlag::Alive)) {
        m_predValid = false;
        return;
    }
    const Vec2 before = m_pred.pos + m_predSmooth;
    if (!m_predValid) {
        m_pred = MoveState{};
        m_predSmooth = {};
    }
    // Adopt the authoritative movement state, then replay unacknowledged inputs.
    m_pred.pos = fs->pos;
    m_pred.vel = fs->vel;
    m_pred.onGround = fs->has(FighterFlag::OnGround);
    m_pred.thrusting = fs->has(FighterFlag::Thrusting);
    m_pred.facingLeft = fs->has(FighterFlag::FacingLeft);
    m_pred.fuel = static_cast<float>(fs->fuel) / 100.f * tuning().move.fuelMax;
    m_pred.dashCooldown = static_cast<float>(fs->dashCooldown) / 255.f * tuning().move.dashCooldown;
    if (!fs->has(FighterFlag::Dashing)) m_pred.dashTimer = 0.f;
    m_predFlags = fs->flags;
    std::uint32_t tick = msg.snapshot.tick;
    for (const auto& cmd : m_history) predictTick(cmd, ++tick);
    if (m_predValid) {
        const Vec2 err = before - m_pred.pos;
        // Small corrections are blended out over a few frames; large ones snap.
        m_predSmooth = lengthSq(err) < 140.f * 140.f ? err : Vec2{};
    }
    m_predValid = true;
}

void GameSession::updateNetwork(float dt, sf::RenderWindow& window, Input& input) {
    net::NetClient& net = *m_net;
    if (net.rosterVersion() != m_rosterVersion) {
        m_rosterVersion = net.rosterVersion();
        m_roster = net.roster();
        m_renderer.setRoster(m_roster);
    }

    // 1) Incoming snapshots
    auto& q = net.snapshots();
    while (!q.empty()) {
        net::SnapshotMsg msg = std::move(q.front());
        q.pop_front();
        if (!m_buffer.empty() && msg.snapshot.tick <= m_buffer.back().tick) continue;
        m_cur = msg.snapshot;
        for (const auto& e : msg.events) processEvent(e);
        reconcile(msg);
        m_lastServerTick = msg.snapshot.tick;
        m_sinceSnapshot = 0.f;
        m_buffer.push_back(std::move(msg.snapshot));
        while (m_buffer.size() > 40) m_buffer.pop_front();
    }
    if (auto end = net.takeMatchEnd()) {
        m_stats.standings = end->standings;
        m_stats.winner = end->winner;
        m_stats.winningTeam = end->winningTeam;
        m_stats.completed = true;
        m_ended = true;
    }
    m_sinceSnapshot += dt;

    // 2) Local input at the simulation rate, predicted immediately.
    m_netAccumulator += std::min(dt, 0.25f);
    while (m_netAccumulator >= kDt) {
        m_netAccumulator -= kDt;
        const Vec2 origin = m_predValid ? m_pred.pos : localRenderPos();
        InputCmd cmd = m_paused ? InputCmd{} : input.sample(window, m_camera.view(), origin, 0.f);
        if (m_paused) cmd.aim = input.lastAim();
        if (input.usingGamepad() && !m_paused) cmd.aim += aimAssist(origin, cmd.aim);
        cmd.seq = ++m_inputSeq;
        net.sendInput(cmd);
        m_history.push_back(cmd);
        while (m_history.size() > 360) m_history.pop_front();
        if (m_predValid) {
            const auto estTick = m_lastServerTick + static_cast<std::uint32_t>(m_sinceSnapshot / kDt) +
                                 static_cast<std::uint32_t>(net.rttMs() / 2.f / 1000.f / kDt);
            predictTick(cmd, estTick + 1);
        }
    }
    m_predSmooth = lerp(m_predSmooth, Vec2{}, smoothFactor(14.f, dt));

    // 3) Interpolated view of everything else.
    if (m_buffer.empty()) return;
    const double target = static_cast<double>(m_buffer.back().tick) + static_cast<double>(m_sinceSnapshot / kDt) - kInterpDelayTicks;
    if (!m_renderTickValid || std::fabs(m_renderTick - target) > 30.0) {
        m_renderTick = target;
        m_renderTickValid = true;
    } else {
        m_renderTick += static_cast<double>(dt / kDt);
        m_renderTick += (target - m_renderTick) * 0.08;  // gentle drift correction
    }
    const Snapshot* a = &m_buffer.front();
    const Snapshot* b = a;
    for (std::size_t i = 0; i + 1 < m_buffer.size(); ++i) {
        if (static_cast<double>(m_buffer[i + 1].tick) >= m_renderTick) {
            a = &m_buffer[i];
            b = &m_buffer[i + 1];
            break;
        }
        a = b = &m_buffer[i + 1];
    }
    float t = 1.f;
    if (b->tick > a->tick)
        t = static_cast<float>(std::clamp((m_renderTick - static_cast<double>(a->tick)) / static_cast<double>(b->tick - a->tick), 0.0, 1.0));
    interpolate(*a, *b, t, m_view);
    m_viewTime = static_cast<float>(m_renderTick) * kDt;

    // The local fighter is drawn at its predicted position with its live aim.
    for (auto& f : m_view.fighters) {
        if (f.id != m_localId) continue;
        if (const FighterSnap* latest = m_cur.fighter(m_localId)) {
            const Vec2 pos = f.pos;
            f = *latest;
            f.pos = pos;
        }
        if (m_predValid && f.has(FighterFlag::Alive)) {
            f.pos = m_pred.pos + m_predSmooth;
            f.vel = m_pred.vel;
            f.flags = static_cast<std::uint16_t>((f.flags & ~(FighterFlag::OnGround | FighterFlag::Thrusting | FighterFlag::FacingLeft)) |
                                                 (m_pred.onGround ? FighterFlag::OnGround : 0) |
                                                 (m_pred.thrusting ? FighterFlag::Thrusting : 0) |
                                                 (m_pred.facingLeft ? FighterFlag::FacingLeft : 0));
        }
        f.aim = input.lastAim();
    }
}

// ---------------------------------------------------------------- render

void GameSession::render(sf::RenderWindow& window) {
    const sf::View& view = m_camera.view();
    m_renderer.drawBackground(window, view);
    m_renderer.draw(window, view, m_view, m_viewTime, m_localId);

    Hud::Frame f;
    f.snap = &m_cur;
    f.view = &m_view;
    f.localId = m_localId;
    f.roster = &m_roster;
    f.crosshair = Vec2(sf::Mouse::getPosition(window));
    if (const FighterSnap* me = m_view.fighter(m_localId); me && m_lastWindowSize.x > 0) {
        // Gamepad: place the crosshair along the aim direction.
        const sf::Vector2i fp = window.mapCoordsToPixel(me->pos, view);
        if (m_gamepadAim) f.crosshair = Vec2(fp) + fromAngle(me->aim) * 140.f;
    }
    f.showScoreboard = m_showScoreboard;
    f.showFps = m_showFps;
    f.showPing = m_showPing;
    f.showMinimap = m_showMinimap;
    f.fps = m_fps;
    f.paused = m_paused;
    if (m_net) {
        f.ping = m_net->rttMs();
        char buf[48];
        std::snprintf(buf, sizeof buf, "%.1f KiB/s", static_cast<double>(m_net->kbpsIn()));
        f.netInfo = buf;
    }
    m_hud.draw(window, f);
}

MatchResults GameSession::results() const {
    MatchResults r = m_stats;
    r.duration = m_elapsed;
    if (m_world) {
        r.standings = m_world->standings();
        r.winner = m_world->winner();
        r.winningTeam = m_world->winningTeam();
    }
    for (const auto& s : r.standings) {
        if (s.id != m_localId) continue;
        r.kills = s.kills;
        r.deaths = s.deaths;
        r.assists = s.assists;
        r.score = s.score;
        r.bestStreak = s.bestStreak;
        r.damage = s.damage;
        r.shotsFired = s.shotsFired;
        r.shotsHit = s.shotsHit;
        if (isTeamMode(m_mode)) r.won = s.team != Team::None && s.team == r.winningTeam;
        else r.won = r.winner == m_localId;
    }
    return r;
}

}  // namespace bzr::client

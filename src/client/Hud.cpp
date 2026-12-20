#include "client/Hud.hpp"

#include "client/Assets.hpp"
#include "client/Audio.hpp"
#include "client/Draw.hpp"
#include "client/Input.hpp"
#include "sim/Tuning.hpp"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <cstdio>

namespace bzr::client {

using namespace bzr::sim;
namespace D = draw;

namespace {
std::string causeName(std::uint8_t cause) {
    if (cause < kWeaponCount) return weaponDef(static_cast<WeaponId>(cause)).shortName;
    switch (cause) {
        case Cause::HandGrenade: return "GRENADE";
        case Cause::Barrel: return "BARREL";
        case Cause::GravityWell: return "SINGULARITY";
        case Cause::Hazard: return "ACID";
        case Cause::Suicide: return "SELF";
        default: return "?";
    }
}

std::string formatTime(float seconds) {
    const int s = std::max(0, static_cast<int>(std::ceil(seconds)));
    char buf[16];
    std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
    return buf;
}

std::string pickupText(PickupType t) {
    switch (t) {
        case PickupType::Health: return "+ HEALTH";
        case PickupType::Armor: return "+ ARMOR";
        case PickupType::WeaponScatter: return weaponDef(WeaponId::Scatter).name;
        case PickupType::WeaponRail: return weaponDef(WeaponId::Rail).name;
        case PickupType::WeaponRocket: return weaponDef(WeaponId::Rocket).name;
        case PickupType::WeaponBouncer: return weaponDef(WeaponId::Bouncer).name;
        case PickupType::Overdrive: return "OVERDRIVE - double damage";
        case PickupType::Haste: return "HASTE - speed boost";
        case PickupType::Regen: return "REGENERATION";
        default: return "";
    }
}

std::string toUpper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

sf::Text& Label::get(unsigned size) {
    if (!text) text.emplace(assets().font(), "", size);
    if (text->getCharacterSize() != size) text->setCharacterSize(size);
    return *text;
}

sf::Text& Label::set(const std::string& s, unsigned size) {
    sf::Text& t = get(size);
    if (s != last) {
        last = s;
        t.setString(sf::String::fromUtf8(s.begin(), s.end()));
    }
    return t;
}

sf::Text& Hud::text(Label& l, const std::string& s, unsigned size, sf::Color color, Vec2 pos, float ox, float oy) {
    sf::Text& t = l.set(s, size);
    t.setFillColor(color);
    t.setOutlineThickness(std::max(1.f, static_cast<float>(size) / 12.f));
    t.setOutlineColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(color.a * 0.7f)));
    const auto b = t.getLocalBounds();
    t.setOrigin({std::floor(b.position.x + b.size.x * ox), std::floor(b.position.y + b.size.y * oy)});
    t.setPosition({std::floor(pos.x), std::floor(pos.y)});
    return t;
}

void Hud::init(const MatchInfo& info, const Input& input) {
    m_info = info;
    auto name = [&](Action a) {
        const auto& b = input.binding(a);
        return bindingName(b.primary >= 0 ? b.primary : b.secondary);
    };
    m_keyNames = {name(Action::Dash), name(Action::Ability), name(Action::Grenade), name(Action::Reload),
                  name(Action::Scoreboard), name(Action::Jump)};
    m_feed.clear();
    m_announce.clear();
    m_toasts.clear();
    m_damageDirs = {};
    m_lastFired.fill(-10.f);
    m_lastCountdown = -1;
}

void Hud::showMessage(const std::string& t, sf::Color color, float seconds, bool big) {
    if (m_announce.size() > 4) m_announce.pop_front();
    m_announce.push_back({t, color, 0.f, seconds, big});
}

void Hud::onEvent(const GameEvent& e, const Snapshot& latest, std::uint8_t localId,
                  const std::array<RosterEntry, kMaxFighters>& roster, Vec2 localPos) {
    (void)latest;
    auto nameOf = [&](std::uint8_t id) { return id < kMaxFighters ? roster[id].name : std::string("World"); };
    switch (e.type) {
        case GameEvent::Type::Fire:
            if (e.a < kMaxFighters) m_lastFired[e.a] = m_time;
            break;
        case GameEvent::Type::Hit:
            if (e.a == localId && e.b != localId && e.b != kNoFighter) {
                m_hitMarker = 1.f;
                m_hitLethal = (e.c & 2) != 0;
            }
            if (e.b == localId && e.a != localId && e.a < kMaxFighters) {
                // Direction indicator toward where the damage came from.
                Vec2 src = e.pos;
                for (const auto& f : latest.fighters)
                    if (f.id == e.a) src = f.pos;
                const float ang = angleOf(src - localPos);
                auto& slot = *std::min_element(m_damageDirs.begin(), m_damageDirs.end(),
                                               [](const DamageDir& a, const DamageDir& b) { return a.strength - a.age < b.strength - b.age; });
                slot = {ang, 0.f, std::clamp(e.value / 40.f, 0.4f, 1.f)};
            }
            break;
        case GameEvent::Type::Kill: {
            FeedEntry fe{e.a, e.b, e.c, e.d, 0.f, {}, {}, {}};
            const auto& font = assets().font();
            const bool self = e.a == e.b || e.a == kNoFighter;
            fe.a.emplace(font, self ? "" : nameOf(e.a), 15);
            fe.mid.emplace(font, " [" + causeName(e.c) + "] ", 13);
            fe.b.emplace(font, nameOf(e.b) + (e.d < kMaxFighters && e.d != e.a ? "  +" + nameOf(e.d) : ""), 15);
            m_feed.push_front(std::move(fe));
            while (m_feed.size() > 6) m_feed.pop_back();
            if (e.b == localId) {
                m_killedBy = e.a;
                m_killedByTimer = 10.f;
            }
            if (e.a == localId && e.b != localId) {
                m_toasts.push_back({"ELIMINATED " + toUpper(nameOf(e.b)), sf::Color(255, 120, 100), 0.f});
            } else if (e.d == localId) {
                m_toasts.push_back({"ASSIST  " + toUpper(nameOf(e.b)), sf::Color(255, 210, 120), 0.f});
            }
            while (m_toasts.size() > 3) m_toasts.pop_front();
            break;
        }
        case GameEvent::Type::Pickup:
            if (e.a == localId) {
                const auto t = static_cast<PickupType>(std::min<int>(e.c, static_cast<int>(PickupType::Count) - 1));
                m_toasts.push_back({pickupText(t), D::pickupColor(t), 0.f});
                while (m_toasts.size() > 3) m_toasts.pop_front();
            }
            break;
        case GameEvent::Type::SupplyDrop:
            showMessage("SUPPLY DROP INCOMING", sf::Color(255, 220, 120), 2.5f, false);
            audio().play(Sfx::Announce, 0.6f, 0.f);
            break;
        case GameEvent::Type::Announcement: {
            const bool me = e.a == localId;
            const std::string who = e.a < kMaxFighters ? nameOf(e.a) : "";
            std::string msg;
            sf::Color col(255, 210, 90);
            switch (e.c) {
                case Announce::FirstBlood: msg = "FIRST BLOOD"; col = sf::Color(255, 80, 70); break;
                case Announce::KillingSpree: msg = "KILLING SPREE"; break;
                case Announce::Rampage: msg = "RAMPAGE"; col = sf::Color(255, 140, 60); break;
                case Announce::Unstoppable: msg = "UNSTOPPABLE"; col = sf::Color(255, 90, 160); break;
                case Announce::Godlike: msg = "GODLIKE"; col = sf::Color(200, 120, 255); break;
                case Announce::DoubleKill: msg = "DOUBLE KILL"; break;
                case Announce::TripleKill: msg = "TRIPLE KILL"; col = sf::Color(255, 140, 60); break;
                case Announce::MultiKill: msg = "MULTI KILL"; col = sf::Color(255, 90, 160); break;
                case Announce::OneMinute: msg = "ONE MINUTE REMAINING"; col = sf::Color(255, 255, 255); break;
                case Announce::Fight: msg = "FIGHT!"; col = sf::Color(255, 230, 120); break;
                case Announce::MatchOver: msg = "MATCH OVER"; col = sf::Color(255, 255, 255); break;
                case Announce::Shutdown: msg = "SHUTDOWN"; col = sf::Color(120, 220, 255); break;
                default: break;
            }
            if (msg.empty()) break;
            const bool global = e.c == Announce::OneMinute || e.c == Announce::Fight || e.c == Announce::MatchOver ||
                                e.c == Announce::FirstBlood;
            if (me || global) {
                showMessage(msg, col, e.c == Announce::Fight ? 1.2f : 2.2f, true);
                audio().play(e.c == Announce::Fight ? Sfx::Fight : Sfx::Announce, 0.9f, 0.f);
                if (e.c == Announce::FirstBlood && !me && !who.empty()) showMessage(who + " drew first blood", col, 2.2f, false);
            } else if (!who.empty()) {
                showMessage(who + ": " + msg, col, 2.2f, false);
            }
            break;
        }
        default: break;
    }
}

void Hud::update(float dt) {
    m_time += dt;
    m_hitMarker = std::max(0.f, m_hitMarker - dt * 5.5f);
    m_lowHealthBeat = std::max(0.f, m_lowHealthBeat - dt);
    m_killedByTimer = std::max(0.f, m_killedByTimer - dt);
    for (auto& f : m_feed) f.age += dt;
    while (!m_feed.empty() && m_feed.back().age > 7.f) m_feed.pop_back();
    if (!m_announce.empty()) {
        m_announce.front().age += dt;
        if (m_announce.front().age > m_announce.front().life) m_announce.pop_front();
    }
    for (auto& t : m_toasts) t.age += dt;
    while (!m_toasts.empty() && m_toasts.front().age > 2.2f) m_toasts.pop_front();
    for (auto& d : m_damageDirs) d.age += dt;
}

// ---------------------------------------------------------------- drawing

void Hud::draw(sf::RenderTarget& t, const Frame& f) {
    const Vec2 screen(t.getSize());
    t.setView(sf::View(sf::FloatRect({0.f, 0.f}, screen)));
    const float s = std::clamp(screen.y / 720.f, 0.75f, 2.4f);
    const FighterSnap* me = f.snap ? f.snap->fighter(f.localId) : nullptr;

    // Low-health vignette + heartbeat
    if (me && me->has(FighterFlag::Alive) && me->health < 35) {
        const float k = (1.f - static_cast<float>(me->health) / 35.f) * (0.65f + 0.35f * std::sin(m_time * 6.f));
        m_va.clear();
        const sf::Color edge(200, 0, 0, static_cast<std::uint8_t>(150 * k)), clear(200, 0, 0, 0);
        const float b = screen.y * 0.22f;
        D::quad4(m_va, {0, 0}, {screen.x, 0}, {screen.x, b}, {0, b}, edge, edge, clear, clear);
        D::quad4(m_va, {0, screen.y - b}, {screen.x, screen.y - b}, screen, {0, screen.y}, clear, clear, edge, edge);
        D::quad4(m_va, {0, 0}, {b, 0}, {b, screen.y}, {0, screen.y}, edge, clear, clear, edge);
        D::quad4(m_va, {screen.x - b, 0}, {screen.x, 0}, screen, {screen.x - b, screen.y}, clear, edge, edge, clear);
        t.draw(m_va);
        if (m_lowHealthBeat <= 0.f && !f.paused) {
            audio().play(Sfx::LowHealth, 0.5f, 0.f);
            m_lowHealthBeat = 0.9f;
        }
    }

    if (f.showMinimap) drawMinimap(t, f, s);
    drawTop(t, f, s, screen);
    drawFeed(t, f, s, screen);
    if (me) {
        drawVitals(t, *me, s, screen);
        drawWeapon(t, *me, s, screen);
        if (f.roster) drawAbilities(t, *me, s, screen, f.localId, *f.roster);
    }
    drawCenter(t, f, me, s, screen);

    // FPS / ping
    std::string perf;
    if (f.showFps) perf += std::to_string(static_cast<int>(std::lround(f.fps))) + " FPS";
    if (f.showPing && f.ping >= 0) perf += (perf.empty() ? "" : "   ") + std::to_string(f.ping) + " ms";
    if (!f.netInfo.empty() && f.showPing) perf += (perf.empty() ? "" : "   ") + f.netInfo;
    if (!perf.empty()) {
        const sf::Color pc = f.ping > 120 ? sf::Color(255, 140, 120) : sf::Color(200, 210, 225, 200);
        t.draw(text(m_lFps, perf, static_cast<unsigned>(12 * s), pc, {screen.x - 10.f * s, screen.y - 6.f * s}, 1.f, 1.f));
    }

    if (f.showScoreboard || (f.snap && f.snap->phase == MatchPhase::Ended)) drawScoreboard(t, f, s);
    if (!f.paused) drawCrosshair(t, f, me, s);
}

void Hud::drawVitals(sf::RenderTarget& t, const FighterSnap& me, float s, Vec2 screen) {
    if (!me.has(FighterFlag::Alive)) return;
    const CombatTuning& ct = tuning().combat;
    const Vec2 o{18.f * s, screen.y - 18.f * s};
    const float w = 250.f * s;
    m_va.clear();
    // Panel
    D::rect(m_va, {o.x - 8.f * s, o.y - 74.f * s}, {w + 16.f * s, 82.f * s}, D::kPanel);
    D::rect(m_va, {o.x - 8.f * s, o.y - 74.f * s}, {3.f * s, 82.f * s}, D::kAccent);
    // Health
    const float hp = std::clamp(static_cast<float>(me.health) / ct.maxHealth, 0.f, 1.f);
    const sf::Color hc = hp > 0.5f ? sf::Color(110, 235, 130) : hp > 0.25f ? sf::Color(255, 200, 70) : sf::Color(255, 80, 70);
    const Vec2 hb{o.x + 62.f * s, o.y - 40.f * s};
    D::rect(m_va, hb, {w - 62.f * s, 16.f * s}, sf::Color(255, 255, 255, 25));
    D::quad4(m_va, hb, {hb.x + (w - 62.f * s) * hp, hb.y}, {hb.x + (w - 62.f * s) * hp, hb.y + 16.f * s}, {hb.x, hb.y + 16.f * s},
             D::mix(hc, sf::Color::White, 0.25f), D::mix(hc, sf::Color::White, 0.25f), hc, hc);
    for (int i = 1; i < 4; ++i) D::rect(m_va, {hb.x + (w - 62.f * s) * static_cast<float>(i) / 4.f, hb.y}, {1.f, 16.f * s}, sf::Color(0, 0, 0, 90));
    // Shield
    const float sh = std::clamp(static_cast<float>(me.shield) / ct.maxShield, 0.f, 1.f);
    const Vec2 sb{hb.x, o.y - 60.f * s};
    D::rect(m_va, sb, {w - 62.f * s, 8.f * s}, sf::Color(255, 255, 255, 18));
    D::rect(m_va, sb, {(w - 62.f * s) * sh, 8.f * s}, sf::Color(100, 180, 255));
    // Jetpack fuel
    const float fuel = static_cast<float>(me.fuel) / 100.f;
    const Vec2 fb{hb.x, o.y - 16.f * s};
    D::rect(m_va, fb, {w - 62.f * s, 5.f * s}, sf::Color(255, 255, 255, 18));
    D::rect(m_va, fb, {(w - 62.f * s) * fuel, 5.f * s}, fuel < 0.2f ? sf::Color(255, 120, 60) : sf::Color(120, 220, 255));
    t.draw(m_va);
    t.draw(text(m_lHealth, std::to_string(me.health), static_cast<unsigned>(34 * s), hc, {o.x, o.y - 14.f * s}, 0.f, 1.f));
    if (me.shield > 0)
        t.draw(text(m_lShield, std::to_string(me.shield), static_cast<unsigned>(13 * s), sf::Color(130, 195, 255),
                    {o.x + w, o.y - 66.f * s}, 1.f, 1.f));

    // Power-up timers above the panel
    struct P { std::uint8_t secs; const char* name; sf::Color c; };
    const P powers[3] = {{me.overdriveTime, "OVERDRIVE", D::pickupColor(PickupType::Overdrive)},
                         {me.hasteTime, "HASTE", D::pickupColor(PickupType::Haste)},
                         {me.regenTime, "REGEN", D::pickupColor(PickupType::Regen)}};
    float px = o.x - 8.f * s;
    for (int i = 0; i < 3; ++i) {
        if (powers[i].secs == 0) continue;
        sf::Text& tx = text(m_lPower[i], std::string(powers[i].name) + " " + std::to_string(powers[i].secs), static_cast<unsigned>(13 * s),
                            powers[i].c, {px + 8.f * s, o.y - 88.f * s}, 0.f, 1.f);
        m_va.clear();
        const auto b = tx.getGlobalBounds();
        D::rect(m_va, {px, b.position.y - 5.f * s}, {b.size.x + 16.f * s, b.size.y + 10.f * s}, D::withAlpha(powers[i].c, 0.18f));
        t.draw(m_va);
        t.draw(tx);
        px += b.size.x + 24.f * s;
    }
}

void Hud::drawWeapon(sf::RenderTarget& t, const FighterSnap& me, float s, Vec2 screen) {
    if (!me.has(FighterFlag::Alive)) return;
    const WeaponDef& def = weaponDef(me.weapon);
    const Vec2 o{screen.x - 18.f * s, screen.y - 18.f * s};
    const float w = 300.f * s;
    m_va.clear();
    D::rect(m_va, {o.x - w - 8.f * s, o.y - 74.f * s}, {w + 16.f * s, 82.f * s}, D::kPanel);
    D::rect(m_va, {o.x + 5.f * s, o.y - 74.f * s}, {3.f * s, 82.f * s}, D::weaponColor(me.weapon));
    // Weapon slots
    for (int i = 0; i < kWeaponCount; ++i) {
        const bool owned = (me.ownedWeapons >> i) & 1u;
        const bool current = static_cast<int>(me.weapon) == i;
        const Vec2 p{o.x - w + static_cast<float>(i) * 40.f * s, o.y - 68.f * s};
        const sf::Color c = current ? D::weaponColor(static_cast<WeaponId>(i)) : owned ? sf::Color(200, 205, 215, 150) : sf::Color(90, 95, 105, 90);
        D::rect(m_va, p, {36.f * s, 22.f * s}, current ? D::withAlpha(c, 0.25f) : sf::Color(255, 255, 255, 10));
        D::rect(m_va, {p.x, p.y + 20.f * s}, {36.f * s, 2.f * s}, c);
        D::weapon(m_va, static_cast<WeaponId>(i), p + Vec2{6.f * s, 11.f * s}, 0.f, false, 0.62f * s, 0.f, owned ? 1.f : 0.25f);
    }
    // Reload / switch progress
    if (me.has(FighterFlag::Reloading) || me.has(FighterFlag::Switching)) {
        const float a = static_cast<float>(me.actionProgress) / 255.f;
        D::rect(m_va, {o.x - w, o.y - 4.f * s}, {w, 3.f * s}, sf::Color(255, 255, 255, 30));
        D::rect(m_va, {o.x - w, o.y - 4.f * s}, {w * a, 3.f * s}, sf::Color(255, 220, 120));
    }
    t.draw(m_va);
    for (int i = 0; i < kWeaponCount; ++i) {
        const bool owned = (me.ownedWeapons >> i) & 1u;
        t.draw(text(m_lSlot[i], std::to_string(i + 1), static_cast<unsigned>(10 * s),
                    owned ? sf::Color(230, 230, 240, 200) : sf::Color(140, 140, 150, 110),
                    {o.x - w + static_cast<float>(i) * 40.f * s + 2.f * s, o.y - 68.f * s}, 0.f, 0.f));
    }
    // Ammo
    const bool low = me.mag <= def.magSize / 4;
    const sf::Color ac = me.mag == 0 ? sf::Color(255, 80, 70) : low ? sf::Color(255, 200, 80) : sf::Color(240, 240, 248);
    sf::Text& ammo = text(m_lAmmo, std::to_string(me.mag), static_cast<unsigned>(34 * s), ac, {o.x - 70.f * s, o.y - 10.f * s}, 1.f, 1.f);
    t.draw(ammo);
    const std::string reserve = me.reserve < 0 ? "/ inf" : "/ " + std::to_string(me.reserve);
    t.draw(text(m_lReserve, reserve, static_cast<unsigned>(16 * s), sf::Color(180, 185, 200), {o.x - 64.f * s, o.y - 12.f * s}, 0.f, 1.f));
    std::string wname = toUpper(def.name);
    if (me.has(FighterFlag::Reloading)) wname = "RELOADING...";
    else if (me.mag == 0 && me.reserve != 0) wname = "PRESS " + toUpper(m_keyNames[3]) + " TO RELOAD";
    else if (me.mag == 0) wname = "OUT OF AMMO";
    t.draw(text(m_lWeapon, wname, static_cast<unsigned>(13 * s), D::mix(D::weaponColor(me.weapon), sf::Color::White, 0.4f),
                {o.x - w, o.y - 14.f * s}, 0.f, 1.f));
}

void Hud::drawAbilities(sf::RenderTarget& t, const FighterSnap& me, float s, Vec2 screen, std::uint8_t localId,
                        const std::array<RosterEntry, kMaxFighters>& roster) {
    if (!me.has(FighterFlag::Alive) || localId >= kMaxFighters) return;
    const Special sp = roster[localId].special;
    struct A { float cd; bool active; int count; std::string name; std::string key; sf::Color c; };
    static const sf::Color specialColors[] = {{90, 200, 255}, {190, 190, 230}, {170, 90, 255}, {255, 90, 90}, {255, 160, 40}};
    const A abilities[3] = {
        {static_cast<float>(me.dashCooldown) / 255.f, me.has(FighterFlag::Dashing), -1, "DASH", m_keyNames[0], sf::Color(120, 220, 255)},
        {static_cast<float>(me.specialCooldown) / 255.f, me.specialActive > 0, -1, toUpper(abilityDef(sp).name), m_keyNames[1],
         specialColors[static_cast<int>(sp)]},
        {me.grenades > 0 ? 0.f : 1.f, false, me.grenades, "GRENADE", m_keyNames[2], sf::Color(255, 150, 90)},
    };
    const float r = 24.f * s;
    const float gap = 74.f * s;
    const Vec2 c0{screen.x * 0.5f - gap, screen.y - 46.f * s};
    m_va.clear();
    for (int i = 0; i < 3; ++i) {
        const A& a = abilities[i];
        const Vec2 c = c0 + Vec2{gap * static_cast<float>(i), 0.f};
        const bool ready = a.cd <= 0.001f;
        D::disc(m_va, c, r, sf::Color(14, 20, 32, 215), sf::Color(14, 20, 32, 215), 28);
        if (a.active) D::disc(m_va, c, r, D::withAlpha(a.c, 0.55f), D::withAlpha(a.c, 0.15f), 28);
        D::ring(m_va, c, r, 2.f * s, ready ? a.c : sf::Color(255, 255, 255, 50), 32);
        if (!ready) D::arc(m_va, c, r, 3.f * s, -kPi / 2.f, kTau * (1.f - a.cd), D::withAlpha(a.c, 0.8f), 32);
        if (ready && !a.active) D::ring(m_va, c, r + 3.f * s + std::sin(m_time * 4.f) * 1.f * s, 1.f * s, D::withAlpha(a.c, 0.35f), 32);
        // Simple icon
        if (i == 0) {
            D::quad(m_va, c + Vec2{-10.f, -6.f} * s, c + Vec2{2.f, 0.f} * s, c + Vec2{-10.f, 6.f} * s, c + Vec2{-6.f, 0.f} * s, ready ? a.c : sf::Color(150, 150, 160));
            D::quad(m_va, c + Vec2{-1.f, -6.f} * s, c + Vec2{11.f, 0.f} * s, c + Vec2{-1.f, 6.f} * s, c + Vec2{3.f, 0.f} * s, ready ? a.c : sf::Color(150, 150, 160));
        } else if (i == 1) {
            D::quad(m_va, c + Vec2{0.f, -11.f} * s, c + Vec2{9.f, 0.f} * s, c + Vec2{0.f, 11.f} * s, c + Vec2{-9.f, 0.f} * s, ready ? a.c : sf::Color(150, 150, 160));
            D::quad(m_va, c + Vec2{0.f, -5.f} * s, c + Vec2{4.f, 0.f} * s, c + Vec2{0.f, 5.f} * s, c + Vec2{-4.f, 0.f} * s, sf::Color(14, 20, 32));
        } else {
            for (int g = 0; g < static_cast<int>(tuning().combat.grenadesPerLife); ++g) {
                const Vec2 gc = c + Vec2{(static_cast<float>(g) - 0.5f) * 12.f * s, 0.f};
                D::disc(m_va, gc, 5.f * s, g < a.count ? a.c : sf::Color(80, 80, 90), g < a.count ? D::mix(a.c, sf::Color::Black, 0.3f) : sf::Color(60, 60, 70), 12);
            }
        }
    }
    t.draw(m_va);
    for (int i = 0; i < 3; ++i) {
        const A& a = abilities[i];
        const Vec2 c = c0 + Vec2{gap * static_cast<float>(i), 0.f};
        t.draw(text(m_lAbility[i], a.name, static_cast<unsigned>(10 * s), sf::Color(210, 215, 228, 220), c + Vec2{0.f, r + 4.f * s}, 0.5f, 0.f));
        t.draw(text(m_lAbilityKey[i], a.key, static_cast<unsigned>(10 * s), D::withAlpha(a.c, 0.9f), c + Vec2{0.f, -r - 4.f * s}, 0.5f, 1.f));
    }
}

void Hud::drawTop(sf::RenderTarget& t, const Frame& f, float s, Vec2 screen) {
    if (!f.snap || !f.roster) return;
    const Snapshot& snap = *f.snap;
    const Vec2 c{screen.x * 0.5f, 10.f * s};
    m_va.clear();
    D::rect(m_va, {c.x - 150.f * s, c.y}, {300.f * s, 46.f * s}, D::kPanel);
    D::rect(m_va, {c.x - 150.f * s, c.y + 46.f * s}, {300.f * s, 2.f * s}, D::kPanelEdge);
    std::string timer;
    if (snap.phase == MatchPhase::Warmup) timer = "WARMUP";
    else if (m_info.timeLimit > 0.f) timer = formatTime(snap.phaseTime);
    else timer = formatTime(snap.phaseTime);
    const bool urgent = snap.phase == MatchPhase::Playing && m_info.timeLimit > 0.f && snap.phaseTime < 30.f;

    std::string left, right;
    sf::Color lc = D::kNeutral, rc = D::kNeutral;
    if (isTeamMode(m_info.mode)) {
        left = std::to_string(snap.teamScore[1]);
        right = std::to_string(snap.teamScore[2]);
        lc = D::kRed;
        rc = D::kBlue;
        const float lim = static_cast<float>(std::max(1, m_info.scoreLimit));
        const float rw = 120.f * s * std::min(1.f, static_cast<float>(snap.teamScore[1]) / lim);
        const float bw = 120.f * s * std::min(1.f, static_cast<float>(snap.teamScore[2]) / lim);
        D::rect(m_va, {c.x - 30.f * s - rw, c.y + 40.f * s}, {rw, 4.f * s}, D::kRed);
        D::rect(m_va, {c.x + 30.f * s, c.y + 40.f * s}, {bw, 4.f * s}, D::kBlue);
    } else {
        // You vs best other.
        const FighterSnap* me = snap.fighter(f.localId);
        int best = -1, bestScore = -9999;
        for (const auto& fs : snap.fighters)
            if (fs.id != f.localId && fs.kills > bestScore) {
                bestScore = fs.kills;
                best = fs.id;
            }
        left = me ? std::to_string(me->kills) : "-";
        right = best >= 0 ? std::to_string(bestScore) : "-";
        lc = sf::Color(255, 225, 120);
        rc = sf::Color(230, 230, 240);
    }
    t.draw(m_va);
    t.draw(text(m_lTimer, timer, static_cast<unsigned>(24 * s), urgent ? sf::Color(255, 110, 90) : sf::Color(245, 245, 250),
                {c.x, c.y + 22.f * s}, 0.5f, 0.5f));
    t.draw(text(m_lScoreA, left, static_cast<unsigned>(24 * s), lc, {c.x - 112.f * s, c.y + 21.f * s}, 0.5f, 0.5f));
    t.draw(text(m_lScoreB, right, static_cast<unsigned>(24 * s), rc, {c.x + 112.f * s, c.y + 21.f * s}, 0.5f, 0.5f));
    const std::string lim = std::string(modeName(m_info.mode)) + (m_info.scoreLimit > 0 ? "  -  first to " + std::to_string(m_info.scoreLimit) : "");
    t.draw(text(m_lLimit, lim, static_cast<unsigned>(11 * s), sf::Color(190, 195, 210, 200), {c.x, c.y + 52.f * s}, 0.5f, 0.f));
}

void Hud::drawFeed(sf::RenderTarget& t, const Frame& f, float s, Vec2 screen) {
    if (!f.roster) return;
    float y = 12.f * s;
    for (auto& e : m_feed) {
        const float a = std::clamp((7.f - e.age) * 1.5f, 0.f, 1.f) * std::min(1.f, e.age * 8.f);
        auto teamCol = [&](std::uint8_t id) {
            if (id >= kMaxFighters) return sf::Color(200, 200, 200);
            if (id == f.localId) return sf::Color(255, 225, 120);
            const Team tm = (*f.roster)[id].team;
            return tm == Team::None ? sf::Color(235, 235, 240) : D::mix(D::teamColor(tm), sf::Color::White, 0.3f);
        };
        const unsigned big = static_cast<unsigned>(15 * s), small = static_cast<unsigned>(12 * s);
        e.a->setCharacterSize(big);
        e.mid->setCharacterSize(small);
        e.b->setCharacterSize(big);
        const float wa = e.a->getLocalBounds().size.x, wm = e.mid->getLocalBounds().size.x, wb = e.b->getLocalBounds().size.x;
        const float total = wa + wm + wb;
        const float x0 = screen.x - 14.f * s - total;
        const bool involved = e.killer == f.localId || e.victim == f.localId;
        m_va.clear();
        D::rect(m_va, {x0 - 8.f * s, y - 3.f * s}, {total + 16.f * s, 24.f * s},
                involved ? sf::Color(120, 30, 30, static_cast<std::uint8_t>(170 * a)) : sf::Color(10, 14, 24, static_cast<std::uint8_t>(150 * a)));
        t.draw(m_va);
        e.a->setFillColor(D::withAlpha(teamCol(e.killer), a));
        e.mid->setFillColor(D::withAlpha(sf::Color(255, 200, 120), a));
        e.b->setFillColor(D::withAlpha(teamCol(e.victim), a));
        e.a->setPosition({std::floor(x0), std::floor(y)});
        e.mid->setPosition({std::floor(x0 + wa), std::floor(y + 2.f * s)});
        e.b->setPosition({std::floor(x0 + wa + wm), std::floor(y)});
        t.draw(*e.a);
        t.draw(*e.mid);
        t.draw(*e.b);
        y += 28.f * s;
    }
}

void Hud::drawMinimap(sf::RenderTarget& t, const Frame& f, float s) {
    if (!m_info.minimap || !f.view || !f.roster) return;
    const Vec2 ms(m_info.minimap->getSize());
    const float w = 190.f * s;
    const float scale = w / ms.x;
    const float h = ms.y * scale;
    const Vec2 o{12.f * s, 12.f * s};
    m_va.clear();
    D::rect(m_va, o - Vec2{4.f, 4.f} * s, {w + 8.f * s, h + 8.f * s}, sf::Color(8, 12, 22, 185));
    t.draw(m_va);
    sf::Sprite map(*m_info.minimap);
    map.setScale({scale, scale});
    map.setPosition(o);
    t.draw(map);
    m_va.clear();
    const Vec2 k{w / m_info.worldSize.x, h / m_info.worldSize.y};
    auto toMap = [&](Vec2 p) { return o + Vec2{p.x * k.x, p.y * k.y}; };
    for (const auto& pk : f.view->pickups) {
        if (!pk.active) continue;
        const Vec2 p = toMap(pk.pos);
        D::rect(m_va, p - Vec2{1.5f, 1.5f} * s, Vec2{3.f, 3.f} * s, D::withAlpha(D::pickupColor(pk.type), 0.85f));
    }
    const Team myTeam = f.localId < kMaxFighters ? (*f.roster)[f.localId].team : Team::None;
    for (const auto& fs : f.view->fighters) {
        if (!fs.has(FighterFlag::Alive) || fs.id >= kMaxFighters) continue;
        const Team tm = (*f.roster)[fs.id].team;
        const bool ally = tm != Team::None && tm == myTeam;
        const bool me = fs.id == f.localId;
        // Enemies show only when they recently fired (radar) or are revealed by Scan.
        const bool loud = m_time - m_lastFired[fs.id] < 1.5f;
        if (!me && !ally && !loud && !fs.has(FighterFlag::Revealed)) continue;
        if (!me && !ally && fs.has(FighterFlag::Cloaked) && !fs.has(FighterFlag::Revealed)) continue;
        const Vec2 p = toMap(fs.pos);
        const sf::Color c = me ? sf::Color(255, 230, 120) : ally ? D::teamColor(tm) : sf::Color(255, 80, 80);
        D::disc(m_va, p, (me ? 4.f : 3.f) * s, c, c, 10);
        if (me) D::ring(m_va, p, 7.f * s + std::sin(m_time * 5.f) * s, 1.2f * s, D::withAlpha(c, 0.6f), 16);
    }
    t.draw(m_va);
}

void Hud::drawCrosshair(sf::RenderTarget& t, const Frame& f, const FighterSnap* me, float s) {
    if (!me || !me->has(FighterFlag::Alive)) return;
    const Vec2 c = f.crosshair;
    const WeaponDef& def = weaponDef(me->weapon);
    const float gap = (5.f + def.spreadDeg * 1.6f + (def.pellets > 1 ? 6.f : 0.f)) * s;
    const float len = 7.f * s;
    const sf::Color col = D::mix(sf::Color(255, 255, 255, 230), D::weaponColor(me->weapon), 0.25f);
    m_va.clear();
    auto tick = [&](Vec2 dir) {
        const Vec2 a = c + dir * gap, b = c + dir * (gap + len);
        D::line(m_va, a, b, 4.f * s, sf::Color(0, 0, 0, 120), sf::Color(0, 0, 0, 120));
        D::line(m_va, a, b, 2.f * s, col, col);
    };
    tick({1.f, 0.f});
    tick({-1.f, 0.f});
    tick({0.f, 1.f});
    tick({0.f, -1.f});
    D::disc(m_va, c, 1.6f * s, col, col, 8);
    if (me->has(FighterFlag::Reloading) || me->has(FighterFlag::Switching))
        D::arc(m_va, c, gap + len + 6.f * s, 2.5f * s, -kPi / 2.f, kTau * static_cast<float>(me->actionProgress) / 255.f,
               sf::Color(255, 220, 120, 220), 28);
    if (m_hitMarker > 0.f) {
        const sf::Color hc = m_hitLethal ? sf::Color(255, 60, 50, static_cast<std::uint8_t>(255 * m_hitMarker))
                                         : sf::Color(255, 255, 255, static_cast<std::uint8_t>(255 * m_hitMarker));
        const float r0 = 6.f * s, r1 = (14.f + (1.f - m_hitMarker) * 4.f) * s;
        for (int i = 0; i < 4; ++i) {
            const Vec2 d = fromAngle(kPi / 4.f + static_cast<float>(i) * kPi / 2.f);
            D::line(m_va, c + d * r0, c + d * r1, 2.5f * s, hc, hc);
        }
    }
    t.draw(m_va);
}

void Hud::drawCenter(sf::RenderTarget& t, const Frame& f, const FighterSnap* me, float s, Vec2 screen) {
    const Vec2 c = screen * 0.5f;
    // Damage direction arcs
    m_va.clear();
    for (const auto& d : m_damageDirs) {
        if (d.age > 1.1f) continue;
        const float a = (1.f - d.age / 1.1f) * d.strength;
        D::arc(m_va, c, 130.f * s, 10.f * s, d.angle - 0.35f, 0.7f, sf::Color(255, 40, 30, static_cast<std::uint8_t>(200 * a)), 14);
    }
    t.draw(m_va);

    // Warmup countdown
    if (f.snap && f.snap->phase == MatchPhase::Warmup) {
        const int n = static_cast<int>(std::ceil(f.snap->phaseTime));
        if (n != m_lastCountdown && n >= 1 && n <= 5) {
            audio().play(Sfx::Countdown, 0.8f, 0.f);
        }
        m_lastCountdown = n;
        const float frac = f.snap->phaseTime - std::floor(f.snap->phaseTime);
        const float pop = 1.f + frac * 0.4f;
        sf::Text& tx = text(m_lCenter, std::to_string(std::max(1, n)), static_cast<unsigned>(84 * s), sf::Color(255, 230, 140, static_cast<std::uint8_t>(255 * std::min(1.f, frac * 2.f + 0.2f))),
                            {c.x, c.y - 120.f * s}, 0.5f, 0.5f);
        tx.setScale({pop, pop});
        t.draw(tx);
        tx.setScale({1.f, 1.f});
        t.draw(text(m_lSub, "GET READY - " + m_info.mapName, static_cast<unsigned>(18 * s), sf::Color(230, 235, 245),
                    {c.x, c.y - 60.f * s}, 0.5f, 0.5f));
    }

    // Announcements
    if (!m_announce.empty()) {
        const Announcement& a = m_announce.front();
        const float in = std::min(1.f, a.age * 6.f);
        const float out = std::clamp((a.life - a.age) * 3.f, 0.f, 1.f);
        const float scale = a.big ? 1.f + (1.f - in) * 0.6f : 1.f;
        Label& l = a.big ? m_lAnnounce : m_lAnnounceSmall;
        sf::Text& tx = text(l, a.text, static_cast<unsigned>((a.big ? 46 : 20) * s), D::withAlpha(a.color, in * out),
                            {c.x, c.y - (a.big ? 190.f : 150.f) * s}, 0.5f, 0.5f);
        tx.setScale({scale, scale});
        t.draw(tx);
        tx.setScale({1.f, 1.f});
    }

    // Toasts (pickups, eliminations)
    float ty = screen.y - 120.f * s;
    for (auto it = m_toasts.rbegin(); it != m_toasts.rend(); ++it) {
        const float a = std::min(1.f, it->age * 8.f) * std::clamp((2.2f - it->age) * 2.f, 0.f, 1.f);
        t.draw(text(m_lToast, it->text, static_cast<unsigned>(15 * s), D::withAlpha(it->color, a), {c.x, ty}, 0.5f, 1.f));
        ty -= 22.f * s;
    }

    // Respawn overlay
    if (me && !me->has(FighterFlag::Alive) && f.snap && f.snap->phase != MatchPhase::Ended) {
        m_va.clear();
        D::rect(m_va, {0.f, c.y - 50.f * s}, {screen.x, 100.f * s}, sf::Color(0, 0, 0, 110));
        t.draw(m_va);
        const float secs = static_cast<float>(me->respawnTime) / 10.f;
        char buf[48];
        std::snprintf(buf, sizeof buf, "RESPAWNING IN %.1f", static_cast<double>(secs));
        t.draw(text(m_lRespawn, buf, static_cast<unsigned>(28 * s), sf::Color(240, 240, 248), {c.x, c.y - 12.f * s}, 0.5f, 0.5f));
        if (m_killedByTimer > 0.f && f.roster) {
            std::string by = m_killedBy < kMaxFighters && m_killedBy != f.localId ? "Eliminated by " + (*f.roster)[m_killedBy].name
                                                                                  : "You took yourself out";
            t.draw(text(m_lSub, by, static_cast<unsigned>(16 * s), sf::Color(255, 140, 120), {c.x, c.y + 24.f * s}, 0.5f, 0.5f));
        }
    }

    if (f.paused) {
        m_va.clear();
        D::rect(m_va, {0.f, 0.f}, screen, sf::Color(0, 0, 0, 120));
        t.draw(m_va);
    }
}

void Hud::drawScoreboard(sf::RenderTarget& t, const Frame& f, float s) {
    if (!f.snap || !f.roster) return;
    const Vec2 screen(t.getSize());
    std::vector<const FighterSnap*> rows;
    for (const auto& fs : f.snap->fighters)
        if (fs.id < kMaxFighters && (*f.roster)[fs.id].active) rows.push_back(&fs);
    const bool teams = isTeamMode(m_info.mode);
    std::sort(rows.begin(), rows.end(), [&](const FighterSnap* a, const FighterSnap* b) {
        if (teams && (*f.roster)[a->id].team != (*f.roster)[b->id].team)
            return static_cast<int>((*f.roster)[a->id].team) < static_cast<int>((*f.roster)[b->id].team);
        if (a->score != b->score) return a->score > b->score;
        return a->deaths < b->deaths;
    });
    const float w = 620.f * s, rowH = 30.f * s;
    const float h = (90.f + 30.f * static_cast<float>(rows.size())) * s;
    const Vec2 o{(screen.x - w) * 0.5f, std::max(80.f * s, (screen.y - h) * 0.45f)};
    m_va.clear();
    D::rect(m_va, o, {w, h}, sf::Color(10, 14, 24, 225));
    D::rect(m_va, o, {w, 3.f * s}, D::kAccent);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto* fs = rows[i];
        const Team tm = (*f.roster)[fs->id].team;
        const Vec2 rp{o.x + 10.f * s, o.y + 66.f * s + static_cast<float>(i) * rowH};
        sf::Color bg = i % 2 ? sf::Color(255, 255, 255, 8) : sf::Color(255, 255, 255, 16);
        if (fs->id == f.localId) bg = sf::Color(255, 220, 120, 40);
        D::rect(m_va, rp, {w - 20.f * s, rowH - 2.f * s}, bg);
        if (tm != Team::None) D::rect(m_va, rp, {4.f * s, rowH - 2.f * s}, D::teamColor(tm));
    }
    t.draw(m_va);
    const float cols[] = {0.f, 300.f, 370.f, 440.f, 510.f};
    const char* heads[] = {"PLAYER", "K", "D", "A", "SCORE"};
    std::string title = std::string(modeName(m_info.mode)) + "  -  " + m_info.mapName;
    if (f.snap->phase == MatchPhase::Ended) title = "FINAL STANDINGS  -  " + m_info.mapName;
    t.draw(text(m_lBoard[0], title, static_cast<unsigned>(18 * s), sf::Color(255, 225, 140), {o.x + 20.f * s, o.y + 14.f * s}, 0.f, 0.f));
    for (int i = 0; i < 5; ++i)
        t.draw(text(m_lBoard[1 + i], heads[i], static_cast<unsigned>(11 * s), sf::Color(170, 175, 190), {o.x + (24.f + cols[i]) * s, o.y + 46.f * s}, 0.f, 0.f));
    if (f.ping >= 0) t.draw(text(m_lBoard[6], "PING", static_cast<unsigned>(11 * s), sf::Color(170, 175, 190), {o.x + w - 20.f * s, o.y + 46.f * s}, 1.f, 0.f));
    for (std::size_t i = 0; i < rows.size() && i < m_lRows.size(); ++i) {
        const auto* fs = rows[i];
        const RosterEntry& re = (*f.roster)[fs->id];
        const float y = o.y + 66.f * s + static_cast<float>(i) * rowH + 7.f * s;
        const sf::Color nc = fs->id == f.localId ? sf::Color(255, 230, 140) : sf::Color(235, 238, 245);
        const std::string vals[] = {re.name + (re.isBot ? "  [BOT]" : ""), std::to_string(fs->kills), std::to_string(fs->deaths),
                                    std::to_string(fs->assists), std::to_string(fs->score)};
        for (int c = 0; c < 5; ++c)
            t.draw(text(m_lRows[i][static_cast<std::size_t>(c)], vals[c], static_cast<unsigned>(14 * s), c == 0 ? nc : sf::Color(220, 225, 235),
                        {o.x + (24.f + cols[c]) * s, y}, 0.f, 0.f));
        if (f.ping >= 0)
            t.draw(text(m_lRows[i][5], re.isBot ? "BOT" : std::to_string(re.ping), static_cast<unsigned>(12 * s), sf::Color(170, 180, 195),
                        {o.x + w - 20.f * s, y + 2.f * s}, 1.f, 0.f));
    }
}

}  // namespace bzr::client

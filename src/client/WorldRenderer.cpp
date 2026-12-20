#include "client/WorldRenderer.hpp"

#include "client/Assets.hpp"
#include "client/Audio.hpp"
#include "client/Draw.hpp"
#include "core/Settings.hpp"
#include "sim/Movement.hpp"
#include "sim/Tuning.hpp"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

namespace bzr::client {

using namespace bzr::sim;
namespace D = draw;

namespace {
const char* kCharacterFiles[7] = {
    "assets/sprites/player/Player1S.png", "assets/sprites/player/Player2S.png", "assets/sprites/player/Player3S.png",
    "assets/sprites/player/Player4S.png", "assets/sprites/bots/enemyt01.png",   "assets/sprites/bots/enemyt02.png",
    "assets/sprites/bots/enemyt03.png",
};

Sfx shotSound(WeaponId w) {
    switch (w) {
        case WeaponId::Scatter: return Sfx::ShotScatter;
        case WeaponId::Rail: return Sfx::ShotRail;
        case WeaponId::Rocket: return Sfx::ShotRocket;
        case WeaponId::Bouncer: return Sfx::ShotBouncer;
        default: return Sfx::ShotRifle;
    }
}

const char* pickupGlyph(PickupType t) {
    switch (t) {
        case PickupType::Overdrive: return "2x";
        case PickupType::Haste: return ">>";
        case PickupType::Regen: return "+";
        default: return "";
    }
}

float ease(float t) { return 1.f - (1.f - t) * (1.f - t); }

template <class T>
void age(std::vector<T>& v, float dt) {
    for (std::size_t i = 0; i < v.size();) {
        v[i].age += dt;
        if (v[i].age >= v[i].life) {
            v[i] = std::move(v.back());
            v.pop_back();
        } else {
            ++i;
        }
    }
}
}  // namespace

void WorldRenderer::init(const TileMap& map, const MapInfo& info, const Settings& settings) {
    m_tiles = &map;
    m_map.build(map, info.tileset, info.background);
    m_particles.setCollision(this);
    m_particles.clear();
    for (int i = 0; i < 7; ++i) m_charTex[i] = &assets().texture(kCharacterFiles[i]);
    m_medkit = &assets().texture("assets/sprites/effects/Firstaid.png");
    m_fx = {};
    m_beams.clear();
    m_rings.clear();
    m_flashes.clear();
    m_ghosts.clear();
    m_numbers.clear();
    m_markers.clear();
    m_beams.reserve(32);
    m_rings.reserve(32);
    m_flashes.reserve(32);
    m_ghosts.reserve(64);
    m_numbers.reserve(32);
    m_glyph.emplace(assets().font(), "", 16);
    applySettings(settings);
}

void WorldRenderer::applySettings(const Settings& s) {
    m_particles.setQuality(s.particleQuality);
    m_damageNumbers = s.showDamageNumbers;
    m_shakeScale = static_cast<float>(s.screenShake) / 100.f;
}

void WorldRenderer::setRoster(const std::array<RosterEntry, kMaxFighters>& roster) {
    for (std::size_t i = 0; i < kMaxFighters; ++i) {
        if (!roster[i].active) {
            m_names[i].reset();
        } else if (!m_names[i] || roster[i].name != m_roster[i].name || !m_roster[i].active) {
            m_names[i].emplace(assets().font(), roster[i].name, 13);
            m_names[i]->setOutlineThickness(2.f);
            m_names[i]->setOutlineColor(sf::Color(0, 0, 0, 170));
        }
    }
    m_roster = roster;
}

const sf::Texture& WorldRenderer::characterTexture(int c) const { return *m_charTex[static_cast<std::size_t>(std::clamp(c, 0, 6))]; }

// ---------------------------------------------------------------- events

void WorldRenderer::onEvent(const GameEvent& e, const Snapshot& latest, std::uint8_t localId) {
    auto& rng = m_particles.rng();
    const bool mine = e.a == localId;
    switch (e.type) {
        case GameEvent::Type::Fire: {
            const auto w = static_cast<WeaponId>(std::min<int>(e.c, kWeaponCount - 1));
            const sf::Color wc = D::weaponColor(w);
            const Vec2 dir = fromAngle(e.value);
            ParticleSpec flash;
            flash.pos = e.pos;
            flash.life = 0.07f;
            flash.size0 = w == WeaponId::Scatter || w == WeaponId::Rocket ? 22.f : 14.f;
            flash.size1 = 4.f;
            flash.color0 = sf::Color(255, 240, 200, 255);
            flash.color1 = D::withAlpha(wc, 0.f);
            m_particles.emit(flash);
            ParticleSpec spark;
            spark.pos = e.pos;
            spark.life = 0.12f;
            spark.size0 = 3.f;
            spark.size1 = 1.f;
            spark.color0 = D::mix(wc, sf::Color::White, 0.5f);
            spark.color1 = D::withAlpha(wc, 0.f);
            spark.stretch = true;
            spark.drag = 6.f;
            m_particles.burst(spark, w == WeaponId::Scatter ? 10 : 5, 250.f, 700.f, e.value, 0.7f);
            if (w == WeaponId::Rocket || w == WeaponId::Scatter) {
                ParticleSpec smoke;
                smoke.pos = e.pos;
                smoke.additive = false;
                smoke.life = 0.5f;
                smoke.size0 = 8.f;
                smoke.size1 = 22.f;
                smoke.color0 = sf::Color(200, 200, 200, 90);
                smoke.color1 = sf::Color(120, 120, 120, 0);
                smoke.drag = 3.f;
                m_particles.burst(smoke, 4, 30.f, 120.f, e.value + kPi, 1.2f);
            }
            if (w == WeaponId::Rail) {
                m_beams.push_back({e.pos, e.pos2, 0.f, 0.45f, wc, 7.f});
                // Spiral particles along the beam.
                const Vec2 d = e.pos2 - e.pos;
                const float len = length(d);
                const Vec2 n{-dir.y, dir.x};
                const int count = std::min(60, static_cast<int>(len / 14.f));
                for (int i = 0; i < count; ++i) {
                    const float t = static_cast<float>(i) / static_cast<float>(std::max(1, count));
                    ParticleSpec s;
                    s.pos = e.pos + d * t + n * (std::sin(t * len * 0.08f) * 6.f);
                    s.vel = n * (std::cos(t * len * 0.08f) * 40.f);
                    s.life = 0.5f + rng.uniform() * 0.3f;
                    s.size0 = 4.f;
                    s.size1 = 0.f;
                    s.color0 = sf::Color(220, 200, 255, 200);
                    s.color1 = sf::Color(140, 90, 255, 0);
                    m_particles.emit(s);
                }
                m_flashes.push_back({e.pos2, 0.f, 0.12f, 50.f, wc});
            }
            if (e.a < kMaxFighters) m_fx[e.a].recoil = 1.f;
            if (mine) {
                audio().play(shotSound(w), 0.9f);
                const float kickAmt = weaponDef(w).cameraKick;
                m_kick += -dir * kickAmt * 1.5f;
                m_trauma += kickAmt * 0.012f;
            } else {
                audio().playAt(shotSound(w), e.pos, 0.75f);
            }
            break;
        }
        case GameEvent::Type::Hit: {
            const bool wall = e.b == kNoFighter;
            const bool shield = (e.c & 1) != 0;
            ParticleSpec s;
            s.pos = e.pos;
            s.life = wall ? 0.25f : 0.35f;
            s.size0 = 3.f;
            s.size1 = 0.5f;
            s.stretch = true;
            s.gravity = 900.f;
            s.drag = 2.f;
            s.collide = true;
            if (wall) {
                s.color0 = sf::Color(255, 230, 160);
                s.color1 = sf::Color(255, 120, 40, 0);
                const float normal = length(e.pos2) > 0.1f ? angleOf(e.pos2) : -kPi / 2.f;
                m_particles.burst(s, 6, 120.f, 380.f, normal, 2.2f);
                ParticleSpec dust;
                dust.pos = e.pos;
                dust.additive = false;
                dust.life = 0.4f;
                dust.size0 = 5.f;
                dust.size1 = 14.f;
                dust.color0 = sf::Color(160, 150, 140, 110);
                dust.color1 = sf::Color(120, 110, 100, 0);
                dust.drag = 4.f;
                m_particles.burst(dust, 2, 20.f, 80.f, normal, 1.f);
                audio().playAt(Sfx::Impact, e.pos, 0.35f, 0.15f);
            } else {
                const int ch = e.b < kMaxFighters ? m_roster[e.b].character : 0;
                s.color0 = shield ? sf::Color(140, 200, 255) : D::mix(D::characterColor(ch), sf::Color::White, 0.35f);
                s.color1 = shield ? sf::Color(60, 120, 255, 0) : D::withAlpha(D::characterColor(ch), 0.f);
                const int n = std::clamp(static_cast<int>(e.value / 4.f), 3, 18);
                m_particles.burst(s, n, 100.f, 420.f, -kPi / 2.f, kTau);
                if (e.b < kMaxFighters) m_fx[e.b].hitFlash = 1.f;
                if (e.a == localId && e.b != localId) {
                    addDamageNumber(e.b, e.pos, e.value, shield, (e.c & 2) != 0);
                    audio().play(Sfx::HitMarker, 0.7f, 0.02f);
                } else if (e.b == localId) {
                    m_trauma += std::min(0.45f, e.value / 90.f);
                    audio().play(Sfx::HitFlesh, 0.8f);
                } else {
                    audio().playAt(Sfx::HitFlesh, e.pos, 0.5f);
                }
            }
            break;
        }
        case GameEvent::Type::Kill: {
            if (e.b < kMaxFighters) {
                burstDeath(m_fx[e.b].lastPos, m_roster[e.b].character);
                if (e.b == localId) {
                    audio().play(Sfx::Death, 1.f, 0.f);
                    m_trauma += 0.5f;
                } else {
                    audio().playAt(Sfx::Death, m_fx[e.b].lastPos, 0.8f);
                }
            }
            if (e.a == localId && e.b != localId) audio().play(Sfx::KillConfirm, 0.9f, 0.f);
            break;
        }
        case GameEvent::Type::Explosion: {
            explosionFx(e.pos, e.value, e.c);
            const FighterSnap* me = latest.fighter(localId);
            const float dist = me ? length(me->pos - e.pos) : 600.f;
            m_trauma += std::clamp(1.1f - dist / 650.f, 0.f, 0.8f) * (e.c == 3 ? 0.4f : 1.f);
            audio().playAt(e.c == 3 ? Sfx::GravityWell : Sfx::Explosion, e.pos, 1.f, 0.1f);
            break;
        }
        case GameEvent::Type::Pickup: {
            const auto t = static_cast<PickupType>(std::min<int>(e.c, static_cast<int>(PickupType::Count) - 1));
            ParticleSpec s;
            s.pos = e.pos;
            s.life = 0.5f;
            s.size0 = 5.f;
            s.size1 = 0.f;
            s.color0 = D::mix(D::pickupColor(t), sf::Color::White, 0.3f);
            s.color1 = D::withAlpha(D::pickupColor(t), 0.f);
            s.drag = 3.f;
            m_particles.burst(s, 18, 80.f, 260.f);
            m_rings.push_back({e.pos, 0.f, 0.35f, 10.f, 60.f, 5.f, D::pickupColor(t)});
            Sfx sfx = Sfx::PickupWeapon;
            if (t == PickupType::Health) sfx = Sfx::PickupHealth;
            else if (t == PickupType::Armor) sfx = Sfx::PickupArmor;
            else if (t >= PickupType::Overdrive) sfx = Sfx::PickupPower;
            if (mine) audio().play(sfx, 0.9f, 0.f);
            else audio().playAt(sfx, e.pos, 0.6f, 0.f);
            break;
        }
        case GameEvent::Type::PickupSpawn: {
            const auto t = static_cast<PickupType>(std::min<int>(e.c, static_cast<int>(PickupType::Count) - 1));
            m_rings.push_back({e.pos, 0.f, 0.5f, 50.f, 8.f, 4.f, D::pickupColor(t)});
            audio().playAt(Sfx::PickupSpawn, e.pos, 0.5f, 0.f);
            break;
        }
        case GameEvent::Type::Jump:
        case GameEvent::Type::Land: {
            const bool land = e.type == GameEvent::Type::Land;
            if (land && e.value < 260.f) break;
            ParticleSpec dust;
            dust.pos = e.pos + Vec2{0.f, kFighterHalf.y - 2.f};
            dust.additive = false;
            dust.life = 0.45f;
            dust.size0 = 6.f;
            dust.size1 = 16.f;
            dust.color0 = sf::Color(210, 205, 195, 120);
            dust.color1 = sf::Color(180, 175, 165, 0);
            dust.drag = 5.f;
            const int n = land ? std::clamp(static_cast<int>(e.value / 90.f), 3, 12) : 5;
            m_particles.burst(dust, n / 2 + 1, 60.f, 200.f, 0.f, 0.5f);
            m_particles.burst(dust, n / 2 + 1, 60.f, 200.f, kPi, 0.5f);
            if (e.a < kMaxFighters) m_fx[e.a].squash = land ? std::min(0.35f, e.value / 2600.f) : -0.2f;
            const Sfx sfx = land ? Sfx::Land : Sfx::Jump;
            const float vol = land ? std::clamp(e.value / 900.f, 0.25f, 0.9f) : 0.55f;
            if (mine) audio().play(sfx, vol);
            else audio().playAt(sfx, e.pos, vol * 0.7f);
            if (mine && land && e.value > 700.f) m_trauma += 0.12f;
            break;
        }
        case GameEvent::Type::Reload:
            if (mine) audio().play(Sfx::Reload, 0.8f, 0.f);
            else if (e.a < kMaxFighters) audio().playAt(Sfx::Reload, m_fx[e.a].lastPos, 0.4f, 0.f);
            break;
        case GameEvent::Type::DryFire:
            if (mine) audio().play(Sfx::DryFire, 0.8f, 0.f);
            break;
        case GameEvent::Type::WeaponSwitch:
            if (mine) audio().play(Sfx::Switch, 0.6f, 0.03f);
            break;
        case GameEvent::Type::Dash: {
            ParticleSpec s;
            s.pos = e.pos;
            s.life = 0.3f;
            s.size0 = 4.f;
            s.size1 = 0.f;
            s.stretch = true;
            s.color0 = sf::Color(200, 240, 255, 200);
            s.color1 = sf::Color(80, 180, 255, 0);
            m_particles.burst(s, 14, 200.f, 500.f, e.value > 0.f ? kPi : 0.f, 0.9f);
            if (mine) audio().play(Sfx::Dash, 0.8f);
            else audio().playAt(Sfx::Dash, e.pos, 0.6f);
            break;
        }
        case GameEvent::Type::AbilityStart: {
            const auto sp = static_cast<Special>(std::min<int>(e.c, kSpecialCount - 1));
            static const sf::Color colors[] = {{90, 200, 255}, {180, 180, 220}, {170, 90, 255}, {255, 80, 80}, {255, 160, 40}};
            static const Sfx sfx[] = {Sfx::Aegis, Sfx::Cloak, Sfx::GravityWell, Sfx::Scan, Sfx::Adrenaline};
            const sf::Color c = colors[static_cast<int>(sp)];
            const float radius = sp == Special::Scan ? 900.f : 90.f;
            m_rings.push_back({e.pos, 0.f, sp == Special::Scan ? 0.8f : 0.4f, 20.f, radius, sp == Special::Scan ? 10.f : 6.f, c});
            ParticleSpec s;
            s.pos = e.pos;
            s.life = 0.5f;
            s.size0 = 5.f;
            s.size1 = 0.f;
            s.color0 = D::mix(c, sf::Color::White, 0.4f);
            s.color1 = D::withAlpha(c, 0.f);
            s.drag = 4.f;
            if (sp != Special::Cloak || mine) m_particles.burst(s, 20, 100.f, 320.f);
            if (sp == Special::Cloak && !mine) break;  // cloak is silent for others beyond a soft shimmer
            if (mine) audio().play(sfx[static_cast<int>(sp)], 0.9f, 0.f);
            else audio().playAt(sfx[static_cast<int>(sp)], e.pos, 0.7f, 0.f);
            break;
        }
        case GameEvent::Type::Respawn: {
            m_rings.push_back({e.pos, 0.f, 0.5f, 60.f, 10.f, 5.f, sf::Color(200, 240, 255)});
            m_beams.push_back({e.pos + Vec2{0.f, -420.f}, e.pos + Vec2{0.f, kFighterHalf.y}, 0.f, 0.5f, sf::Color(170, 230, 255), 34.f});
            if (e.a < kMaxFighters) {
                m_fx[e.a].lastPos = e.pos;
                m_fx[e.a].squash = -0.3f;
            }
            if (mine) audio().play(Sfx::Respawn, 0.8f, 0.f);
            else audio().playAt(Sfx::Respawn, e.pos, 0.5f, 0.f);
            break;
        }
        case GameEvent::Type::JumpPad: {
            ParticleSpec s;
            s.pos = e.pos + Vec2{0.f, kFighterHalf.y};
            s.life = 0.45f;
            s.size0 = 5.f;
            s.size1 = 0.f;
            s.stretch = true;
            s.color0 = sf::Color(170, 245, 255);
            s.color1 = sf::Color(60, 200, 255, 0);
            m_particles.burst(s, 18, 200.f, 520.f, -kPi / 2.f, 1.0f);
            if (mine) audio().play(Sfx::JumpPad, 0.9f);
            else audio().playAt(Sfx::JumpPad, e.pos, 0.7f);
            break;
        }
        case GameEvent::Type::SupplyDrop:
            m_markers.push_back({e.pos, 0.f, 5.f, D::pickupColor(static_cast<PickupType>(std::min<int>(e.c, 8)))});
            break;
        case GameEvent::Type::Bounce:
            audio().playAt(Sfx::Bounce, e.pos, 0.5f, 0.12f);
            break;
        case GameEvent::Type::ShieldBreak: {
            ParticleSpec s;
            s.pos = e.pos;
            s.life = 0.6f;
            s.size0 = 6.f;
            s.size1 = 1.f;
            s.gravity = 700.f;
            s.color0 = sf::Color(170, 215, 255, 230);
            s.color1 = sf::Color(60, 120, 255, 0);
            s.collide = true;
            m_particles.burst(s, 16, 120.f, 380.f);
            if (mine) audio().play(Sfx::ShieldBreak, 0.9f, 0.f);
            else audio().playAt(Sfx::ShieldBreak, e.pos, 0.7f, 0.f);
            break;
        }
        case GameEvent::Type::Grenade:
            if (mine) audio().play(Sfx::GrenadeThrow, 0.8f);
            else audio().playAt(Sfx::GrenadeThrow, e.pos, 0.6f);
            break;
        default: break;
    }
}

void WorldRenderer::burstDeath(Vec2 pos, int character) {
    const sf::Color c = D::characterColor(character);
    ParticleSpec s;
    s.pos = pos;
    s.life = 0.9f;
    s.size0 = 7.f;
    s.size1 = 2.f;
    s.gravity = 1100.f;
    s.drag = 1.f;
    s.additive = false;
    s.collide = true;
    s.color0 = c;
    s.color1 = D::withAlpha(c, 0.f);
    m_particles.burst(s, 26, 150.f, 520.f, -kPi / 2.f, kTau, 0.4f, 0.5f);
    ParticleSpec g;
    g.pos = pos;
    g.life = 0.5f;
    g.size0 = 6.f;
    g.size1 = 0.f;
    g.color0 = sf::Color(255, 255, 255, 240);
    g.color1 = D::withAlpha(c, 0.f);
    g.drag = 3.f;
    m_particles.burst(g, 20, 150.f, 400.f);
    m_rings.push_back({pos, 0.f, 0.4f, 10.f, 90.f, 6.f, D::mix(c, sf::Color::White, 0.5f)});
    m_flashes.push_back({pos, 0.f, 0.18f, 110.f, D::mix(c, sf::Color::White, 0.5f)});
}

void WorldRenderer::explosionFx(Vec2 pos, float radius, std::uint8_t kind) {
    if (kind == 3) {  // gravity implosion
        m_rings.push_back({pos, 0.f, 0.45f, radius, 10.f, 14.f, sf::Color(190, 120, 255)});
        m_flashes.push_back({pos, 0.f, 0.25f, radius * 0.8f, sf::Color(170, 90, 255)});
        return;
    }
    const float r = std::max(40.f, radius);
    m_flashes.push_back({pos, 0.f, 0.22f, r * 1.7f, sf::Color(255, 190, 110)});
    m_rings.push_back({pos, 0.f, 0.35f, r * 0.2f, r * 1.15f, 10.f, sf::Color(255, 220, 170, 200)});
    ParticleSpec fire;
    fire.pos = pos;
    fire.life = 0.45f;
    fire.size0 = r * 0.32f;
    fire.size1 = 4.f;
    fire.drag = 5.f;
    fire.color0 = sf::Color(255, 230, 150, 255);
    fire.color1 = sf::Color(255, 70, 20, 0);
    m_particles.burst(fire, 26, r * 0.6f, r * 3.2f, 0.f, kTau, 0.4f, 0.5f);
    ParticleSpec smoke;
    smoke.pos = pos;
    smoke.additive = false;
    smoke.life = 1.4f;
    smoke.size0 = r * 0.25f;
    smoke.size1 = r * 0.6f;
    smoke.drag = 3.f;
    smoke.gravity = -60.f;
    smoke.color0 = sf::Color(70, 64, 60, 170);
    smoke.color1 = sf::Color(40, 40, 40, 0);
    m_particles.burst(smoke, 14, r * 0.3f, r * 1.6f, 0.f, kTau, 0.4f, 0.4f);
    ParticleSpec debris;
    debris.pos = pos;
    debris.life = 1.1f;
    debris.size0 = 4.f;
    debris.size1 = 2.f;
    debris.gravity = 1300.f;
    debris.collide = true;
    debris.stretch = true;
    debris.color0 = sf::Color(255, 200, 120);
    debris.color1 = sf::Color(120, 40, 10, 0);
    m_particles.burst(debris, 18, 250.f, 750.f, -kPi / 2.f, kPi * 1.6f);
    if (kind == 2) {  // barrel: extra burning chunks
        debris.size0 = 7.f;
        debris.additive = false;
        debris.stretch = false;
        debris.color0 = sf::Color(170, 40, 30);
        debris.color1 = sf::Color(60, 20, 20, 0);
        m_particles.burst(debris, 10, 300.f, 700.f, -kPi / 2.f, kPi);
    }
}

void WorldRenderer::addDamageNumber(std::uint8_t victim, Vec2 pos, float amount, bool shield, bool lethal) {
    if (!m_damageNumbers) return;
    // Merge rapid hits on the same victim (shotgun pellets, rifle streams) into one number.
    for (auto& n : m_numbers)
        if (n.victim == victim && n.age < 0.3f) {
            n.amount += amount;
            n.age = 0.f;
            n.lethal = n.lethal || lethal;
            n.shield = shield;
            n.text->setString(std::to_string(static_cast<int>(std::lround(n.amount))));
            return;
        }
    if (m_numbers.size() >= 24) m_numbers.erase(m_numbers.begin());
    DamageNumber n;
    n.victim = victim;
    n.pos = pos + Vec2{m_particles.rng().range(-10.f, 10.f), -18.f};
    n.amount = amount;
    n.shield = shield;
    n.lethal = lethal;
    n.text.emplace(assets().font(), std::to_string(static_cast<int>(std::lround(amount))), 18);
    n.text->setOutlineThickness(2.5f);
    n.text->setOutlineColor(sf::Color(0, 0, 0, 200));
    n.text->setStyle(sf::Text::Bold);
    m_numbers.push_back(std::move(n));
}

// ---------------------------------------------------------------- continuous effects

void WorldRenderer::update(float dt, const Snapshot& view, std::uint8_t localId, float simTime) {
    m_time += dt;
    m_particles.update(dt);
    age(m_beams, dt);
    age(m_rings, dt);
    age(m_flashes, dt);
    age(m_ghosts, dt);
    age(m_markers, dt);
    for (std::size_t i = 0; i < m_numbers.size();) {
        m_numbers[i].age += dt;
        m_numbers[i].pos.y -= 40.f * dt;
        if (m_numbers[i].age > 0.9f) m_numbers.erase(m_numbers.begin() + static_cast<long>(i));
        else ++i;
    }
    (void)simTime;

    auto& rng = m_particles.rng();
    for (const auto& f : view.fighters) {
        if (f.id >= kMaxFighters) continue;
        FighterFx& fx = m_fx[f.id];
        fx.recoil = std::max(0.f, fx.recoil - dt * 9.f);
        fx.hitFlash = std::max(0.f, fx.hitFlash - dt * 7.f);
        fx.squash = approach(fx.squash, 0.f, dt * 2.2f);
        const bool alive = f.has(FighterFlag::Alive);
        fx.wasAlive = alive;
        if (!alive) continue;
        fx.lastPos = f.pos;
        const bool cloakedEnemy = f.has(FighterFlag::Cloaked) && f.id != localId;

        // Jetpack flame from the hover disc.
        if (f.has(FighterFlag::Thrusting) && !cloakedEnemy) {
            fx.jetAcc += dt * 70.f * m_particles.density();
            while (fx.jetAcc >= 1.f) {
                fx.jetAcc -= 1.f;
                ParticleSpec s;
                s.pos = f.pos + Vec2{rng.range(-9.f, 9.f), kFighterHalf.y - 2.f};
                s.vel = Vec2{rng.range(-40.f, 40.f), rng.range(260.f, 420.f)} + f.vel * 0.3f;
                s.life = rng.range(0.12f, 0.24f);
                s.size0 = rng.range(7.f, 11.f);
                s.size1 = 1.f;
                s.color0 = sf::Color(180, 230, 255, 230);
                s.color1 = sf::Color(255, 120, 40, 0);
                m_particles.emit(s);
                if (rng.chance(0.25f)) {
                    ParticleSpec sm = s;
                    sm.additive = false;
                    sm.life = 0.6f;
                    sm.size0 = 6.f;
                    sm.size1 = 18.f;
                    sm.vel *= 0.4f;
                    sm.drag = 2.f;
                    sm.color0 = sf::Color(190, 190, 200, 60);
                    sm.color1 = sf::Color(150, 150, 160, 0);
                    m_particles.emit(sm);
                }
            }
        } else {
            fx.jetAcc = 0.f;
        }

        // Status auras.
        fx.auraAcc += dt * 18.f * m_particles.density();
        while (fx.auraAcc >= 1.f && !cloakedEnemy) {
            fx.auraAcc -= 1.f;
            ParticleSpec s;
            s.pos = f.pos + Vec2{rng.range(-14.f, 14.f), rng.range(-20.f, 20.f)};
            s.life = 0.5f;
            s.size0 = 4.f;
            s.size1 = 0.f;
            bool any = false;
            if (f.has(FighterFlag::Overdrive)) {
                s.vel = {0.f, -60.f};
                s.color0 = sf::Color(255, 90, 90, 220);
                s.color1 = sf::Color(255, 0, 40, 0);
                m_particles.emit(s);
                any = true;
            }
            if (f.has(FighterFlag::RegenPower)) {
                s.vel = {0.f, -90.f};
                s.color0 = sf::Color(120, 255, 170, 220);
                s.color1 = sf::Color(40, 255, 120, 0);
                m_particles.emit(s);
                any = true;
            }
            if (f.has(FighterFlag::Adrenaline)) {
                s.vel = {rng.range(-30.f, 30.f), -50.f};
                s.color0 = sf::Color(255, 180, 60, 220);
                s.color1 = sf::Color(255, 90, 0, 0);
                m_particles.emit(s);
                any = true;
            }
            if (!any) fx.auraAcc = 0.f;
        }

        // Speed ghosts (dash / haste).
        const bool fast = f.has(FighterFlag::Dashing) || (f.has(FighterFlag::Haste) && std::fabs(f.vel.x) > 150.f);
        if (fast && !cloakedEnemy) {
            fx.ghostAcc += dt * (f.has(FighterFlag::Dashing) ? 45.f : 14.f);
            while (fx.ghostAcc >= 1.f) {
                fx.ghostAcc -= 1.f;
                if (m_ghosts.size() < 60)
                    m_ghosts.push_back({f.pos, m_roster[f.id].character, f.has(FighterFlag::FacingLeft), 0.f, 0.22f,
                                        f.has(FighterFlag::Haste) ? sf::Color(255, 230, 90) : sf::Color(120, 200, 255)});
            }
        } else {
            fx.ghostAcc = 0.f;
        }
        fx.bob += dt * (f.has(FighterFlag::OnGround) ? 5.f + std::fabs(f.vel.x) * 0.03f : 3.f);
    }

    // Projectile trails.
    for (const auto& p : view.projectiles) {
        if (p.type == ProjectileType::Rocket) {
            ParticleSpec s;
            s.pos = p.pos - normalizeOr(p.vel) * 10.f;
            s.additive = false;
            s.life = 0.7f;
            s.size0 = 6.f;
            s.size1 = 20.f;
            s.drag = 2.f;
            s.vel = {rng.range(-20.f, 20.f), rng.range(-20.f, 20.f)};
            s.color0 = sf::Color(200, 200, 200, 110);
            s.color1 = sf::Color(110, 110, 110, 0);
            if (rng.chance(std::min(1.f, dt * 90.f * m_particles.density()))) m_particles.emit(s);
            s.additive = true;
            s.life = 0.12f;
            s.size0 = 9.f;
            s.size1 = 2.f;
            s.color0 = sf::Color(255, 220, 120);
            s.color1 = sf::Color(255, 80, 20, 0);
            m_particles.emit(s);
        } else if (p.type == ProjectileType::Grenade || p.type == ProjectileType::HandGrenade) {
            if (rng.chance(std::min(1.f, dt * 40.f * m_particles.density()))) {
                ParticleSpec s;
                s.pos = p.pos;
                s.life = 0.3f;
                s.size0 = 5.f;
                s.size1 = 0.f;
                const bool hand = p.type == ProjectileType::HandGrenade;
                s.color0 = hand ? sf::Color(255, 120, 80, 160) : sf::Color(160, 255, 120, 180);
                s.color1 = hand ? sf::Color(255, 60, 40, 0) : sf::Color(60, 255, 60, 0);
                m_particles.emit(s);
            }
        } else if (p.type == ProjectileType::GravityOrb && p.state == 1) {
            const float radius = abilityDef(Special::GravityWell).radius;
            if (rng.chance(std::min(1.f, dt * 60.f * m_particles.density()))) {
                const float a = rng.uniform() * kTau;
                ParticleSpec s;
                s.pos = p.pos + fromAngle(a) * radius * rng.range(0.6f, 1.f);
                s.vel = (p.pos - s.pos) * 2.2f + Vec2{-std::sin(a), std::cos(a)} * 120.f;
                s.life = 0.45f;
                s.size0 = 3.f;
                s.size1 = 6.f;
                s.stretch = true;
                s.color0 = sf::Color(200, 150, 255, 0);
                s.color1 = sf::Color(170, 90, 255, 220);
                m_particles.emit(s);
            }
        }
    }
}

// ---------------------------------------------------------------- drawing

void WorldRenderer::draw(sf::RenderTarget& target, const sf::View& view, const Snapshot& snap, float simTime,
                         std::uint8_t localId) {
    target.setView(view);
    m_map.drawTiles(target, view);
    m_map.drawFeatures(target, view, m_time);

    const sf::FloatRect vr({view.getCenter() - view.getSize() * 0.6f}, view.getSize() * 1.2f);
    auto visible = [&](Vec2 p, float pad = 60.f) {
        return p.x > vr.position.x - pad && p.x < vr.position.x + vr.size.x + pad && p.y > vr.position.y - pad &&
               p.y < vr.position.y + vr.size.y + pad;
    };
    sf::RenderStates add;
    add.blendMode = sf::BlendAdd;

    m_shapes.clear();
    m_glow.clear();

    // Moving platforms (deterministic from simulation time).
    if (m_tiles) {
        for (const auto& def : m_tiles->platforms()) {
            const Vec2 p = platformPosition(def, simTime);
            const Vec2 s = def.size;
            if (!visible(p + s * 0.5f, s.x)) continue;
            D::rect(m_shapes, p + Vec2{0.f, 3.f}, {s.x, s.y - 3.f}, sf::Color(52, 60, 74));
            D::rect(m_shapes, p, {s.x, 4.f}, sf::Color(150, 165, 185));
            D::rect(m_shapes, p + Vec2{0.f, s.y - 3.f}, {s.x, 3.f}, sf::Color(30, 34, 44));
            for (float x = 10.f; x < s.x - 6.f; x += 24.f) D::rect(m_shapes, p + Vec2{x, 7.f}, {3.f, 3.f}, sf::Color(110, 120, 135));
            // Thrusters
            const float flick = 0.7f + 0.3f * std::sin(m_time * 30.f + p.x);
            for (float x : {14.f, s.x - 14.f}) {
                const Vec2 c = p + Vec2{x, s.y + 2.f};
                D::disc(m_glow, c + Vec2{0.f, 6.f}, 9.f * flick, sf::Color(120, 210, 255, 180), sf::Color(40, 120, 255, 0), 10);
            }
        }
    }

    // Pickups
    for (const auto& pk : snap.pickups) {
        if (!visible(pk.pos)) continue;
        const sf::Color col = D::pickupColor(pk.type);
        const float bob = std::sin(m_time * 3.f + pk.pos.x * 0.01f) * 4.f;
        const Vec2 c = pk.pos + Vec2{0.f, bob};
        // Base pad
        D::rect(m_shapes, pk.pos + Vec2{-16.f, 14.f}, {32.f, 4.f}, D::withAlpha(sf::Color(40, 48, 60), pk.active ? 1.f : 0.6f));
        D::rect(m_shapes, pk.pos + Vec2{-14.f, 13.f}, {28.f, 2.f}, D::withAlpha(col, pk.active ? 0.9f : 0.3f));
        if (!pk.active) continue;
        D::disc(m_glow, c, 34.f, D::withAlpha(col, 0.35f), D::withAlpha(col, 0.f), 18);
        switch (pk.type) {
            case PickupType::Health: break;  // sprite below
            case PickupType::Armor: {
                const sf::Color dark(40, 80, 160);
                D::quad(m_shapes, c + Vec2{-12.f, -12.f}, c + Vec2{12.f, -12.f}, c + Vec2{10.f, 4.f}, c + Vec2{0.f, 14.f}, col);
                D::quad(m_shapes, c + Vec2{-12.f, -12.f}, c + Vec2{0.f, 14.f}, c + Vec2{-10.f, 4.f}, c + Vec2{-12.f, -12.f}, col);
                D::quad(m_shapes, c + Vec2{-6.f, -7.f}, c + Vec2{6.f, -7.f}, c + Vec2{5.f, 2.f}, c + Vec2{0.f, 8.f}, dark);
                D::quad(m_shapes, c + Vec2{-6.f, -7.f}, c + Vec2{0.f, 8.f}, c + Vec2{-5.f, 2.f}, c + Vec2{-6.f, -7.f}, dark);
                break;
            }
            case PickupType::WeaponScatter:
            case PickupType::WeaponRail:
            case PickupType::WeaponRocket:
            case PickupType::WeaponBouncer: {
                const auto w = static_cast<WeaponId>(static_cast<int>(pk.type) - static_cast<int>(PickupType::WeaponScatter) + 1);
                const float ang = std::sin(m_time * 1.5f + pk.pos.x) * 0.25f - 0.2f;
                D::weapon(m_shapes, w, c + Vec2{-12.f, 2.f}, ang, false, 1.1f);
                break;
            }
            default: {
                const float pulse = 1.f + 0.08f * std::sin(m_time * 6.f);
                D::disc(m_shapes, c, 13.f * pulse, D::mix(col, sf::Color::White, 0.5f), col, 18);
                D::ring(m_glow, c, 18.f * pulse, 2.5f, D::withAlpha(col, 0.8f), 24);
                break;
            }
        }
        if (pk.temporary) D::ring(m_glow, c, 24.f + std::sin(m_time * 8.f) * 2.f, 2.f, sf::Color(255, 255, 255, 120), 20);
    }

    // Barrels
    for (const auto& b : snap.barrels) {
        if (!b.alive || !visible(b.pos)) continue;
        const Vec2 p = b.pos - Vec2{13.f, 16.f};
        D::rect(m_shapes, p, {26.f, 32.f}, sf::Color(170, 40, 34));
        D::rect(m_shapes, p, {5.f, 32.f}, sf::Color(205, 70, 60));
        D::rect(m_shapes, p + Vec2{0.f, 6.f}, {26.f, 3.f}, sf::Color(90, 20, 20));
        D::rect(m_shapes, p + Vec2{0.f, 23.f}, {26.f, 3.f}, sf::Color(90, 20, 20));
        D::rect(m_shapes, p + Vec2{4.f, 12.f}, {18.f, 8.f}, sf::Color(250, 200, 50));
        D::quad(m_shapes, p + Vec2{11.f, 13.f}, p + Vec2{15.f, 13.f}, p + Vec2{13.f, 19.f}, p + Vec2{13.f, 19.f}, sf::Color(40, 30, 20));
        D::rect(m_shapes, p - Vec2{1.f, 1.f}, {28.f, 3.f}, sf::Color(110, 30, 30));
    }
    target.draw(m_glow, add);
    target.draw(m_shapes);
    for (const auto& pk : snap.pickups) {
        if (!pk.active || pk.type != PickupType::Health || !visible(pk.pos)) continue;
        sf::Sprite s(*m_medkit);
        s.setOrigin({16.f, 12.f});
        s.setPosition(pk.pos + Vec2{0.f, std::sin(m_time * 3.f + pk.pos.x * 0.01f) * 4.f});
        target.draw(s);
    }
    for (const auto& pk : snap.pickups) {
        const char* g = pickupGlyph(pk.type);
        if (!pk.active || !*g || !visible(pk.pos)) continue;
        m_glyph->setString(g);
        m_glyph->setCharacterSize(14);
        m_glyph->setStyle(sf::Text::Bold);
        m_glyph->setFillColor(sf::Color(30, 20, 30));
        const auto bounds = m_glyph->getLocalBounds();
        m_glyph->setOrigin(bounds.position + bounds.size * 0.5f);
        m_glyph->setPosition(pk.pos + Vec2{0.f, std::sin(m_time * 3.f + pk.pos.x * 0.01f) * 4.f});
        target.draw(*m_glyph);
    }

    // Supply-drop beacons
    m_glow.clear();
    for (const auto& m : m_markers) {
        const float a = std::min(1.f, (m.life - m.age) * 2.f) * (0.6f + 0.4f * std::sin(m.age * 10.f));
        D::line(m_glow, m.pos + Vec2{0.f, -700.f}, m.pos, 20.f, D::withAlpha(m.color, 0.f), D::withAlpha(m.color, a * 0.6f));
        D::ring(m_glow, m.pos, 26.f + std::fmod(m.age, 0.8f) * 40.f, 3.f, D::withAlpha(m.color, a * 0.7f), 24);
    }
    target.draw(m_glow, add);

    // Speed ghosts
    for (const auto& g : m_ghosts) {
        sf::Sprite s(characterTexture(g.character));
        const Vec2 ts(s.getTexture().getSize());
        const float scale = g.character >= 4 ? 1.5f : 1.f;
        s.setOrigin({ts.x * 0.5f, ts.y});
        s.setScale({g.facingLeft ? -scale : scale, scale});
        s.setPosition(g.pos + Vec2{0.f, kFighterHalf.y + 2.f});
        s.setColor(D::withAlpha(g.tint, (1.f - g.age / g.life) * 0.45f));
        target.draw(s, add);
    }

    // Fighters
    for (const auto& f : snap.fighters) {
        if (!f.has(FighterFlag::Alive) || !visible(f.pos)) continue;
        drawFighter(m_shapes, m_glow, target, f, f.id == localId, simTime, localId, snap);
    }

    // Projectiles
    m_shapes.clear();
    m_glow.clear();
    for (const auto& p : snap.projectiles) {
        if (!visible(p.pos)) continue;
        const Vec2 dir = normalizeOr(p.vel);
        const sf::Color oc = p.owner < kMaxFighters && m_roster[p.owner].team != Team::None ? D::teamColor(m_roster[p.owner].team)
                                                                                          : sf::Color(255, 255, 255);
        switch (p.type) {
            case ProjectileType::Bullet: {
                const sf::Color c = D::mix(sf::Color(140, 230, 255), oc, 0.25f);
                D::line(m_glow, p.pos - dir * 26.f, p.pos, 3.f, D::withAlpha(c, 0.f), c);
                D::disc(m_glow, p.pos, 7.f, D::withAlpha(c, 0.6f), D::withAlpha(c, 0.f), 8);
                break;
            }
            case ProjectileType::Pellet:
                D::line(m_glow, p.pos - dir * 16.f, p.pos, 2.5f, sf::Color(255, 180, 80, 0), sf::Color(255, 220, 140));
                break;
            case ProjectileType::Rocket: {
                D::obox(m_shapes, p.pos, dir, 18.f, 7.f, sf::Color(90, 96, 80));
                D::obox(m_shapes, p.pos + dir * 8.f, dir, 4.f, 6.f, sf::Color(230, 70, 50));
                D::obox(m_shapes, p.pos - dir * 8.f, dir, 4.f, 11.f, sf::Color(60, 64, 54));
                D::disc(m_glow, p.pos - dir * 12.f, 14.f, sf::Color(255, 210, 120, 220), sf::Color(255, 80, 20, 0), 10);
                break;
            }
            case ProjectileType::Grenade:
                D::disc(m_shapes, p.pos, 6.f, sf::Color(170, 255, 140), sf::Color(60, 160, 50), 12);
                D::disc(m_glow, p.pos, 18.f, sf::Color(120, 255, 90, 120), sf::Color(60, 255, 60, 0), 12);
                break;
            case ProjectileType::HandGrenade: {
                D::disc(m_shapes, p.pos, 6.5f, sf::Color(90, 96, 86), sf::Color(50, 54, 48), 12);
                const bool blink = std::fmod(m_time * 8.f, 1.f) < 0.5f;
                if (blink) D::disc(m_glow, p.pos + Vec2{0.f, -3.f}, 8.f, sf::Color(255, 80, 60, 230), sf::Color(255, 0, 0, 0), 10);
                break;
            }
            case ProjectileType::GravityOrb: {
                if (p.state == 1) {
                    const float radius = abilityDef(Special::GravityWell).radius;
                    D::disc(m_glow, p.pos, radius, sf::Color(120, 60, 220, 70), sf::Color(80, 40, 200, 0), 32);
                    for (int i = 0; i < 3; ++i)
                        D::arc(m_glow, p.pos, radius * (0.35f + 0.2f * static_cast<float>(i)), 3.f, m_time * (3.f + static_cast<float>(i)),
                               kPi * 0.9f, sf::Color(200, 150, 255, 150), 16);
                    D::disc(m_shapes, p.pos, 10.f, sf::Color(20, 0, 40), sf::Color(90, 40, 170), 14);
                } else {
                    D::disc(m_shapes, p.pos, 8.f, sf::Color(240, 220, 255), sf::Color(150, 90, 255), 12);
                    D::disc(m_glow, p.pos, 22.f, sf::Color(170, 90, 255, 150), sf::Color(120, 40, 255, 0), 12);
                }
                break;
            }
            default: break;
        }
    }
    target.draw(m_shapes);
    target.draw(m_glow, add);

    // Particles and transient light
    m_particles.draw(target, view, false);
    m_particles.draw(target, view, true);
    m_glow.clear();
    for (const auto& b : m_beams) {
        const float t = b.age / b.life;
        const float w = b.width * (1.f - ease(t));
        D::line(m_glow, b.a, b.b, w * 2.6f, D::withAlpha(b.color, 0.35f * (1.f - t)), D::withAlpha(b.color, 0.35f * (1.f - t)));
        D::line(m_glow, b.a, b.b, w, D::withAlpha(sf::Color::White, 1.f - t), D::withAlpha(sf::Color::White, 1.f - t));
    }
    for (const auto& r : m_rings) {
        const float t = r.age / r.life;
        D::ring(m_glow, r.pos, lerp(r.r0, r.r1, ease(t)), r.thickness * (1.f - t) + 1.f, D::withAlpha(r.color, 1.f - t), 40);
    }
    for (const auto& fl : m_flashes) {
        const float t = fl.age / fl.life;
        D::disc(m_glow, fl.pos, fl.radius * (0.6f + 0.4f * t), D::withAlpha(fl.color, 0.85f * (1.f - t)), D::withAlpha(fl.color, 0.f), 24);
    }
    target.draw(m_glow, add);

    // Name tags and health bars (others); spawn-protection and reveal markers.
    m_shapes.clear();
    for (const auto& f : snap.fighters) {
        if (!f.has(FighterFlag::Alive) || f.id >= kMaxFighters || f.id == localId || !visible(f.pos)) continue;
        if (f.has(FighterFlag::Cloaked) && !f.has(FighterFlag::Revealed)) continue;
        const bool enemy = m_roster[f.id].team == Team::None || localId >= kMaxFighters ||
                           m_roster[f.id].team != m_roster[localId].team;
        const Vec2 top = f.pos + Vec2{0.f, -kFighterHalf.y - 16.f};
        const float hp = static_cast<float>(f.health) / tuning().combat.maxHealth;
        const float sh = static_cast<float>(f.shield) / tuning().combat.maxShield;
        D::rect(m_shapes, top + Vec2{-21.f, -1.f}, {42.f, 7.f}, sf::Color(0, 0, 0, 160));
        D::rect(m_shapes, top + Vec2{-20.f, 0.f}, {40.f * std::clamp(hp, 0.f, 1.f), 5.f},
                enemy ? D::mix(sf::Color(255, 70, 70), sf::Color(255, 200, 70), hp) : sf::Color(110, 230, 120));
        if (sh > 0.f) D::rect(m_shapes, top + Vec2{-20.f, -3.f}, {40.f * std::clamp(sh, 0.f, 1.f), 2.f}, sf::Color(100, 180, 255));
        if (f.has(FighterFlag::Revealed)) {
            const Vec2 m = top + Vec2{0.f, -34.f};
            D::quad(m_shapes, m + Vec2{0.f, -7.f}, m + Vec2{7.f, 0.f}, m + Vec2{0.f, 7.f}, m + Vec2{-7.f, 0.f}, sf::Color(255, 70, 70));
        }
    }
    target.draw(m_shapes);
    for (const auto& f : snap.fighters) {
        if (!f.has(FighterFlag::Alive) || f.id >= kMaxFighters || f.id == localId || !m_names[f.id] || !visible(f.pos)) continue;
        if (f.has(FighterFlag::Cloaked) && !f.has(FighterFlag::Revealed)) continue;
        sf::Text& t = *m_names[f.id];
        const Team team = m_roster[f.id].team;
        t.setFillColor(team == Team::None ? sf::Color(235, 235, 240) : D::mix(D::teamColor(team), sf::Color::White, 0.35f));
        const auto lb = t.getLocalBounds();
        t.setOrigin({lb.position.x + lb.size.x * 0.5f, lb.position.y + lb.size.y});
        t.setPosition(f.pos + Vec2{0.f, -kFighterHalf.y - 20.f});
        target.draw(t);
    }

    // Damage numbers
    for (auto& n : m_numbers) {
        const float t = n.age / 0.9f;
        const float pop = n.age < 0.08f ? 1.f + (0.08f - n.age) * 6.f : 1.f;
        sf::Color c = n.lethal ? sf::Color(255, 70, 60) : n.shield ? sf::Color(120, 190, 255) : D::mix(sf::Color::White, sf::Color(255, 220, 60), n.amount / 60.f);
        c.a = static_cast<std::uint8_t>(255.f * std::min(1.f, (1.f - t) * 2.5f));
        n.text->setFillColor(c);
        n.text->setOutlineColor(sf::Color(0, 0, 0, c.a));
        const auto lb = n.text->getLocalBounds();
        n.text->setOrigin(lb.position + lb.size * 0.5f);
        n.text->setScale({pop, pop});
        n.text->setPosition(n.pos);
        target.draw(*n.text);
    }
}

void WorldRenderer::drawFighter(sf::VertexArray& shapes, sf::VertexArray& glow, sf::RenderTarget& target, const FighterSnap& f,
                                bool isLocal, float simTime, std::uint8_t localId, const Snapshot& snap) {
    (void)simTime;
    (void)snap;
    const FighterFx& fx = m_fx[f.id];
    const RosterEntry& r = m_roster[f.id];
    const bool ally = localId < kMaxFighters && r.team != Team::None && r.team == m_roster[localId].team;

    // Visibility: cloaked enemies are nearly invisible (a faint shimmer when moving).
    float alpha = 1.f;
    if (f.has(FighterFlag::Cloaked)) {
        if (isLocal || ally) alpha = 0.35f;
        else if (f.has(FighterFlag::Revealed)) alpha = 0.5f;
        else alpha = std::min(0.12f, std::fabs(f.vel.x) / 2500.f + 0.03f);
    }
    if (f.has(FighterFlag::SpawnProtected)) alpha *= 0.55f + 0.45f * std::sin(m_time * 30.f);

    sf::RenderStates add;
    add.blendMode = sf::BlendAdd;
    shapes.clear();
    glow.clear();

    const Vec2 feet = f.pos + Vec2{0.f, kFighterHalf.y};
    // Team ring / local marker on the ground
    if (alpha > 0.2f) {
        const sf::Color tc = isLocal ? sf::Color(255, 230, 120) : (r.team == Team::None ? sf::Color(255, 255, 255, 90) : D::teamColor(r.team));
        D::disc(glow, feet + Vec2{0.f, 1.f}, 26.f, D::withAlpha(tc, 0.35f * alpha), D::withAlpha(tc, 0.f), 18);
    }
    // Status bubbles
    if (f.has(FighterFlag::Aegis)) {
        const float pulse = 1.f + 0.04f * std::sin(m_time * 9.f);
        D::disc(glow, f.pos, 40.f * pulse, sf::Color(60, 160, 255, 25), sf::Color(90, 200, 255, 90), 28);
        D::ring(glow, f.pos, 40.f * pulse, 2.5f, sf::Color(150, 220, 255, 200), 28);
    }
    if (f.has(FighterFlag::Overdrive) && alpha > 0.2f)
        D::disc(glow, f.pos, 46.f, sf::Color(255, 40, 60, static_cast<std::uint8_t>(70 * alpha)), sf::Color(255, 0, 40, 0), 18);
    target.draw(glow, add);

    // Body sprite with procedural animation
    const sf::Texture& tex = characterTexture(r.character);
    sf::Sprite body(tex);
    const Vec2 ts(tex.getSize());
    const float base = r.character >= 4 ? 1.5f : 1.f;
    const float hover = f.has(FighterFlag::OnGround) ? std::sin(fx.bob) * 1.2f : 0.f;
    float sy = 1.f - fx.squash * 0.6f;
    float sx = 1.f + fx.squash * 0.45f;
    if (!f.has(FighterFlag::OnGround)) {
        const float stretch = std::clamp(-f.vel.y / 3000.f, -0.08f, 0.1f);
        sy += stretch;
        sx -= stretch * 0.5f;
    }
    const bool facingLeft = f.has(FighterFlag::FacingLeft);
    body.setOrigin({ts.x * 0.5f, ts.y});
    body.setScale({(facingLeft ? -1.f : 1.f) * base * sx, base * sy});
    body.setRotation(sf::degrees(std::clamp(f.vel.x * 0.012f, -9.f, 9.f)));
    body.setPosition(feet + Vec2{0.f, 2.f + hover});
    sf::Color tint = sf::Color::White;
    if (f.has(FighterFlag::Adrenaline)) tint = sf::Color(255, 210, 160);
    if (f.has(FighterFlag::Overdrive)) tint = D::mix(tint, sf::Color(255, 150, 150), 0.5f);
    tint = D::withAlpha(tint, alpha);
    body.setColor(tint);
    target.draw(body);
    if (fx.hitFlash > 0.01f && alpha > 0.1f) {
        body.setColor(sf::Color(255, 255, 255, static_cast<std::uint8_t>(fx.hitFlash * 200.f * alpha)));
        target.draw(body, add);
    }

    // Weapon
    if (alpha > 0.05f) {
        const bool flip = std::cos(f.aim) < 0.f;
        const Vec2 grip = f.pos + Vec2{flip ? -4.f : 4.f, -2.f + hover};
        D::weapon(shapes, f.weapon, grip, f.aim, flip, 1.f, fx.recoil, alpha);
        if (f.has(FighterFlag::Reloading)) {
            const float a = static_cast<float>(f.actionProgress) / 255.f;
            D::arc(shapes, f.pos + Vec2{0.f, -kFighterHalf.y - 30.f}, 7.f, 3.f, -kPi / 2.f, kTau * a, sf::Color(255, 220, 120, 220), 16);
        }
        target.draw(shapes);
    }
}

}  // namespace bzr::client

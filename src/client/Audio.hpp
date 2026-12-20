#pragma once
// Audio: fixed voice pool (no allocation while playing), three volume buses
// (music / effects / interface), distance attenuation + stereo pan for world
// sounds, per-sound rate limiting, and crossfading music.

#include "core/MathUtil.hpp"

#include <SFML/Audio/Music.hpp>
#include <SFML/Audio/Sound.hpp>
#include <SFML/System/Clock.hpp>

#include <array>
#include <memory>
#include <optional>
#include <string>

namespace bzr::client {

enum class Sfx : std::uint8_t {
    UiHover, UiClick, UiBack, UiError,
    ShotRifle, ShotScatter, ShotRail, ShotRocket, ShotBouncer,
    Explosion, Impact, HitFlesh, HitMarker, KillConfirm, Death,
    Jump, Land, Jetpack, Dash, Reload, DryFire, Switch,
    PickupHealth, PickupArmor, PickupWeapon, PickupPower, PickupSpawn,
    Aegis, Cloak, GravityWell, Scan, Adrenaline, ShieldBreak,
    GrenadeThrow, Bounce, JumpPad, Countdown, Fight, Announce, Victory, Defeat, Respawn, LowHealth,
    Count
};

class Audio {
public:
    Audio();
    ~Audio();

    void loadAll();
    void setVolumes(int master, int music, int sfx, int ui);

    void setListener(Vec2 pos) { m_listener = pos; }
    // Non-positional (interface or the local player's own sounds).
    void play(Sfx id, float volume = 1.f, float pitchVariance = 0.04f);
    // World sound: attenuated and panned relative to the listener.
    void playAt(Sfx id, Vec2 pos, float volume = 1.f, float pitchVariance = 0.06f);
    // Looping sound for the local jetpack; volume 0 stops it.
    void setJetpack(float volume);

    void playMusic(const std::string& file, float fadeSeconds = 1.5f);
    void stopMusic(float fadeSeconds = 1.f);
    void update(float dt);
    void stopAllEffects();
    // Releases every sound and music stream; call before the asset cache goes away.
    void shutdown();

private:
    struct Voice {
        std::optional<sf::Sound> sound;
        float started = 0.f;
        float priority = 0.f;
    };
    void start(Sfx id, float volume, float pitch, float pan, float priority);
    [[nodiscard]] bool isUi(Sfx id) const { return id <= Sfx::UiError || id == Sfx::Countdown; }

    std::array<const sf::SoundBuffer*, static_cast<int>(Sfx::Count)> m_buffers{};
    std::array<float, static_cast<int>(Sfx::Count)> m_lastPlay{};
    std::array<Voice, 40> m_voices;
    std::optional<sf::Sound> m_jet;
    float m_jetVolume = 0.f;
    std::unique_ptr<sf::Music> m_music, m_fading;
    float m_musicFade = 1.f, m_musicFadeSpeed = 1.f, m_oldFade = 0.f, m_oldFadeSpeed = 1.f;
    std::string m_musicFile;
    float m_master = 0.8f, m_musicVol = 0.55f, m_sfx = 0.85f, m_ui = 0.7f;
    Vec2 m_listener;
    sf::Clock m_clock;
    std::uint32_t m_rng = 0x1234567u;
};

Audio& audio();

}  // namespace bzr::client

#include "client/Audio.hpp"

#include "client/Assets.hpp"
#include "core/Log.hpp"

#include <algorithm>
#include <cmath>

namespace bzr::client {

namespace {
constexpr const char* kFiles[] = {
    "ui_hover", "ui_click", "ui_back", "ui_error",
    "shot_rifle", "shot_scatter", "shot_rail", "shot_rocket", "shot_bouncer",
    "explosion", "impact", "hit_flesh", "hitmarker", "kill_confirm", "death",
    "jump", "land", "jetpack", "dash", "reload", "dryfire", "switch",
    "pickup_health", "pickup_armor", "pickup_weapon", "pickup_power", "pickup_spawn",
    "aegis", "cloak", "gravity_well", "scan", "adrenaline", "shield_break",
    "grenade_throw", "bounce", "jumppad", "countdown", "fight", "announce", "victory", "defeat", "respawn",
    "low_health",
};
static_assert(std::size(kFiles) == static_cast<std::size_t>(Sfx::Count));

// Minimum seconds between two plays of the same sound (prevents phasing walls of noise).
float minInterval(Sfx id) {
    switch (id) {
        case Sfx::Impact: return 0.03f;
        case Sfx::HitFlesh: return 0.025f;
        case Sfx::HitMarker: return 0.035f;
        case Sfx::Bounce: return 0.05f;
        case Sfx::UiHover: return 0.04f;
        case Sfx::ShotScatter: return 0.05f;
        default: return 0.012f;
    }
}

float priorityOf(Sfx id) {
    switch (id) {
        case Sfx::Explosion: case Sfx::KillConfirm: case Sfx::Fight: case Sfx::Announce: case Sfx::Victory:
        case Sfx::Defeat: case Sfx::Death: return 3.f;
        case Sfx::ShotRail: case Sfx::ShotRocket: case Sfx::HitMarker: return 2.f;
        default: return 1.f;
    }
}
}  // namespace

Audio& audio() {
    static Audio instance;
    return instance;
}

Audio::Audio() { m_lastPlay.fill(-10.f); }

Audio::~Audio() {
    for (auto& v : m_voices) v.sound.reset();
    m_jet.reset();
}

void Audio::loadAll() {
    int loaded = 0;
    for (int i = 0; i < static_cast<int>(Sfx::Count); ++i) {
        m_buffers[i] = assets().sound(std::string("assets/audio/sfx/") + kFiles[i] + ".wav");
        loaded += m_buffers[i] ? 1 : 0;
    }
    log::info("Audio: ", loaded, "/", static_cast<int>(Sfx::Count), " effects loaded");
}

void Audio::setVolumes(int master, int music, int sfx, int ui) {
    m_master = std::clamp(master, 0, 100) / 100.f;
    m_musicVol = std::clamp(music, 0, 100) / 100.f;
    m_sfx = std::clamp(sfx, 0, 100) / 100.f;
    m_ui = std::clamp(ui, 0, 100) / 100.f;
}

void Audio::play(Sfx id, float volume, float pitchVariance) {
    m_rng = m_rng * 1664525u + 1013904223u;
    const float r = static_cast<float>((m_rng >> 8) & 0xFFFF) / 65535.f * 2.f - 1.f;
    start(id, volume, 1.f + r * pitchVariance, 0.f, priorityOf(id) + 0.5f);
}

void Audio::playAt(Sfx id, Vec2 pos, float volume, float pitchVariance) {
    const Vec2 d = pos - m_listener;
    const float dist = length(d);
    constexpr float kFull = 260.f, kSilent = 1700.f;
    if (dist >= kSilent) return;
    const float t = std::clamp((dist - kFull) / (kSilent - kFull), 0.f, 1.f);
    const float atten = (1.f - t) * (1.f - t);
    if (volume * atten < 0.02f) return;
    const float pan = std::clamp(d.x / 900.f, -0.85f, 0.85f);
    m_rng = m_rng * 1664525u + 1013904223u;
    const float r = static_cast<float>((m_rng >> 8) & 0xFFFF) / 65535.f * 2.f - 1.f;
    start(id, volume * atten, 1.f + r * pitchVariance, pan, priorityOf(id) * atten);
}

void Audio::start(Sfx id, float volume, float pitch, float pan, float priority) {
    const auto idx = static_cast<int>(id);
    const sf::SoundBuffer* buffer = m_buffers[idx];
    if (!buffer) return;
    const float now = m_clock.getElapsedTime().asSeconds();
    if (now - m_lastPlay[idx] < minInterval(id)) return;
    m_lastPlay[idx] = now;
    const float bus = isUi(id) ? m_ui : m_sfx;
    const float finalVolume = std::clamp(volume, 0.f, 1.5f) * bus * m_master * 100.f;
    if (finalVolume < 0.5f) return;

    // Free voice, else steal the oldest lowest-priority one.
    Voice* target = nullptr;
    float worst = 1e9f;
    for (auto& v : m_voices) {
        if (!v.sound || v.sound->getStatus() != sf::Sound::Status::Playing) {
            target = &v;
            break;
        }
        const float score = v.priority * 10.f - (now - v.started);
        if (score < worst) {
            worst = score;
            target = &v;
        }
    }
    if (!target || (target->sound && target->sound->getStatus() == sf::Sound::Status::Playing && target->priority > priority + 1.f))
        return;
    if (!target->sound) target->sound.emplace(*buffer);
    else {
        target->sound->stop();
        target->sound->setBuffer(*buffer);
    }
    sf::Sound& s = *target->sound;
    s.setSpatializationEnabled(false);
    s.setVolume(std::min(finalVolume, 100.f));
    s.setPitch(std::clamp(pitch, 0.5f, 2.f));
    s.setPan(pan);
    s.play();
    target->started = now;
    target->priority = priority;
}

void Audio::setJetpack(float volume) {
    const sf::SoundBuffer* buffer = m_buffers[static_cast<int>(Sfx::Jetpack)];
    if (!buffer) return;
    m_jetVolume = volume;
    if (volume <= 0.01f) {
        if (m_jet && m_jet->getStatus() == sf::Sound::Status::Playing) m_jet->pause();
        return;
    }
    if (!m_jet) {
        m_jet.emplace(*buffer);
        m_jet->setLooping(true);
        m_jet->setSpatializationEnabled(false);
    }
    m_jet->setVolume(std::min(100.f, volume * m_sfx * m_master * 100.f));
    if (m_jet->getStatus() != sf::Sound::Status::Playing) m_jet->play();
}

void Audio::playMusic(const std::string& file, float fadeSeconds) {
    if (file == m_musicFile && m_music) return;
    auto next = std::make_unique<sf::Music>();
    if (!next->openFromFile(assets().path(file))) {
        log::warn("Missing music: ", file);
        return;
    }
    if (m_music) {
        m_fading = std::move(m_music);
        m_oldFade = m_musicFade;
        m_oldFadeSpeed = 1.f / std::max(0.05f, fadeSeconds);
    }
    m_music = std::move(next);
    m_musicFile = file;
    m_music->setLooping(true);
    m_musicFade = 0.f;
    m_musicFadeSpeed = 1.f / std::max(0.05f, fadeSeconds);
    m_music->setVolume(0.f);
    m_music->play();
}

void Audio::stopMusic(float fadeSeconds) {
    if (!m_music) return;
    m_fading = std::move(m_music);
    m_oldFade = m_musicFade;
    m_oldFadeSpeed = 1.f / std::max(0.05f, fadeSeconds);
    m_musicFile.clear();
}

void Audio::update(float dt) {
    const float base = m_musicVol * m_master * 100.f;
    if (m_music) {
        m_musicFade = std::min(1.f, m_musicFade + dt * m_musicFadeSpeed);
        m_music->setVolume(base * m_musicFade * m_musicFade);
    }
    if (m_fading) {
        m_oldFade -= dt * m_oldFadeSpeed;
        if (m_oldFade <= 0.f) m_fading.reset();
        else m_fading->setVolume(base * m_oldFade * m_oldFade);
    }
    if (m_jet && m_jet->getStatus() == sf::Sound::Status::Playing)
        m_jet->setVolume(std::min(100.f, m_jetVolume * m_sfx * m_master * 100.f));
}

void Audio::shutdown() {
    for (auto& v : m_voices) v.sound.reset();
    m_jet.reset();
    m_music.reset();
    m_fading.reset();
    m_buffers.fill(nullptr);
}

void Audio::stopAllEffects() {
    for (auto& v : m_voices)
        if (v.sound) v.sound->stop();
    if (m_jet) m_jet->stop();
}

}  // namespace bzr::client

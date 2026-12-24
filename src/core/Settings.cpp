#include "core/Settings.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <sstream>

namespace bzr {

namespace {
std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

bool toInt(const std::string& s, int& out) {
    try {
        std::size_t used = 0;
        const int v = std::stoi(s, &used);
        if (used != s.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

// Binds every persisted field to a key so load/save stay in sync automatically.
template <typename S, typename IntFn, typename BoolFn, typename StrFn>
void visitFields(S& s, IntFn intField, BoolFn boolField, StrFn strField) {
    strField("playerName", s.playerName);
    intField("character", s.character);
    intField("special", s.special);
    intField("resolutionW", s.resolutionW);
    intField("resolutionH", s.resolutionH);
    boolField("fullscreen", s.fullscreen);
    boolField("vsync", s.vsync);
    intField("fpsLimit", s.fpsLimit);
    intField("masterVolume", s.masterVolume);
    intField("musicVolume", s.musicVolume);
    intField("sfxVolume", s.sfxVolume);
    intField("uiVolume", s.uiVolume);
    intField("particleQuality", s.particleQuality);
    intField("screenShake", s.screenShake);
    boolField("showFps", s.showFps);
    boolField("showPing", s.showPing);
    boolField("showDamageNumbers", s.showDamageNumbers);
    boolField("showMinimap", s.showMinimap);
    intField("aimAssistGamepad", s.aimAssistGamepad);
    strField("lastIp", s.lastIp);
    strField("lastRoomCode", s.lastRoomCode);
    strField("joinAddress", s.joinAddress);
    intField("soloMode", s.soloMode);
    intField("soloMap", s.soloMap);
    intField("soloBots", s.soloBots);
    intField("soloDifficulty", s.soloDifficulty);
    intField("soloMinutes", s.soloMinutes);
    intField("soloScoreLimit", s.soloScoreLimit);
    intField("hostMode", s.hostMode);
    intField("hostMap", s.hostMap);
    intField("hostScoreLimit", s.hostScoreLimit);
    intField("hostMinutes", s.hostMinutes);
    intField("hostBots", s.hostBots);
    intField("hostDifficulty", s.hostDifficulty);
}
}  // namespace

bool Settings::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::map<std::string, std::string> kv;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        kv[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    visitFields(
        *this,
        [&](const char* key, int& v) {
            auto it = kv.find(key);
            int parsed = 0;
            if (it != kv.end() && toInt(it->second, parsed)) v = parsed;
        },
        [&](const char* key, bool& v) {
            auto it = kv.find(key);
            if (it != kv.end()) v = (it->second == "1" || it->second == "true");
        },
        [&](const char* key, std::string& v) {
            auto it = kv.find(key);
            if (it != kv.end()) v = it->second;
        });
    for (const auto& [k, v] : kv) {
        if (k.rfind("bind.", 0) == 0) {
            int code = 0;
            if (toInt(v, code)) bindings[k.substr(5)] = code;
        }
    }
    clampValues();
    return true;
}

bool Settings::save(const std::string& path) const {
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        log::warn("Could not write settings to ", path);
        return false;
    }
    out << "# Battle Zone Rampage settings (edit while the game is closed)\n";
    Settings copy = *this;
    visitFields(
        copy, [&](const char* key, int& v) { out << key << " = " << v << "\n"; },
        [&](const char* key, bool& v) { out << key << " = " << (v ? 1 : 0) << "\n"; },
        [&](const char* key, std::string& v) { out << key << " = " << v << "\n"; });
    for (const auto& [k, v] : bindings) out << "bind." << k << " = " << v << "\n";
    return true;
}

void Settings::clampValues() {
    auto sanitizeName = [](std::string n) {
        std::string clean;
        for (char c : n)
            if (c >= 32 && c < 127 && c != '=') clean.push_back(c);
        clean = trim(clean);
        if (clean.size() > 16) clean.resize(16);
        return clean.empty() ? std::string("Player") : clean;
    };
    playerName = sanitizeName(playerName);
    character = std::clamp(character, 0, 3);
    special = std::clamp(special, 0, 4);
    resolutionW = std::clamp(resolutionW, 800, 7680);
    resolutionH = std::clamp(resolutionH, 600, 4320);
    fpsLimit = std::clamp(fpsLimit, 0, 500);
    masterVolume = std::clamp(masterVolume, 0, 100);
    musicVolume = std::clamp(musicVolume, 0, 100);
    sfxVolume = std::clamp(sfxVolume, 0, 100);
    uiVolume = std::clamp(uiVolume, 0, 100);
    particleQuality = std::clamp(particleQuality, 0, 2);
    screenShake = std::clamp(screenShake, 0, 150);
    aimAssistGamepad = std::clamp(aimAssistGamepad, 0, 1);
    soloMode = std::clamp(soloMode, 0, 3);
    soloMap = std::clamp(soloMap, 0, 7);
    soloBots = std::clamp(soloBots, 1, 7);
    soloDifficulty = std::clamp(soloDifficulty, 0, 3);
    soloMinutes = std::clamp(soloMinutes, 2, 30);
    soloScoreLimit = std::clamp(soloScoreLimit, 5, 100);
    hostMode = std::clamp(hostMode, 0, 2);
    hostMap = std::clamp(hostMap, 0, 7);
    hostScoreLimit = std::clamp(hostScoreLimit, 5, 100);
    hostMinutes = std::clamp(hostMinutes, 2, 30);
    hostBots = std::clamp(hostBots, 0, 4);
    hostDifficulty = std::clamp(hostDifficulty, 0, 3);
    if (lastIp.size() > 64) lastIp.resize(64);
    if (lastRoomCode.size() > 16) lastRoomCode.resize(16);
    if (joinAddress.size() > 64) joinAddress.resize(64);
}

}  // namespace bzr

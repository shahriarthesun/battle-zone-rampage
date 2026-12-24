#pragma once
// User settings persisted to settings.cfg (simple "key = value" text file).

#include <map>
#include <string>

namespace bzr {

struct Settings {
    // Identity / loadout
    std::string playerName = "Player";
    int character = 0;  // 0..3
    int special = 0;    // sim::Special index

    // Video
    int resolutionW = 1280;
    int resolutionH = 720;
    bool fullscreen = false;
    bool vsync = false;
    int fpsLimit = 120;  // 0 = unlimited

    // Audio (0..100)
    int masterVolume = 80;
    int musicVolume = 55;
    int sfxVolume = 85;
    int uiVolume = 70;

    // Gameplay / presentation
    int particleQuality = 2;  // 0 low, 1 medium, 2 high
    int screenShake = 100;    // percent
    bool showFps = true;
    bool showPing = true;
    bool showDamageNumbers = true;
    bool showMinimap = true;
    int aimAssistGamepad = 1;  // 0 off, 1 on

    // Last used match setup
    std::string lastIp = "127.0.0.1";   // legacy (pre room codes); no longer used
    std::string lastRoomCode;           // last room code typed on the Join panel
    std::string joinAddress;            // optional host IP that skips the LAN search
    int soloMode = 0;
    int soloMap = 0;
    int soloBots = 3;
    int soloDifficulty = 1;
    int soloMinutes = 5;
    int soloScoreLimit = 20;
    int hostMode = 0;
    int hostMap = 0;
    int hostScoreLimit = 20;
    int hostMinutes = 8;
    int hostBots = 0;
    int hostDifficulty = 1;

    // Input bindings: action name -> encoded binding (see client/Input.hpp)
    std::map<std::string, int> bindings;

    bool load(const std::string& path);
    bool save(const std::string& path) const;
    void clampValues();
};

}  // namespace bzr

#pragma once
// Player progression: XP and levels, lifetime statistics, achievements and a
// short match history, persisted as JSON (profile.json next to settings.cfg).

#include "client/GameSession.hpp"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace bzr {

struct AchievementDef {
    const char* id;
    const char* name;
    const char* description;
};
const std::vector<AchievementDef>& achievementList();

struct MatchRecord {
    std::string when;  // local date/time
    std::string mode;
    std::string map;
    int kills = 0, deaths = 0, assists = 0, score = 0, xp = 0, place = 0, players = 0;
    bool won = false;
    bool online = false;
};

struct XpAward {
    int total = 0;
    std::vector<std::pair<std::string, int>> breakdown;
    std::vector<std::string> newAchievements;  // ids
    int levelBefore = 1, levelAfter = 1;
};

class Profile {
public:
    bool load(const std::string& path);
    bool save(const std::string& path) const;

    XpAward record(const client::MatchResults& r);

    [[nodiscard]] int level() const;
    [[nodiscard]] float levelProgress() const;  // 0..1 toward the next level
    [[nodiscard]] int xpIntoLevel() const;
    [[nodiscard]] int xpForNextLevel() const;
    [[nodiscard]] static int levelForXp(int xp);
    [[nodiscard]] bool unlocked(const std::string& id) const { return m_unlocked.count(id) != 0; }
    [[nodiscard]] int stat(const std::string& key) const;
    [[nodiscard]] const std::vector<MatchRecord>& history() const { return m_history; }
    [[nodiscard]] int xp() const { return m_xp; }
    [[nodiscard]] std::size_t unlockedCount() const { return m_unlocked.size(); }

private:
    void unlock(const std::string& id, XpAward& award);

    int m_xp = 0;
    std::map<std::string, int> m_stats;  // matches, wins, kills, deaths, assists, bestStreak, shotsFired, shotsHit, damage, ...
    std::set<std::string> m_unlocked;
    std::vector<MatchRecord> m_history;  // newest first, max 25
};

}  // namespace bzr

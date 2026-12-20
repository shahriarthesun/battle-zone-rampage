#include "app/Profile.hpp"

#include "core/Json.hpp"
#include "core/Log.hpp"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace bzr {

using namespace bzr::sim;

const std::vector<AchievementDef>& achievementList() {
    static const std::vector<AchievementDef> list = {
        {"victor", "Victor", "Win a match."},
        {"first_blood", "First Blood", "Score the first kill of a match."},
        {"rampage", "Rampage", "Get 5 kills without dying."},
        {"godlike", "Godlike", "Get 10 kills without dying."},
        {"triple", "Triple Threat", "Score a triple kill."},
        {"rail_artist", "Rail Artist", "Get 3 Rail Lance kills in one match."},
        {"demolition", "Demolitionist", "Take someone out with an exploding barrel."},
        {"grenadier", "Grenadier", "Get 10 hand-grenade kills in total."},
        {"event_horizon", "Event Horizon", "Finish an enemy with a Gravity Well."},
        {"flawless", "Flawless", "Win a match without dying."},
        {"sharpshooter", "Sharpshooter", "Finish a match with 10+ kills and 45% accuracy."},
        {"frequent_flyer", "Frequent Flyer", "Use jump pads 25 times."},
        {"collector", "Collector", "Grab 10 power-ups in total."},
        {"veteran", "Veteran", "Complete 10 matches."},
        {"centurion", "Centurion", "Reach 100 total kills."},
        {"team_player", "Team Player", "Earn 25 assists in total."},
        {"lan_party", "LAN Party", "Complete an online match."},
        {"insane", "Bot Breaker", "Win a solo match against Insane bots."},
    };
    return list;
}

namespace {
std::string nowString() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}
}  // namespace

int Profile::levelForXp(int xp) {
    int level = 1, need = 1000;
    while (xp >= need && level < 99) {
        xp -= need;
        ++level;
        need = 1000 + 250 * (level - 1);
    }
    return level;
}

int Profile::level() const { return levelForXp(m_xp); }

int Profile::xpIntoLevel() const {
    int xp = m_xp, level = 1, need = 1000;
    while (xp >= need && level < 99) {
        xp -= need;
        ++level;
        need = 1000 + 250 * (level - 1);
    }
    return xp;
}

int Profile::xpForNextLevel() const { return 1000 + 250 * (level() - 1); }

float Profile::levelProgress() const {
    return std::clamp(static_cast<float>(xpIntoLevel()) / static_cast<float>(xpForNextLevel()), 0.f, 1.f);
}

int Profile::stat(const std::string& key) const {
    auto it = m_stats.find(key);
    return it == m_stats.end() ? 0 : it->second;
}

void Profile::unlock(const std::string& id, XpAward& award) {
    if (m_unlocked.insert(id).second) {
        award.newAchievements.push_back(id);
        award.breakdown.emplace_back("Achievement", 250);
        award.total += 250;
    }
}

XpAward Profile::record(const client::MatchResults& r) {
    XpAward a;
    a.levelBefore = level();
    if (r.mode == GameMode::Training) return a;  // practice never awards XP

    auto add = [&](const std::string& what, int xp) {
        if (xp <= 0) return;
        a.breakdown.emplace_back(what, xp);
        a.total += xp;
    };
    add("Kills x" + std::to_string(r.kills), r.kills * 100);
    add("Assists x" + std::to_string(r.assists), r.assists * 50);
    if (r.completed) add("Match completed", 200);
    if (r.completed && r.won) add("Victory", 500);
    if (r.bestStreak >= 5) add("Kill streak", r.bestStreak * 25);
    add("Pickups", std::min(r.pickups, 30) * 5);

    auto& s = m_stats;
    if (r.completed) ++s["matches"];
    if (r.completed && r.won) ++s["wins"];
    s["kills"] += r.kills;
    s["deaths"] += r.deaths;
    s["assists"] += r.assists;
    s["bestStreak"] = std::max(s["bestStreak"], r.bestStreak);
    s["shotsFired"] += r.shotsFired;
    s["shotsHit"] += r.shotsHit;
    s["damage"] += static_cast<int>(r.damage);
    s["grenadeKills"] += r.grenadeKills;
    s["jumpPads"] += r.jumpPads;
    s["powerups"] += r.powerups;
    s["playSeconds"] += static_cast<int>(r.duration);

    if (r.completed && r.won) unlock("victor", a);
    if (r.firstBlood) unlock("first_blood", a);
    if (r.bestStreak >= 5) unlock("rampage", a);
    if (r.bestStreak >= 10) unlock("godlike", a);
    if (r.bestMulti >= 3) unlock("triple", a);
    if (r.railKills >= 3) unlock("rail_artist", a);
    if (r.barrelKills >= 1) unlock("demolition", a);
    if (s["grenadeKills"] >= 10) unlock("grenadier", a);
    if (r.singularityKills >= 1) unlock("event_horizon", a);
    if (r.completed && r.won && r.deaths == 0 && r.kills > 0) unlock("flawless", a);
    if (r.kills >= 10 && r.shotsFired > 0 && static_cast<float>(r.shotsHit) / static_cast<float>(r.shotsFired) >= 0.45f)
        unlock("sharpshooter", a);
    if (s["jumpPads"] >= 25) unlock("frequent_flyer", a);
    if (s["powerups"] >= 10) unlock("collector", a);
    if (s["matches"] >= 10) unlock("veteran", a);
    if (s["kills"] >= 100) unlock("centurion", a);
    if (s["assists"] >= 25) unlock("team_player", a);
    if (r.online && r.completed) unlock("lan_party", a);
    if (!r.online && r.completed && r.won && r.hardestBot == static_cast<int>(BotDifficulty::Insane)) unlock("insane", a);

    m_xp += a.total;
    a.levelAfter = level();

    MatchRecord rec;
    rec.when = nowString();
    rec.mode = modeName(r.mode);
    rec.map = r.mapName;
    rec.kills = r.kills;
    rec.deaths = r.deaths;
    rec.assists = r.assists;
    rec.score = r.score;
    rec.xp = a.total;
    rec.won = r.won && r.completed;
    rec.online = r.online;
    rec.players = static_cast<int>(r.standings.size());
    for (std::size_t i = 0; i < r.standings.size(); ++i)
        if (r.standings[i].id == r.localId) rec.place = static_cast<int>(i) + 1;
    m_history.insert(m_history.begin(), rec);
    if (m_history.size() > 25) m_history.resize(25);
    return a;
}

bool Profile::load(const std::string& path) {
    auto res = json::parseFile(path);
    if (!res.ok) return false;
    const json::Value& v = res.value;
    m_xp = std::max(0, v["xp"].asInt());
    m_stats.clear();
    for (const auto& [k, val] : v["stats"].members()) m_stats[k] = val.asInt();
    m_unlocked.clear();
    for (const auto& id : v["achievements"].items())
        if (id.isString()) m_unlocked.insert(id.asString());
    m_history.clear();
    for (const auto& h : v["history"].items()) {
        MatchRecord r;
        r.when = h["when"].asString("");
        r.mode = h["mode"].asString("");
        r.map = h["map"].asString("");
        r.kills = h["kills"].asInt();
        r.deaths = h["deaths"].asInt();
        r.assists = h["assists"].asInt();
        r.score = h["score"].asInt();
        r.xp = h["xp"].asInt();
        r.place = h["place"].asInt();
        r.players = h["players"].asInt();
        r.won = h["won"].asBool();
        r.online = h["online"].asBool();
        m_history.push_back(std::move(r));
        if (m_history.size() >= 25) break;
    }
    return true;
}

bool Profile::save(const std::string& path) const {
    json::Value v = json::Value::makeObject();
    v.set("version", json::Value(1.0));
    v.set("xp", json::Value(static_cast<double>(m_xp)));
    json::Value stats = json::Value::makeObject();
    for (const auto& [k, val] : m_stats) stats.set(k, json::Value(static_cast<double>(val)));
    v.set("stats", std::move(stats));
    json::Value ach = json::Value::makeArray();
    for (const auto& id : m_unlocked) ach.push(json::Value(id));
    v.set("achievements", std::move(ach));
    json::Value hist = json::Value::makeArray();
    for (const auto& r : m_history) {
        json::Value h = json::Value::makeObject();
        h.set("when", json::Value(r.when));
        h.set("mode", json::Value(r.mode));
        h.set("map", json::Value(r.map));
        h.set("kills", json::Value(static_cast<double>(r.kills)));
        h.set("deaths", json::Value(static_cast<double>(r.deaths)));
        h.set("assists", json::Value(static_cast<double>(r.assists)));
        h.set("score", json::Value(static_cast<double>(r.score)));
        h.set("xp", json::Value(static_cast<double>(r.xp)));
        h.set("place", json::Value(static_cast<double>(r.place)));
        h.set("players", json::Value(static_cast<double>(r.players)));
        h.set("won", json::Value(r.won));
        h.set("online", json::Value(r.online));
        hist.push(std::move(h));
    }
    v.set("history", std::move(hist));
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << v.dump(2);
        if (!out) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        log::warn("Could not save profile: ", ec.message());
        return false;
    }
    return true;
}

}  // namespace bzr

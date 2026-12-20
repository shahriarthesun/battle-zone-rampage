#include "sim/TileMap.hpp"

#include "core/Json.hpp"
#include "core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace bzr::sim {

namespace {

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

const json::Value* findProperty(const json::Value& props, const std::string& name) {
    if (!props.isArray()) return nullptr;
    for (const auto& p : props.items())
        if (p["name"].asString() == name) return &p["value"];
    return nullptr;
}

float propFloat(const json::Value& obj, const std::string& name, float fallback) {
    const auto* v = findProperty(obj["properties"], name);
    return v && v->isNumber() ? v->asFloat(fallback) : fallback;
}

std::string propString(const json::Value& obj, const std::string& name, const std::string& fallback) {
    const auto* v = findProperty(obj["properties"], name);
    return v && v->isString() ? v->asString() : fallback;
}

Team parseTeam(const std::string& s) {
    const std::string l = lower(s);
    if (l == "red") return Team::Red;
    if (l == "blue") return Team::Blue;
    return Team::None;
}

}  // namespace

PickupType pickupTypeFromName(const std::string& name, bool* ok) {
    static const std::pair<const char*, PickupType> table[] = {
        {"health", PickupType::Health},         {"armor", PickupType::Armor},
        {"scatter", PickupType::WeaponScatter}, {"rail", PickupType::WeaponRail},
        {"rocket", PickupType::WeaponRocket},   {"bouncer", PickupType::WeaponBouncer},
        {"overdrive", PickupType::Overdrive},   {"haste", PickupType::Haste},
        {"regen", PickupType::Regen},
    };
    const std::string l = lower(name);
    for (const auto& [n, t] : table) {
        if (l == n) {
            if (ok) *ok = true;
            return t;
        }
    }
    if (ok) *ok = false;
    return PickupType::Health;
}

int TileMap::solidCount() const {
    return static_cast<int>(std::count(m_solid.begin(), m_solid.end(), std::uint8_t{1}));
}

const Tileset* TileMap::tilesetFor(std::uint32_t gid) const {
    gid &= kGidMask;
    const Tileset* best = nullptr;
    for (const auto& ts : m_tilesets)
        if (ts.firstGid <= gid && (!best || ts.firstGid > best->firstGid)) best = &ts;
    return best;
}

bool TileMap::loadFromFile(const std::string& path, std::string* error) {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        log::error("Map load failed: ", msg);
        return false;
    };

    auto parsed = json::parseFile(path);
    if (!parsed.ok) return fail(parsed.error);
    const json::Value& root = parsed.value;

    if (root["orientation"].asString("orthogonal") != "orthogonal") return fail("only orthogonal maps are supported");
    if (root["infinite"].asBool(false)) return fail("infinite maps are not supported");

    m_width = root["width"].asInt();
    m_height = root["height"].asInt();
    m_tileSize = root["tilewidth"].asInt(32);
    if (m_width <= 0 || m_height <= 0 || m_width > 2048 || m_height > 2048 || m_tileSize <= 0)
        return fail("invalid map dimensions");
    if (root["tileheight"].asInt(m_tileSize) != m_tileSize) return fail("tiles must be square");

    const std::size_t cellCount = static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
    m_solid.assign(cellCount, 0);
    m_layers.clear();
    m_tilesets.clear();
    m_spawns.clear();
    m_pickups.clear();
    m_jumpPads.clear();
    m_barrels.clear();
    m_platforms.clear();
    m_hazards.clear();

    // Tilesets (embedded only) and the set of collidable global tile ids.
    std::unordered_set<std::uint32_t> collidable;
    for (const auto& ts : root["tilesets"].items()) {
        if (ts.has("source") && !ts.has("image"))
            return fail("external tilesets (.tsx) are not supported; embed the tileset in the map");
        Tileset info;
        info.firstGid = static_cast<std::uint32_t>(ts["firstgid"].asInt(1));
        info.columns = std::max(1, ts["columns"].asInt(1));
        info.tileWidth = ts["tilewidth"].asInt(m_tileSize);
        info.tileHeight = ts["tileheight"].asInt(m_tileSize);
        info.tileCount = ts["tilecount"].asInt(0);
        info.image = ts["image"].asString("");
        for (const auto& tile : ts["tiles"].items()) {
            const auto* v = findProperty(tile["properties"], "collidable");
            if (v && v->asBool(false))
                collidable.insert(info.firstGid + static_cast<std::uint32_t>(tile["id"].asInt()));
        }
        m_tilesets.push_back(info);
    }
    if (m_tilesets.empty()) return fail("map has no tilesets");

    const json::Value* entityLayer = nullptr;
    for (const auto& layer : root["layers"].items()) {
        const std::string type = layer["type"].asString();
        if (type == "tilelayer") {
            const auto& data = layer["data"];
            if (!data.isArray()) return fail("tile layer '" + layer["name"].asString() + "' must use CSV/array encoding");
            if (data.size() != cellCount) return fail("tile layer size does not match map size");
            TileLayer tl;
            tl.name = layer["name"].asString();
            tl.visible = layer["visible"].asBool(true);
            tl.opacity = layer["opacity"].asFloat(1.f);
            tl.gids.resize(cellCount);
            for (std::size_t i = 0; i < cellCount; ++i) {
                const auto gid = static_cast<std::uint32_t>(data[i].asInt64(0));
                tl.gids[i] = gid;
                if (gid != 0 && collidable.count(gid & kGidMask)) m_solid[i] = 1;
            }
            m_layers.push_back(std::move(tl));
        } else if (type == "objectgroup" && lower(layer["name"].asString()) == "entities") {
            entityLayer = &layer;
        }
    }
    if (m_layers.empty()) return fail("map has no tile layers");

    if (entityLayer) {
        for (const auto& obj : (*entityLayer)["objects"].items()) {
            std::string kind = obj["type"].asString("");
            if (kind.empty()) kind = obj["class"].asString("");
            if (kind.empty()) kind = obj["name"].asString("");
            kind = lower(kind);
            const Vec2 p{obj["x"].asFloat(), obj["y"].asFloat()};
            const Vec2 size{obj["width"].asFloat(), obj["height"].asFloat()};
            if (kind == "spawn") {
                m_spawns.push_back({p + size * 0.5f, parseTeam(propString(obj, "team", ""))});
            } else if (kind == "pickup") {
                bool ok = false;
                const auto t = pickupTypeFromName(propString(obj, "item", "health"), &ok);
                if (ok) m_pickups.push_back({p + size * 0.5f, t});
                else log::warn("Map: unknown pickup item in object ", obj["id"].asInt());
            } else if (kind == "jumppad") {
                m_jumpPads.push_back({sf::FloatRect(p, size), propFloat(obj, "strength", 1.f)});
            } else if (kind == "barrel") {
                m_barrels.push_back(p + size * 0.5f);
            } else if (kind == "platform") {
                PlatformDef def;
                def.start = p;
                def.size = size;
                def.end = p + Vec2{propFloat(obj, "dx", 0.f), propFloat(obj, "dy", 0.f)};
                def.period = std::max(1.f, propFloat(obj, "period", 6.f));
                def.phase = propFloat(obj, "phase", 0.f);
                m_platforms.push_back(def);
            } else if (kind == "hazard") {
                m_hazards.push_back({sf::FloatRect(p, size), propFloat(obj, "dps", 25.f)});
            }
        }
    }

    // Derive a readable name from the file name if the map does not set one.
    m_name = propString(root, "displayName", "");
    if (m_name.empty()) {
        const auto slash = path.find_last_of("/\\");
        m_name = path.substr(slash == std::string::npos ? 0 : slash + 1);
        const auto dot = m_name.find_last_of('.');
        if (dot != std::string::npos) m_name.resize(dot);
    }

    generateMissingEntities();
    log::info("Map '", m_name, "' loaded: ", m_width, "x", m_height, " tiles, ", solidCount(), " solid, ",
              m_spawns.size(), " spawns, ", m_pickups.size(), " pickups, ", m_jumpPads.size(), " jump pads, ",
              m_platforms.size(), " platforms, ", m_barrels.size(), " barrels");
    return true;
}

void TileMap::loadFromAscii(const std::vector<std::string>& rows, int tileSize) {
    m_height = static_cast<int>(rows.size());
    m_width = 0;
    for (const auto& r : rows) m_width = std::max(m_width, static_cast<int>(r.size()));
    m_tileSize = tileSize;
    m_solid.assign(static_cast<std::size_t>(m_width * m_height), 0);
    for (int y = 0; y < m_height; ++y)
        for (int x = 0; x < static_cast<int>(rows[static_cast<std::size_t>(y)].size()); ++x)
            if (rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == '#')
                m_solid[static_cast<std::size_t>(y * m_width + x)] = 1;
    m_layers.clear();
    m_tilesets.clear();
    m_spawns.clear();
    m_pickups.clear();
    m_jumpPads.clear();
    m_barrels.clear();
    m_platforms.clear();
    m_hazards.clear();
    m_name = "test";
    generateMissingEntities();
}

std::vector<Vec2> TileMap::standablePositions() const {
    std::vector<Vec2> out;
    const float ts = static_cast<float>(m_tileSize);
    for (int y = 2; y < m_height - 1; ++y) {
        for (int x = 1; x < m_width - 1; ++x) {
            if (isSolid(x, y) || isSolid(x, y - 1) || !isSolid(x, y + 1)) continue;
            // Require some elbow room so fighters never spawn wedged in a crack.
            if (isSolid(x - 1, y) && isSolid(x + 1, y)) continue;
            if (isSolid(x, y - 2)) continue;
            out.push_back({x * ts + ts * 0.5f, (y + 1) * ts - kFighterHalf.y - 0.5f});
        }
    }
    return out;
}

void TileMap::generateMissingEntities() {
    if (!m_spawns.empty() && !m_pickups.empty()) return;
    std::vector<Vec2> candidates = standablePositions();
    if (candidates.empty()) {
        // Degenerate map (tests): fall back to the centre.
        if (m_spawns.empty()) m_spawns.push_back({worldSize() * 0.5f, Team::None});
        return;
    }

    // Farthest-point sampling: deterministic and spreads points evenly.
    auto sample = [&](std::size_t count, const std::vector<Vec2>& avoid) {
        std::vector<Vec2> chosen;
        std::vector<float> best(candidates.size(), 1e30f);
        auto relax = [&](Vec2 p) {
            for (std::size_t i = 0; i < candidates.size(); ++i)
                best[i] = std::min(best[i], lengthSq(candidates[i] - p));
        };
        for (const auto& a : avoid) relax(a);
        std::size_t first = candidates.size() / 2;
        if (avoid.empty()) {
            chosen.push_back(candidates[first]);
            relax(candidates[first]);
        }
        while (chosen.size() < count) {
            std::size_t pick = 0;
            float far = -1.f;
            for (std::size_t i = 0; i < candidates.size(); ++i)
                if (best[i] > far) { far = best[i]; pick = i; }
            if (far <= 1.f) break;
            chosen.push_back(candidates[pick]);
            relax(candidates[pick]);
        }
        return chosen;
    };

    if (m_spawns.empty()) {
        const auto pts = sample(12, {});
        for (std::size_t i = 0; i < pts.size(); ++i) {
            // Left half of the map belongs to red, right half to blue (used in team modes).
            const Team team = pts[i].x < worldSize().x * 0.5f ? Team::Red : Team::Blue;
            m_spawns.push_back({pts[i], team});
        }
    }
    if (m_pickups.empty()) {
        std::vector<Vec2> avoid;
        for (const auto& s : m_spawns) avoid.push_back(s.pos);
        const auto pts = sample(11, avoid);
        static const PickupType rotation[] = {
            PickupType::Health,       PickupType::WeaponRocket, PickupType::Armor,    PickupType::WeaponScatter,
            PickupType::Health,       PickupType::WeaponRail,   PickupType::Overdrive, PickupType::WeaponBouncer,
            PickupType::Haste,        PickupType::Health,       PickupType::Regen,
        };
        for (std::size_t i = 0; i < pts.size(); ++i) {
            const Vec2 itemPos = pts[i] + Vec2{0.f, kFighterHalf.y - 14.f};
            m_pickups.push_back({itemPos, rotation[i % std::size(rotation)]});
        }
    }
}

}  // namespace bzr::sim

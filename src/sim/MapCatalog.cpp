#include "sim/MapCatalog.hpp"

#include <algorithm>

namespace bzr::sim {

const std::vector<MapInfo>& mapCatalog() {
    static const std::vector<MapInfo> maps = {
        {"assets/maps/mapu.json", "Skyreach Ruins", "assets/maps/mapspng1.png", "assets/background/static.png",
         "Floating islands over a buried temple. Jump pads, lifts and long sightlines."},
        {"assets/maps/mapwu.json", "Highland Outpost", "assets/maps/mapspng1.png", "assets/background/static.png",
         "Open highlands and a cliffside temple. Long sightlines and vertical fights."},
    };
    return maps;
}

const MapInfo& mapInfo(int index) {
    const auto& maps = mapCatalog();
    index = std::clamp(index, 0, static_cast<int>(maps.size()) - 1);
    return maps[static_cast<std::size_t>(index)];
}

}  // namespace bzr::sim

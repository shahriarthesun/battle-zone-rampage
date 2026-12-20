#pragma once
// The list of playable maps. Server and clients refer to maps by index into
// this table, so both sides must ship the same catalogue.

#include <string>
#include <vector>

namespace bzr::sim {

struct MapInfo {
    std::string file;        // Tiled JSON
    std::string name;        // display name
    std::string tileset;     // tileset image (the JSON references the editor-side file name)
    std::string background;  // parallax backdrop
    std::string description;
};

const std::vector<MapInfo>& mapCatalog();
const MapInfo& mapInfo(int index);  // clamps out-of-range indices

}  // namespace bzr::sim

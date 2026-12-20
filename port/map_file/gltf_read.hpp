// A binary glTF file (.glb) read as a map's geometry: what the map editor and Blender save. Every node with a mesh is
// a model named as the node, with its points where the node puts them, in the game's units and axes (centimetres, y
// down). Pictures are PNGs inside the file. Skins, animations and cameras are passed over. Any thread.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_models.hpp"

namespace port::map {

struct Geometry {
    Models models; // each surface is named as its material
};

// nullopt with *error: what is wrong with the file, for the person who made it
std::optional<Geometry> read_glb(std::span<const std::uint8_t> file, std::string *error);

} // namespace port::map

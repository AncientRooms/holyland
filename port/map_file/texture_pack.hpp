// Pictures made into the texture packets of a map: 8 bits a pixel with 256 colours each, where the game's own maps keep
// theirs in the GS's memory. No disc, no globals. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_contents.hpp"
#include "map_textures.hpp"

namespace port::map {

// When a picture is in the GS's memory: the rooms drawn late (water, glass) have a part of it of their own
enum class TextureUse { rooms, late_rooms };

struct PackRequest {
    const Picture *picture = nullptr;
    TextureUse use = TextureUse::rooms;
};

struct TexturePack {
    std::array<Blob, MapContents::kTexturePackets> packets;
    std::vector<std::uint64_t> tex0; // for each request, what its surfaces are drawn with
    int halvings = 0;                // how often the largest pictures were halved until all fitted
};

// The most pixels all the pictures may have together, and the most pictures
inline constexpr std::size_t kTexturePixels = std::size_t{0xE00} * 256, kTexturePictures = 80;

// Sides that are not powers of two from 16 to 512 are scaled to the next one; the largest are halved until all fit.
// nullopt with *error: more than kTexturePictures.
std::optional<TexturePack> pack_textures(std::span<const PackRequest> requests, std::string *error);

} // namespace port::map

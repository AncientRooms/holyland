// Numbers in the game's files: little-endian, at any alignment. The caller has checked they are in range.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace port::map {

using Bytes = std::span<const std::uint8_t>;

inline std::uint16_t get16(Bytes b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
inline std::uint32_t get32(Bytes b, std::size_t at) {
    return get16(b, at) | static_cast<std::uint32_t>(get16(b, at + 2)) << 16;
}
inline std::uint64_t get64(Bytes b, std::size_t at) {
    return get32(b, at) | static_cast<std::uint64_t>(get32(b, at + 4)) << 32;
}
inline float get_float(Bytes b, std::size_t at) {
    const std::uint32_t word = get32(b, at);
    float value;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}

} // namespace port::map

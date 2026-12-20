// The mod section of the save being written or read (port/include/port/mod_save.h): which mod's map has which number
// now, and what is kept of mods that are not there. The section itself is mod_section.hpp's. The game's thread.
#include "port/mod_save.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "mod_section.hpp"

extern "C" {
#include "port/mods.h"
}

using port::saves::ModPlace;
using port::saves::ModSection;

namespace {

// A section as a save has it: read, or (a newer Holyland's) its bytes alone
struct Held {
    ModSection section;
    std::vector<std::uint8_t> unread;

    Held copy() const { return {section.copy(), unread}; }
};

struct Saves {
    Held kept;    // the game being played: what its save had
    Held offered; // the save last read from a file, or written: the next image the game reads is its
    ModSection writing;
    std::vector<std::uint8_t> written; // port_mod_section's
    std::string missing;
};

Saves &saves() {
    static Saves all;
    return all;
}

constexpr int kMaps = 128;

std::string name_of(int map) { // "" when it is the disc's
    const char *mod = port_mods_map_mod(map);
    char number[8];
    if (mod == nullptr)
        return "";
    std::snprintf(number, sizeof(number), "/%03d", map);
    return mod + std::string(number);
}

std::vector<std::string> numbers_now() {
    std::vector<std::string> out;
    for (int map = 0; map < kMaps; map++) {
        if (port_mods_map_mod(map) != nullptr)
            out.push_back(name_of(map) + "=" + std::to_string(map));
    }
    std::sort(out.begin(), out.end());
    return out;
}

void list_missing() {
    saves().missing.clear();
    for (const auto &mod : saves().offered.section.mods()) {
        const PortMod *now = port_mods_by_id(mod.id.c_str());
        if (now != nullptr && now->applied)
            continue;
        saves().missing += (saves().missing.empty() ? "" : ", ") + (mod.name.empty() ? mod.id : mod.name);
    }
}

} // namespace

void port_mod_save_new_game(void) {
    saves().kept = {};
}

int port_mod_save_is_mods_map(int map) {
    return port_mods_map_mod(map) != nullptr;
}

void port_mod_save_begin(void) {
    saves().writing = saves().kept.section.copy();
    saves().writing.forget_numbers();
    saves().writing.set_place(nullptr);
}

void port_mod_save_put_map(int map, const PortModMapState *state) {
    std::string name = name_of(map);
    if (name.empty())
        return;
    const PortMod *mod = port_mods_by_id(port_mods_map_mod(map));
    if (mod != nullptr)
        saves().writing.set_mod({mod->id, mod->name, mod->version});
    saves().writing.set_map(name, map, *state);
}

void port_mod_save_put_place(const PortModPlace *place) {
    ModPlace named{name_of(place->map), {}, {}};
    std::copy_n(place->position, 3, named.position);
    std::copy_n(place->rotation, 3, named.rotation);
    if (!named.map.empty())
        saves().writing.set_place(&named);
}

void port_mod_save_done(void) {
    if (!saves().kept.unread.empty()) { // (what is in it cannot be added to: it is kept whole)
        saves().written = saves().kept.unread;
        saves().offered = saves().kept.copy();
        return;
    }
    saves().written = saves().writing.empty() ? std::vector<std::uint8_t>() : saves().writing.bytes();
    saves().offered = {saves().writing.copy(), {}};
}

void port_mod_save_take(void) {
    saves().kept = saves().offered.copy();
}

int port_mod_save_get_map(int map, PortModMapState *state) {
    auto found = saves().kept.section.map(name_of(map));
    *state = found.value_or(PortModMapState{});
    return found.has_value();
}

int port_mod_save_get_place(PortModPlace *place) {
    auto found = saves().kept.section.place();
    for (int map = 0; found && map < kMaps; map++) {
        if (name_of(map) != found->map)
            continue;
        place->map = map;
        std::copy_n(found->position, 3, place->position);
        std::copy_n(found->rotation, 3, place->rotation);
        return 1;
    }
    return 0;
}

const uint8_t *port_mod_section(size_t *size) {
    *size = saves().written.size();
    return saves().written.empty() ? nullptr : saves().written.data();
}

PortModSectionState port_mod_section_offer(const uint8_t *bytes, size_t size) {
    saves().missing.clear();
    saves().offered = {};
    if (size == 0)
        return PORT_MOD_SECTION_OK;
    auto read = ModSection::read({bytes, size});
    if (!read) {
        saves().offered.unread.assign(bytes, bytes + size);
        return PORT_MOD_SECTION_UNREAD;
    }
    saves().offered.section = std::move(*read);
    list_missing();
    return saves().missing.empty() ? PORT_MOD_SECTION_OK : PORT_MOD_SECTION_MISSING;
}

const char *port_mod_section_missing(void) {
    return saves().missing.c_str();
}

int port_mod_section_same_numbers(void) {
    return saves().offered.unread.empty() && saves().offered.section.numbers() == numbers_now();
}

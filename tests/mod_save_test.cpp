// What mods add to a save (port/include/port/mod_save.h): the section written and read, kept for mods that are not
// there, read after the mods' maps changed numbers, and damaged in every way a file can be. The mod list is made up.
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "mod_section.hpp"
#include "port/mod_save.h"
extern "C" {
#include "port/mods.h"
}

using port::saves::ModSection;

static int failed, checked;

static void check(const char *what, bool ok) {
    checked++;
    failed += !ok;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

// ---- the mods there are now
static std::map<int, std::string> maps;        // number -> mod
static std::map<std::string, PortMod> mods;

static void add_mod(const char *id, const char *name) {
    PortMod mod{};
    std::snprintf(mod.id, sizeof(mod.id), "%s", id);
    std::snprintf(mod.name, sizeof(mod.name), "%s", name);
    mod.applied = 1;
    mods[id] = mod;
}

const char *port_mods_map_mod(int map) {
    auto found = maps.find(map);
    return found != maps.end() ? found->second.c_str() : nullptr;
}

PortMod *port_mods_by_id(const char *id) {
    auto found = mods.find(id);
    return found != mods.end() ? &found->second : nullptr;
}

static PortModMapState state_of(int mark) {
    PortModMapState state;
    std::memset(&state, mark, sizeof(state));
    state.visited = mark != 0;
    return state;
}

static bool same(const PortModMapState &a, const PortModMapState &b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

static std::vector<std::uint8_t> section() {
    std::size_t size;
    const std::uint8_t *bytes = port_mod_section(&size);
    return {bytes, bytes + size};
}

// the game saved, with each mods' map's state being `mark`s, the player in map `in` (-1: in one of the disc's)
static std::vector<std::uint8_t> save(const std::map<int, int> &marks, int in) {
    port_mod_save_begin();
    for (auto [map, mark] : marks) {
        PortModMapState state = state_of(mark);
        port_mod_save_put_map(map, &state);
    }
    if (in >= 0) {
        PortModPlace place = {in, {1.5f, -20.25f, 12345.678f}, {0.1f, -2.5f, 0.0f}};
        port_mod_save_put_place(&place);
    }
    port_mod_save_done();
    return section();
}

static PortModSectionState load(const std::vector<std::uint8_t> &bytes) {
    PortModSectionState state = port_mod_section_offer(bytes.data(), bytes.size());
    port_mod_save_take();
    return state;
}

static bool map_is(int map, int mark) {
    PortModMapState state;
    int there = port_mod_save_get_map(map, &state);
    return there == (mark != 0) && same(state, state_of(mark));
}

static void without_mods() {
    port_mod_save_new_game();
    check("a save without mods has no section", save({}, -1).empty());
    check("a save that had none reads as nothing", load({}) == PORT_MOD_SECTION_OK && save({}, -1).empty());
    check("and its exact state is this game's", port_mod_section_same_numbers());
}

static void round_trip() {
    PortModPlace place{};

    add_mod("keep", "The Keep");
    maps = {{60, "keep"}, {5, "keep"}};
    auto bytes = save({{60, 0x5A}, {5, 0xFF}}, 60);
    check("a section is written", bytes.size() > 20);
    port_mod_save_new_game();
    check("a new game has none of it", map_is(60, 0) && !port_mod_save_get_place(&place));
    check("read back", load(bytes) == PORT_MOD_SECTION_OK && map_is(60, 0x5A) && map_is(5, 0xFF));
    check("with the player's place to the bit",
          port_mod_save_get_place(&place) && place.map == 60 && place.position[0] == 1.5f &&
              place.position[1] == -20.25f && place.position[2] == 12345.678f && place.rotation[0] == 0.1f &&
              place.rotation[1] == -2.5f);
    check("its exact state is this game's", port_mod_section_same_numbers());
    check("a save in the disc's maps has no place",
          load(save({{60, 1}, {5, 1}}, -1)) == PORT_MOD_SECTION_OK && !port_mod_save_get_place(&place));
}

static void renumbered() {
    PortModPlace place{};

    maps = {{60, "keep"}};
    auto bytes = save({{60, 7}}, 60);
    // (a map's name is its folder's today: the same mod with another map at 60 as well shows it goes by name)
    maps = {{60, "other"}, {61, "keep"}};
    add_mod("other", "Other");
    load(bytes);
    check("another mod's map of that number has none of it", map_is(60, 0) && !port_mod_save_get_place(&place));
    check("and the exact state is another game's", !port_mod_section_same_numbers());
}

static void missing_mod() {
    port_mod_save_new_game();
    maps = {{60, "keep"}, {61, "cave"}};
    add_mod("cave", "Deep Cave");
    auto bytes = save({{60, 3}, {61, 4}}, 61);
    mods.erase("cave");
    maps.erase(61);
    check("a mod that is gone is told", load(bytes) == PORT_MOD_SECTION_MISSING &&
                                            std::string(port_mod_section_missing()) == "Deep Cave");
    PortModPlace place{};
    check("the player is where the image has them", !port_mod_save_get_place(&place));
    for (int i = 0; i < 3; i++)
        load(save({{60, 10 + i}}, -1));
    check("the others go on through three saves", map_is(60, 12));
    maps.clear();
    auto kept = save({}, -1);
    check("with no mod on at all it is still kept", !kept.empty());
    maps = {{60, "keep"}, {61, "cave"}};
    add_mod("cave", "Deep Cave");
    check("back on, its things are back", load(kept) == PORT_MOD_SECTION_OK && map_is(61, 4) && map_is(60, 12));
    mods["cave"].applied = 0;
    check("one turned off is missing too", load(kept) == PORT_MOD_SECTION_MISSING);
    mods["cave"].applied = 1;
}

static void unknown_kept() {
    ModSection made;
    made.set_map("keep/060", 60, state_of(9));
    auto bytes = made.bytes();
    // a newer Holyland's: the version changed
    bytes[8] = 2;
    check("a newer section is not read", load(bytes) == PORT_MOD_SECTION_UNREAD && map_is(60, 0));
    check("but written again byte for byte", save({{60, 1}}, 60) == bytes);
    check("and its exact state is not used", !port_mod_section_same_numbers());
    port_mod_save_new_game();
    check("a new game leaves it", save({}, -1).empty());
}

// every bit flipped, every length: read or refused, never worse (the sanitizers watch)
static void damaged() {
    port_mod_save_new_game();
    maps = {{60, "keep"}};
    const auto bytes = save({{60, 0x33}}, 60);
    int read = 0;
    for (std::size_t size = 0; size < bytes.size(); size++)
        read += ModSection::read({bytes.data(), size}).has_value();
    check("no part of one is taken for a whole", read == 0);
    std::mt19937 random(4);
    for (int i = 0; i < 20000; i++) {
        auto bad = bytes;
        for (unsigned n = 1 + random() % 4; n > 0; n--)
            bad[random() % bad.size()] = (std::uint8_t)random();
        load(bad);
        map_is(60, 0);
        save({{60, 1}}, 60);
    }
    check("damaged ones are read or refused", true);
    // whole, but the JSON says odd things
    ModSection odd;
    check("an empty one is empty", odd.empty() && ModSection::read(odd.bytes()).has_value());
}

int main() {
    without_mods();
    round_trip();
    renumbered();
    missing_mod();
    unknown_kept();
    damaged();
    std::printf("%d of %d checks failed\n", failed, checked);
    return failed != 0;
}

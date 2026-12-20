// The magic mods add and change (content.json's "magic" and "magic_changes", port/content.h): rows of param/magic.prm.
// The game has 256 rows and no room for more (fx_table): a mod's magic goes in one of the rows the disc leaves doing
// nothing, which nothing of the game's names (free_rows), and a mod's weapon casts it. The spells the player learns
// (rows 1 to 90) may be changed, not added to. No files and no game here: the file's bytes go in and come out. One
// thread at a time.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "param_fields.hpp"

namespace port::content {

using Bytes = std::vector<std::uint8_t>;
using Problem = std::function<void(const std::string &line)>;
// a name as the game writes it, its end mark and the rest of the room filled: into `room` bytes
using WriteName = std::function<void(const char *name, std::uint8_t *to, std::size_t room)>;

class Magics final {
public:
    static constexpr int kRows = 256;
    static std::span<const int> free_rows(); // the rows a mod's magic may have, in the order they are given

    // One mod's: its root's "magic" and "magic_changes", kept to build with; what is wrong told
    void add(const std::string &mod, const cJSON *root, const Problem &problem);

    bool empty() const { return magics_.empty() && changes_.empty(); }

    // magic.prm as the game will read it: the changes made, then the mods' rows, each a copy of the row it is like, then
    // its name and fields. False, with the file left as it was, when it is not the disc's.
    bool build(Bytes &magic_prm, const Names &names, const WriteName &write_name, const Problem &problem) const;

    int row(std::string_view name) const;  // "<mod>/<name>", or one of the game's by number; -1: there is none
    const char *name(int row) const;       // "<mod>/<name>" of a mod's, nullptr: not one
    const char *behaviour(int row) const;  // "<mod>/<path in its folder>" of its script, nullptr: none

private:
    struct Magic {
        std::string name, mod, behaviour;
        const cJSON *json; // (kept alive by the mod's root, which Content holds)
        int like;
    };
    struct Change {
        std::string mod;
        int row;
        const cJSON *json;
    };

    std::vector<Magic> magics_; // the first in the first free row, and so on
    std::vector<Change> changes_;
    std::map<std::string, int, std::less<>> rows_;
    std::map<int, std::string> behaviours_; // a changed row's
};

} // namespace port::content

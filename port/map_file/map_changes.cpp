#include "map_changes.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "cJSON.h"
#include "map_file.hpp"
#include "port/sha256.hpp"

namespace port::map {
namespace {

constexpr int kFormat = 1;
constexpr float kHiddenDown = 100000.0F; // y grows downward: far under any floor, over the same room as before
constexpr int kStartByScript = 2;        // an enemy's "start": not until the map's script starts it

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
using Record = std::pair<ListId, std::size_t>;
using Touched = std::map<Record, std::uint64_t>; // which mods changed each of the map's own records

// What is wrong with a changes file; empty: nothing
using Problem = std::string;

std::string name_of(ListId list, std::size_t index) {
    return std::string(list_info(list).name) + " " + std::to_string(index);
}

std::optional<std::size_t> whole_number(const char *text) {
    if (text == nullptr || *text == 0 || std::strlen(text) > 6 || std::strspn(text, "0123456789") != std::strlen(text)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::strtoul(text, nullptr, 10));
}

std::optional<std::size_t> whole_number(const cJSON *item) {
    if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > 65535 ||
        item->valuedouble != static_cast<double>(static_cast<int>(item->valuedouble))) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(item->valuedouble);
}

void set_if_there(MapFile &map, ListId list, std::size_t index, std::string_view name, double value) {
    if (const Field *field = field_named(list, name)) {
        field_set(map.record(list, index), *field, 0, value);
    }
}

Problem set_field(std::span<std::uint8_t> record, const Field &field, const cJSON *value) {
    if (field.count == 1) {
        return cJSON_IsNumber(value) && field_set(record, field, 0, value->valuedouble) ? "" : "a value it cannot hold";
    }
    if (!cJSON_IsArray(value) || cJSON_GetArraySize(value) != field.count) {
        return "wants " + std::to_string(field.count) + " numbers";
    }
    for (int i = 0; i < field.count; i++) {
        const cJSON *number = cJSON_GetArrayItem(value, i);
        if (!cJSON_IsNumber(number) || !field_set(record, field, static_cast<std::size_t>(i), number->valuedouble)) {
            return "a value it cannot hold";
        }
    }
    return "";
}

Problem set_fields(MapFile &map, ListId list, std::size_t index, const cJSON *fields, std::string_view but = "") {
    if (!cJSON_IsObject(fields)) {
        return name_of(list, index) + " is not an object of fields";
    }
    const cJSON *value = nullptr;
    cJSON_ArrayForEach(value, fields) {
        const std::string_view name = value->string;
        if (name == but) {
            continue;
        }
        const Field *field = field_named(list, name);
        if (field == nullptr || !field->editable) {
            return name_of(list, index) + " has no field \"" + std::string(name) + "\" to change";
        }
        if (const Problem problem = set_field(map.record(list, index), *field, value); !problem.empty()) {
            return name_of(list, index) + ", " + std::string(name) + ": " + problem;
        }
    }
    return "";
}

// Puts a record where and how the game never shows it. Its models stay in use: the game's loader only steps over a
// model that some object uses (Map_BuildModels).
void hide(MapFile &map, ListId list, std::size_t index) {
    const Field &position = *field_named(list, "position");
    const std::span<std::uint8_t> record = map.record(list, index);
    field_set(record, position, 1, field_get(record, position, 1) + kHiddenDown); // (for a save that has it active)
    set_if_there(map, list, index, "starts_off", 1);
    set_if_there(map, list, index, "chance", 0);
    set_if_there(map, list, index, "start", kStartByScript);
    set_if_there(map, list, index, "respawn_distance", 1); // (0 would be the game's usual distance)
}

// A number no record of the list has, from the highest down. 0 (objects: none) when the game looks up the first of them.
std::uint8_t free_id(const MapFile &map, ListId list) {
    std::array<bool, 256> used{};
    const Field &id = *field_named(list, "id");
    for (std::size_t i = 0; i < map.count(list); i++) {
        used[static_cast<std::size_t>(field_get(map.record(list, i), id))] = true;
    }
    for (std::size_t i = 255; i > 0 && list != ListId::objects; i--) {
        if (!used[i]) {
            return static_cast<std::uint8_t>(i);
        }
    }
    return 0;
}

Problem add(MapFile &map, ListId list, std::size_t original, const cJSON *entry) {
    const auto of = whole_number(cJSON_GetObjectItemCaseSensitive(entry, "copy_of"));
    if (!of || *of >= original) {
        return "added " + std::string(list_info(list).name) + ": \"copy_of\" names none of the map's";
    }
    if (map.count(list) >= list_info(list).room) {
        return "more than the game's " + std::to_string(list_info(list).room) + " " + std::string(list_info(list).name);
    }
    const std::uint8_t id = free_id(map, list);
    const std::size_t index = map.add_copy(list, *of);
    set_if_there(map, list, index, "id", id);
    for (const Field &field : list_info(list).fields) {
        if (field.name.ends_with("_script")) {
            field_set(map.record(list, index), field, 0, 0);
        }
    }
    return set_fields(map, list, index, entry, "copy_of");
}

using EachList = Problem (*)(MapFile &, const MapFile &, ListId, const cJSON *, Touched &, std::uint64_t);

// `each` for every list named in a part of the file ("changed")
Problem for_lists(MapFile &map, const MapFile &original, const cJSON *part, EachList each, Touched &touched,
                  std::uint64_t mod) {
    const cJSON *entries = nullptr;
    cJSON_ArrayForEach(entries, part) {
        const auto list = entries->string != nullptr ? list_named(entries->string) : std::nullopt;
        if (!list) {
            return "it has no list \"" + std::string(entries->string != nullptr ? entries->string : "") + "\"";
        }
        if (const Problem problem = each(map, original, *list, entries, touched, mod); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

Problem change_all(MapFile &map, const MapFile &original, ListId list, const cJSON *entries, Touched &touched,
                   std::uint64_t mod) {
    const cJSON *fields = nullptr;
    cJSON_ArrayForEach(fields, entries) {
        const auto index = whole_number(fields->string);
        if (!index || *index >= original.count(list)) {
            return "the map has no " + std::string(list_info(list).name) + " \"" +
                   (fields->string != nullptr ? fields->string : "") + "\"";
        }
        touched[{list, *index}] |= mod;
        if (const Problem problem = set_fields(map, list, *index, fields); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

Problem remove_all(MapFile &map, const MapFile &original, ListId list, const cJSON *entries, Touched &touched,
                   std::uint64_t mod) {
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, entries) {
        const auto index = whole_number(entry);
        if (!list_info(list).grows || !index || *index >= original.count(list)) {
            return "removed " + std::string(list_info(list).name) + ": not one of the map's that can be removed";
        }
        touched[{list, *index}] |= mod;
        hide(map, list, *index);
    }
    return "";
}

Problem add_all(MapFile &map, const MapFile &original, ListId list, const cJSON *entries, Touched &, std::uint64_t) {
    if (!list_info(list).grows) {
        return "nothing can be added to " + std::string(list_info(list).name);
    }
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, entries) {
        if (const Problem problem = add(map, list, original.count(list), entry); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

Problem apply(MapFile &map, const MapFile &original, const std::string &fingerprint, const MapChanges &changes,
              Touched &touched, std::uint64_t mod) {
    const Json root(cJSON_ParseWithLength(changes.json, changes.size), &cJSON_Delete);
    const cJSON *made_from = cJSON_GetObjectItemCaseSensitive(root.get(), "made_from");
    const auto format = whole_number(cJSON_GetObjectItemCaseSensitive(root.get(), "format"));

    if (!cJSON_IsObject(root.get())) {
        return "not valid JSON";
    }
    if (format != kFormat) {
        return "made for another Holyland (its \"format\" is not " + std::to_string(kFormat) + ")";
    }
    if (!cJSON_IsString(made_from) || fingerprint != made_from->valuestring) {
        return "made from another copy of this map";
    }
    constexpr std::array<std::pair<const char *, EachList>, 3> kParts = {
        {{"changed", change_all}, {"removed", remove_all}, {"added", add_all}}};
    for (const auto &[name, each] : kParts) {
        const cJSON *part = cJSON_GetObjectItemCaseSensitive(root.get(), name);
        if (const Problem problem = for_lists(map, original, part, each, touched, mod); !problem.empty()) {
            return problem;
        }
    }
    if (map.work_bytes() > MapFile::kWorkRoom) {
        return "more than the game has memory for";
    }
    return "";
}

std::string fingerprint_of(std::span<const std::uint8_t> bytes) {
    Sha256Hasher hasher;
    hasher.add({reinterpret_cast<const char *>(bytes.data()), bytes.size()});
    return to_hex(hasher.finish());
}

// Which earlier mods changed what `mod` did
std::uint64_t replaced_by(const Touched &before, const Touched &after, std::uint64_t mod) {
    std::uint64_t replaced = 0;
    for (const auto &[record, mods] : after) {
        const auto earlier = before.find(record);
        if ((mods & mod) != 0 && earlier != before.end()) {
            replaced |= earlier->second;
        }
    }
    return replaced;
}

} // namespace
} // namespace port::map

unsigned char *map_changes_apply(const unsigned char *map, size_t size, MapChanges *changes, int count,
                                 size_t *out_size) {
    using namespace port::map;
    const std::span<const std::uint8_t> bytes(map, size);
    std::string error;
    const auto original = MapFile::read(bytes, &error);

    if (!original) {
        std::fprintf(stderr, "[mods] the map cannot be changed: %s\n", error.c_str());
        return nullptr;
    }
    const std::string fingerprint = fingerprint_of(bytes);
    MapFile changed = *original;
    Touched touched;
    bool any = false;
    for (int i = 0; i < count && i < MAP_CHANGES_MAX; i++) {
        MapFile with = changed;
        Touched touched_with = touched;
        const std::uint64_t mod = std::uint64_t{1} << i;
        const Problem problem = apply(with, *original, fingerprint, changes[i], touched_with, mod);
        changes[i].applied = problem.empty();
        changes[i].replaces = 0;
        if (!problem.empty()) {
            std::fprintf(stderr, "[mods]   %s: its map changes are left out: %s\n", changes[i].mod, problem.c_str());
            continue;
        }
        changes[i].replaces = replaced_by(touched, touched_with, mod);
        changed = std::move(with);
        touched = std::move(touched_with);
        any = true;
    }
    if (!any) {
        return nullptr;
    }
    const std::vector<std::uint8_t> file = changed.write();
    auto *out = static_cast<unsigned char *>(std::malloc(file.size())); // (for mods.c, in C)
    if (out != nullptr) {
        std::memcpy(out, file.data(), file.size());
        *out_size = file.size();
    }
    return out;
}

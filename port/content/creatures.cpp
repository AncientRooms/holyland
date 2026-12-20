#include "creatures.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace port::content {
namespace {

constexpr std::size_t kRecord = 0x450;
constexpr std::size_t kDiscRecords = static_cast<std::size_t>(Creatures::kDiscKinds) * kRecord;
// (decomp: EntityParams.anim_effect_offsets and anim_sound_offsets) offsets from the file's start, by animation
constexpr std::size_t kOffsetLists[] = {0x130, 0x1B0};
constexpr std::size_t kOffsetsInList = 0x20;

const cJSON *get(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

int disc_kind(std::string_view text) {
    int number = -1;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size() && number >= 0 && number < Creatures::kDiscKinds
               ? number
               : -1;
}

std::int32_t get32(const std::uint8_t *at) {
    std::uint32_t value = 0;
    std::memcpy(&value, at, sizeof(value));
    return static_cast<std::int32_t>(value);
}

void put32(std::uint8_t *at, std::int32_t value) {
    std::memcpy(at, &value, sizeof(value));
}

// What follows the disc's records, as far as the records say: false when one points outside the file
bool offsets_fit(const Bytes &file) {
    for (std::size_t record = 0; record < kDiscRecords; record += kRecord) {
        for (const std::size_t list : kOffsetLists) {
            for (std::size_t i = 0; i < kOffsetsInList; i++) {
                const std::int32_t offset = get32(file.data() + record + list + i * 4);
                if (offset != 0 && (offset < static_cast<std::int32_t>(kDiscRecords) ||
                                    static_cast<std::size_t>(offset) >= file.size())) {
                    return false;
                }
            }
        }
    }
    return true;
}

// The items a mod's file names: any by "<mod>/<name>" or number, its own by name alone too
struct ItemsOfMod final : Names {
    ItemsOfMod(const Names &all, const std::string &mod) : all(all), mod(mod) {}
    int number(std::string_view name) const override {
        const int found = all.number(name);
        return found >= 0 ? found : all.number(mod + "/" + std::string(name));
    }
    int magic(std::string_view name) const override {
        const int found = all.magic(name);
        return found >= 0 ? found : all.magic(mod + "/" + std::string(name));
    }
    const Names &all;
    const std::string &mod;
};

} // namespace

void Creatures::add(const std::string &mod, const cJSON *root, const Problem &problem) {
    std::vector<const cJSON *> own;
    for (const cJSON *json = get(root, "creatures") ? get(root, "creatures")->child : nullptr; json != nullptr;
         json = json->next) {
        own.push_back(json);
    }
    std::sort(own.begin(), own.end(), [](const cJSON *a, const cJSON *b) { return std::strcmp(a->string, b->string) < 0; });
    for (const cJSON *json : own) {
        const std::string name = mod + "/" + json->string;
        const cJSON *like = get(json, "like");
        const cJSON *behaviour = get(json, "behaviour");
        const char *wrong = !cJSON_IsObject(json) || !good_name(json->string) ? "its name is not small letters, digits and _"
                            : !cJSON_IsNumber(like) || like->valueint < 0 || like->valueint >= kDiscKinds
                                ? "\"like\" is not one of the game's creatures, 0 to 255"
                            : numbers_.contains(name) ? "there are two of that name"
                            : behaviour != nullptr && (!cJSON_IsString(behaviour) || !script_path(behaviour->valuestring))
                                ? "\"behaviour\" is not a script's path in the mod's folder"
                                : nullptr;
        if (wrong != nullptr) {
            problem(name + " is left out: " + wrong);
            continue;
        }
        numbers_[name] = limit();
        kinds_.push_back({name, mod, behaviour != nullptr ? mod + "/" + behaviour->valuestring : "", json, like->valueint});
    }
    for (const cJSON *json = get(root, "creature_changes") ? get(root, "creature_changes")->child : nullptr;
         json != nullptr; json = json->next) {
        const int kind = disc_kind(json->string);
        if (kind < 0 || !cJSON_IsObject(json)) {
            problem(mod + ": creature_changes \"" + json->string + "\" is left out: it is not one of the game's creatures, 0 to 255");
            continue;
        }
        changes_.push_back({mod, kind, json});
        const cJSON *behaviour = get(json, "behaviour");
        if (cJSON_IsString(behaviour) && script_path(behaviour->valuestring)) {
            behaviours_[kind] = mod + "/" + behaviour->valuestring; // (a later mod's has the last word)
        } else if (behaviour != nullptr) {
            problem(mod + ": creature " + json->string + "'s behaviour is left out: it is not a script's path in the mod's folder");
        }
    }
}

void Creatures::set_fields(const std::string &what, const std::string &mod, const cJSON *json, const Names &items,
                           std::uint8_t *record, const Problem &problem) const {
    const ItemsOfMod names(items, mod);
    for (const cJSON *value = json->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        if (name == "like" || name == "behaviour" || name == "name") {
            continue;
        }
        const auto fields = creature_fields();
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
        if (field == fields.end()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: a creature has no such field");
            continue;
        }
        if (const std::string wrong = set_field(*field, value, names, std::span(record, kRecord)); !wrong.empty()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: " + wrong);
        }
    }
}

bool Creatures::build(Bytes &chr_prm, const Names &items, const Problem &problem) {
    if (empty()) {
        return true;
    }
    if (chr_prm.size() < kDiscRecords || !offsets_fit(chr_prm)) {
        problem("the mods' creatures are left out: param/chr.prm is not the one they are made for");
        return false;
    }
    const std::size_t added = kinds_.size() * kRecord;
    if (chr_prm.size() + added > kRoom) {
        problem("the mods' creatures are left out: there are more than the game has room for (" +
                std::to_string((kRoom - chr_prm.size()) / kRecord) + ")");
        return false;
    }
    Bytes out(chr_prm.begin(), chr_prm.begin() + kDiscRecords);
    for (const Change &change : changes_) { // (first: a kind like a changed one is like it as the game has it now)
        set_fields(change.mod + ": creature " + std::to_string(change.kind), change.mod, change.json, items,
                   out.data() + static_cast<std::size_t>(change.kind) * kRecord, problem);
    }
    for (const Kind &kind : kinds_) {
        const std::size_t at = out.size();
        out.insert(out.end(), out.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(kind.like) * kRecord),
                   out.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(kind.like + 1) * kRecord));
        set_fields(kind.name, kind.mod, kind.json, items, out.data() + at, problem);
    }
    out.insert(out.end(), chr_prm.begin() + kDiscRecords, chr_prm.end());
    // every record's offsets into what followed the disc's records, now that it is `added` further on
    for (std::size_t record = 0; record < static_cast<std::size_t>(limit()) * kRecord; record += kRecord) {
        for (const std::size_t list : kOffsetLists) {
            for (std::size_t i = 0; i < kOffsetsInList; i++) {
                std::uint8_t *at = out.data() + record + list + i * 4;
                if (const std::int32_t offset = get32(at); offset != 0) {
                    put32(at, offset + static_cast<std::int32_t>(added));
                }
            }
        }
    }
    chr_prm = std::move(out);
    return true;
}

int Creatures::number(std::string_view name) const {
    const auto found = numbers_.find(name);
    return found != numbers_.end() ? found->second : -1;
}

const char *Creatures::name(int kind) const {
    return kind >= kDiscKinds && kind < limit() ? kinds_[static_cast<std::size_t>(kind - kDiscKinds)].name.c_str() : nullptr;
}

const char *Creatures::behaviour(int kind) const {
    if (kind >= kDiscKinds && kind < limit()) {
        const std::string &path = kinds_[static_cast<std::size_t>(kind - kDiscKinds)].behaviour;
        return path.empty() ? nullptr : path.c_str();
    }
    const auto found = behaviours_.find(kind);
    return found != behaviours_.end() ? found->second.c_str() : nullptr;
}

} // namespace port::content

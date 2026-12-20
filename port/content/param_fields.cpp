#include "param_fields.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace port::content {
namespace {

using Is = ParamField::Is;

constexpr TableInfo kTables[] = {
    {"param/item_nam.prm", 0x40, 0, 380},
    {"param/item_cmn.prm", 0x20, 0, 150},
    {"param/item_wpn.prm", 0x90, 150, 70},
    {"param/item_pct.prm", 0x40, 220, 160},
    {"param/chr.prm", 0x450, 0, 256}, // (after the records, data they point into: creatures.cpp)
};

// (decomp: GameDefinition, LevelDef, ItemCommonDef, PlayerItemDef, LevelRecordDef)
constexpr ParamField kFields[] = {
    // every item
    {.name = "weight", .table = ParamTable::name, .offset = 0x33, .is = Is::byte, .scale = 10, .most = 255}, // kilograms
    {.name = "upgrade_minutes", .table = ParamTable::name, .offset = 0x36, .is = Is::byte, .most = 255},
    {.name = "experience_per_level", .table = ParamTable::name, .offset = 0x37, .is = Is::byte, .most = 255},
    {.name = "starting_level", .table = ParamTable::name, .offset = 0x3C, .is = Is::byte, .least = 1, .most = 100}, // percent
    // what is carried
    {.name = "use", .table = ParamTable::carried, .offset = 0x00, .is = Is::byte, .most = 8}, // ItemCommonDef.type
    {.name = "after_use", .table = ParamTable::carried, .offset = 0x01, .is = Is::bits, .most = 2, .shift = 4, .width = 4}, // 0 gone, 1 kept, 2 turns_into
    {.name = "turns_into", .table = ParamTable::carried, .offset = 0x02, .is = Is::item},
    {.name = "hp_heal", .table = ParamTable::carried, .offset = 0x04, .is = Is::number},
    {.name = "mp_heal", .table = ParamTable::carried, .offset = 0x06, .is = Is::number},
    {.name = "cures", .table = ParamTable::carried, .offset = 0x08, .is = Is::number, .most = 63}, // a bit per ailment
    {.name = "not_usable", .table = ParamTable::carried, .offset = 0x0E, .is = Is::bits, .most = 1, .shift = 0, .width = 1},
    {.name = "only_one", .table = ParamTable::carried, .offset = 0x0E, .is = Is::bits, .most = 1, .shift = 1, .width = 1},
    // a weapon: slash, strike, stab, fire, earth, wind, water, light, dark
    {.name = "attack", .table = ParamTable::weapon, .offset = 0x00, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "attack_level_2", .table = ParamTable::weapon, .offset = 0x12, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "attack_level_3", .table = ParamTable::weapon, .offset = 0x24, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "ailments", .table = ParamTable::weapon, .offset = 0x36, .is = Is::number, .count = 6, .most = 100},
    {.name = "magic", .table = ParamTable::weapon, .offset = 0x42, .is = Is::number},
    {.name = "magic_frame", .table = ParamTable::weapon, .offset = 0x44, .is = Is::number},
    {.name = "magic_power", .table = ParamTable::weapon, .offset = 0x8A, .is = Is::number},
    {.name = "magic_magic", .table = ParamTable::weapon, .offset = 0x8C, .is = Is::number},
    {.name = "second_magic", .table = ParamTable::weapon, .offset = 0x52, .is = Is::number},
    {.name = "second_magic_frame", .table = ParamTable::weapon, .offset = 0x54, .is = Is::number},
    {.name = "ammunition", .table = ParamTable::weapon, .offset = 0x62, .is = Is::byte, .most = 149}, // one of the game's items
    {.name = "handling", .table = ParamTable::weapon, .offset = 0x63, .is = Is::byte, .most = 2}, // one hand, two, a bow
    {.name = "weapon_bonuses", .table = ParamTable::weapon, .offset = 0x64, .is = Is::byte, .count = 2, .most = 11},
    {.name = "weapon_bonus_amounts", .table = ParamTable::weapon, .offset = 0x66, .is = Is::byte, .count = 2, .most = 255},
    {.name = "length", .table = ParamTable::weapon, .offset = 0x68, .is = Is::number}, // centimetres, as the shops show it
    {.name = "arc_up_down", .table = ParamTable::weapon, .offset = 0x6C, .is = Is::real, .most = 360}, // degrees
    {.name = "arc_sideways", .table = ParamTable::weapon, .offset = 0x70, .is = Is::real, .most = 360},
    {.name = "reach", .table = ParamTable::weapon, .offset = 0x74, .is = Is::real, .most = 10000}, // centimetres, and 100 more
    {.name = "damage_to_objects", .table = ParamTable::weapon, .offset = 0x7F, .is = Is::byte, .most = 255},
    {.name = "double_hit", .table = ParamTable::weapon, .offset = 0x86, .is = Is::byte, .most = 100}, // percent
    // what is worn
    {.name = "defence", .table = ParamTable::worn, .offset = 0x00, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "ailment_defence", .table = ParamTable::worn, .offset = 0x12, .is = Is::number, .count = 6, .most = 100},
    {.name = "bonuses", .table = ParamTable::worn, .offset = 0x1F, .is = Is::byte, .count = 2, .most = 11},
    {.name = "bonus_amounts", .table = ParamTable::worn, .offset = 0x21, .is = Is::byte, .count = 2, .most = 255},
};

// (decomp: EntityParams, entity/entity.h)
constexpr ParamField kCreatureFields[] = {
    {.name = "hit_points", .table = ParamTable::creature, .offset = 0x0A, .is = Is::number, .least = 1},
    {.name = "experience", .table = ParamTable::creature, .offset = 0x0E, .is = Is::number},
    {.name = "gold", .table = ParamTable::creature, .offset = 0x230, .is = Is::number}, // half for sure, the rest by chance
    {.name = "drop", .table = ParamTable::creature, .offset = 0x232, .is = Is::item},
    {.name = "drop_chance", .table = ParamTable::creature, .offset = 0x236, .is = Is::byte, .most = 100}, // percent
    {.name = "second_drop", .table = ParamTable::creature, .offset = 0x234, .is = Is::item}, // when the first's roll fails
    {.name = "second_drop_chance", .table = ParamTable::creature, .offset = 0x237, .is = Is::byte, .most = 100},
    // slash, strike, stab, fire, earth, wind, water, light, dark: 100 and up, immune
    {.name = "resistances", .table = ParamTable::creature, .offset = 0xD4, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "physical_defence", .table = ParamTable::creature, .offset = 0xE6, .is = Is::number, .most = 999},
    {.name = "magic_defence", .table = ParamTable::creature, .offset = 0xE8, .is = Is::number, .most = 999},
    {.name = "ailment_defence", .table = ParamTable::creature, .offset = 0xEA, .is = Is::byte, .count = 4, .most = 100}, // percent
    {.name = "critical_defence", .table = ParamTable::creature, .offset = 0xC9, .is = Is::byte, .most = 100},
    {.name = "dodge_chance", .table = ParamTable::creature, .offset = 0xCA, .is = Is::byte, .most = 255}, // out of 500
    {.name = "guard_chance", .table = ParamTable::creature, .offset = 0xCB, .is = Is::byte, .most = 255},
    {.name = "attack_delay", .table = ParamTable::creature, .offset = 0xC8, .is = Is::byte, .most = 255}, // frames
    {.name = "speed", .table = ParamTable::creature, .offset = 0x54, .is = Is::real, .most = 1000},
    {.name = "turn_speed", .table = ParamTable::creature, .offset = 0x5C, .is = Is::real, .most = 1000},
    {.name = "size", .table = ParamTable::creature, .offset = 0xD2, .is = Is::byte, .least = 10, .most = 255}, // percent
};

void put16(std::uint8_t *at, unsigned value) {
    at[0] = static_cast<std::uint8_t>(value);
    at[1] = static_cast<std::uint8_t>(value >> 8);
}

void put(const ParamField &field, std::uint8_t *at, double value) {
    const long whole = std::lround(value);
    switch (field.is) {
    case Is::byte:
        *at = static_cast<std::uint8_t>(whole);
        break;
    case Is::number:
    case Is::signed_number:
    case Is::item:
        put16(at, static_cast<unsigned>(whole) & 0xFFFF);
        break;
    case Is::real: {
        const auto real = static_cast<float>(value);
        std::uint32_t bits = 0;
        std::memcpy(&bits, &real, sizeof(bits));
        put16(at, bits & 0xFFFF);
        put16(at + 2, bits >> 16);
        break;
    }
    case Is::bits: {
        const unsigned mask = ((1u << field.width) - 1) << field.shift;
        *at = static_cast<std::uint8_t>((*at & ~mask) | (static_cast<unsigned>(whole) << field.shift & mask));
        break;
    }
    }
}

std::size_t size_of(Is is) {
    return is == Is::real ? 4 : is == Is::byte || is == Is::bits ? 1 : 2;
}

} // namespace

const TableInfo &table_info(ParamTable table) {
    return kTables[static_cast<std::size_t>(table)];
}

ParamTable table_of(int disc_item) {
    if (disc_item >= table_info(ParamTable::worn).first_item) {
        return ParamTable::worn;
    }
    return disc_item >= table_info(ParamTable::weapon).first_item ? ParamTable::weapon : ParamTable::carried;
}

std::span<const ParamField> item_fields() {
    return kFields;
}

std::span<const ParamField> creature_fields() {
    return kCreatureFields;
}

bool good_name(std::string_view name) {
    constexpr std::size_t kMostName = 48;
    return !name.empty() && name.size() <= kMostName && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    }) && !std::all_of(name.begin(), name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool script_path(std::string_view path) {
    return path.size() > 3 && path.size() < 200 && path.ends_with(".gd") && path.front() != '/' &&
           path.find('\\') == path.npos && path.find(':') == path.npos && path.find("..") == path.npos;
}

std::string set_field(const ParamField &field, const cJSON *value, const ItemNames &names, std::span<std::uint8_t> record) {
    const std::size_t size = size_of(field.is);
    if (field.offset + size * static_cast<std::size_t>(field.count) > record.size()) {
        return "the item has no such field";
    }
    if (field.is == Is::item && cJSON_IsNull(value)) { // (none)
        put(field, record.data() + field.offset, 0xFFFF);
        return "";
    }
    if (field.is == Is::item) {
        const int item = cJSON_IsString(value) ? names.number(value->valuestring)
                         : cJSON_IsNumber(value) ? names.number(std::to_string(value->valueint)) : -1;
        if (item < 0) {
            return "there is no such item";
        }
        put(field, record.data() + field.offset, item);
        return "";
    }
    if (field.count > 1 && (!cJSON_IsArray(value) || cJSON_GetArraySize(value) != field.count)) {
        return "it is a list of " + std::to_string(field.count) + " numbers";
    }
    for (int i = 0; i < field.count; i++) {
        const cJSON *one = field.count > 1 ? cJSON_GetArrayItem(value, i) : value;
        const double given = cJSON_IsBool(one) ? (cJSON_IsTrue(one) ? 1 : 0) : cJSON_IsNumber(one) ? one->valuedouble : NAN;
        const double number = given * field.scale;
        if (!(number >= field.least && number <= field.most)) { // (NaN too)
            char range[64];
            std::snprintf(range, sizeof(range), "it goes from %g to %g", field.least / field.scale, field.most / field.scale);
            return range;
        }
        put(field, record.data() + field.offset + size * static_cast<std::size_t>(i), number);
    }
    return "";
}

} // namespace port::content

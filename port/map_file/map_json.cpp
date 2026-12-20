#include "map_json.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <span>

namespace port::map {
namespace {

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

} // namespace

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

Problem set_fields(MapFile &map, ListId list, std::size_t index, const cJSON *fields,
                   std::initializer_list<std::string_view> passed_over) {
    if (!cJSON_IsObject(fields)) {
        return name_of(list, index) + " is not an object of fields";
    }
    const cJSON *value = nullptr;
    cJSON_ArrayForEach(value, fields) {
        const std::string_view name = value->string;
        if (std::find(passed_over.begin(), passed_over.end(), name) != passed_over.end()) {
            continue;
        }
        const Field *field = field_named(list, name);
        if (field == nullptr || !field->editable) {
            return name_of(list, index) + " has no field \"" + std::string(name) + "\" to change";
        }
        if (const Problem problem = set_field(map.record(list, index), *field, value); !problem.empty()) {
            return name_of(list, index) + ", " + std::string(name) + ": " + problem;
        }
        if (name == "position") {
            set_if_there(map, list, index, "shown_from", 0); // (the rooms that saw it where it was)
        }
    }
    return "";
}

} // namespace port::map

// The fields content.json may give an item (port/content.h): what each is called there and where it lies in the game's
// tables. A new field is a new row. No state: any thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "cJSON.h"

namespace port::content {

// The game's item tables, as their files in the archive have them, a record per item
enum class ItemTable { name, carried, weapon, worn };

struct TableInfo {
    const char *member;
    std::size_t record_size;
    int first_item; // whose record is the table's first
    int disc_rows;
};
const TableInfo &table_info(ItemTable table);

// The one of `carried`, `weapon` and `worn` that the game's item `item` (0 to 379) has a record in
ItemTable table_of(int disc_item);

struct ItemField {
    const char *name;
    ItemTable table;
    std::size_t offset;
    enum class Is { byte, number, signed_number, real, bits, item } is;
    int count = 1;           // numbers in a list, one after the other
    double scale = 1;        // the game's number is this times the file's
    double least = 0, most = 65535;
    unsigned shift = 0, width = 8; // Is::bits: of the byte at offset
};
std::span<const ItemField> item_fields();

// Finds an item's number by what a file calls it; -1: there is none
struct ItemNames {
    virtual int number(std::string_view name) const = 0;

protected:
    ~ItemNames() = default;
};

// Puts `value` into an item's record of the field's table; "" when done, else what is wrong with it
std::string set_field(const ItemField &field, const cJSON *value, const ItemNames &names, std::span<std::uint8_t> record);

} // namespace port::content

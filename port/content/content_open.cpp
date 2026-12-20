#include "content_open.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

#include "content.hpp"

namespace {

using namespace port::content;

struct Open {
    Content content;
    int problems = 0;
};

Open &open() {
    static Open all;
    return all;
}

void tell(const std::string &line) {
    std::fprintf(stderr, "[mods] %s\n", line.c_str());
    open().problems++;
}

constexpr ItemTable kTables[] = {ItemTable::name, ItemTable::carried, ItemTable::weapon, ItemTable::worn};

bool read_tables(const ContentGame &game, std::array<Bytes, 4> &tables) {
    for (const ItemTable table : kTables) {
        std::uint32_t size = 0;
        const std::unique_ptr<unsigned char, decltype(&std::free)> data(game.read_member(table_info(table).member, &size), std::free);
        if (data == nullptr) {
            return false;
        }
        tables[static_cast<std::size_t>(table)].assign(data.get(), data.get() + size);
    }
    return true;
}

} // namespace

int content_add(const char *mod, const char *json, size_t size) {
    return open().content.add(mod, {json, size}, Tools{{}, {}, tell}) ? 1 : 0;
}

int content_build(const ContentGame *game) {
    Open &all = open();
    if (all.content.empty()) {
        return all.problems;
    }
    std::array<Bytes, 4> tables;
    if (!read_tables(*game, tables)) {
        tell("content.json is left out: the disc's item tables could not be read");
        return all.problems;
    }
    all.content.build(tables, Tools{game->add_message, game->write_name, tell});
    for (const ItemTable table : kTables) {
        const Bytes &bytes = tables[static_cast<std::size_t>(table)];
        if (!game->replace_member(table_info(table).member, bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
            tell(std::string(table_info(table).member) + " could not be replaced: the mods' items are not right");
        }
    }
    std::fprintf(stderr, "[mods] %d items added to the game's\n", all.content.limit() - PORT_CONTENT_DISC_ITEMS);
    return all.problems;
}

int port_content_item_limit(void) {
    return open().content.limit();
}

int port_content_item_like(int item) {
    return open().content.like(item);
}

int port_content_item_text(int item) {
    return open().content.text(item);
}

const char *port_content_item_name(int item) {
    return open().content.name(item);
}

int port_content_item_number(const char *name) {
    return open().content.number(name);
}

int port_content_shop_lines(const PortShopLine **lines) {
    const auto &all = open().content.shop_lines();
    *lines = all.data();
    return static_cast<int>(all.size());
}

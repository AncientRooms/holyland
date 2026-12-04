#include <string.h>
#include <stdlib.h>
#include "common.h"
#include "core/game.h"
#include "map/map.h"
#include "player/player.h"
#include "ui/menu.h"
#include "port/data_editor.h"

extern MapSlot map_slots[2];
extern int current_map_slot;
extern PlayerItemDef weapon_defs[70];
extern LevelRecordDef worn_defs[160];
extern LevelRecord weapon_level_records[70];
extern LevelRecord worn_item_level_records[160];
extern ItemCommonDef item_common_defs[150];
extern TradeValue trade_values_1[], trade_values_2[], trade_values_3[];
extern TradeValue trade_values_4[], trade_values_5[], trade_values_6[];
extern u8 trade_stock_1[], trade_stock_2[], trade_stock_3[], trade_stock_4[], trade_stock_5[];
extern u8 spell_levels[6][5];
extern u16 spell_experience[6][5];
void Player_RecomputeStats(void);

static PlayerLevelStep level_edits[100];
static u8 level_changed[100];
static u8 *original_rows[6];
static u8 *row_touched[6];
static u8 original_stock[5][380];
static u8 stock_touched[5][380];
static u8 spell_touched[30], spell_original_level[30];
static u16 spell_original_experience[30];
extern const PlayerLevelStep player_level_steps[100];

int port_data_ready(void) { return map_slots[current_map_slot & 1].loaded != 0; }
int port_spell_status_get(int id, int *level, int *experience) {
    if (!port_data_ready() || id < 0 || id >= 30 || !level || !experience) return 0;
    *level = spell_levels[id / 5][id % 5];
    *experience = spell_experience[id / 5][id % 5];
    return 1;
}
int port_spell_status_set(int id, int level, int experience) {
    if (!port_data_ready() || id < 0 || id >= 30 || level < 0 || level > 3 ||
        experience < 0 || experience > 65535) return 0;
    if (!spell_touched[id]) {
        spell_original_level[id] = spell_levels[id / 5][id % 5];
        spell_original_experience[id] = spell_experience[id / 5][id % 5];
        spell_touched[id] = 1;
    }
    spell_levels[id / 5][id % 5] = (u8)level;
    spell_experience[id / 5][id % 5] = (u16)experience;
    return 1;
}
int port_spell_status_reset(int id) {
    if (!port_data_ready() || id < 0 || id >= 30 || !spell_touched[id]) return 0;
    spell_levels[id / 5][id % 5] = spell_original_level[id];
    spell_experience[id / 5][id % 5] = spell_original_experience[id];
    spell_touched[id] = 0;
    return 1;
}
int port_spell_status_reset_all(void) {
    int id, restored = 0;
    for (id = 0; id < 30; ++id) restored += port_spell_status_reset(id);
    return restored;
}
int port_data_count(int kind) {
    switch (kind) {
    case PORT_DATA_LEVEL: return 100;
    case PORT_DATA_WEAPON: return 70;
    case PORT_DATA_WORN: return 160;
    case PORT_DATA_EQUIPMENT_STATUS: return 230;
    case PORT_DATA_ITEM: return 150;
    case PORT_DATA_MERCHANT: return 6 * 380;
    default: return 0;
    }
}
int port_data_size(int kind) {
    switch (kind) {
    case PORT_DATA_LEVEL: return sizeof(PlayerLevelStep);
    case PORT_DATA_WEAPON: return sizeof(PlayerItemDef);
    case PORT_DATA_WORN: return sizeof(LevelRecordDef);
    case PORT_DATA_EQUIPMENT_STATUS: return sizeof(LevelRecord);
    case PORT_DATA_ITEM: return sizeof(ItemCommonDef);
    case PORT_DATA_MERCHANT: return sizeof(TradeValue);
    default: return 0;
    }
}
static u8 *row(int kind, int record) {
    static TradeValue *const prices[] = {trade_values_1, trade_values_2, trade_values_3,
                                         trade_values_4, trade_values_5, trade_values_6};
    if (!port_data_ready() || record < 0 || record >= port_data_count(kind)) return 0;
    switch (kind) {
    case PORT_DATA_LEVEL:
        if (!level_changed[record]) return (u8 *)&player_level_steps[record];
        return (u8 *)&level_edits[record];
    case PORT_DATA_WEAPON: return (u8 *)&weapon_defs[record];
    case PORT_DATA_WORN: return (u8 *)&worn_defs[record];
    case PORT_DATA_EQUIPMENT_STATUS:
        return record < 70 ? (u8 *)&weapon_level_records[record] : (u8 *)&worn_item_level_records[record - 70];
    case PORT_DATA_ITEM: return (u8 *)&item_common_defs[record];
    case PORT_DATA_MERCHANT: return (u8 *)&prices[record / 380][record % 380];
    default: return 0;
    }
}
static int remember_row(int kind, int record) {
    int count = port_data_count(kind), size = port_data_size(kind);
    u8 *p;
    if (!original_rows[kind]) {
        original_rows[kind] = (u8 *)malloc((size_t)count * size);
        row_touched[kind] = (u8 *)calloc((size_t)count, 1);
        if (!original_rows[kind] || !row_touched[kind]) return 0;
    }
    if (row_touched[kind][record]) return 1;
    p = row(kind, record);
    if (!p) return 0;
    memcpy(original_rows[kind] + (size_t)record * size, p, (size_t)size);
    row_touched[kind][record] = 1;
    return 1;
}
int port_data_read(int kind, int record, int offset, int *value) {
    u8 *p = row(kind, record);
    if (!p || !value || offset < 0 || offset >= port_data_size(kind)) return 0;
    *value = p[offset]; return 1;
}
int port_data_write(int kind, int record, int offset, int value) {
    u8 *p;
    if (value < 0 || value > 255 || offset < 0 || offset >= port_data_size(kind) ||
        record < 0 || record >= port_data_count(kind) || !port_data_ready()) return 0;
    if (!remember_row(kind, record)) return 0;
    if (kind == PORT_DATA_LEVEL && !level_changed[record]) {
        memcpy(&level_edits[record], &player_level_steps[record], sizeof(PlayerLevelStep));
        level_changed[record] = 1;
    }
    p = row(kind, record);
    if (!p) return 0;
    p[offset] = (u8)value; return 1;
}
int port_data_merchant_stock(int merchant, int item, int *value, int write) {
    static u8 *const stock[] = {trade_stock_1, trade_stock_2, trade_stock_3,
                                trade_stock_4, trade_stock_5};
    if (!port_data_ready() || !value || merchant < 0 || merchant >= 5 || item < 0 || item >= 380)
        return 0;
    if (write) {
        if (*value < 0 || *value > 255) return 0;
        if (!stock_touched[merchant][item]) {
            original_stock[merchant][item] = stock[merchant][item];
            stock_touched[merchant][item] = 1;
        }
        stock[merchant][item] = (u8)*value;
    } else *value = stock[merchant][item];
    return 1;
}
int port_data_reset(int kind, int record) {
    static u8 *const stock[] = {trade_stock_1, trade_stock_2, trade_stock_3,
                                trade_stock_4, trade_stock_5};
    int restored = 0, size;
    u8 *p;
    if (!port_data_ready() || kind < PORT_DATA_LEVEL || kind > PORT_DATA_MERCHANT ||
        record < 0 || record >= port_data_count(kind)) return 0;
    if (row_touched[kind] && row_touched[kind][record]) {
        size = port_data_size(kind);
        p = row(kind, record);
        if (p) {
            memcpy(p, original_rows[kind] + (size_t)record * size, (size_t)size);
            row_touched[kind][record] = 0;
            if (kind == PORT_DATA_LEVEL) level_changed[record] = 0;
            restored = 1;
        }
    }
    if (kind == PORT_DATA_MERCHANT && record / 380 < 5 &&
        stock_touched[record / 380][record % 380]) {
        stock[record / 380][record % 380] = original_stock[record / 380][record % 380];
        stock_touched[record / 380][record % 380] = 0;
        restored = 1;
    }
    if (restored && (kind == PORT_DATA_WEAPON || kind == PORT_DATA_WORN ||
                     kind == PORT_DATA_EQUIPMENT_STATUS)) Player_RecomputeStats();
    return restored;
}
int port_data_reset_all(int kind) {
    int record, count = 0;
    if (kind < PORT_DATA_LEVEL || kind > PORT_DATA_MERCHANT || !port_data_ready()) return 0;
    for (record = 0; record < port_data_count(kind); ++record)
        count += port_data_reset(kind, record);
    return count;
}
const void *port_data_level_row(int level, const void *original) {
    return level >= 0 && level < 100 && level_changed[level] ? &level_edits[level] : original;
}
void port_data_recompute_equipment(void) {
    if (port_data_ready()) Player_RecomputeStats();
}

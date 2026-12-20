/* mod_save.c: PC-only (game/mod_save.h). A map of a mod's own has the rows of its number in the tables of
   save/save_state.c while the game runs. Where the disc has a map of that number too, that map's rows wait in
   disc_rows, and trade places with the mod's while the image is written. */
#include <string.h>

#include "common.h"
#include "core/game.h"
#include "map/map.h"
#include "player/player.h"
#include "port/mod_save.h"
#include "mod_save.h"

#define MAPS 0x80
#define FIRST_MAP 0x63 /* where the game begins, and its header's start_position and start_heading */
#define FIRST_X (-4390.0f)
#define FIRST_Y 10.0f
#define FIRST_Z (-12733.0f)
#define FIRST_HEADING (-0.785398f)

extern u8 map_visited_flags[MAPS / 8];
extern u8 map_script_flags[MAPS][0x40];
extern u8 map_entry_flags[MAPS][0x100];
extern u8 map_entry_counters[MAPS][0x40];
extern u8 map_item_pickup_counts[MAPS][0x40];
extern u8 dropped_item_records[MAPS][0x140];
extern u8 map_object_marks[MAPS][0xA0];
extern s32 saved_map_tag;
extern PlayerState player_state;
extern MapSlot map_slots[2];
extern int current_map_slot;
const char *Quick_WhyNotInPlay(void); /* game/quicksave.c */

static PortModMapState disc_rows[MAPS];
static PortModPlace disc_place; /* where the player last stood in a map of the disc's */
static PortModPlace place_held; /* where they are, while the image is written with disc_place */
static int place_is_held;

static void get_rows(int map, PortModMapState *rows) {
    rows->visited = map_visited_flags[map / 8] >> (map % 8) & 1;
    memcpy(rows->script_flags, map_script_flags[map], sizeof(rows->script_flags));
    memcpy(rows->object_flags, map_entry_flags[map], sizeof(rows->object_flags));
    memcpy(rows->death_counts, map_entry_counters[map], sizeof(rows->death_counts));
    memcpy(rows->pickup_counts, map_item_pickup_counts[map], sizeof(rows->pickup_counts));
    memcpy(rows->dropped_items, dropped_item_records[map], sizeof(rows->dropped_items));
    memcpy(rows->object_marks, map_object_marks[map], sizeof(rows->object_marks));
}

static void set_rows(int map, const PortModMapState *rows) {
    map_visited_flags[map / 8] &= (u8)~(1 << (map % 8));
    map_visited_flags[map / 8] |= (u8)((rows->visited & 1) << (map % 8));
    memcpy(map_script_flags[map], rows->script_flags, sizeof(rows->script_flags));
    memcpy(map_entry_flags[map], rows->object_flags, sizeof(rows->object_flags));
    memcpy(map_entry_counters[map], rows->death_counts, sizeof(rows->death_counts));
    memcpy(map_item_pickup_counts[map], rows->pickup_counts, sizeof(rows->pickup_counts));
    memcpy(dropped_item_records[map], rows->dropped_items, sizeof(rows->dropped_items));
    memcpy(map_object_marks[map], rows->object_marks, sizeof(rows->object_marks));
}

static void swap_with_disc_rows(int map) {
    PortModMapState now;

    get_rows(map, &now);
    set_rows(map, &disc_rows[map]);
    disc_rows[map] = now;
}

static PortModPlace player_place(int map) {
    PortModPlace place = {map,
                          {player_state.position.x, player_state.position.y, player_state.position.z},
                          {player_state.rotation.x, player_state.rotation.y, player_state.rotation.z}};

    return place;
}

static void put_player(const PortModPlace *place) {
    player_state.position.x = place->position[0];
    player_state.position.y = place->position[1];
    player_state.position.z = place->position[2];
    player_state.rotation.x = place->rotation[0];
    player_state.rotation.y = place->rotation[1];
    player_state.rotation.z = place->rotation[2];
}

void ModSave_NewGame(void) {
    static const PortModPlace first = {FIRST_MAP, {FIRST_X, FIRST_Y, FIRST_Z}, {0.0f, FIRST_HEADING, 0.0f}};

    memset(disc_rows, 0, sizeof(disc_rows));
    disc_place = first;
    place_is_held = 0;
    port_mod_save_new_game();
}

void ModSave_BeforeWrite(void) {
    MapSlot *slot = &map_slots[current_map_slot];
    int map;

    port_mod_save_begin();
    if (port_mod_save_is_mods_map(slot->tag)) {
        place_held = player_place(slot->tag);
        place_is_held = 1;
        port_mod_save_put_place(&place_held);
        put_player(&disc_place);
        slot->tag = (u8)disc_place.map;
    }
    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            swap_with_disc_rows(map);
            port_mod_save_put_map(map, &disc_rows[map]);
        }
    }
    port_mod_save_done();
}

void ModSave_AfterWrite(void) {
    int map;

    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            swap_with_disc_rows(map);
        }
    }
    if (place_is_held) {
        place_is_held = 0;
        put_player(&place_held);
        map_slots[current_map_slot].tag = (u8)place_held.map;
    }
}

void ModSave_AfterRead(void) {
    PortModPlace place;
    int map;

    port_mod_save_take();
    disc_place = player_place(saved_map_tag);
    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            PortModMapState rows;

            get_rows(map, &disc_rows[map]);
            port_mod_save_get_map(map, &rows);
            set_rows(map, &rows);
        }
    }
    if (port_mod_save_get_place(&place)) {
        saved_map_tag = place.map;
        put_player(&place);
    }
}

void ModSave_Poll(void) {
    const MapSlot *slot = &map_slots[current_map_slot];

    if (!port_mod_save_is_mods_map(slot->tag) && Quick_WhyNotInPlay() == NULL) {
        disc_place = player_place(slot->tag);
    }
}

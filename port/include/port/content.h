/* What mods add to the game's items and change in them: <mod>/content.json, which Verdot (editor/godot) writes.

     {
       "format": 1,
       "items": {
         "blood_katana": { "like": 183, "name": "Blood Katana", "text": "It is thirsty.", "model": "models/katana.glb",
                           "attack": [40, 0, 10, 0, 0, 0, 0, 0, 0], "weight": 1.2, "reach": 320 },
         "iron_key":     { "like": 47, "name": "Iron Key", "text": "Cold to the touch." }
       },
       "changes": { "6": { "hp_heal": 80 } },
       "shops": { "0": { "iron_key": { "stock": 1, "price": 300, "pays": 20 }, "6": { "stock": "endless" } } }
     }

   items    the mod's own, each by a name of small letters, digits and _: "<mod>/<name>" everywhere outside the mod. An
            item is first a copy of the game's item `like` (0 to 379; what kind of thing it is, the model and the sounds
            come from there), then has the fields given here. The fields are the table in port/content/item_fields.cpp.
            "model" is a glTF file in the mod's folder, made into the models the game has of an item: on the ground, in
            the menus, a weapon's in the hand and a weapon's or shield's on the doll (port/map_file/item_model.hpp says
            how it is to be). What it cannot give, such as armour on the doll, stays that of the item it is like.
            "behaviour" is a script in the mod's folder (port/verdot.h), for this item and for a change alike.
   changes  the game's own items by number: only the fields given change. Two mods may change one item; where they
            change one field, the later mod's is used.
   shops    by the number a script opens it with (open_trade), 0 to 4: what the shop has of an item when a game begins ("endless":
            never less), what it asks for one (0: not for sale) and what it pays for one (0: it will not have it). An
            item is a number, a name of this mod's, or "<mod>/<name>".

   The mods' items get the numbers after the game's, afresh at each start: mods in their order, a mod's items by name. A
   number is never in a file; saves have the names (port/mod_save.h).

   port_mods_open reads and applies them (port/platform/mods.c), before the game starts; after that the answers do not
   change, and any thread may ask. */
#ifndef PORT_CONTENT_H
#define PORT_CONTENT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CONTENT_DISC_ITEMS 380
#define PORT_CONTENT_ITEM_ROOM 4096 /* numbers there are (ITEM_ROOM, item/item.h) */
#define PORT_CONTENT_SHOPS 5
#define PORT_CONTENT_FIRST_MODEL 10000 /* LevelDef.file_number: from here on the files are made from mods' models */
#define PORT_CONTENT_ENDLESS 255

/* One past the last item: 380 with no mods' items */
int port_content_item_limit(void);
/* The game's item that `item` was first a copy of; itself for one of the game's own, -1: there is no such item */
int port_content_item_like(int item);
/* The message that describes a mod's item, 0: it has none (or is not a mod's) */
int port_content_item_text(int item);
/* "<mod>/<name>" of a mod's item, NULL: not one */
const char *port_content_item_name(int item);
/* "<mod>/<path in its folder>" of the script that is its behaviour (port/verdot.h), NULL: none */
const char *port_content_item_behaviour(int item);
/* The number of "<mod>/<name>", or of "23" for one of the game's own; -1: there is none now */
int port_content_item_number(const char *name);

/* The model the items of a kind (LevelDef.file_number) lie on the ground with, a mod's or the disc's, as a map's file has
   it: malloc'd, NULL: there is none. Reads the disc: not for every frame. */
unsigned char *port_content_lying_model(int kind, size_t *size);

typedef struct {
    int shop;  /* 0 to 4, as open_trade has it */
    int item;
    int stock; /* when a game begins, to 99, or PORT_CONTENT_ENDLESS; -1: as it is */
    int price; /* what it asks, -1: as it is */
    int pays;  /* what it pays, -1: as it is */
} PortShopLine;

/* The shops' lines, in the order they are to be applied; how many */
int port_content_shop_lines(const PortShopLine **lines);

#ifdef __cplusplus
}
#endif

#endif

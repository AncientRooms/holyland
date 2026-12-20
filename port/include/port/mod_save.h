/* What mods add to a save: the mod section, kept in the same file after the game's own save image.

   The image is always a whole save the game without mods can load, and nothing a mod added is in it: where a map is
   a mod's own (port/map_file/custom_map.h), the image has what the disc's map of that number had, and a player who
   stands in such a map is, in the image, where they last stood in one of the disc's. The section has the rest, by
   name ("my-mod/060"), so it means the same whatever numbers the mods' things have the next time. What belongs to a
   mod that is not there now is kept and written again with the next save.

   A save made with no mod's content in play, and none kept, has no section: its bytes are those of a save without
   mods.

   The section's bytes (little-endian, written byte by byte):
     0   "HLMODS\0\0"
     8   u32 format version (1)
     12  u32 the size of what follows unpacked
     16  u32 its size here
     20  zlib: a JSON object,
         { "mods": { "<mod>": { "name": "My Mod", "version": "1.0" } },   those it has things of
           "maps": { "<mod>/<map>": { "number": 60, "visited": true, "script_flags": "<hex>", ... } },
                                     (PortModMapState's fields, one all zeros left out; "number": what it had when the
                                     save was made, none if its mod was not there then)
           "place": { "map": "<mod>/<map>", "position": [x, y, z], "rotation": [x, y, z] } }   in a mod's map
         A name it has that this build does not know is kept as it is.
   There is no checksum of its own: the file's covers it (port/save_files.h, port/quicksave.h).

   A save's way out: the game writes its image (Game_WriteSaveImage), in which game/mod_save.c gives this module the
   mods' part; the file's writer then takes the bytes (port_mod_section). In: the file's reader hands over what the
   file had (port_mod_section_offer), the game reads the image (Game_ReadSaveImage) and game/mod_save.c the mods' part.
   The game's thread only. */
#ifndef PORT_MOD_SAVE_H
#define PORT_MOD_SAVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the game keeps of a map (save/save_state.c): its row of each of these tables */
typedef struct {
    uint8_t visited;             /* map_visited_flags' bit */
    uint8_t script_flags[0x40];
    uint8_t object_flags[0x100]; /* map_entry_flags */
    uint8_t death_counts[0x40];  /* map_entry_counters */
    uint8_t pickup_counts[0x40];
    uint8_t dropped_items[0x140];
    uint8_t object_marks[0xA0];
} PortModMapState;

typedef struct {
    int map; /* its number now */
    float position[3], rotation[3];
} PortModPlace;

/* ---- The game's side (game/mod_save.c) -------------------------------------------------------------------- */
/* A new game: nothing is kept from the one before */
void port_mod_save_new_game(void);
/* 1 when `map` is a mod's own, under whatever number */
int port_mod_save_is_mods_map(int map);

/* The section of the save being written: begun from what is kept, each of the mods' maps put in, and the player's
   place when it is in one; done, its bytes are port_mod_section's. */
void port_mod_save_begin(void);
void port_mod_save_put_map(int map, const PortModMapState *state);
void port_mod_save_put_place(const PortModPlace *place);
void port_mod_save_done(void);

/* The save being read: what was offered is now what is kept. Then a map's state (0, and zeros, when the save has none)
   and the player's place (0 when it is the image's: not in a mod's map, or in one that is not there now). */
void port_mod_save_take(void);
int port_mod_save_get_map(int map, PortModMapState *state);
int port_mod_save_get_place(PortModPlace *place);

/* ---- The files' side -------------------------------------------------------------------------------------- */
/* The section of the last image the game wrote; NULL, *size 0: it needs none. Good until the next is written. */
const uint8_t *port_mod_section(size_t *size);

typedef enum {
    PORT_MOD_SECTION_OK,
    PORT_MOD_SECTION_MISSING, /* mods it has things of are not there now: port_mod_section_missing names them */
    PORT_MOD_SECTION_UNREAD,  /* not a section this build reads (a newer one's): kept, and written again as it is */
} PortModSectionState;

/* What a file had after its image (size 0: nothing), for the game to take when it reads that image. Copied. */
PortModSectionState port_mod_section_offer(const uint8_t *bytes, size_t size);
/* The mods of the section last offered that are not there now, "a-mod, another"; "" none */
const char *port_mod_section_missing(void);
/* Whether the section last offered was made with the same mods' maps under the same numbers as now: if not, the exact
   state beside a quick save has another game's numbers in it and is not to be used. */
int port_mod_section_same_numbers(void);

#ifdef __cplusplus
}
#endif

#endif

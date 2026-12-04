#ifndef PORT_GENERATED_MAP_SECTIONS_H
#define PORT_GENERATED_MAP_SECTIONS_H
#include <stddef.h>
#include <stdint.h>
#include "port/generated_geometry.h"

/* Unrelocated, little endian on-disc collision meshes. Each face is one mesh.
   A map loader must relocate these before collision queries. */
int port_generated_collision_section(const GeneratedGeometry *geometry,
                                     uint8_t **data, size_t *size);
/* Six empty packet groups: each consists of a zero length word and padding. */
int port_generated_packet_section(uint8_t **data, size_t *size);
/* Copy all six donor packet blocks, preserving their original lengths and
   texture memory destinations. The returned buffer is 16-byte aligned data;
   the generated map header must point to its final offset. */
int port_generated_packets_from_disc(int disc_map, uint8_t **data, size_t *size);
/* Spawn entry script: starts with the game's automatic 0x7FFF map-entry label,
   plays an optional sound at the selected floor cell, then terminates.
   ambient_sound_id=-1 suppresses playback when no donor cue was identified.
   The engine installs donor fog/light and BGM when making the map current. */
int port_generated_spawn_script_section(const FloorPlan *plan, int spawn_x,
                                        int spawn_y, int ambient_sound_id,
                                        uint8_t **data, size_t *size);
/* A label terminating an otherwise empty script; no map events are installed. */
int port_generated_script_section(uint8_t **data, size_t *size);
/* A silent bank descriptor. Audio streaming must be disabled for this bank. */
int port_generated_silent_sound_section(uint8_t **data, size_t *size);
/* Copy a donor disc map's sound descriptor and both embedded sound payloads.
   destination_offset is the position of this section in the FINAL map image;
   offsets in the returned descriptor are rewritten relative to that image.
   Requires an open disc and a map member such as 000.map (Village Ruins). */
int port_generated_sound_from_disc(int disc_map, uint32_t destination_offset,
                                   uint8_t **data, size_t *size);
#endif

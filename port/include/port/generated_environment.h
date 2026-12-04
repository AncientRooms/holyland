#ifndef PORT_GENERATED_ENVIRONMENT_H
#define PORT_GENERATED_ENVIRONMENT_H
#include <stdint.h>

/* The source disc map's header, fog/light blocks, and texture scroll tables.
   The header also has file offsets and counts: never install the entire donor
   header as a generated map header. Copy only its environmental fields. */
typedef struct {
    uint8_t header[0x80];
    uint8_t fog_blocks[32][0x20];
    uint8_t light_blocks[32][0x80];
    uint8_t scroll_copy_textures[0xC0];
    uint8_t scroll_draw_textures[0x280];
} PortGeneratedEnvironment;

/* Returns 1 when MAP is a member of the user's KF4.DAT and can be read. */
int port_generated_environment_read(int disc_map, PortGeneratedEnvironment *environment);

/* Copies the fog color (header 0x50..0x5F) and tint (0x78..0x7B) into a
   synthetic header, leaving its offsets, counts and spawn position alone. */
void port_generated_environment_copy_header(uint8_t generated_header[0x80],
                                            const PortGeneratedEnvironment *environment);
#endif

/* PC-only Developer editor for the live param/magic.prm table. */
#include <stdio.h>
#include <string.h>
#include "common.h"
#include "effect/effect.h"
#include "map/map.h"
#include "port/magic_editor.h"

extern FxTableEntry fx_table[PORT_MAGIC_COUNT];
extern MapSlot map_slots[2];
extern int current_map_slot;
_Static_assert(sizeof(FxTableEntry) == PORT_MAGIC_RECORD_SIZE, "magic.prm record layout changed");

int port_magic_ready(void) {
    return map_slots[current_map_slot & 1].loaded != 0;
}

int port_magic_read_byte(int id, int offset, int *value) {
    if (!port_magic_ready() || !value || id < 0 || id >= PORT_MAGIC_COUNT ||
        offset < 0 || offset >= PORT_MAGIC_RECORD_SIZE) return 0;
    *value = ((unsigned char *)&fx_table[id])[offset];
    return 1;
}

int port_magic_write_byte(int id, int offset, int value) {
    if (!port_magic_ready() || id < 0 || id >= PORT_MAGIC_COUNT ||
        offset < 0 || offset >= PORT_MAGIC_RECORD_SIZE || value < 0 || value > 255) return 0;
    ((unsigned char *)&fx_table[id])[offset] = (unsigned char)value;
    return 1;
}

void port_magic_name(int id, char *out, int capacity) {
    int i, at = 0;
    const unsigned char *name;
    if (!out || capacity <= 0) return;
    out[0] = 0;
    if (!port_magic_ready() || id < 0 || id >= PORT_MAGIC_COUNT) return;
    name = (const unsigned char *)&fx_table[id];
    for (i = 0; i < 24 && at + 1 < capacity; ++i) {
        unsigned code = name[i * 2] | (unsigned)name[i * 2 + 1] << 8;
        if (code == 0xFFFF) break;
        if (code == 0x8000) out[at++] = ' ';
        else if ((code & 0xFF00) == 0x0800) out[at++] = (char)((code & 255) + 0x20);
    }
    out[at] = 0;
    if (!at) snprintf(out, (size_t)capacity, "Effect #%d", id);
}

int port_magic_set_name(int id, const char *name) {
    unsigned char *bytes;
    int i;
    size_t length;
    if (!port_magic_ready() || id < 0 || id >= PORT_MAGIC_COUNT || !name) return 0;
    length = strlen(name);
    if (length > 23) return 0;
    for (i = 0; i < (int)length; ++i)
        if ((unsigned char)name[i] < 0x20 || (unsigned char)name[i] > 0x7E) return 0;
    bytes = (unsigned char *)&fx_table[id];
    for (i = 0; i < 24; ++i) {
        unsigned code = i < (int)length ? 0x0800u + (unsigned char)name[i] - 0x20u : 0xFFFFu;
        bytes[i * 2] = (unsigned char)code;
        bytes[i * 2 + 1] = (unsigned char)(code >> 8);
    }
    return 1;
}

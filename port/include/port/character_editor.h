#ifndef PORT_CHARACTER_EDITOR_H
#define PORT_CHARACTER_EDITOR_H

#ifdef __cplusplus
extern "C" {
#endif

/* The first 256 chr.prm records; the rest of the file contains auxiliary data. */
#define PORT_CHARACTER_COUNT 256

typedef struct {
    int spawn_index, record_id, hp, hp_max;
    float x, y, z;
} PortCharacterInstance;

/* Field indices are stable in presets. Values are numeric, never raw pointers. */
typedef enum {
    PORT_CHR_HP, PORT_CHR_XP, PORT_CHR_MOVE_SPEED, PORT_CHR_SCALE,
    PORT_CHR_PHYSICAL_DEFENSE, PORT_CHR_MAGICAL_DEFENSE,
    PORT_CHR_GOLD, PORT_CHR_DROP_ITEM, PORT_CHR_DROP_CHANCE,
    PORT_CHR_FIELD_COUNT
} PortCharacterField;

int port_character_ready(void);
const char *port_character_name(int record);
int port_character_get(int record, PortCharacterField field, double *value);
int port_character_set(int record, PortCharacterField field, double value);
int port_character_read_byte(int record, int offset, int *value);
int port_character_write_byte(int record, int offset, int value);
/* Copies source into destination, or exchanges both complete 0x450-byte records. */
int port_character_transfer(int source, int destination, int swap);
int port_character_instances(PortCharacterInstance *out, int capacity);
int port_character_set_instance_hp(int spawn_index, int hp);
int port_character_move_instance(int spawn_index, float x, float y, float z);

#ifdef __cplusplus
}
#endif
#endif

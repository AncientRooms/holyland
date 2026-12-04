#ifndef PORT_DATA_EDITOR_H
#define PORT_DATA_EDITOR_H
#ifdef __cplusplus
extern "C" {
#endif
/* Game-thread only; changes are in memory until the next parameter load. */
enum { PORT_DATA_LEVEL, PORT_DATA_WEAPON, PORT_DATA_WORN, PORT_DATA_EQUIPMENT_STATUS,
       PORT_DATA_ITEM, PORT_DATA_MERCHANT };
int port_data_ready(void);
int port_data_count(int kind);
int port_data_size(int kind);
int port_data_read(int kind, int record, int offset, int *value);
int port_data_write(int kind, int record, int offset, int value);
int port_data_merchant_stock(int merchant, int item, int *value, int write);
/* Player spell progress: 30 spells, in six groups of five. Levels 0-3. */
int port_spell_status_get(int id, int *level, int *experience);
int port_spell_status_set(int id, int level, int experience);
int port_spell_status_reset(int id);
int port_spell_status_reset_all(void);
/* Restore editor-touched records to the values captured before their first edit. */
int port_data_reset(int kind, int record);
int port_data_reset_all(int kind);
void port_data_recompute_equipment(void);
/* Returns the original level row unless the editor has changed it. */
const void *port_data_level_row(int level, const void *original);
#ifdef __cplusplus
}
#endif
#endif

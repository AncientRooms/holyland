#ifndef PORT_MAGIC_EDITOR_H
#define PORT_MAGIC_EDITOR_H
#ifdef __cplusplus
extern "C" {
#endif
#define PORT_MAGIC_COUNT 256
#define PORT_MAGIC_RECORD_SIZE 0x110
int port_magic_ready(void);
int port_magic_read_byte(int id, int offset, int *value);
int port_magic_write_byte(int id, int offset, int value);
void port_magic_name(int id, char *out, int capacity);
int port_magic_set_name(int id, const char *name);
#ifdef __cplusplus
}
#endif
#endif

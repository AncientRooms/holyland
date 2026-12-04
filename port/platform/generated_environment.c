#include "port/generated_environment.h"
#include "port/platform.h"
#include <stdio.h>
#include <string.h>

int port_generated_environment_read(int disc_map,PortGeneratedEnvironment *environment){
    uint32_t sector,size;
    uint8_t bytes[3*DISC_SECTOR_SIZE];
    char name[16];
    if(!environment||disc_map<0||disc_map>999)return 0;
    snprintf(name,sizeof(name),"%03d.map",disc_map);
    if(!port_disc_find_member(name,&sector,&size)||size<sizeof(*environment)||
       !port_disc_read(sector,3,bytes))return 0;
    /* Map_ParseFile lays these sections at fixed offsets. */
    memcpy(environment->header,bytes,0x80);
    memcpy(environment->fog_blocks,bytes+0x80,sizeof(environment->fog_blocks));
    memcpy(environment->light_blocks,bytes+0x480,sizeof(environment->light_blocks));
    memcpy(environment->scroll_copy_textures,bytes+0x1480,sizeof(environment->scroll_copy_textures));
    memcpy(environment->scroll_draw_textures,bytes+0x1540,sizeof(environment->scroll_draw_textures));
    return 1;
}
void port_generated_environment_copy_header(uint8_t generated_header[0x80],
                                            const PortGeneratedEnvironment *environment){
    if(!generated_header||!environment)return;
    memcpy(generated_header+0x50,environment->header+0x50,0x10);
    memcpy(generated_header+0x78,environment->header+0x78,4);
}

#include "port/generated_environment.h"
#include "port/platform.h"
#include <assert.h>
#include <string.h>

static uint8_t disc_bytes[3*DISC_SECTOR_SIZE];
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    if(strcmp(name,"000.map"))return 0;
    *sector=10;*size=sizeof(disc_bytes);return 1;
}
int port_disc_read(uint32_t sector,uint32_t count,void *buffer){
    assert(sector==10&&count==3);memcpy(buffer,disc_bytes,sizeof(disc_bytes));return 1;
}
int main(void){
    PortGeneratedEnvironment source={0};uint8_t generated[0x80];
    for(unsigned i=0;i<sizeof(disc_bytes);i++)disc_bytes[i]=(uint8_t)(i*37u+7u);
    assert(port_generated_environment_read(0,&source));
    assert(!port_generated_environment_read(1,&source));
    assert(!port_generated_environment_read(-1,&source));
    assert(!memcmp(source.header,disc_bytes,0x80));
    assert(!memcmp(source.fog_blocks,disc_bytes+0x80,0x400));
    assert(!memcmp(source.light_blocks,disc_bytes+0x480,0x1000));
    assert(!memcmp(source.scroll_copy_textures,disc_bytes+0x1480,0xC0));
    assert(!memcmp(source.scroll_draw_textures,disc_bytes+0x1540,0x280));
    memset(generated,0xAA,sizeof(generated));
    port_generated_environment_copy_header(generated,&source);
    for(int i=0;i<0x80;i++)assert(generated[i]==((i>=0x50&&i<0x60)||(i>=0x78&&i<0x7C)?source.header[i]:0xAA));
    return 0;
}

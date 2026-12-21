#include "port/generated_map_header.h"
#include "port/platform.h"
#include <assert.h>
#include <string.h>
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){(void)name;(void)sector;(void)size;return 0;}
int port_disc_read(uint32_t sector,uint32_t sectors,void *buffer){(void)sector;(void)sectors;(void)buffer;return 0;}
static unsigned read16(const uint8_t *p){return p[0]|p[1]<<8;}
static unsigned read32(const uint8_t *p){return p[0]|p[1]<<8|p[2]<<16|p[3]<<24;}
static float readf(const uint8_t *p){unsigned bits=read32(p);float f;memcpy(&f,&bits,4);return f;}
int main(void){
    uint8_t cells[9]={0,0,0,0,1,0,0,0,0},header[0x80];
    FloorPlan p={3,3,cells};GeneratedGeometry g={0};PortGeneratedEnvironment donor={0};
    PortGeneratedMapLayout l={0};
    assert(generated_geometry_build_room(&p,&g));
    assert(g.count==5);
    l.image_bytes=0x6000;l.model_offset=0x3000;l.collision_offset=0x3800;
    l.packet_offset=0x4000;l.sound_offset=0x5000;l.script_offset=0x5800;
    l.model_count=5;l.flag_block_count=1;
    donor.header[0x50]=71;donor.header[0x78]=82;donor.header[0x70]=4;
    assert(port_generated_header_build(header,&p,&g,1,1,&donor,&l));
    assert(read32(header)==0x6000&&read16(header+0x3c)==5);
    assert(read16(header+0x3e)==1&&read16(header+0x42)==0);
    assert(read32(header+0x04)==0x3000&&read32(header+0x08)==0x3800);
    assert(read32(header+0x24)==0x4000&&read32(header+0x4c)==0x5800);
    assert(readf(header+0x60)==384&&readf(header+0x64)==-50&&readf(header+0x68)==384);
    assert(header[0x50]==71&&header[0x78]==82&&header[0x70]==4);
    assert(readf(header+0x7c)==16.0f*GENERATED_CELL_SIZE);
    l.packet_offset=0;assert(!port_generated_header_build(header,&p,&g,1,1,&donor,&l));
    l.packet_offset=0x4000;assert(!port_generated_header_build(header,&p,&g,0,0,&donor,&l));
    generated_geometry_free(&g);return 0;
}

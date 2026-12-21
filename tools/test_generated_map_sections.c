#include "port/generated_map_sections.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    (void)name;(void)sector;(void)size;return 0;
}
int port_disc_read(uint32_t sector,uint32_t count,void *buffer){
    (void)sector;(void)count;(void)buffer;return 0;
}
static uint32_t u32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static float f32(const uint8_t *p){uint32_t n=u32(p);float f;memcpy(&f,&n,4);return f;}
int main(void){
    GeneratedSurface faces[2]={0};
    GeneratedGeometry geometry={faces,2};
    uint8_t *p=NULL;size_t bytes=0;
    faces[0].kind=GENERATED_FLOOR;
    faces[1].kind=GENERATED_WALL;
    for(int i=0;i<2;i++)for(int j=0;j<4;j++){
        faces[i].corners[j].x=(float)(j%2)*256;
        faces[i].corners[j].z=(float)(j/2)*256;
        faces[i].corners[j].y=i?(j%2?-4096.0f:0.0f):0;
        faces[i].collision_corners[j]=faces[i].corners[j];
    }
    faces[0].collision_enabled=faces[1].collision_enabled=1;
    assert(port_generated_collision_section(&geometry,&p,&bytes));
    assert(bytes==0x1E0);
    for(int i=0;i<2;i++){
        const uint8_t *mesh=p+i*0xF0;
        assert(u32(mesh)==1 && u32(mesh+0x0C)==4 && u32(mesh+0x14)==0xF0);
        assert(u32(mesh+0x18)==(i?0x50:0xB0));
        assert(u32(mesh+0x1C)==(i?0xB0:0x50));
        assert(mesh[0x50]==4);
        for(int j=0;j<4;j++)assert(u32(mesh+0x70+j*16)==(uint32_t)j);
    }
    free(p);
    assert(port_generated_packet_section(&p,&bytes)&&bytes==96);free(p);
    assert(port_generated_script_section(&p,&bytes)&&u32(p)==0x01907FFF&&
           u32(p+4)==0x01910000&&u32(p+8)==0x01907FFE);free(p);
    uint8_t cells[4]={0,1,0,0};FloorPlan plan={0};
    plan.width=2;plan.height=2;plan.cells=cells;
    assert(port_generated_spawn_script_section(&plan,1,0,7,&p,&bytes));
    assert(bytes==64&&u32(p)==0x01907FFF&&u32(p+4)==(161u<<16|6));
    assert(u32(p+12)==7&&f32(p+28)==2048.0f);
    assert(f32(p+36)==384.0f&&f32(p+44)==-50.0f&&f32(p+52)==128.0f);
    assert(u32(p+56)==0x01910000&&u32(p+60)==0x01907FFE);free(p);
    assert(!port_generated_spawn_script_section(&plan,0,0,7,&p,&bytes));
    assert(port_generated_silent_sound_section(&p,&bytes)&&bytes==32);free(p);
    return 0;
}

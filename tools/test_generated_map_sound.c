#include "port/generated_map_sections.h"
#include "port/platform.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static uint8_t disc[4*DISC_SECTOR_SIZE];
static void put(uint8_t *p,uint32_t n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);p[2]=(uint8_t)(n>>16);p[3]=(uint8_t)(n>>24);}
static uint32_t get(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    if(strcmp(name,"000.map"))return 0;
    *sector=42;*size=sizeof(disc);return 1;
}
int port_disc_read(uint32_t sector,uint32_t count,void *buffer){
    if(sector<42||sector>=46||count!=1)return 0;
    memcpy(buffer,disc+(sector-42)*DISC_SECTOR_SIZE,DISC_SECTOR_SIZE);return 1;
}
int main(void){
    uint8_t *out=NULL;size_t length=0;
    const uint32_t section=2032,offset_b=2112,offset_a=4097;
    put(disc+0x28,section);
    put(disc+section,13);put(disc+section+4,offset_b);
    put(disc+section+8,123);put(disc+section+12,offset_a);
    for(int i=0;i<13;i++)disc[offset_b+i]=(uint8_t)(0xA0+i);
    for(int i=0;i<123;i++)disc[offset_a+i]=(uint8_t)(0x40+i);
    assert(port_generated_sound_from_disc(0,0x8000,&out,&length));
    assert(length==offset_a+123-section);
    assert(get(out)==13&&get(out+8)==123);
    assert(get(out+4)==0x8000+offset_b-section);
    assert(get(out+12)==0x8000+offset_a-section);
    assert(!memcmp(out+offset_b-section,disc+offset_b,13));
    assert(!memcmp(out+offset_a-section,disc+offset_a,123));
    free(out);
    put(disc+section+12,0xFFFFFFF0);
    assert(!port_generated_sound_from_disc(0,0x8000,&out,&length));
    assert(!port_generated_sound_from_disc(1,0x8000,&out,&length));
    return 0;
}

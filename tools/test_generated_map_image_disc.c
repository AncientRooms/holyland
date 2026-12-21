#include "port/generated_map_image.h"
#include "port/generated_model.h"
#include "port/platform.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static FILE *disc;
static uint32_t first_sector,member_size;
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    if(strcmp(name,"000.map"))return 0;
    *sector=first_sector;*size=member_size;return 1;
}
int port_disc_read(uint32_t sector,uint32_t count,void *out){
    if(sector<first_sector)return 0;
    if(fseek(disc,(long)((uint64_t)sector*DISC_SECTOR_SIZE),SEEK_SET))return 0;
    return fread(out,DISC_SECTOR_SIZE,count,disc)==count;
}
static uint32_t rd(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(int argc,char **argv){
    if(argc!=2||(disc=fopen(argv[1],"rb"))==NULL)return 2;
    uint8_t hdr[0x80];
    if(fread(hdr,1,0x80,disc)!=0x80)return 3;
    uint32_t entries=rd(hdr+4);int found=0;
    for(uint32_t i=0;i<entries;i++){
        uint8_t item[0x40];
        if(fseek(disc,0x40+(long)i*0x40,SEEK_SET)||fread(item,1,sizeof(item),disc)!=sizeof(item))return 4;
        if(!memcmp(item,"000.map",8)){
            first_sector=rd(item+0x3c)/DISC_SECTOR_SIZE;
            member_size=rd(item+0x34);found=1;break;
        }
    }
    if(!found)return 5;
    uint8_t cells[8*8]={0};for(int y=1;y<7;y++)for(int x=1;x<7;x++)cells[y*8+x]=1;
    FloorPlan plan={8,8,cells};uint8_t *image=NULL;size_t length=0;
    int ok=port_generated_map_image_build(&plan,0,0,10,3,3,GENERATED_ROOM_HEIGHT,&image,&length);
    if(!ok){fprintf(stderr,"generated map image failed\n");return 6;}
    uint32_t models=rd(image+4),collision=rd(image+8),packet=rd(image+0x24),sound=rd(image+0x28);
    printf("image %zu bytes, models %u, collision %u, packet %u, sound %u, records %u\n",
           length,models,collision,packet,sound,image[0x3c]|image[0x3d]<<8);
    int good=length<=0xA80000&&models<collision&&collision<packet&&packet<sound&&sound<length;
    uint8_t donor_map_header[0x80],floor_header[0x90],wall_header[0x90];
    if(fseek(disc,(long)((uint64_t)first_sector*DISC_SECTOR_SIZE),SEEK_SET)||
       fread(donor_map_header,1,sizeof(donor_map_header),disc)!=sizeof(donor_map_header)||
       !port_generated_model_donor_read(0,0,10,floor_header,wall_header))good=0;
    uint8_t donor_scroll[0x340];
    if(fseek(disc,(long)((uint64_t)first_sector*DISC_SECTOR_SIZE+0x1480),SEEK_SET)||
       fread(donor_scroll,1,sizeof(donor_scroll),disc)!=sizeof(donor_scroll)||
       memcmp(image+0x1480,donor_scroll,sizeof(donor_scroll)))good=0;
    size_t donor_packet_size=rd(donor_map_header+0x28)-rd(donor_map_header+0x24);
    uint8_t *donor_packets=malloc(donor_packet_size);
    if(!donor_packets||donor_packet_size!=sound-packet||
       fseek(disc,(long)((uint64_t)first_sector*DISC_SECTOR_SIZE+rd(donor_map_header+0x24)),SEEK_SET)||
       fread(donor_packets,1,donor_packet_size,disc)!=donor_packet_size||
       memcmp(donor_packets,image+packet,donor_packet_size))good=0;
    uint32_t first_generated=models;
    if(rd(image+0x17C0+0x3C)&0x80000000u)first_generated+=rd(image+models);
    uint32_t second_generated=first_generated+rd(image+first_generated);
    if(second_generated>=collision||
       memcmp(image+first_generated+0x80,floor_header+0x40,8)||
       memcmp(image+second_generated+0x80,wall_header+0x40,8))good=0;
    printf("donor upload bytes %zu, floor TEX0 TBP0 %u, wall TEX0 TBP0 %u: %s\n",
           donor_packet_size,rd(floor_header+0x40)&0x3FFF,rd(wall_header+0x40)&0x3FFF,
           good?"preserved":"MISMATCH");
    uint8_t *taller=NULL;size_t taller_size=0;
    if(!port_generated_map_image_build(&plan,0,0,10,3,3,2048.0f,&taller,&taller_size))good=0;
    else {
        uint32_t wall_model_at=rd(taller+4);
        if(rd(taller+0x17C0+0x3C)&0x80000000u)wall_model_at+=rd(taller+wall_model_at);
        wall_model_at+=rd(taller+wall_model_at); /* floor model */
        uint32_t y=rd(taller+wall_model_at+0x40+0x90+20+64+4);
        if(y!=(uint32_t)(int32_t)-2048||taller_size!=length)good=0;
        printf("alternate wall height 2048: vertex Y %d\n",(int32_t)y);
    }
    free(taller);
    free(donor_packets);
    free(image);fclose(disc);return good?0:7;
}

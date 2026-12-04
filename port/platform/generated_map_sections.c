#include "port/generated_map_sections.h"
#include "port/platform.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static void word(uint8_t *p,uint32_t n){
    p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);p[2]=(uint8_t)(n>>16);p[3]=(uint8_t)(n>>24);
}
static uint32_t read_word(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void half(uint8_t *p,uint16_t n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void real(uint8_t *p,float f){uint32_t n;memcpy(&n,&f,4);word(p,n);}
static int constant_section(uint8_t **data,size_t *size,size_t bytes){
    if(!data||!size)return 0;
    *data=NULL;*size=0;
    uint8_t *p=calloc(bytes,1);
    if(!p)return 0;
    *data=p;*size=bytes;return 1;
}

int port_generated_collision_section(const GeneratedGeometry *geometry,
                                     uint8_t **data,size_t *size){
    /* 0x50 header + 0x20 strip header + four 0x10 strip points + four
       0x10 local vertices. No face has more than four scratchpad vertices. */
    const size_t stride=0xF0;
    const int order[4]={0,1,3,2};
    if(!geometry||!geometry->surfaces||!geometry->count||
       geometry->count>SIZE_MAX/stride||geometry->count>UINT32_MAX/stride||
       !constant_section(data,size,geometry->count*stride))return 0;
    for(size_t i=0;i<geometry->count;i++){
        const GeneratedSurface *face=&geometry->surfaces[i];
        uint8_t *p=*data+i*stride;
        if(face->kind!=GENERATED_FLOOR&&face->kind!=GENERATED_WALL&&
           face->kind!=GENERATED_CEILING&&
           (face->kind<GENERATED_DADO||face->kind>GENERATED_BEAM))goto fail;
        /* Every mesh must remain structurally valid for the game's loader,
           even if its record opts out with collision index 0xFFFF. */
        word(p,1);
        word(p+0x0C,4);              /* transformed vertex count */
        real(p+0x10,8192.0f);       /* conservative reach radius */
        word(p+0x14,(uint32_t)stride);
        /* Relocation adds the base address to each of these eight offsets. */
        for(int k=0;k<8;k++)word(p+0x18+4*k,0xB0);
        int floor_collision=face->kind==GENERATED_FLOOR;
        if(face->kind==GENERATED_BEAM&&face->collision_enabled&&
           face->corners[0].y==face->corners[1].y&&
           face->corners[0].y==face->corners[2].y){
            const GeneratedVertex *a=&face->corners[0],*b=&face->corners[1],*d=&face->corners[3];
            floor_collision=(b->x-a->x)*(d->z-a->z)-(b->z-a->z)*(d->x-a->x)>0;
        }
        word(p+0x18,floor_collision?0xB0:0x50);
        word(p+0x1C,floor_collision?0x50:0xB0);
        half(p+0x38+(floor_collision?2:0),1);
        half(p+0x50,4);
        for(int k=0;k<4;k++){
            const GeneratedVertex *v=face->collision_enabled?
                &face->collision_corners[order[k]]:&face->corners[order[k]];
            uint8_t *point=p+0x70+k*0x10;
            uint8_t *vertex=p+0xB0+k*0x10;
            if(!isfinite(v->x)||!isfinite(v->y)||!isfinite(v->z))goto fail;
            word(point,(uint32_t)k);
            word(point+4,0);
            word(point+8,255);
            word(point+12,0);      /* stone material */
            /* The model matrix already translates to face corner 0. Store
               collision points in precisely the same local coordinate frame. */
            real(vertex,v->x-face->corners[0].x);
            real(vertex+4,v->y-face->corners[0].y);
            real(vertex+8,v->z-face->corners[0].z);real(vertex+12,1.0f);
        }
    }
    return 1;
fail:
    free(*data);*data=NULL;*size=0;return 0;
}

int port_generated_packet_section(uint8_t **data,size_t *size){
    return constant_section(data,size,6*16);
}
int port_generated_packets_from_disc(int disc_map,uint8_t **data,size_t *size){
    uint8_t first[DISC_SECTOR_SIZE],sector_buffer[DISC_SECTOR_SIZE];
    uint32_t lsn,file_size,at,limit;
    char name[16];
    if(!data||!size)return 0;
    *data=NULL;*size=0;
    if(disc_map<0||disc_map>999)return 0;
    snprintf(name,sizeof(name),"%03d.map",disc_map);
    if(!port_disc_find_member(name,&lsn,&file_size)||file_size<0x80||
       !port_disc_read(lsn,1,first))return 0;
    at=read_word(first+0x24);limit=read_word(first+0x28);
    if(at<0x17C0||at>limit||limit>file_size||limit-at<96||
       (at&15u)||(limit&15u)||limit-at>16u*1024u*1024u)return 0;
    size_t length=limit-at;
    uint8_t *out=malloc(length);
    if(!out)return 0;
    for(size_t copied=0;copied<length;){
        uint32_t absolute=at+(uint32_t)copied;
        size_t inside=absolute%DISC_SECTOR_SIZE;
        size_t amount=DISC_SECTOR_SIZE-inside;
        if(amount>length-copied)amount=length-copied;
        if(!port_disc_read(lsn+absolute/DISC_SECTOR_SIZE,1,sector_buffer))goto fail_packets;
        memcpy(out+copied,sector_buffer+inside,amount);
        copied+=amount;
    }
    size_t offset=0;
    for(int i=0;i<6;i++){
        if(offset>length||length-offset<16)goto fail_packets;
        uint32_t qwc=read_word(out+offset);
        if(qwc> (length-offset)/16-1)goto fail_packets;
        offset+=((size_t)qwc+1)*16;
    }
    /* Preserve any donor data between packet 5 and the sound descriptor: map
       setup and draw code can refer to unindexed data inside this region. */
    *data=out;*size=length;return 1;
fail_packets:
    free(out);return 0;
}
int port_generated_script_section(uint8_t **data,size_t *size){
    if(!constant_section(data,size,16))return 0;
    word(*data,0x01907FFF); /* automatic map-entry label */
    word(*data+4,0x01910000); /* stop the entry thread */
    word(*data+8,0x01907FFE); /* SCRIPT_LABEL_END */
    return 1;
}
int port_generated_spawn_script_section(const FloorPlan *plan,int spawn_x,
                                        int spawn_y,int ambient_sound_id,
                                        uint8_t **data,size_t *size){
    /* Script command 161: PlaySoundAtPoint(sound, mode, range, x, y, z).
       Each constant is an opcode word followed by its raw value. */
    if(!plan||!plan->cells||plan->width<=0||plan->height<=0||
       spawn_x<0||spawn_y<0||spawn_x>=plan->width||spawn_y>=plan->height||
       plan->cells[(size_t)spawn_y*plan->width+spawn_x]!=1||
       ambient_sound_id< -1||ambient_sound_id>255||!data||!size)return 0;
    if(ambient_sound_id<0)return port_generated_script_section(data,size);
    if(!constant_section(data,size,64))return 0;
    word(*data,0x01907FFF);
    word(*data+4,(161u<<16)|6u);
    const uint32_t values[6]={ (uint32_t)ambient_sound_id,0,0,
        0,0,0};
    for(int i=0;i<6;i++){
        float f;
        uint32_t value=values[i];
        if(i>=2){
            f=i==2?2048.0f:i==3?(spawn_x+0.5f)*GENERATED_CELL_SIZE:
              i==4?GENERATED_FLOOR_Y-50.0f:(spawn_y+0.5f)*GENERATED_CELL_SIZE;
            memcpy(&value,&f,4);
        }
        word(*data+8+i*8,(i>=2?6u:4u)<<16);
        word(*data+12+i*8,value);
    }
    word(*data+56,0x01910000);
    word(*data+60,0x01907FFE);
    return 1;
}
int port_generated_silent_sound_section(uint8_t **data,size_t *size){
    return constant_section(data,size,32);
}

int port_generated_sound_from_disc(int disc_map,uint32_t destination_offset,
                                   uint8_t **data,size_t *size){
    uint8_t header[DISC_SECTOR_SIZE];
    uint8_t sector_buffer[DISC_SECTOR_SIZE];
    uint32_t first_sector,file_size,section,b_size,b_start,a_size,a_start,end;
    char name[16];
    if(!data||!size)return 0;
    *data=NULL;*size=0;
    if(disc_map<0||disc_map>999||destination_offset&15u)return 0;
    snprintf(name,sizeof(name),"%03d.map",disc_map);
    if(!port_disc_find_member(name,&first_sector,&file_size)||file_size<0x80||
       !port_disc_read(first_sector,1,header))return 0;
    section=read_word(header+0x28);
    if(section>file_size||file_size-section<16)return 0;
    if(!port_disc_read(first_sector+section/DISC_SECTOR_SIZE,1,sector_buffer))return 0;
    uint32_t in_sector=section%DISC_SECTOR_SIZE;
    if(in_sector>DISC_SECTOR_SIZE-16)return 0;
    b_size=read_word(sector_buffer+in_sector);
    b_start=read_word(sector_buffer+in_sector+4);
    a_size=read_word(sector_buffer+in_sector+8);
    a_start=read_word(sector_buffer+in_sector+12);
    if(!a_size||!b_size||b_start<section+16||a_start<section+16||
       b_start>file_size||b_size>file_size-b_start||
       a_start>file_size||a_size>file_size-a_start)return 0;
    end=b_start+b_size>a_start+a_size?b_start+b_size:a_start+a_size;
    if(end-section>16u*1024u*1024u||destination_offset>UINT32_MAX-(end-section))return 0;
    size_t length=(size_t)end-section;
    uint8_t *out=malloc(length);
    if(!out)return 0;
    /* Read sectors individually to support a sound descriptor at any byte
       position within its first sector without reading past a disc member. */
    for(size_t copied=0;copied<length;){
        uint32_t absolute=section+(uint32_t)copied;
        size_t within=absolute%DISC_SECTOR_SIZE;
        size_t chunk=DISC_SECTOR_SIZE-within;
        if(chunk>length-copied)chunk=length-copied;
        if(!port_disc_read(first_sector+absolute/DISC_SECTOR_SIZE,1,sector_buffer)){
            free(out);return 0;
        }
        memcpy(out+copied,sector_buffer+within,chunk);
        copied+=chunk;
    }
    word(out+4,destination_offset+(b_start-section));
    word(out+12,destination_offset+(a_start-section));
    *data=out;*size=length;return 1;
}

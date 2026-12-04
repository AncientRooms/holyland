#include "port/generated_map_header.h"
#include <string.h>

static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){
    p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);
}
static void putf(uint8_t *p,float value){uint32_t bits;memcpy(&bits,&value,sizeof(bits));put32(p,bits);}

int port_generated_header_build(uint8_t header[0x80],const FloorPlan *plan,
                                const GeneratedGeometry *geometry,int spawn_x,int spawn_y,
                                const PortGeneratedEnvironment *environment,
                                const PortGeneratedMapLayout *layout){
    const uint32_t offsets[]={layout?layout->model_offset:0,layout?layout->collision_offset:0,
        layout?layout->packet_offset:0,layout?layout->sound_offset:0,layout?layout->script_offset:0};
    unsigned i;
    if(!header||!plan||!plan->cells||!geometry||!geometry->surfaces||!environment||!layout||
        geometry->count==0||geometry->count>65535-layout->extra_record_count||layout->model_count==0||
       spawn_x<0||spawn_y<0||spawn_x>=plan->width||spawn_y>=plan->height||
       plan->cells[spawn_y*plan->width+spawn_x]!=1||
       layout->image_bytes<0x17C0u||layout->image_bytes>0x7fffffffu)return 0;
    for(i=0;i<5;i++)if(offsets[i]<0x17C0u||offsets[i]>=layout->image_bytes||
                         (offsets[i]&15u))return 0;
    if(layout->object_count && !layout->plain_object_model_count && !layout->skinned_object_model_count)return 0;
    if((layout->plain_object_model_count && (layout->object_model_offset<0x17C0u||layout->object_model_offset>=layout->image_bytes))||
       (layout->skinned_object_model_count && (layout->skinned_object_model_offset<0x17C0u||layout->skinned_object_model_offset>=layout->image_bytes))||
       (layout->object_collision_count && (layout->object_collision_offset<0x17C0u||layout->object_collision_offset>=layout->image_bytes))||
       (layout->object_motion_count && (layout->object_motion_offset<0x17C0u||layout->object_motion_offset>=layout->image_bytes)))return 0;
    memset(header,0,0x80);
    put32(header,layout->image_bytes);
    put32(header+0x04,layout->model_offset);
    put32(header+0x08,layout->collision_offset);
    put32(header+0x0C,layout->plain_object_model_count?layout->object_model_offset:layout->model_offset);
    put32(header+0x10,layout->skinned_object_model_count?layout->skinned_object_model_offset:layout->model_offset);
    put32(header+0x14,layout->object_collision_offset?layout->object_collision_offset:layout->collision_offset);
    put32(header+0x18,layout->object_motion_offset?layout->object_motion_offset:layout->model_offset);
    put32(header+0x24,layout->packet_offset);
    put32(header+0x28,layout->sound_offset);
    put16(header+0x2C,layout->model_count);
    put16(header+0x30,layout->plain_object_model_count);
    put16(header+0x32,layout->skinned_object_model_count);
    put16(header+0x34,layout->object_collision_count);
    put16(header+0x36,layout->object_motion_count);
    put16(header+0x3A,layout->extra_model_count);
      put16(header+0x3C,(uint16_t)(geometry->count+layout->extra_record_count));
    put16(header+0x3E,layout->flag_block_count);
    put16(header+0x40,layout->object_count);
    put16(header+0x42,layout->enemy_spawn_count);
    put16(header+0x44,layout->item_count);
    put32(header+0x4C,layout->script_offset);
    port_generated_environment_copy_header(header,environment);
    /* A zero draw distance disables distance rejection in the original map
       draw-list builder. Generated maps can span many times the donor map's
       footprint; default their record draw distance to 16 floor cells. */
    putf(header+0x7C,16.0f*GENERATED_CELL_SIZE);
    putf(header+0x60,(spawn_x+0.5f)*GENERATED_CELL_SIZE);
    putf(header+0x64,GENERATED_FLOOR_Y-50.0f);
    putf(header+0x68,(spawn_y+0.5f)*GENERATED_CELL_SIZE);
    putf(header+0x6C,0.0f);
    header[0x70]=environment->header[0x70];
    return 1;
}

#include "port/generated_map_image.h"
#include "port/generated_map_sections.h"
#include "port/platform.h"
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *disc;
static uint32_t map_sector,map_size;
static uint32_t word(const uint8_t *p){
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    if(strcmp(name,"000.map"))return 0;
    *sector=map_sector;*size=map_size;return 1;
}
int port_disc_read(uint32_t sector,uint32_t count,void *out){
    return fseek(disc,(long)((uint64_t)sector*DISC_SECTOR_SIZE),SEEK_SET)==0&&
           fread(out,DISC_SECTOR_SIZE,count,disc)==count;
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc!=2||(disc=fopen(argv[1],"rb"))==NULL)return 2;
    uint8_t header[0x80];
    assert(fread(header,1,sizeof(header),disc)==sizeof(header));
    for(uint32_t i=0;i<word(header+4);i++){
        uint8_t entry[0x40];
        assert(fseek(disc,0x40+(long)i*0x40,SEEK_SET)==0);
        assert(fread(entry,1,sizeof(entry),disc)==sizeof(entry));
        if(!memcmp(entry,"000.map",8)){
            map_sector=word(entry+0x3c)/DISC_SECTOR_SIZE;
            map_size=word(entry+0x34);break;
        }
    }
    assert(map_size);
    uint8_t cells[64]={0},zones[64]={0};
    for(int y=1;y<7;y++)for(int x=1;x<7;x++){
        cells[y*8+x]=1;zones[y*8+x]=x>=4?2:1;
    }
    FloorPlan plan={8,8,cells};
    GeneratedWallTrimmings trim={32,{{1,128,0,0},{1,32,48,0},{1,16,16,0}},0,1,16,2};
    const unsigned textures[4]={10,10,10,10};
    GeneratedGeometry geometry={0};
    assert(generated_geometry_build_trimmings_zones(&plan,NULL,zones,0,512,384,0,&trim,&geometry));
    int ends=0;
    for(size_t i=0;i<geometry.count;i++)if(geometry.surfaces[i].kind==GENERATED_BEAM&&
        geometry.surfaces[i].corners[0].y==0&&geometry.surfaces[i].corners[1].y==-512)ends++;
    assert(ends==8); /* Four vertical faces at each end of the opening. */
    generated_geometry_free(&geometry);
    trim.beam_to_low_ceiling=1;
    trim.sill_enabled=trim.transom_enabled=1;
    trim.sill_height=trim.transom_height=4;
    assert(generated_geometry_build_trimmings_zones(&plan,NULL,zones,0,512,384,0,&trim,&geometry));
    int sill=0,transom=0,long_sill=0;
    for(size_t i=0;i<geometry.count;i++){
        const GeneratedSurface *face=&geometry.surfaces[i];
        if(face->kind!=GENERATED_BEAM||!face->collision_enabled)continue;
        if(face->corners[0].y==0||face->corners[0].y==-4){
            sill++;
            if(fabsf(face->corners[3].z-face->corners[0].z)>=1536.0f||
               fabsf(face->corners[1].z-face->corners[0].z)>=1536.0f)long_sill++;
        }else if(face->corners[0].y==-380||face->corners[0].y==-384)transom++;
    }
    assert(sill==1&&transom==6&&long_sill>0);
    uint8_t *collision_section=NULL;size_t collision_bytes=0;
    assert(port_generated_collision_section(&geometry,&collision_section,&collision_bytes));
    assert(collision_bytes==geometry.count*0xF0);
    int sill_top_collisions=0;
    for(size_t i=0;i<geometry.count;i++){
        const GeneratedSurface *face=&geometry.surfaces[i];
        if(face->kind==GENERATED_BEAM&&face->collision_enabled&&
           face->corners[0].y==-4&&face->corners[1].y==-4&&face->corners[2].y==-4){
            assert(word(collision_section+i*0xF0+0x1C)==0x50);
            sill_top_collisions++;
        }
    }
    assert(sill_top_collisions>0);
    free(collision_section);
    generated_geometry_free(&geometry);
    uint8_t *image=NULL;size_t size=0;
    assert(port_generated_map_image_build_zones(&plan,NULL,zones,0,0,10,0,0,&trim,
        textures,NULL,NULL,3,3,512,384,NULL,&image,&size));
    assert(image&&size>0);
    printf("beamed map: %zu bytes, %u records\n",size,
        (unsigned)image[0x3c]|(unsigned)image[0x3d]<<8);
    free(image);image=NULL;size=0;
    assert(port_generated_map_image_build_zones(&plan,NULL,zones,0,0,10,1,0,&trim,
        textures,NULL,NULL,3,3,512,384,NULL,&image,&size));
    assert(image&&size>0);
    free(image);image=NULL;size=0;
    trim.corridor_trim[0]=(GeneratedTrim){1,64,48,0};
    trim.corridor_trim[1]=(GeneratedTrim){0,32,0,0};
    trim.corridor_trim[2]=(GeneratedTrim){1,16,32,0};
    unsigned primary[13]={0,10,0,10,10,10,10,0,10,0,10,10,10};
    assert(port_generated_map_image_build_zone_materials(&plan,NULL,zones,0,primary,NULL,0,
        &trim,NULL,3,3,512,384,NULL,&image,&size));
    assert(image&&size>0);
    free(image);image=NULL;size=0;
    PortSurfaceNoise noise={0};
    noise.seed=1;noise.octaves=4;noise.persistence=.5f;noise.lacunarity=2;
    noise.blend_seed=2;noise.blend_octaves=4;noise.blend_persistence=.5f;noise.blend_lacunarity=2;
    noise.warp_seed=3;noise.warp_octaves=4;noise.warp_persistence=.5f;noise.warp_lacunarity=2;
    noise.color_range=32;
    for(int set=0;set<2;set++)for(int kind=0;kind<13;kind++)noise.baseline[set][kind]=128;
    noise.baseline[0][1]=160;noise.baseline[0][8]=96;noise.baseline[0][6]=192;
    noise.enabled[1]=noise.enabled[8]=noise.enabled[6]=1;
    noise.blend_enabled[0]=noise.blend_enabled[7]=1;
    assert(port_generated_map_image_build_zone_materials(&plan,NULL,zones,0,primary,primary,0,
        &trim,&noise,3,3,512,384,NULL,&image,&size));
    assert(image&&size>0);
    free(image);fclose(disc);
    return 0;
}

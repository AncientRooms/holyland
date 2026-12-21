#include "port/generated_model.h"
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
static uint32_t get(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(void){
    GeneratedSurface faces[2]={0};GeneratedGeometry geometry={faces,2};
    uint8_t floor_header[0x90]={0},wall_header[0x90]={0};
    uint8_t *out=NULL;size_t size=0;GeneratedVertex *anchors=NULL;
    faces[0].kind=GENERATED_FLOOR;
    faces[0].corners[0]=(GeneratedVertex){256,0,256};
    faces[0].corners[1]=(GeneratedVertex){512,0,256};
    faces[0].corners[2]=(GeneratedVertex){512,0,512};
    faces[0].corners[3]=(GeneratedVertex){256,0,512};
    faces[1].kind=GENERATED_WALL;
    faces[1].corners[0]=(GeneratedVertex){256,0,256};
    faces[1].corners[1]=(GeneratedVertex){256,-1024,256};
    faces[1].corners[2]=(GeneratedVertex){256,-1024,512};
    faces[1].corners[3]=(GeneratedVertex){256,0,512};
    floor_header[0x40]=0xAA;wall_header[0x40]=0xBB;
    assert(port_generated_models_write(&geometry,floor_header,wall_header,&out,&size,&anchors));
    const size_t block=0x150,first=0x40+block;
    assert(size==first+0x40+4*block);
    for(int i=0;i<2;i++){
        uint8_t *file=out+(i?first:0),*tile=file+0x40,*vif=tile+0x90;
        assert(get(file)==0x40+(i?4:1)*block&&file[4]==1);
        assert(get(file+0x34)==0x40&&file[0x38]==(i?4:1));
        assert(tile[0]==20&&tile[0x40]==(i?0xBB:0xAA));
        assert((size_t)(tile+0x10+16*get(tile)-file)<=get(file));
        assert(get(tile+0x6c)==0x6c018000&&get(tile+0x70)==0x8004);
        assert(get(tile+0x8c)==0x6d108001&&get(vif+128)==0x6c0380a0);
        assert(vif[0]==0&&vif[1]==0&&vif[2]==0);
        assert(vif[6]==1&&vif[24]==255&&vif[30]==255);
        assert((vif[32]|vif[33]<<8)==256 || i==1);
        assert((vif[32+16]|vif[32+17]<<8)==4096);
        assert((vif[64+18]|vif[64+19]<<8)==4096);
        assert(get(vif+128+44)==8&&get(vif+180)==0x14000000);
        assert(anchors[i].x==256&&anchors[i].z==256);
    }
    free(out);free(anchors);
    uint8_t trim_headers[4][0x90]={0};
    PortSurfaceNoise noise={37,4,0.5f,2.0f,{1,1,0,0,0,0},
                            97,4,0.5f,2.0f,{1,0,0,0,0,0},
                            211,4,0.5f,2.0f,16.0f,128.0f,{0},{0}};
    for(int set=0;set<2;set++)for(int kind=0;kind<6;kind++)noise.baseline[set][kind]=128;
    noise.color_range=32;
    assert(port_generated_models_write_noise(&geometry,floor_header,wall_header,
        floor_header,trim_headers,&noise,&out,&size,&anchors));
    uint8_t floor_shade=out[0x40+0x90+24];
    uint8_t wall_shade=out[first+0x40+0x90+24];
    assert(floor_shade==wall_shade&&floor_shade<255);
    free(out);free(anchors);
    noise.enabled[1]=0;
    assert(port_generated_models_write_noise(&geometry,floor_header,wall_header,
        floor_header,trim_headers,&noise,&out,&size,&anchors));
    assert(out[first+0x40+0x90+24]==128);
    free(out);free(anchors);
    geometry.count=1;
    faces[0].corners[1].x=1024;
    faces[0].corners[2].x=1024;
    faces[0].corners[2].z=1024;
    faces[0].corners[3].z=1024;
    assert(port_generated_models_write_noise(&geometry,floor_header,wall_header,
        floor_header,trim_headers,&noise,&out,&size,&anchors));
    uint8_t darkest=255,lightest=0;
    for(size_t offset=0x40;offset+0x150<=size;offset+=0x150)
        for(int v=0;v<4;v++){
            uint8_t shade=out[offset+0x90+v*32+24];
            if(shade<darkest)darkest=shade;
            if(shade>lightest)lightest=shade;
        }
    assert(darkest>=96&&lightest<=160&&lightest>darkest);
    free(out);free(anchors);
    uint8_t second[6][0x90]={0};
    second[GENERATED_FLOOR][0x40]=0xCC;
    assert(port_generated_models_write_blend(&geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    const size_t tiles=36,second_block=0x40+tiles*0x160;
    assert(size==0x40+tiles*2*0x160);
    assert(out[0x40+0x40]==0xAA&&out[second_block+0x40]==0xCC);
    assert((out[0x40+0x90+32+16]|out[0x40+0x90+32+17]<<8)==2048);
    assert((out[0x40+0x160+0x90+16]|out[0x40+0x160+0x90+17]<<8)==2048);
    assert(get(out+second_block+0x74)&(1u<<21));
    assert(get(out+second_block+0x90+128+36)==0x44);
    assert(get(out+second_block+0x90+128+60)==0x49);
    assert(out[second_block+0x90+30]<=128);
    uint8_t alpha_min=128,alpha_max=0;
    for(size_t tile=0;tile<tiles;tile++)for(int v=0;v<4;v++){
        uint8_t alpha=out[second_block+tile*0x160+0x90+v*32+30];
        if(alpha<alpha_min)alpha_min=alpha;
        if(alpha>alpha_max)alpha_max=alpha;
    }
    assert(alpha_min>=16&&alpha_max<=112&&alpha_max>alpha_min);
    for(size_t row=0;row<6;row++)for(size_t col=0;col<6;col++){
        const uint8_t *block=out+second_block+(row*6+col)*0x160+0x90;
        if(col<5){
            const uint8_t *right=block+0x160;
            assert(block[32+30]==right[30]&&block[96+30]==right[64+30]);
        }
        if(row<5){
            const uint8_t *below=block+6*0x160;
            assert(block[64+30]==below[30]&&block[96+30]==below[32+30]);
        }
    }
    free(out);free(anchors);
    noise.draw_tile_256=1;
    assert(port_generated_models_write_blend(&geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    assert(size==0x40+9*2*0x160);
    assert(get(out+0x38)==18);
    free(out);free(anchors);
    noise.draw_tile_256=0;
    noise.enabled[0]=0; /* Texture blending remains active without vertex coloring. */
    assert(port_generated_models_write_blend(&geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    assert(size==0x40+tiles*2*0x160);
    assert(out[0x40+0x90+24]==128&&out[second_block+0x40]==0xCC);
    uint16_t uv_before[4],alpha_before[4];
    for(int v=0;v<4;v++){
        const uint8_t *q=out+second_block+0x90+v*32;
        uv_before[v]=(uint16_t)(q[16]|q[17]<<8);
        alpha_before[v]=(uint16_t)(q[30]|q[31]<<8);
    }
    free(out);free(anchors);
    noise.uv_enabled[0]=1;noise.boundary_enabled[0]=1;
    assert(port_generated_models_write_blend(&geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    int uv_changed=0,boundary_changed=0;
    for(int v=0;v<4;v++){
        const uint8_t *q=out+second_block+0x90+v*32;
        uv_changed|=(uint16_t)(q[16]|q[17]<<8)!=uv_before[v];
        boundary_changed|=(uint16_t)(q[30]|q[31]<<8)!=alpha_before[v];
    }
    assert(uv_changed&&boundary_changed);
    assert(out[0x40+0x90+24]==128); /* Warp does not enable coloring. */
    free(out);free(anchors);
    noise.baseline[0][GENERATED_FLOOR]=160;
    noise.baseline[1][GENERATED_FLOOR]=96;
    assert(port_generated_models_write_blend(&geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    assert(out[0x40+0x90+24]==160&&out[second_block+0x90+24]==96);
    free(out);free(anchors);
    noise.baseline[0][GENERATED_FLOOR]=noise.baseline[1][GENERATED_FLOOR]=128;
    GeneratedSurface adjacent[2]={0};
    for(int i=0;i<2;i++){
        adjacent[i].kind=GENERATED_FLOOR;
        int left=256+i*256,right=left+256;
        adjacent[i].corners[0]=(GeneratedVertex){left,0,256};
        adjacent[i].corners[1]=(GeneratedVertex){right,0,256};
        adjacent[i].corners[2]=(GeneratedVertex){right,0,512};
        adjacent[i].corners[3]=(GeneratedVertex){left,0,512};
    }
    GeneratedGeometry shared_edge={adjacent,2};
    assert(port_generated_models_write_blend(&shared_edge,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    size_t per_face=0x40+8*0x160,overlay=0x40+4*0x160;
    const uint8_t *a=out+overlay+0x160+0x90;
    const uint8_t *b=out+per_face+overlay+0x90;
    assert(a[32+30]==b[30]&&a[96+30]==b[64+30]);
    free(out);free(anchors);
    geometry.count=2;
    noise.draw_tile_256=1;
    faces[0].corners[1].x=512;
    faces[0].corners[2].x=512;
    faces[0].corners[2].z=512;
    faces[0].corners[3].z=512;
    faces[0].corners[1].x=768;
    faces[0].corners[2].x=768;
    assert(port_generated_models_write(&geometry,floor_header,wall_header,&out,&size,&anchors));
    assert(get(out+0x38)==2&&(out[0x40+0x90+32+16]|out[0x40+0x90+32+17]<<8)==4096);
    free(out);free(anchors);
    faces[0].corners[1].x=65536;
    assert(!port_generated_models_write(&geometry,floor_header,wall_header,&out,&size,&anchors));
    GeneratedSurface beam={0};
    beam.kind=GENERATED_BEAM;
    beam.corners[0]=(GeneratedVertex){512,-384,256};
    beam.corners[1]=(GeneratedVertex){512,-512,256};
    beam.corners[2]=(GeneratedVertex){512,-512,272};
    beam.corners[3]=(GeneratedVertex){512,-384,272};
    GeneratedGeometry beam_geometry={&beam,1};
    trim_headers[3][0x40]=0xDD;
    assert(port_generated_models_write_blend(&beam_geometry,floor_header,wall_header,
        floor_header,trim_headers,second,&noise,&out,&size,&anchors));
    assert(out[0x40+0x40]==0xDD);
    free(out);free(anchors);
    uint8_t zone_headers[13][0x90]={0};
    for(int i=0;i<13;i++)zone_headers[i][0x40]=(uint8_t)(0x30+i);
    faces[0].kind=GENERATED_FLOOR;faces[0].zone=1;
    faces[0].corners[0]=(GeneratedVertex){256,0,256};
    faces[0].corners[1]=(GeneratedVertex){512,0,256};
    faces[0].corners[2]=(GeneratedVertex){512,0,512};
    faces[0].corners[3]=(GeneratedVertex){256,0,512};
    faces[1]=faces[0];faces[1].zone=2;
    geometry.count=2;
    noise.enabled[0]=noise.enabled[7]=0;
    noise.baseline[0][0]=96;noise.baseline[0][7]=160;
    assert(port_generated_models_write_zone_materials(&geometry,zone_headers,NULL,
        &noise,&out,&size,&anchors));
    assert(out[0x40+0x40]==0x30);
    assert(out[first+0x40+0x40]==0x37);
    assert(out[0x40+0x90+24]==96);
    assert(out[first+0x40+0x90+24]==160);
    free(out);free(anchors);
    return 0;
}

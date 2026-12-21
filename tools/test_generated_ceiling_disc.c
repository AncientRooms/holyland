#define main original_map_image_test_main
#include "test_generated_map_image_disc.c"
#undef main
#include "port/generated_environment.h"
#include <assert.h>
int main(int argc,char **argv){
    if(argc!=2||(disc=fopen(argv[1],"rb"))==NULL)return 2;
    uint8_t hdr[0x80];
    if(fread(hdr,1,sizeof(hdr),disc)!=sizeof(hdr))return 3;
    uint32_t entries=rd(hdr+4);
    for(uint32_t i=0;i<entries;i++){
        uint8_t item[0x40];
        if(fseek(disc,0x40+(long)i*0x40,SEEK_SET)||fread(item,1,sizeof(item),disc)!=sizeof(item))return 4;
        if(!memcmp(item,"000.map",8)){
            first_sector=rd(item+0x3c)/DISC_SECTOR_SIZE;
            member_size=rd(item+0x34);break;
        }
    }
    if(!first_sector)return 5;
    uint8_t cells[8*8]={0};
    for(int y=1;y<7;y++)for(int x=1;x<7;x++)cells[y*8+x]=1;
    FloorPlan plan={8,8,cells};uint8_t *image=NULL;size_t length=0;
    if(!port_generated_map_image_build_ceiling(&plan,NULL,0,0,10,1,1,3,3,1024.0f,
                                                NULL,&image,&length))return 6;
    float draw_distance=0;
    memcpy(&draw_distance,image+0x7c,sizeof(draw_distance));
    assert(draw_distance==16.0f*GENERATED_CELL_SIZE);
    free(image);image=NULL;
    PortAtmosphereOverride distance_override={0};
    distance_override.draw_distance_cells=24;
    assert(port_generated_map_image_build_ceiling(&plan,NULL,0,0,10,1,1,3,3,1024.0f,
                                                  &distance_override,&image,&length));
    memcpy(&draw_distance,image+0x7c,sizeof(draw_distance));
    assert(draw_distance==24.0f*GENERATED_CELL_SIZE);
    free(image);image=NULL;
    PortGeneratedEnvironment donor_environment={0};
    assert(port_generated_environment_read(0,&donor_environment));
    distance_override.fog_distance=1;
    distance_override.fog_distance_cells=32;
    distance_override.fluid[0].alpha_enabled=1;
    distance_override.fluid[0].alpha=73;
    distance_override.fluid[1].alpha_enabled=1;
    distance_override.fluid[1].alpha=181;
    assert(port_generated_map_image_build_ceiling(&plan,NULL,0,0,10,1,1,3,3,1024.0f,
                                                  &distance_override,&image,&length));
    for(int i=0;i<32;i++){
        float original,scaled;
        memcpy(&original,donor_environment.fog_blocks[i]+0x0c,sizeof(original));
        memcpy(&scaled,image+0x80+i*0x20+0x0c,sizeof(scaled));
        assert(scaled==original*2.0f);
    }
    uint16_t targets[2]={0,0};int found_targets=0;
    for(int i=0;i<16;i++){
        const uint8_t *draw=image+0x1540+i*0x28;
        uint16_t target=(uint16_t)(draw[0x1a]|draw[0x1b]<<8);
        if(!target)continue;
        int index=0;
        while(index<found_targets&&targets[index]!=target)index++;
        if(index==found_targets&&found_targets<2)targets[found_targets++]=target;
        if(index<2)assert(draw[0x1f]==(index==0?73:181));
    }
    assert(found_targets>0);
    /* The donor backdrop remains present even when the ceiling occludes it. */
    assert(rd(image+0x17C0+0x3c)&0x80000000u);
    uint32_t collision_at=rd(image+8);
    int ceiling_collision=0;
    size_t face_count=(size_t)(image[0x2c]|image[0x2d]<<8)-1;
    for(size_t i=0;i<face_count;i++){
        const uint8_t *mesh=image+collision_at+i*0xF0;
        if(mesh[0x38]==1){assert(rd(mesh+0x18)==0x50);ceiling_collision++;}
    }
    assert(ceiling_collision>0);
    uint32_t at=rd(image+4),end=rd(image+8);
    int ceiling_models=0;
    while(at<end){
        uint32_t n=rd(image+at);
        assert(n>=0x40&&n<=end-at);
        if(image[at+0x80]==0xC0)ceiling_models++; /* donor index 1's TEX0 TBP low byte */
        at+=n;
    }
    assert(ceiling_models>0);
    free(image);image=NULL;
    uint8_t zone_cells[64]={0};
    for(int y=1;y<7;y++)for(int x=1;x<7;x++)zone_cells[y*8+x]=x<4?1:2;
    assert(port_generated_map_image_build_zones(&plan,NULL,zone_cells,0,0,10,1,1,
        NULL,NULL,NULL,NULL,3,3,512.0f,384.0f,NULL,&image,&length));
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    assert(port_generated_map_image_build_zones(&plan,NULL,zone_cells,0,0,10,0,1,
        NULL,NULL,NULL,NULL,3,3,512.0f,384.0f,NULL,&image,&length));
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    const unsigned trim_indices[3]={1,1,1};
    GeneratedWallTrimmings depth_only={32,{{0,128,0,0},{0,32,0,0},{0,16,0,0}},0};
    assert(port_generated_map_image_build_trimmings(&plan,NULL,0,0,10,0,0,
        &depth_only,trim_indices,3,3,1024.0f,NULL,&image,&length));
    size_t depth_records=(size_t)(image[0x2c]|image[0x2d]<<8)-1;
    int noncolliding_patches=0;
    for(size_t i=0;i<depth_records;i++){
        const uint8_t *record=image+0x17C0+(i+1)*0x80;
        noncolliding_patches+=(record[0x32]|record[0x33]<<8)==0xFFFF;
    }
    assert(noncolliding_patches>0);
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    GeneratedWallTrimmings trim={16,{{1,128,0,0},{1,32,16,32},{1,16,32,0}}};
    assert(port_generated_map_image_build_trimmings(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,3,3,1024.0f,NULL,&image,&length));
    assert(image&&length>0&&rd(image+8)<length);
    uint32_t trim_collision=rd(image+8);
    size_t trimmed_faces=(size_t)(image[0x2c]|image[0x2d]<<8)-1;
    int horizontal_trims=0,visual_only_trims=0;
    for(size_t i=0;i<trimmed_faces;i++){
        const uint8_t *mesh=image+trim_collision+i*0xF0;
        if(mesh[0x38]==1){assert(rd(mesh+0x18)==0x50);horizontal_trims++;}
        assert(rd(mesh)==1&&rd(mesh+0x14)==0xF0);
        const uint8_t *record=image+0x17C0+(i+1)*0x80;
        if(record[0x32]==0xFF&&record[0x33]==0xFF)visual_only_trims++;
    }
    assert(horizontal_trims>0);
    assert(visual_only_trims>0);
    free(image);image=NULL;
    trim.complex_collisions=1;
    assert(port_generated_map_image_build_trimmings(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,3,3,1024.0f,NULL,&image,&length));
    trim_collision=rd(image+8);
    trimmed_faces=(size_t)(image[0x2c]|image[0x2d]<<8)-1;
    for(size_t i=0;i<trimmed_faces;i++){
        const uint8_t *mesh=image+trim_collision+i*0xF0;
        const uint8_t *record=image+0x17C0+(i+1)*0x80;
        assert(rd(mesh)==1);
        assert((record[0x32]|record[0x33]<<8)==i);
    }
    free(image);image=NULL;
    PortSurfaceNoise noise={37,4,0.5f,2.0f,{1,1,1,1,1,1},
                            97,4,0.5f,2.0f,{1,1,1,1,1,1},
                            211,4,0.5f,2.0f,16.0f,128.0f,{1,1,1,1,1,1},{1,1,1,1,1,1}};
    for(int set=0;set<2;set++)for(int kind=0;kind<6;kind++)noise.baseline[set][kind]=128;
    noise.color_range=32;
    const unsigned set_b[6]={1,1,1,1,1,1};
    PortSurfaceNoise quiet=noise;
    memset(quiet.enabled,0,sizeof(quiet.enabled));
    memset(quiet.blend_enabled,0,sizeof(quiet.blend_enabled));
    memset(quiet.uv_enabled,0,sizeof(quiet.uv_enabled));
    memset(quiet.boundary_enabled,0,sizeof(quiet.boundary_enabled));
    assert(port_generated_map_image_build_blend(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,set_b,&quiet,3,3,1024.0f,NULL,&image,&length));
    size_t quiet_bytes=length,quiet_records=(size_t)(image[0x2c]|image[0x2d]<<8);
    free(image);image=NULL;
    assert(port_generated_map_image_build_trimmings(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,3,3,1024.0f,NULL,&image,&length));
    assert(length==quiet_bytes&&(size_t)(image[0x2c]|image[0x2d]<<8)==quiet_records);
    free(image);image=NULL;
    assert(port_generated_map_image_build_blend(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,set_b,&noise,3,3,1024.0f,NULL,&image,&length));
    assert(image&&rd(image+4)<rd(image+8)&&rd(image+8)<length);
    free(image);image=NULL;
    uint8_t large_cells[64*32];memset(large_cells,1,sizeof(large_cells));
    FloorPlan large={64,32,large_cells};
    PortSurfaceNoise large_noise=noise;
    for(int i=1;i<6;i++){
        large_noise.enabled[i]=0;large_noise.blend_enabled[i]=0;
        large_noise.uv_enabled[i]=0;large_noise.boundary_enabled[i]=0;
    }
    PortSurfaceNoise plain_noise=large_noise;
    memset(plain_noise.blend_enabled,0,sizeof(plain_noise.blend_enabled));
    memset(plain_noise.uv_enabled,0,sizeof(plain_noise.uv_enabled));
    memset(plain_noise.boundary_enabled,0,sizeof(plain_noise.boundary_enabled));
    assert(port_generated_map_image_build_blend(&large,NULL,0,0,10,0,0,NULL,NULL,
        set_b,&plain_noise,3,3,1024.0f,NULL,&image,&length));
    assert(length<=0xA80000&&port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    assert(port_generated_map_image_build_blend(&large,NULL,0,0,10,0,0,NULL,NULL,
        set_b,&large_noise,3,3,1024.0f,NULL,&image,&length));
    assert(length>0x480000&&length<=0xA80000);
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    /* Exercise the costly combination with a full 64x32 floor and three
       independently inset trimming bands, using 128-unit blended tiles. */
    GeneratedWallTrimmings combined={32,{{1,128,0,0},{1,32,16,32},{1,16,32,0}},0};
    assert(port_generated_map_image_build_blend(&large,NULL,0,0,10,0,0,
        &combined,trim_indices,set_b,&large_noise,3,3,1024.0f,NULL,&image,&length));
    assert(port_generated_install_image(0,image,length));
    fprintf(stderr,"combined trimmed/blended 64x32: %zu bytes, %u records\n",
            length,(unsigned)(image[0x2c]|image[0x2d]<<8));
    port_generated_clear_image();image=NULL;
    uint8_t large_zones[64*32];
    for(int y=0;y<32;y++)for(int x=0;x<64;x++)large_zones[y*64+x]=x<32?1:2;
    assert(port_generated_map_image_build_zones(&large,NULL,large_zones,0,0,10,0,0,
        &combined,trim_indices,set_b,&large_noise,3,3,512.0f,384.0f,NULL,&image,&length));
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    uint8_t budget_image[0x80]={0};
    budget_image[0x3c]=1;
    assert(!port_generated_install_image(0,budget_image,0xA80001));
    budget_image[0x3c]=0xB9;budget_image[0x3d]=0x0B; /* 3001 records */
    assert(!port_generated_install_image(0,budget_image,sizeof(budget_image)+0x17C0));
    assert(port_generated_map_image_build_trimmings(&plan,NULL,0,0,10,1,1,
        &trim,trim_indices,3,3,1024.0f,NULL,&image,&length));
    assert(port_generated_install_image(0,image,length));
    port_generated_clear_image();image=NULL;
    free(image);fclose(disc);return 0;
}

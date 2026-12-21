from pathlib import Path
src=Path('port/overlay/overlay.cpp').read_text()
src=src.replace('options.seed = next_seed;', '{ static unsigned test_seed_index=0; static const int test_seeds[]={67482900,190037225,464418348,123456,777777}; options.seed=test_seeds[test_seed_index++%5]; }')
src=src.replace('static int active_generated_id=-1;','static bool portal_test_bootstrap=false;static int portal_test_id=0;\nstatic int active_generated_id=-1;')
src=src.replace('    if(background){\n        GeneratedMap *target=', '    if(portal_test_bootstrap)generated_id=portal_test_id;\n    if(background&&!portal_test_bootstrap){\n        GeneratedMap *target=')
src=src.replace('                selected_id = entry->id;generated_for_transition=true;','''                selected_id = entry->id;generated_for_transition=true;
                if(entry->surface_noise.ceiling_style[0]!=PORT_CEILING_DOME||entry->surface_noise.ceiling_style[1]!=PORT_CEILING_CAVE||
                   entry->surface_noise.ceiling_height[0]!=256||entry->surface_noise.ceiling_height[1]!=512)std::abort();
                if(!entry->surface_noise.spline_enabled[0]||!entry->surface_noise.spline_enabled[1]||entry->surface_noise.spline_resolution[0]!=3||entry->surface_noise.spline_resolution[1]!=3)std::abort();
                if(entry->spawn_reservations[entry->spawn_y*entry->plan.width+entry->spawn_x]!=1 ||
                   entry->spawn_reservations[entry->exit_y*entry->plan.width+entry->exit_x]!=1)std::abort();
                std::fprintf(stderr,"TEST map %d seed %d entrance %d,%d exit %d,%d\\n",entry->id,entry->seed,entry->spawn_x,entry->spawn_y,entry->exit_x,entry->exit_y);''')
src=src.replace('    if(portal_test_bootstrap)generated_id=portal_test_id;', '    if(portal_test_bootstrap){generated_id=portal_test_id;story_selection=1;story_vial_minimum=3;story_provide_stool=true;story_stool_y_adjust=-16;door_options.small_max_width=1;surface_noise.ceiling_style[0]=PORT_CEILING_DOME;surface_noise.ceiling_style[1]=PORT_CEILING_CAVE;surface_noise.ceiling_height[0]=256;surface_noise.ceiling_height[1]=512;wall_style[0]=wall_style[1]=1;surface_noise.spline_enabled[0]=surface_noise.spline_enabled[1]=1;surface_noise.spline_resolution[0]=surface_noise.spline_resolution[1]=3;}')
src+='''
extern "C" int portal_integration_test(const char *disc){
    port_disc_open(disc,NULL);
    uint8_t cells[16*16]={};std::vector<uint8_t> zones(256,1);
    for(int y=1;y<15;y++)for(int x=1;x<15;x++)cells[y*16+x]=1;
    FloorPlan plan{16,16,cells};PackedPrefabs packed;std::string error;
    int entrance,exit;
    if(!port_generated_portals(&plan,nullptr,21,0,&entrance,&exit))return 1;
    if(entrance%16!=1)return 2;
    if(!pack_prefabs(plan,zones,entrance,exit+1,{},{},{},123,packed,error)){
        std::fprintf(stderr,"Symbol packing error: %s\\n",error.c_str());return 3;
    }
    if(packed.image.count!=1 || !packed.reserved[entrance] || !packed.reserved[exit])return 4;
    const uint8_t *record=packed.records.data();
    if(texture_u16(record+0x30)!=253 || texture_u16(record+0x34)!=65535)return 5;
    float scale;std::memcpy(&scale,record+0x20,4);
    const uint8_t *symbol=packed.plain.data();int min_x=32767,max_x=-32768,min_z=32767,max_z=-32768;
    for(unsigned part=0;part<texture_u16(symbol+4);part++){
        unsigned part_at=16+part*48,block=texture_u32(symbol+part_at+0x24);
        for(unsigned k=0;k<texture_u16(symbol+part_at+0x28);k++){
            unsigned vertices=texture_u16(symbol+block+0x70)&32767;
            for(unsigned j=0;j<vertices;j++){
                int x=(int16_t)texture_u16(symbol+block+0x90+j*32),z=(int16_t)texture_u16(symbol+block+0x94+j*32);
                min_x=std::min(min_x,x);max_x=std::max(max_x,x);min_z=std::min(min_z,z);max_z=std::max(max_z,z);
            }
            block+=(texture_u16(symbol+block)+1)*16;
        }
    }
    if(std::abs((max_x-min_x)*scale-256)>0.01f || std::abs((max_z-min_z)*scale-256)>0.01f)return 6;
    int story_cell=port_generated_story_cell(&plan,nullptr,entrance,packed.reserved.data());if(!story_cell)return 29;
    PackedPrefabs with_stool;
    if(!pack_prefabs(plan,zones,entrance,exit+1,{},{},{},123,with_stool,error,{story_cell},story_cell,-16))return 30;
    if(with_stool.image.count!=2 || texture_u16(with_stool.records.data()+128+0x30)!=59)return 31;
    float npc_position[3];
    if(!port_generated_npc_position(&plan,nullptr,story_cell,0,npc_position,nullptr))return 32;
    const uint8_t *stool=with_stool.records.data()+128;float stool_position[3];std::memcpy(stool_position,stool,12);
    if(stool_position[0]!=npc_position[0]||stool_position[2]!=npc_position[2]||stool_position[1]!=-16)return 33;
    PackedPrefabs lowered_stool;
    if(!pack_prefabs(plan,zones,entrance,exit+1,{},{},{},123,lowered_stool,error,{story_cell},story_cell,24))return 34;
    float lowered_y;std::memcpy(&lowered_y,lowered_stool.records.data()+128+4,4);if(lowered_y!=24)return 35;
    unsigned models[13]={};PortEnemySpawnOptions enemies{};enemies.prize_item=114;
    PortItemSpawnOptions items{};items.prize_item=114;items.prefabs=&with_stool.image;items.reserved_cells=with_stool.reserved.data();items.story_cell=story_cell;
    uint8_t *image=nullptr;size_t bytes=0;
    if(!port_generated_map_image_build_items(&plan,nullptr,zones.data(),0,models,nullptr,0,nullptr,nullptr,
       entrance%16,entrance/16,512,384,nullptr,&enemies,&items,&image,&bytes))return 7;
    if(!port_generated_install_image(0,image,bytes))return 8;
    std::vector<uint8_t> copy(bytes);if(!port_generated_copy_map(0,copy.data(),bytes))return 9;
    port_generated_set_exit(exit%16,exit/16);
    float x=(exit%16+0.5f)*256,z=(exit/16+0.5f)*256;
    if(port_generated_exit_reached(0,x+33,-50,z))return 10;
    if(port_generated_exit_reached(1,x,-50,z))return 11;
    if(!port_generated_exit_reached(0,x+32,-50,z-32))return 12;
    if(port_generated_exit_reached(0,x,-50,z))return 13;
    port_generated_clear_image();if(port_generated_exit_reached(0,x,-50,z))return 14;
    // Bootstrap generated maps through the real non-UI generation/assembly path.
    portal_test_bootstrap=true;portal_test_id=10;map_generator_section(true);
    if(active_generated_id!=10){std::fprintf(stderr,"generation error %s\\n",generated_portal_message.c_str());return 20;}
    portal_test_bootstrap=false;map_generator_section(true);if(active_generated_id!=10){std::fprintf(stderr,"generation error %s\\n",generated_portal_message.c_str());return 21;}
    portal_test_bootstrap=true;portal_test_id=20;map_generator_section(true);if(active_generated_id!=20){std::fprintf(stderr,"generation error %s\\n",generated_portal_message.c_str());return 22;}
    portal_test_bootstrap=false;active_generated_id=10;map_generator_section(true);if(active_generated_id!=20){std::fprintf(stderr,"generation error %s\\n",generated_portal_message.c_str());return 23;}
    map_generator_section(true);if(active_generated_id!=10){std::fprintf(stderr,"generation error %s\\n",generated_portal_message.c_str());return 24;}
    std::vector<uint8_t> story_loaded(16*1024*1024);
    if(!port_generated_copy_map(0,story_loaded.data(),story_loaded.size()))return 25;
    if(!port_generated_is_lynn(0,108,250))return 26;
    port_generated_select_trader_spawn(108,250);
    const auto *story=port_generated_active_lynn_trade();
    if(!story||story->terms.story_vial_minimum!=3)return 27;
    unsigned at=0x17c0+texture_u16(story_loaded.data()+0x3c)*128+
        texture_u16(story_loaded.data()+0x3e)*64+512+texture_u16(story_loaded.data()+0x40)*128;
    if(texture_u16(story_loaded.data()+at+0x30)!=108)return 28;
    unsigned object_at=0x17c0+texture_u16(story_loaded.data()+0x3c)*128+texture_u16(story_loaded.data()+0x3e)*64+512;
    unsigned stool_at=0;int doors_in_map=0;
    for(unsigned i=0;i<texture_u16(story_loaded.data()+0x40);i++){
        unsigned obj=object_at+i*128,id=texture_u16(story_loaded.data()+obj+0x30);
        if(id==59)stool_at=obj;if(id==26||id==55)doors_in_map++;
    }
    if(!stool_at)return 36;
    float story_position[3],stored_stool[3];std::memcpy(story_position,story_loaded.data()+at,12);
    std::memcpy(stored_stool,story_loaded.data()+stool_at,12);
    if(story_position[0]!=stored_stool[0]||story_position[2]!=stored_stool[2]||stored_stool[1]!=-16)return 37;
    // Two separate interfaces: one-cell and three-cell openings, between actual beams.
    uint8_t door_cells[12*12]={};std::vector<uint8_t> door_zones(12*12);
    for(int y=1;y<11;y++)for(int x=1;x<11;x++){
        door_cells[y*12+x]=1;door_zones[y*12+x]=1;
    }
    // Remove a separating wall except for the two openings.
    for(int y=1;y<11;y++){
        if(y!=2 && (y<5||y>7))door_cells[y*12+5]=0;
        for(int x=6;x<11;x++)door_zones[y*12+x]=2;
        if(door_cells[y*12+5])door_zones[y*12+5]=2;
    }
    FloorPlan dp{12,12,door_cells};DoorPlacementOptions dop;GeneratedWallTrimmings dt{};
    dt.beam_enabled=1;dt.wall_depth=dt.corridor_wall_depth=16;
    auto planned=plan_doors(dp,door_zones,dop,dt,512,384);
    if(planned.size()!=2||!planned[0].small||planned[1].small)return 40;
    if(planned[0].width!=200||planned[1].width!=300||planned[0].x!=5*256+8)return 41;
    std::vector<uint8_t> transposed(144),tz(144);
    for(int y=0;y<12;y++)for(int x=0;x<12;x++){transposed[x*12+y]=door_cells[y*12+x];tz[x*12+y]=door_zones[y*12+x];}
    FloorPlan tp{12,12,transposed.data()};auto rotated=plan_doors(tp,tz,dop,dt,512,384);
    if(rotated.size()!=2||rotated[0].yaw!=0||rotated[1].width!=300)return 42;
    dop.enabled=false;if(!plan_doors(dp,door_zones,dop,dt,512,384).empty())return 43;dop.enabled=true;
    dt.beam_enabled=0;if(!plan_doors(dp,door_zones,dop,dt,512,384).empty())return 44;dt.beam_enabled=1;
    if(!plan_doors(dp,door_zones,dop,dt,512,512).empty())return 45;
    PackedPrefabs doors_packed;error.clear();
    if(!pack_prefabs(dp,door_zones,13,0,{},{},{},123,doors_packed,error,{},0,0,nullptr,&dop,&dt,512,384)){
        std::fprintf(stderr,"Door packing: %s\\n",error.c_str());return 46;
    }
    if(doors_packed.image.count!=2||texture_u16(doors_packed.records.data()+0x30)!=55||
        texture_u16(doors_packed.records.data()+128+0x30)!=26)return 47;
    for(int i=0;i<2;i++){
        const uint8_t *r=doors_packed.records.data()+i*128;float scale_x,scale_y,yaw,position[3];
        std::memcpy(&scale_x,r+0x20,4);std::memcpy(&scale_y,r+0x24,4);std::memcpy(&yaw,r+0x14,4);std::memcpy(position,r,12);
        if(std::abs(scale_x-1.0f)>0.001f||
           std::abs(scale_y-(i?384.0f/350:384.0f/300))>0.001f||yaw!=planned[i].yaw)return 48;
        if(position[0]!=planned[i].x||position[2]!=planned[i].z||position[1]!=0)return 49;
        if(texture_u16(r+0x36)==65535||texture_u16(r+0x40)||texture_u16(r+0x44)||r[0x3b]!=255)return 50;
        for(int cell:planned[i].cells)if(!doors_packed.reserved[cell])return 51;
    }
    // The clear gap is formed by extending existing posts inward, with solid
    // collision; the original outside edges never move toward the wall.
    auto check_beam_gaps=[&](const FloorPlan &floor,const std::vector<uint8_t> &zone,const PortPrefabImage &image){
        GeneratedWallTrimmings fitted=dt;fitted.door_gaps=image.door_gaps;fitted.door_gap_count=image.door_gap_count;
        GeneratedGeometry geometry{};
        if(!generated_geometry_build_trimmings_zones(&floor,nullptr,zone.data(),0,512,384,0,&fitted,&geometry))return false;
        bool ok=true;
        for(size_t i=0;i<image.door_gap_count;i++){
            auto gap=image.door_gaps[i];float span=std::hypot(gap.x1-gap.x0,gap.z1-gap.z0);
            float tx=(gap.x1-gap.x0)/span,tz=(gap.z1-gap.z0)/span;
            float targets[4]={-16,(span-gap.width)/2,(span+gap.width)/2,span+16};bool found[4]={};
            for(size_t k=0;k<geometry.count;k++){
                auto &face=geometry.surfaces[k];if(face.kind!=GENERATED_BEAM)continue;
                float lo=1e20f,hi=-1e20f,ylo=1e20f,yhi=-1e20f;
                for(auto v:face.corners){float t=(v.x-gap.x0)*tx+(v.z-gap.z0)*tz;
                    lo=std::min(lo,t);hi=std::max(hi,t);ylo=std::min(ylo,v.y);yhi=std::max(yhi,v.y);}
                if(hi-lo>0.01f||yhi!=0||ylo>=0)continue;
                for(int q=0;q<4;q++)if(std::abs(lo-targets[q])<0.01f){
                    found[q]=true;if((q==1||q==2)&&gap.width<span&&!face.collision_enabled)ok=false;
                }
            }
            for(bool hit:found)ok&=hit;
        }
        generated_geometry_free(&geometry);return ok;
    };
    if(doors_packed.image.door_gap_count!=2||!check_beam_gaps(dp,door_zones,doors_packed.image))return 56;
    PackedPrefabs rotated_doors;
    if(!pack_prefabs(tp,tz,13,0,{},{},{},123,rotated_doors,error,{},0,0,nullptr,&dop,&dt,512,384)||
       !check_beam_gaps(tp,tz,rotated_doors.image))return 57;
    dop.small.width=dop.big.width=512;
    auto capped=plan_doors(dp,door_zones,dop,dt,512,384);
    if(capped[0].width!=256||capped[1].width!=512)return 58;
    PackedPrefabs wide_doors;
    if(!pack_prefabs(dp,door_zones,13,0,{},{},{},123,wide_doors,error,{},0,0,nullptr,&dop,&dt,512,384)||
       !check_beam_gaps(dp,door_zones,wide_doors.image))return 59;
    dop.small.width=0;dop.big.width=1500;
    auto clamped=plan_doors(dp,door_zones,dop,dt,512,384);
    if(clamped[0].width!=200||clamped[1].width!=768)return 60;
    dop.small.width=dop.big.width=1000;
    uint8_t large_cells[144];std::memcpy(large_cells,door_cells,sizeof(large_cells));
    auto large_zones=door_zones;
    for(int y=8;y<=9;y++){large_cells[y*12+5]=1;large_zones[y*12+5]=2;}
    FloorPlan large_plan{12,12,large_cells};
    auto large_doors=plan_doors(large_plan,large_zones,dop,dt,512,384);
    if(large_doors.size()!=2||large_doors[0].width!=256||large_doors[1].width!=1000)return 63;
    PackedPrefabs thousand;
    if(!pack_prefabs(large_plan,large_zones,13,0,{},{},{},123,thousand,error,{},0,0,nullptr,&dop,&dt,512,384)||
       !check_beam_gaps(large_plan,large_zones,thousand.image))return 64;
    dop.small.width=200;dop.big.width=300;
    auto reversed=plan_doors(dp,door_zones,dop,dt,384,512);
    if(reversed[0].x!=5*256-8||reversed[0].width!=200||reversed[1].width!=300)return 61;
    PackedPrefabs protected_doors;
    if(!pack_prefabs(dp,door_zones,planned[0].cells[0],0,{},{},{},123,protected_doors,error,{},0,0,nullptr,&dop,&dt,512,384)||protected_doors.image.count!=1)return 52;
    if(protected_doors.image.door_gap_count!=1)return 62;
    dop.small_max_width=3;PackedPrefabs both_small;
    if(!pack_prefabs(dp,door_zones,13,0,{},{},{},123,both_small,error,{},0,0,nullptr,&dop,&dt,512,384)||
       both_small.image.count!=2||both_small.image.skinned_count!=1||both_small.image.motion_count!=1)return 53;
    if(texture_u16(both_small.records.data()+128+0x30)!=55)return 54;
    dt.sill_enabled=1;dt.sill_height=4;dt.transom_enabled=1;dt.transom_height=8;
    auto trimmed=plan_doors(dp,door_zones,dop,dt,512,384);if(trimmed[0].height!=372)return 55;
    port_generated_clear_image();
    std::puts("PASS: independent door widths, inward solid beam extensions, width clamps, no beam shrink, threshold, orthogonal orientation, closed-pose fitting, unlocked animated doors, portal reservations, shared assets, and ceiling/door settings across regeneration.");
    std::puts("PASS: Story NPC stool exact X/Z and independent Y, preserved across portal regeneration; cardinal entrance, exit marker model/collision/scale, reserved cells, 64x64 trigger, fresh-seed self/next/wrap generation without UI.");return 0;
}
'''
Path('out/portal_integration_overlay.cpp').write_bytes(src.encode())
Path('out/portal_integration_main.c').write_text('int portal_integration_test(const char*);int main(int n,char **v){return portal_integration_test(v[1]);}')

import subprocess as sp,json
r=Path.cwd();d=r/"out/windows-clang"
commands=json.loads((d/"compile_commands.json").read_text())
cmd=next(c["command"] for c in commands if c["file"].endswith("/overlay.cpp"))
sp.run(cmd[:cmd.rindex(" -o ")]+" -I../../port/overlay -o ../portal_integration_overlay.obj -c ../portal_integration_overlay.cpp",cwd=d,check=True)
sp.run(["clang","-c","../portal_integration_main.c","-o","../portal_integration_main.obj"],cwd=d,check=True)
lines=(d/"build.ninja").read_text().splitlines()
i=next(i for i,l in enumerate(lines) if l.startswith("build kf4.exe ") or l.startswith("build kf4.exe:"))
objs=lines[i].split(": ",1)[1].split(" | ")[0].split()[1:]
libs=next(l.split(" = ",1)[1] for l in lines[i+1:i+12] if "LINK_LIBRARIES =" in l)
main=next(o for o in objs if o.endswith("/main_host.c.obj"))
sp.run(["llvm-objcopy","--redefine-sym","main=kf4_host_main",main,"../portal_host.obj"],cwd=d,check=True)
objs[objs.index(main)]="../portal_host.obj"
rsp=d/"portal_link.rsp"
rsp.write_text(" ".join(objs)+" ../portal_integration_overlay.obj ../portal_integration_main.obj "+libs+" -o portal_integration_test.exe")
sp.run(["clang++","@portal_link.rsp"],cwd=d,check=True)
sp.run([str(d/"portal_integration_test.exe"),str(r.parent/"KingsFieldTAC")],cwd=d,check=True)

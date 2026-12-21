#include "port/generated_geometry.h"
#include <assert.h>

static int in_range(float value,float a,float b){return value>a&&value<b;}
static void check_coverage(unsigned pattern){
    uint8_t cells[16];FloorPlan p={4,4,cells};GeneratedGeometry g={0};
    for(int i=0;i<16;i++)cells[i]=(uint8_t)((pattern>>i)&1);
    assert(generated_geometry_build_room(&p,&g));
    for(int y=0;y<4;y++)for(int x=0;x<4;x++){
        int covering=0;
        float px=(x+0.5f)*GENERATED_CELL_SIZE,pz=(y+0.5f)*GENERATED_CELL_SIZE;
        for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_FLOOR){
            GeneratedSurface *s=&g.surfaces[i];
            covering+=in_range(px,s->corners[0].x,s->corners[1].x)&&
                      in_range(pz,s->corners[0].z,s->corners[2].z);
        }
        assert(covering==cells[y*4+x]);
    }
    for(int x=0;x<=4;x++)for(int y=0;y<4;y++){
        int left=x>0?cells[y*4+x-1]:0,right=x<4?cells[y*4+x]:0,covering=0;
        for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL){
            GeneratedSurface *s=&g.surfaces[i];
            float mid=(y+0.5f)*GENERATED_CELL_SIZE;
            covering+=(s->corners[0].x==x*GENERATED_CELL_SIZE&&
                       s->corners[1].x==x*GENERATED_CELL_SIZE&&
                       in_range(mid,s->corners[0].z<s->corners[2].z?s->corners[0].z:s->corners[2].z,
                                    s->corners[0].z>s->corners[2].z?s->corners[0].z:s->corners[2].z));
        }
        assert(covering==(left!=right));
    }
    for(int y=0;y<=4;y++)for(int x=0;x<4;x++){
        int above=y>0?cells[(y-1)*4+x]:0,below=y<4?cells[y*4+x]:0,covering=0;
        for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL){
            GeneratedSurface *s=&g.surfaces[i];
            float mid=(x+0.5f)*GENERATED_CELL_SIZE;
            covering+=(s->corners[0].z==y*GENERATED_CELL_SIZE&&
                       s->corners[1].z==y*GENERATED_CELL_SIZE&&
                       in_range(mid,s->corners[0].x<s->corners[2].x?s->corners[0].x:s->corners[2].x,
                                    s->corners[0].x>s->corners[2].x?s->corners[0].x:s->corners[2].x));
        }
        assert(covering==(above!=below));
    }
    generated_geometry_free(&g);
}

int main(void){
    uint8_t cells[9]={0,0,0,0,1,0,0,0,0};
    FloorPlan trim_plan={3,3,cells};GeneratedGeometry trimmed={0};
    GeneratedWallTrimmings trims={16,{{1,128,0,0},{1,32,32,0},{1,16,0,0}}};
    assert(generated_geometry_build_trimmings(&trim_plan,NULL,0,1024,0,&trims,&trimmed));
    int full_walls=0,uncollidable_trims=0;
    for(size_t i=0;i<trimmed.count;i++){
        GeneratedSurface *face=&trimmed.surfaces[i];
        if(face->kind==GENERATED_FLOOR)continue;
        if(!face->collision_enabled){uncollidable_trims++;continue;}
        assert(face->collision_corners[0].y==0);
        assert(face->collision_corners[1].y==-1024);
        assert(face->collision_corners[2].y==-1024);
        assert(face->collision_corners[3].y==0);
        assert(face->collision_corners[0].x==face->collision_corners[1].x);
        assert(face->collision_corners[0].z==face->collision_corners[1].z);
        assert(face->collision_corners[0].x==256||face->collision_corners[0].x==512||
               face->collision_corners[0].z==256||face->collision_corners[0].z==512);
        full_walls++;
    }
    assert(full_walls==4&&uncollidable_trims>0);
    generated_geometry_free(&trimmed);
    GeneratedWallTrimmings depth_only={32,{{0,128,0,0},{0,32,0,0},{0,16,0,0}},0};
    assert(generated_geometry_build_trimmings(&trim_plan,NULL,0,1024,0,&depth_only,&trimmed));
    int main_floor=0,visual_patches=0;
    for(size_t i=0;i<trimmed.count;i++)if(trimmed.surfaces[i].kind==GENERATED_FLOOR){
        if(trimmed.surfaces[i].collision_enabled)main_floor++;
        else visual_patches++;
    }
    assert(main_floor==1&&visual_patches>0);
    generated_geometry_free(&trimmed);
    trims.complex_collisions=1;
    assert(generated_geometry_build_trimmings(&trim_plan,NULL,0,1024,0,&trims,&trimmed));
    int detailed_walls=0,collidable_ledges=0;
    for(size_t i=0;i<trimmed.count;i++){
        GeneratedSurface *face=&trimmed.surfaces[i];
        assert(face->collision_enabled);
        for(int k=0;k<4;k++){
            assert(face->collision_corners[k].x==face->corners[k].x);
            assert(face->collision_corners[k].y==face->corners[k].y);
            assert(face->collision_corners[k].z==face->corners[k].z);
        }
        if(face->kind==GENERATED_WALL)detailed_walls++;
        if(face->kind==GENERATED_RAIL&&face->corners[0].y==face->corners[1].y)
            collidable_ledges++;
    }
    assert(detailed_walls>0&&collidable_ledges>0);
    generated_geometry_free(&trimmed);
    FloorPlan map={3,3,cells};GeneratedGeometry g={0};
    GeneratedCollisionTriangle *triangles=0;size_t count=0;
    assert(generated_geometry_build_room(&map,&g));
    assert(g.count==5);
    assert(g.surfaces[0].kind==GENERATED_FLOOR);
    assert(g.surfaces[0].corners[0].x==256);
    assert(g.surfaces[0].corners[0].z==256);
    assert(g.surfaces[0].corners[0].y==0);
    for(size_t i=1;i<5;i++)assert(g.surfaces[i].kind==GENERATED_WALL);
    assert(g.surfaces[1].corners[1].y==-1024);
    assert(generated_collision_build(&g,&triangles,&count));
    assert(count==g.count*2);
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *s=&g.surfaces[i];
        const GeneratedCollisionTriangle *a=&triangles[i*2],*b=&triangles[i*2+1];
        assert(a->kind==s->kind&&b->kind==s->kind);
        for(int axis=0;axis<3;axis++){
            assert(a->corners[axis].x==s->corners[axis].x);
            assert(a->corners[axis].y==s->corners[axis].y);
            assert(a->corners[axis].z==s->corners[axis].z);
        }
        assert(b->corners[0].x==s->corners[0].x);
        assert(b->corners[1].y==s->corners[2].y);
        assert(b->corners[2].z==s->corners[3].z);
    }
    generated_collision_free(triangles);
    generated_geometry_free(&g);
    cells[5]=1;
    assert(generated_geometry_build_room(&map,&g));
    assert(g.count==5); /* two floor cells share one floor quad, with four perimeter walls */
    assert(g.surfaces[0].corners[1].x-g.surfaces[0].corners[0].x==512);
    generated_geometry_free(&g);
    for(int i=0;i<9;i++)cells[i]=1;
    assert(generated_geometry_build_room(&map,&g));
    assert(g.count==5); /* one 768x768 floor and four complete boundary walls */
    assert(g.surfaces[0].corners[1].x-g.surfaces[0].corners[0].x==768);
    generated_geometry_free(&g);
    for(unsigned pattern=0;pattern<65536;pattern++)check_coverage(pattern);
    for(int i=0;i<9;i++)cells[i]=1;
    assert(generated_geometry_build_room(&map,&g));
    const int detail[6]={1,0,0,0,0,0};
    assert(generated_geometry_split_visual_surfaces(&g,detail));
    int split_floors=0;
    for(size_t i=0;i<g.count;i++)split_floors+=g.surfaces[i].kind==GENERATED_FLOOR;
    assert(split_floors==4);
    generated_geometry_free(&g);
    for(int i=0;i<9;i++)cells[i]=0;
    cells[4]=1;
    GeneratedWallTrimmings trim={16,{{1,128,0,0},{1,32,16,64},{1,16,32,0}}};
    assert(generated_geometry_build_trimmings(&map,NULL,0,1024,1,&trim,&g));
    int dado=0,rail=0,cornice=0,caps=0;
    for(size_t i=0;i<g.count;i++){
        GeneratedSurface *s=&g.surfaces[i];
        if(s->kind>=GENERATED_DADO&&s->kind<=GENERATED_CORNICE){
            int horizontal=s->corners[0].y==s->corners[1].y;
            caps+=horizontal;
            if(s->kind==GENERATED_DADO)dado++;
            if(s->kind==GENERATED_RAIL)rail++;
            if(s->kind==GENERATED_CORNICE)cornice++;
        }
    }
    assert(dado==8&&rail==4&&cornice==8&&caps==8);
    generated_geometry_free(&g);
    trim.trim[0].enabled=trim.trim[1].enabled=trim.trim[2].enabled=0;
    assert(generated_geometry_build_trimmings(&map,NULL,0,1024,0,&trim,&g));
    int joined=0;
    int floor_patches=0;
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_FLOOR)floor_patches++;
    assert(floor_patches==13); /* Original tile, four strips, eight corner wedges. */
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL)
        for(int k=0;k<4;k++)if(g.surfaces[i].corners[k].x==240&&g.surfaces[i].corners[k].z==240)joined++;
    assert(joined==4); /* Both adjoining walls share the inset corner. */
    generated_geometry_free(&g);
    assert(generated_geometry_build_trimmings(&map,NULL,0,1024,1,&trim,&g));
    int ceiling_patches=0;
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_CEILING)ceiling_patches++;
    assert(ceiling_patches==13);
    generated_geometry_free(&g);
    uint8_t cuts[9]={0};cuts[1]=3; /* diagonal wall joins the center floor boundary */
    GeneratedGeometry source={0};
    assert(generated_geometry_build_smoothed(&map,cuts,0,1024,&source));
    assert(generated_geometry_build_trimmings(&map,cuts,0,1024,0,&trim,&g));
    int shared=0;float shared_x=0,shared_z=0;
    assert(g.count>source.count);
    size_t mapped=0;
    for(size_t i=0;i<source.count;i++)if(source.surfaces[i].kind==GENERATED_WALL)
        {
        while(mapped<g.count&&g.surfaces[mapped].kind!=GENERATED_WALL)mapped++;
        assert(mapped<g.count);
        for(int k=0;k<4;k+=3)if(source.surfaces[i].corners[k].x==256&&
                                 source.surfaces[i].corners[k].z==256){
            float x=g.surfaces[mapped].corners[k].x,z=g.surfaces[mapped].corners[k].z;
            if(shared++)assert(x==shared_x&&z==shared_z);
            shared_x=x;shared_z=z;
        }
        mapped++;
        }
    assert(shared>=2);
    for(size_t i=0;i<g.count;i++)for(int k=0;k<4;k++){
        assert(g.surfaces[i].corners[k].x==g.surfaces[i].corners[k].x);
        assert(g.surfaces[i].corners[k].z==g.surfaces[i].corners[k].z);
    }
    generated_geometry_free(&g);
    generated_geometry_free(&source);
    /* A lower ceiling next to a chamber leaves an overhanging wall. Its
       trimmed center, beam ends, and ceiling join must stay distinct. */
    uint8_t zone_cells[12]={0,0,0,0, 0,1,1,0, 0,0,0,0};
    uint8_t zones[12]={0,0,0,0, 0,1,2,0, 0,0,0,0};
    FloorPlan zone_plan={4,3,zone_cells};
    GeneratedWallTrimmings framed={32,{{1,128,0,0},{1,32,48,0},{1,16,16,0}},0,1,16,2};
    framed.corridor_wall_depth=32;
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,512,384,0,&framed,&g));
    int beams=0,beam_wall_cells=0,overhang_rails=0,overhang_cornices=0,ceiling_joins=0,inset_overhang=0,inset_low_ceiling=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *face=&g.surfaces[i];
        if(face->kind==GENERATED_BEAM){
            assert(!face->collision_enabled);
            if(face->corners[0].y==0&&face->corners[1].y==-512){
                beams++;
                float z=(face->corners[0].z+face->corners[3].z)*0.5f;
                if(z<256||z>512)beam_wall_cells++;
            }
        }
        if(face->kind==GENERATED_RAIL&&face->corners[0].y<=-384&&
           face->corners[0].y>=-512&&!face->collision_enabled)overhang_rails++;
        if(face->kind==GENERATED_CORNICE&&face->corners[0].y<=-384&&
           face->corners[0].y>=-512&&!face->collision_enabled)overhang_cornices++;
        if(face->kind==GENERATED_WALL&&face->corners[0].y==-384&&
           face->corners[1].y==-464&&!face->collision_enabled&&
           face->corners[0].x==512+framed.wall_depth&&
           face->corners[3].x==512+framed.wall_depth)inset_overhang++;
        if(face->kind==GENERATED_CEILING&&!face->collision_enabled&&
           face->corners[0].y==-384)ceiling_joins++;
        if(face->kind==GENERATED_CEILING&&face->collision_enabled&&
           face->corners[0].y==-384&&face->corners[0].x==512+framed.wall_depth)
            inset_low_ceiling++;
        if(face->kind==GENERATED_CEILING&&face->collision_enabled&&face->corners[0].y==-384&&
           face->corners[0].z>=256&&face->corners[0].z<=512)
            for(int k=0;k<4;k++)assert(face->corners[k].x>=512+framed.wall_depth);
    }
    assert(beams==8&&beam_wall_cells>=4&&overhang_rails>0&&overhang_cornices>0&&ceiling_joins>0&&inset_overhang>0&&inset_low_ceiling>0);
    generated_geometry_free(&g);
    framed.beam_to_low_ceiling=1;
    framed.sill_enabled=framed.transom_enabled=1;
    framed.sill_height=framed.transom_height=4;
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,512,384,0,&framed,&g));
    int short_beam_faces=0,sill_faces=0,sill_visual_sides=0,transom_faces=0,upper_corner_faces=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *face=&g.surfaces[i];
        if(face->kind==GENERATED_WALL&&!face->collision_enabled&&
           face->corners[0].y==-384&&face->corners[1].y==-512)
            upper_corner_faces++;
        if(face->kind!=GENERATED_BEAM)continue;
        if(face->corners[0].y==0&&face->corners[1].y==-384){
            assert(!face->collision_enabled);
            short_beam_faces++;
        }
        if(face->corners[0].y==0&&face->corners[1].y==-4){
            assert(!face->collision_enabled);
            sill_visual_sides++;
        }
        if(face->collision_enabled){
            if(face->corners[0].y==0||face->corners[0].y==-4){
                for(int k=0;k<4;k++)assert(face->corners[k].z>=256&&face->corners[k].z<=512);
                sill_faces++;
            }else if(face->corners[0].y==-380||face->corners[0].y==-384){
                transom_faces++;
            }
        }
    }
    assert(short_beam_faces==8&&upper_corner_faces==0&&sill_visual_sides==4&&sill_faces==1&&transom_faces==6);
    generated_geometry_free(&g);
    framed.beam_to_low_ceiling=framed.sill_enabled=framed.transom_enabled=0;
    framed.corridor_trim[0]=(GeneratedTrim){1,64,48,0};
    framed.corridor_trim[1]=(GeneratedTrim){0,32,0,0};
    framed.corridor_trim[2]=(GeneratedTrim){0,16,0,0};
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,512,384,0,&framed,&g));
    int chamber_dado=0,corridor_dado=0,corridor_floor=0,chamber_floor=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *face=&g.surfaces[i];
        if(face->kind==GENERATED_DADO&&face->corners[0].y==0){
            if(face->zone==1&&face->corners[1].y==-128)chamber_dado++;
            if(face->zone==2&&face->corners[1].y==-64)corridor_dado++;
        }
        if(face->kind==GENERATED_FLOOR&&face->collision_enabled){
            chamber_floor+=face->zone==1;
            corridor_floor+=face->zone==2;
        }
    }
    assert(chamber_dado>0&&corridor_dado>0&&chamber_floor>0&&corridor_floor>0);
    generated_geometry_free(&g);
    for(int t=0;t<3;t++)framed.corridor_trim[t]=(GeneratedTrim){0,0,0,0};
    framed.rail_mode=1;
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,512,384,0,&framed,&g));
    int unsupported_overhang_lips=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *face=&g.surfaces[i];
        if(face->kind==GENERATED_RAIL&&!face->collision_enabled&&
           face->corners[0].y<=-384&&face->corners[0].y>=-512)
            unsupported_overhang_lips++;
    }
    assert(unsupported_overhang_lips==0);
    generated_geometry_free(&g);
    framed.rail_mode=2;
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,384,512,0,&framed,&g));
    int inset_high_corridor=0;
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL&&
        g.surfaces[i].corners[0].y==-384&&g.surfaces[i].corners[1].y==-464&&
        !g.surfaces[i].collision_enabled&&g.surfaces[i].corners[0].x>512)
        inset_high_corridor++;
    assert(inset_high_corridor>0);
    generated_geometry_free(&g);
    framed.rail_mode=1;
    assert(generated_geometry_build_trimmings(&zone_plan,NULL,0,512,0,&framed,&g));
    int dado_lip=0;
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_RAIL&&
        g.surfaces[i].corners[0].y==-128)dado_lip++;
    assert(dado_lip>0);
    generated_geometry_free(&g);
    framed.wall_depth=64;framed.trim[0].depth=64;framed.trim[1].depth=64;
    assert(generated_geometry_build_trimmings(&zone_plan,NULL,0,512,0,&framed,&g));
    generated_geometry_free(&g);
    /* An entrance along the outer wall must meet the beam on both sides,
       even when chamber and corridor insets have different depths. */
    framed.wall_depth=32;framed.corridor_wall_depth=16;
    framed.beam_to_low_ceiling=1;
    framed.trim[0].enabled=framed.trim[1].enabled=framed.trim[2].enabled=0;
    assert(generated_geometry_build_trimmings_zones(&zone_plan,NULL,zones,0,512,384,0,&framed,&g));
    int chamber_join=0,corridor_join=0,beam_corner=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *face=&g.surfaces[i];
        if(face->kind==GENERATED_WALL&&face->zone==1&&
           face->corners[3].x==512&&face->corners[3].z==224)chamber_join++;
        if(face->kind==GENERATED_WALL&&face->zone==2&&
           face->corners[0].x==544&&face->corners[0].z==240)corridor_join++;
        if(face->kind==GENERATED_BEAM&&face->corners[0].x==512&&
           face->corners[0].z==224&&face->corners[1].y==-384)beam_corner++;
    }
    assert(chamber_join>0&&corridor_join>0&&beam_corner>0);
    generated_geometry_free(&g);
    return 0;
}




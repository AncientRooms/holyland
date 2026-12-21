#include "port/floor_zones.h"
#include "port/generated_geometry.h"
#include <assert.h>
#include <string.h>
int main(void){
    uint8_t cells[8*8]={0},cuts[8*8]={0},zones[8*8]={0};
    FloorPlan p={8,8,cells};FloorZoneOptions o={2,8,64};
    for(int y=2;y<6;y++)for(int x=3;x<5;x++)cells[y*8+x]=1;
    assert(floor_zones_build(&p,cuts,&o,zones));
    for(int y=2;y<6;y++)for(int x=3;x<5;x++)assert(zones[y*8+x]==2);
    o.size_min=9;assert(floor_zones_build(&p,cuts,&o,zones));
    for(int y=2;y<6;y++)for(int x=3;x<5;x++)assert(zones[y*8+x]==1);
    o.size_min=8;o.size_max=64;
    o.point_threshold=1;
    assert(floor_zones_build(&p,cuts,&o,zones));
    for(int y=2;y<6;y++)for(int x=3;x<5;x++)assert(zones[y*8+x]==2);
    memset(cells,0,sizeof(cells));
    for(int y=2;y<5;y++)for(int x=2;x<5;x++)cells[y*8+x]=1;
    o.size_max=8;
    assert(floor_zones_build(&p,cuts,&o,zones));
    for(int y=2;y<5;y++)for(int x=2;x<5;x++)assert(zones[y*8+x]==1);
    o.size_max=9;
    assert(floor_zones_build(&p,cuts,&o,zones));
    for(int y=2;y<5;y++)for(int x=2;x<5;x++)assert(zones[y*8+x]==2);
    /* Zone boundaries split wall heights and ceiling rectangles without
       splitting walkable collision cells or introducing a floor step. */
    memset(cells,0,sizeof(cells));memset(zones,0,sizeof(zones));
    cells[3*8+3]=cells[3*8+4]=1;
    zones[3*8+3]=1;zones[3*8+4]=2;
    GeneratedGeometry g={0};
    assert(generated_geometry_build_trimmings_zones(&p,cuts,zones,0,512,384,1,NULL,&g));
    int tall=0,short_wall=0,ceiling384=0,ceiling512=0;
    for(size_t i=0;i<g.count;i++){
        GeneratedSurface *s=&g.surfaces[i];
        if(s->kind==GENERATED_WALL){
            if(s->corners[1].y==-512)tall++;
            if(s->corners[1].y==-384)short_wall++;
        }
        if(s->kind==GENERATED_CEILING){
            if(s->corners[0].y==-384)ceiling384++;
            if(s->corners[0].y==-512)ceiling512++;
        }
    }
    assert(tall&&short_wall&&ceiling384&&ceiling512);
    generated_geometry_free(&g);
    for(int reverse=0;reverse<2;reverse++){
        float chamber=reverse?384:512,corridor=reverse?512:384;
        GeneratedWallTrimmings trims={16,{{1,128,0,0},{1,32,16,0},{1,16,32,0}},0};
        assert(generated_geometry_build_trimmings_zones(&p,cuts,zones,0,chamber,corridor,0,&trims,&g));
        int low_ceiling=0,high_ceiling=0,entrance_wall=0;
        for(size_t i=0;i<g.count;i++){
            GeneratedSurface *s=&g.surfaces[i];
            if(s->kind==GENERATED_CEILING){
                if(s->corners[0].y==-384)low_ceiling++;
                if(s->corners[0].y==-512)high_ceiling++;
            }
            if(s->kind==GENERATED_WALL&&!s->collision_enabled&&
               s->corners[0].y==-384&&s->corners[1].y==-512)entrance_wall++;
        }
        assert(low_ceiling&&high_ceiling==0&&entrance_wall);
        generated_geometry_free(&g);
    }
    return 0;
}

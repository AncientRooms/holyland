#include "port/floor_smoothing.h"
#include "port/generated_geometry.h"
#include "port/generated_model.h"
#include <assert.h>
#include <string.h>
#include <stdlib.h>
int port_disc_find_member(const char *name,uint32_t *sector,uint32_t *size){
    (void)name;(void)sector;(void)size;return 0;
}
int port_disc_read(uint32_t sector,uint32_t count,void *buffer){
    (void)sector;(void)count;(void)buffer;return 0;
}

int main(void){
    uint8_t cells[12*12],cuts[12*12],first[12*12];
    memset(cells,1,sizeof(cells));
    for(int i=2;i<7;i++){
        cells[i*12+i]=0;
        cells[(i+1)*12+i]=0;
    }
    FloorPlan plan={12,12,cells};
    FloorSmoothingOptions options={1,1,2,1};
    assert(floor_smoothing_build(&plan,&options,cuts));
    memcpy(first,cuts,sizeof(cuts));
    int convex=0,concave=0;
    for(int i=0;i<144;i++){
        assert(cells[i]!=1||cuts[i]==0);
        convex+=cuts[i]!=0;
    }
    options.convex_first=0;
    assert(floor_smoothing_build(&plan,&options,cuts));
    for(int i=0;i<144;i++){
        assert(cells[i]!=1||cuts[i]==0);
        concave+=cuts[i]!=0;
    }
    assert(convex>concave&&concave>0);
    assert(first[2*12+2]&&first[7*12+6]);
    assert(!cuts[2*12+2]&&!cuts[7*12+6]);
    uint8_t isolated[5*5],small_cuts[5*5];
    memset(isolated,1,sizeof(isolated));
    isolated[2*5+2]=0;
    FloorPlan single={5,5,isolated};
    options.convex_first=1;
    assert(floor_smoothing_build(&single,&options,small_cuts));
    assert(!small_cuts[2*5+2]); /* default convex minimum protects lone corners */
    isolated[2*5+1]=isolated[3*5+2]=isolated[3*5+1]=0;
    assert(floor_smoothing_build(&single,&options,small_cuts));
    assert(!small_cuts[2*5+2]); /* one backing wall does not make a concave run */
    isolated[1*5+1]=isolated[3*5+3]=0;
    assert(floor_smoothing_build(&single,&options,small_cuts));
    assert(small_cuts[2*5+2]==2); /* both diagonally adjacent wall cells frame it */
    GeneratedGeometry g={0};
    assert(generated_geometry_build_smoothed(&plan,first,GENERATED_FLOOR_Y,1024,&g));
    int diagonals=0,triangles=0;
    for(size_t i=0;i<g.count;i++){
        GeneratedSurface *s=&g.surfaces[i];
        if(s->kind==GENERATED_WALL&&s->corners[0].x!=s->corners[3].x&&
           s->corners[0].z!=s->corners[3].z)diagonals++;
        if(s->kind==GENERATED_FLOOR&&s->corners[2].x==s->corners[3].x&&
           s->corners[2].z==s->corners[3].z)triangles++;
    }
    assert(diagonals==convex&&triangles==convex);
    uint8_t donor[0x90]={0},*models=NULL;
    size_t bytes=0;
    GeneratedVertex *anchors=NULL;
    assert(port_generated_models_write(&g,donor,donor,&models,&bytes,&anchors));
    assert(bytes>0&&models&&anchors);
    free(models);free(anchors);
    generated_geometry_free(&g);
    assert(generated_geometry_build_ceiling(&plan,first,GENERATED_FLOOR_Y,1024,1,&g));
    int floor_count=0,ceiling_count=0;
    for(size_t i=0;i<g.count;i++){
        GeneratedSurface *s=&g.surfaces[i];
        if(s->kind==GENERATED_FLOOR)floor_count++;
        if(s->kind==GENERATED_CEILING){
            ceiling_count++;
            assert(s->corners[0].y==-1024&&s->corners[1].y==-1024);
        }
    }
    assert(floor_count==ceiling_count&&ceiling_count>0);
    uint8_t ceiling_donor[0x90]={0};ceiling_donor[0x40]=0x5A;
    assert(port_generated_models_write_ceiling(&g,donor,donor,ceiling_donor,
                                               &models,&bytes,&anchors));
    size_t offset=0;
    for(size_t i=0;i<g.count;i++){
        if(g.surfaces[i].kind==GENERATED_CEILING)assert(models[offset+0x80]==0x5A);
        offset+=(size_t)models[offset]|(size_t)models[offset+1]<<8|
                (size_t)models[offset+2]<<16|(size_t)models[offset+3]<<24;
    }
    assert(offset==bytes);
    free(models);free(anchors);
    generated_geometry_free(&g);
    return 0;
}


#define main existing_model_test_main
#include "test_generated_model.c"
#undef main
#include "../port/platform/generated_model.c"
#include <stdio.h>

static int ceiling_count(const GeneratedGeometry *g,int zone){
    int n=0;for(size_t i=0;i<g->count;i++)n+=g->surfaces[i].kind==GENERATED_CEILING&&g->surfaces[i].zone==zone;return n;
}
int main(void){
    uint8_t cells[8*8]={0},zones[8*8]={0};
    for(int y=1;y<7;y++)for(int x=1;x<7;x++){cells[y*8+x]=1;zones[y*8+x]=x<4?1:2;}
    FloorPlan plan={8,8,cells};GeneratedGeometry g={0};
    assert(generated_geometry_build_trimmings_zones(&plan,NULL,zones,0,512,384,1,NULL,&g));
    int detailed[6]={0,0,1,0,0,0};assert(generated_geometry_split_visual_surfaces(&g,detailed));
    GeneratedSurface *saved=malloc(g.count*sizeof(*saved));memcpy(saved,g.surfaces,g.count*sizeof(*saved));
    RoofRim rim={0};assert(roof_rim_build(&rim,&g));
    PortSurfaceNoise n={0};n.octaves=n.blend_octaves=n.warp_octaves=4;
    n.persistence=n.blend_persistence=n.warp_persistence=0.5f;
    n.lacunarity=n.blend_lacunarity=n.warp_lacunarity=2;
    n.cave_seed=123456;n.ceiling_style[0]=n.ceiling_style[1]=PORT_CEILING_CAVE;
    n.ceiling_height[0]=256;n.ceiling_height[1]=1024;
    const GeneratedSurface *roof[2]={0};
    for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_CEILING)roof[g.surfaces[i].zone-1]=&g.surfaces[i];
    assert(roof[0]&&roof[1]);
    assert(roof_depth(rim,roof[0],&n,256,768)==0);
    assert(roof_depth(rim,roof[0],&n,1024,768)==0); /* zone seam */
    assert(roof_depth(rim,roof[0],&n,640,768)>0);
    assert(roof_depth(rim,roof[1],&n,1408,768)>0);
    n.ceiling_style[1]=0;assert(roof_depth(rim,roof[1],&n,1408,768)==0);n.ceiling_style[1]=PORT_CEILING_CAVE;
    /* Smooth domes have no seed-dependent noise; caves alter the broad silhouette. */
    n.ceiling_style[0]=PORT_CEILING_DOME;
    float dome=roof_depth(rim,roof[0],&n,640,768);
    n.cave_seed+=918;assert(roof_depth(rim,roof[0],&n,640,768)==dome);
    n.ceiling_height[0]=512;assert(roof_depth(rim,roof[0],&n,640,768)==2*dome);
    n.ceiling_height[0]=256;n.ceiling_style[0]=PORT_CEILING_STANDARD;
    assert(roof_depth(rim,roof[0],&n,640,768)==0);
    n.ceiling_style[0]=PORT_CEILING_CAVE;
    float cave=roof_depth(rim,roof[0],&n,640,768);assert(cave!=dome);
    n.cave_seed-=918;assert(roof_depth(rim,roof[0],&n,640,768)!=cave);
    n.ceiling_style[0]=PORT_CEILING_DOME; /* mixed zone styles in the encoded map */
    /* Encoding, displacement limits, material passes, and shared-vertex seams. */
    uint8_t headers[13][0x90]={0};uint8_t *blob=NULL;size_t bytes=0;GeneratedVertex *anchors=NULL;
    n.blend_enabled[2]=n.blend_enabled[9]=1;
    assert(port_generated_models_write_zone_materials(&g,headers,headers,&n,&blob,&bytes,&anchors));
    int displaced[2]={0};size_t off=0;
    for(size_t i=0;i<g.count;i++){
        const GeneratedSurface *s=&g.surfaces[i];uint8_t *file=blob+off;
        unsigned blocks=read16(file+0x38);size_t stride=s->kind==GENERATED_CEILING?0x160:0x150;
        for(unsigned b=0;b<blocks;b++)for(int j=0;j<4;j++){
            const uint8_t *v=file+0x40+b*stride+0x90+j*32;
            float x=anchors[i].x+(int16_t)read16(v),y=anchors[i].y+(int16_t)read16(v+2),z=anchors[i].z+(int16_t)read16(v+4);
            if(s->kind==GENERATED_CEILING){
                int zone=s->zone-1;float expected=s->corners[0].y-roundf(roof_depth(rim,s,&n,x,z));
                assert(y==expected);assert(y<=s->corners[0].y&&y>=s->corners[0].y-n.ceiling_height[zone]);
                assert((int16_t)read16(v+10)>0);displaced[zone]+=y<s->corners[0].y;
            }
        }
        off+=read32(file);
    }
    assert(off==bytes&&displaced[0]&&displaced[1]);
    assert(!memcmp(saved,g.surfaces,g.count*sizeof(*saved))); /* collision reference untouched */
    free(blob);free(anchors);free(saved);free(rim.edges);generated_geometry_free(&g);
    /* Complete Ceiling off always omits the higher reference plane. */
    for(int reverse=0;reverse<2;reverse++){
        assert(generated_geometry_build_trimmings_zones(&plan,NULL,zones,0,reverse?384:512,reverse?512:384,0,NULL,&g));
        assert(!ceiling_count(&g,reverse?2:1));assert(ceiling_count(&g,reverse?1:2));generated_geometry_free(&g);
    }
    /* An open high zone curls only existing wall edges: no new roof records,
       normal walls stay in rock, entrance headers turn over the lower zone,
       and the lower ceiling and collision reference stay unchanged. */
    for(int axis=0;axis<2;axis++)for(int reverse=0;reverse<2;reverse++)
    for(int style=PORT_CEILING_DOME;style<=PORT_CEILING_CAVE;style++)for(int rough=0;rough<2;rough++){
        for(int y=1;y<7;y++)for(int x=1;x<7;x++)zones[y*8+x]=(axis?y:x)<4?1:2;
        n.cave_start=n.corridor_cave_start=rough?60:0;
        n.cave_range=n.corridor_cave_range=rough?60:0;
        assert(generated_geometry_build_trimmings_zones(&plan,NULL,zones,0,reverse?384:512,reverse?512:384,0,NULL,&g));
        n.ceiling_open_top=1;n.ceiling_zone_height[0]=reverse?384:512;n.ceiling_zone_height[1]=reverse?512:384;
        n.ceiling_style[0]=n.ceiling_style[1]=style;n.ceiling_height[0]=n.ceiling_height[1]=256;
        n.cave_zone_styles=1;n.cave_low_height=384;n.cave_high_height=512;
        int high=reverse?2:1,low=reverse?1:2;size_t before=g.count;
        assert(!ceiling_count(&g,high)&&ceiling_count(&g,low));
        int curled=0,headers_curled=0,joined=0;
        GeneratedSurface *unchanged=malloc(g.count*sizeof(*unchanged));
        memcpy(unchanged,g.surfaces,g.count*sizeof(*unchanged));
        for(size_t i=0;i<g.count;i++){
            GeneratedSurface *s=&g.surfaces[i];if(!open_crest(s,&n))continue;
            CaveTiles t=cave_tiles(s,&n);assert(t.crest>=3&&!t.lip);
            for(unsigned j=0;j<=t.across;j++){
                GeneratedVertex v=cave_vertex(s,&n,(CaveGrid){0},NULL,&g,j,
                    s->corners[0].y-s->corners[1].y+256,0);
                assert(v.y<s->corners[1].y&&v.y>=s->corners[1].y-256);
                float x=fminf(2047.0f,fmaxf(0,v.x)),z=fminf(2047.0f,fmaxf(0,v.z));
                int header=!s->collision_enabled&&s->corners[0].y<0;
                if(!header)assert(!cells[(int)(z/256)*8+(int)(x/256)]);
                else if(j>0&&j<t.across){
                    float dx=s->corners[3].x-s->corners[0].x,dz=s->corners[3].z-s->corners[0].z;
                    GeneratedVertex base=cave_vertex(s,&n,(CaveGrid){0},NULL,&g,j,0,0);
                    GeneratedVertex seam=cave_vertex(s,&n,(CaveGrid){0},NULL,&g,j,s->corners[0].y-s->corners[1].y,0);
                    assert(base.y==s->corners[0].y&&seam.y==s->corners[1].y);
                    float px=s->corners[0].x+dx*j/t.across,pz=s->corners[0].z+dz*j/t.across;
                    assert(base.x==px&&base.z==pz&&seam.x==px&&seam.z==pz);
                    assert((v.x-px)*dz-(v.z-pz)*dx>0); /* away from the high zone */
                    int cx=(int)(x/256),cz=(int)(z/256);
                    assert(cells[cz*8+cx]&&zones[cz*8+cx]==low);headers_curled++;
                }
                if(header&&(j==0||j==t.across)){
                    GeneratedVertex endpoint=s->corners[j?3:0];
                    for(size_t other=0;other<g.count;other++){
                        GeneratedSurface *w=&g.surfaces[other];if(w==s||!open_crest(w,&n))continue;
                        for(int end=0;end<2;end++){
                            GeneratedVertex q=w->corners[end?3:0];
                            if(q.x!=endpoint.x||q.z!=endpoint.z)continue;
                            CaveTiles wt=cave_tiles(w,&n);
                            for(unsigned row=0;row<=t.crest;row++){
                                float rise=256.0f*row/t.crest;
                                GeneratedVertex one=cave_vertex(s,&n,(CaveGrid){0},NULL,&g,j,s->corners[0].y-s->corners[1].y+rise,0);
                                GeneratedVertex two=cave_vertex(w,&n,(CaveGrid){0},NULL,&g,end?wt.across:0,w->corners[0].y-w->corners[1].y+rise,0);
                                assert(!memcmp(&one,&two,sizeof(one)));
                            }
                            joined++;
                        }
                    }
                }
                curled++;
                if(style==PORT_CEILING_DOME){
                    n.cave_seed++;GeneratedVertex again=cave_vertex(s,&n,(CaveGrid){0},NULL,&g,j,s->corners[0].y-s->corners[1].y+256,0);
                    assert(!memcmp(&v,&again,sizeof(v)));n.cave_seed--;
                }
            }
        }
        assert(curled&&headers_curled&&joined&&g.count==before);
        n.ceiling_open_top=0;
        for(size_t i=0;i<g.count;i++)assert(!open_crest(&g.surfaces[i],&n));
        n.ceiling_open_top=1;
        assert(port_generated_models_write_zone_materials(&g,headers,headers,&n,&blob,&bytes,&anchors));
        assert(g.count==before&&!ceiling_count(&g,high));
        assert(!memcmp(unchanged,g.surfaces,g.count*sizeof(*unchanged)));
        free(unchanged);free(blob);free(anchors);generated_geometry_free(&g);
    }
    n.ceiling_open_top=0;n.cave_start=n.corridor_cave_start=0;
    /* Diagonal smoothing triangles are tessellated and share the same height field. */
    GeneratedSurface triangle={0};triangle.kind=GENERATED_CEILING;triangle.zone=1;
    triangle.corners[0]=(GeneratedVertex){0,-512,0};triangle.corners[1]=(GeneratedVertex){0,-512,256};
    triangle.corners[2]=triangle.corners[3]=(GeneratedVertex){256,-512,0};g=(GeneratedGeometry){&triangle,1};
    assert(port_generated_models_write_zone_materials(&g,headers,headers,&n,&blob,&bytes,&anchors));
    assert(read16(blob+0x38)==8);free(blob);free(anchors);
    puts("PASS: Standard/Dome/Cave styles, seed-independent smooth domes, broad cave variation, independent roofs, bounded upward domes, pinned rims, shared vertices, blends, diagonal triangles, unchanged collision geometry, higher-zone omission, and outward entrance overhang curls with exact shared corners on both axes and height orderings.");return 0;
}

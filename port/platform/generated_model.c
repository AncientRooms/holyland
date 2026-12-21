#include "port/generated_model.h"
#include "port/platform.h"
#include "port/wall_spline.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static void u16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void u32(uint8_t *p,uint32_t v){u16(p,(uint16_t)v);u16(p+2,(uint16_t)(v>>16));}
static void f32(uint8_t *p,float f){uint32_t v;memcpy(&v,&f,4);u32(p,v);}
static void u64(uint8_t *p,uint64_t v){u32(p,(uint32_t)v);u32(p+4,(uint32_t)(v>>32));}
static uint32_t read32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint16_t read16(const uint8_t *p){return p[0]|(uint16_t)p[1]<<8;}
static int disc_bytes(uint32_t first,uint32_t file_size,uint32_t offset,uint8_t *dst,size_t count){
    uint8_t sector[DISC_SECTOR_SIZE];
    if(offset>file_size||count>file_size-offset)return 0;
    while(count){
        unsigned inside=offset%DISC_SECTOR_SIZE;
        size_t take=DISC_SECTOR_SIZE-inside;
        if(take>count)take=count;
        if(!port_disc_read(first+offset/DISC_SECTOR_SIZE,1,sector))return 0;
        memcpy(dst,sector+inside,take);
        offset+=(uint32_t)take;dst+=take;count-=take;
    }
    return 1;
}
int port_generated_model_donor_read(int disc_map,unsigned floor_model_index,
                                    unsigned wall_model_index,uint8_t floor_header[0x90],
                                    uint8_t wall_header[0x90]){
    uint8_t header[0x80],part[0x40],block[0x90];
    uint32_t sector,file_size,cursor;
    char name[16];
    if(!floor_header||!wall_header||disc_map<0||disc_map>999)return 0;
    snprintf(name,sizeof(name),"%03d.map",disc_map);
    if(!port_disc_find_member(name,&sector,&file_size)||
       !disc_bytes(sector,file_size,0,header,sizeof(header)))return 0;
    unsigned count=read16(header+0x2C);
    if(floor_model_index>=count||wall_model_index>=count)return 0;
    cursor=read32(header+4);
    for(unsigned i=0;i<= (floor_model_index>wall_model_index?floor_model_index:wall_model_index);i++){
        if(!disc_bytes(sector,file_size,cursor,part,sizeof(part)))return 0;
        uint32_t length=read32(part);
        if(length<0x40||length>file_size-cursor)return 0;
        if(i==floor_model_index||i==wall_model_index){
            uint32_t block_offset=read32(part+0x34);
            if(!read16(part+4)||!read16(part+0x38)||
               block_offset<0x40||block_offset>length||length-block_offset<0x90||
               !disc_bytes(sector,file_size,cursor+block_offset,block,sizeof(block)))return 0;
            /* TEX0_1: a zero texture base may be valid, but a zero-sized
               VIF block is never a usable texture donor. */
            if(!read16(block))return 0;
            if(i==floor_model_index)memcpy(floor_header,block,sizeof(block));
            if(i==wall_model_index)memcpy(wall_header,block,sizeof(block));
        }
        cursor+=length;
    }
    return 1;
}
int port_generated_sky_from_disc(int disc_map,uint8_t record[0x80],
                                 uint8_t **model,size_t *model_size){
    uint8_t header[0x80],short_file[0x40],candidate[0x80];
    uint32_t sector,file_size,cursor;
    char name[16];
    if(!record||!model||!model_size||disc_map<0||disc_map>999)return 0;
    *model=NULL;*model_size=0;
    snprintf(name,sizeof(name),"%03d.map",disc_map);
    if(!port_disc_find_member(name,&sector,&file_size)||
       !disc_bytes(sector,file_size,0,header,sizeof(header)))return 0;
    unsigned records=read16(header+0x3C),models=read16(header+0x2C),index=UINT16_MAX;
    if(records>0x1000||models>0x1000)return 0;
    for(unsigned i=0;i<records;i++){
        uint32_t at=0x17C0u+i*0x80u;
        if(!disc_bytes(sector,file_size,at,candidate,sizeof(candidate)))return 0;
        if(read32(candidate+0x3C)&0x80000000u){
            index=read16(candidate+0x30);
            if(index>=models)return 0;
            memcpy(record,candidate,sizeof(candidate));
            break;
        }
    }
    if(index==UINT16_MAX)return 0;
    cursor=read32(header+4);
    for(unsigned i=0;i<=index;i++){
        if(!disc_bytes(sector,file_size,cursor,short_file,sizeof(short_file)))return 0;
        uint32_t bytes=read32(short_file);
        if(bytes<0x40||bytes>file_size-cursor)return 0;
        if(i==index){
            if(bytes>1024u*1024u)return 0;
            uint8_t *buffer=malloc(bytes);
            if(!buffer)return 0;
            if(!disc_bytes(sector,file_size,cursor,buffer,bytes)){
                free(buffer);return 0;
            }
            *model=buffer;*model_size=bytes;
            return 1;
        }
        cursor+=bytes;
    }
    return 0;
}

/* Packed model vertices occupy block+0x90, just as in the disc models. The
   game's clipped-triangle path reads them there, independently of the VIF
   draw. A block is 0x90 setup + four 0x20 vertices + 0x40 of GS commands. */
enum { MODEL_BLOCK_BYTES=0x150, MODEL_BLOCK_QWORDS=MODEL_BLOCK_BYTES/16-1,
       DRAW_TILE_SIZE=256 };
static uint32_t noise_hash(int x,int y,int z,uint32_t seed){
    uint32_t h=seed^((uint32_t)x*0x9e3779b1u)^((uint32_t)y*0x85ebca6bu)^
               ((uint32_t)z*0xc2b2ae35u);
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;return h^(h>>16);
}
static float noise_gradient(int x,int y,int z,uint32_t seed,float dx,float dy,float dz){
    static const int8_t directions[12][3]={{1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},
        {1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},
        {0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1}};
    const int8_t *g=directions[noise_hash(x,y,z,seed)%12];
    return (g[0]*dx+g[1]*dy+g[2]*dz)*0.70710678f;
}
static float noise_fade(float t){return t*t*t*(t*(t*6-15)+10);}
static float noise_lerp(float a,float b,float t){return a+(b-a)*t;}
static float perlin3(float x,float y,float z,uint32_t seed){
    int ix=(int)floorf(x),iy=(int)floorf(y),iz=(int)floorf(z);
    float fx=x-ix,fy=y-iy,fz=z-iz,ux=noise_fade(fx),uy=noise_fade(fy),uz=noise_fade(fz);
    float side[2];
    for(int k=0;k<2;k++){
        float rows[2];
        for(int j=0;j<2;j++)rows[j]=noise_lerp(
            noise_gradient(ix,iy+j,iz+k,seed,fx,fy-j,fz-k),
            noise_gradient(ix+1,iy+j,iz+k,seed,fx-1,fy-j,fz-k),ux);
        side[k]=noise_lerp(rows[0],rows[1],uy);
    }
    return noise_lerp(side[0],side[1],uz);
}
/* At each grid corner collect the outward wall directions below and above
   the low ceiling. Door headers contribute only to the upper band. */
typedef struct { float x[2],z[2]; int low_rim; } CaveCorner;
typedef struct { CaveCorner *corners; int stride; } CaveGrid;

static int cave_cells(const GeneratedSurface *s){
    return (int)fmaxf(1,lroundf(fmaxf(fabsf(s->corners[3].x-s->corners[0].x),
                              fabsf(s->corners[3].z-s->corners[0].z))/GENERATED_CELL_SIZE));
}

static int cave_grid_build(CaveGrid *grid,const GeneratedGeometry *g,float low){
    int width=0,height=0;
    for(size_t i=0;i<g->count;i++)if(g->surfaces[i].kind==GENERATED_WALL){
        for(int k=0;k<=3;k+=3){
            GeneratedVertex p=g->surfaces[i].corners[k];
            if(p.x<0||p.z<0||p.x>512*GENERATED_CELL_SIZE||p.z>512*GENERATED_CELL_SIZE)return 0;
            width=(int)fmaxf(width,p.x/GENERATED_CELL_SIZE);
            height=(int)fmaxf(height,p.z/GENERATED_CELL_SIZE);
        }
    }
    grid->stride=width+1;
    grid->corners=calloc((size_t)(width+1)*(height+1),sizeof(CaveCorner));
    if(!grid->corners)return 0;
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];
        if(s->kind!=GENERATED_WALL)continue;
        int cells=cave_cells(s);
        if(cells<=0)return 0;
        GeneratedVertex a=s->corners[0],b=s->corners[3];
        int dx=(int)lroundf((b.x-a.x)/(cells*GENERATED_CELL_SIZE));
        int dz=(int)lroundf((b.z-a.z)/(cells*GENERATED_CELL_SIZE));
        float length=hypotf(dx,dz);
        int index=(int)(a.z/GENERATED_CELL_SIZE)*grid->stride+(int)(a.x/GENERATED_CELL_SIZE);
        for(int j=0;j<=cells;j++,index+=dz*grid->stride+dx){
            CaveCorner *c=&grid->corners[index];
            for(int band=0;band<2;band++){
                if(band==0 ? -a.y>=low : -s->corners[1].y<=low)continue;
                c->x[band]+=dz/length;
                c->z[band]-=dx/length;
            }
            if(-a.y==low || -s->corners[1].y==low)c->low_rim=1;
        }
    }
    return 1;
}

static int open_crest(const GeneratedSurface *s,const PortSurfaceNoise *n){
    /* Entrance overhangs belong to the higher zone too. Their visible top
       must share the outward curl; their lower edge stays on the low roof. */
    if(!n||!n->ceiling_open_top||s->kind!=GENERATED_WALL)return 0;
    int z=s->zone==2;
    return n->ceiling_style[z]&&n->ceiling_height[z]>0&&
        n->ceiling_zone_height[z]>n->ceiling_zone_height[!z]&&
        fabsf(-s->corners[1].y-n->ceiling_zone_height[z])<0.01f;
}
/* Average the final contour's normals at corners, then stop the curl short
   of the opposite wall. Only the visible wall edge is extended; no cap exists. */
static GeneratedVertex crest_vertex(const GeneratedGeometry *g,const GeneratedSurface *s,
    const PortSurfaceNoise *n,GeneratedVertex p,float fraction){
    float span=hypotf(s->corners[3].x-s->corners[0].x,s->corners[3].z-s->corners[0].z);
    float nx=(s->corners[3].z-s->corners[0].z)/span,nz=-(s->corners[3].x-s->corners[0].x)/span;
    float sx=0,sz=0;
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *w=&g->surfaces[i];if(!open_crest(w,n))continue;
        GeneratedVertex a=w->corners[0],b=w->corners[3];float l=hypotf(b.x-a.x,b.z-a.z);if(l<0.01f)continue;
        if(hypotf(a.x-p.x,a.z-p.z)<0.01f||hypotf(b.x-p.x,b.z-p.z)<0.01f){sx+=(b.z-a.z)/l;sz-=(b.x-a.x)/l;}
    }
    float l=hypotf(sx,sz);if(l>0.01f){nx=sx/l;nz=sz/l;}
    float limit=(float)n->ceiling_height[s->zone==2];
    if(g->plan){
        if(nx>0)limit=fminf(limit,(g->plan->width*256-p.x)/nx);
        if(nx<0)limit=fminf(limit,-p.x/nx);
        if(nz>0)limit=fminf(limit,(g->plan->height*256-p.z)/nz);
        if(nz<0)limit=fminf(limit,-p.z/nz);
    }
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *w=&g->surfaces[i];if(w->kind!=GENERATED_WALL)continue;
        GeneratedVertex a=w->corners[0],b=w->corners[3];float dx=b.x-a.x,dz=b.z-a.z,den=nx*dz-nz*dx;
        if(fabsf(den)<0.0001f)continue;
        float ax=a.x-p.x,az=a.z-p.z;
        float t=(ax*dz-az*dx)/den,u=(ax*nz-az*nx)/den;
        if(t>0.01f&&u>=0&&u<=1)limit=fminf(limit,fmaxf(0,(t-16)*0.5f));
    }
    float amplitude=n->ceiling_height[s->zone==2];
    if(n->ceiling_style[s->zone==2]==PORT_CEILING_CAVE){
        float rock=perlin3(p.x/410+0.31f,0.57f,p.z/410+0.19f,n->cave_seed);
        amplitude*=fminf(1,fmaxf(0.35f,0.7f+rock*0.6f));
    }
    /* Different wall bottoms must produce exactly the same shared crest row. */
    fraction=roundf(fraction*65536.0f)/65536.0f;
    float theta=fraction*1.57079632679f;
    float depth=fmaxf(0,fminf(amplitude,limit))*(1-cosf(theta));
    p.x+=nx*depth;p.z+=nz*depth;
    p.y=s->corners[1].y-amplitude*sinf(theta);return p;
}
typedef struct { unsigned lower,upper,across,lip,crest; float split,crest_height; } CaveTiles;
static CaveTiles cave_tiles(const GeneratedSurface *s,const PortSurfaceNoise *n){
    float bottom=-s->corners[0].y,top=-s->corners[1].y;
    float split=fminf(top,fmaxf(bottom,n->cave_low_height));
    CaveTiles t={0};
    /* Every adjoining wall uses the same rows even across materials. */
    int spline=n->spline_enabled[s->zone==2];
    float step=n->draw_tile_256||spline?256:192;
    t.split=split-bottom;
    if(split>bottom)t.lower=(unsigned)fmaxf(2,ceilf(t.split/step));
    if(top>split)t.upper=(unsigned)fmaxf(2,ceilf((top-split)/step));
    t.across=(unsigned)cave_cells(s)*2;
    if(spline)t.across*=n->spline_resolution[s->zone==2];
    if(open_crest(s,n)){
        t.crest_height=n->ceiling_height[s->zone==2];
        t.crest=(unsigned)fmaxf(3,ceilf(t.crest_height/128));
    }
    t.lip=!t.crest&&!spline&&n->cave_open_top && top==n->cave_high_height;
    return t;
}
static float cave_row(CaveTiles t,unsigned i,float height){
    if(i>=t.lower+t.upper){
        if(t.crest)return height+t.crest_height*(i-t.lower-t.upper)/t.crest;
        return height;
    }
    if(t.lower && i<=t.lower)return t.split*i/t.lower;
    return t.split+(height-t.split)*(i-t.lower)/t.upper;
}

static GeneratedVertex cave_vertex(const GeneratedSurface *s,const PortSurfaceNoise *n,
                                   CaveGrid grid,const WallSpline *spline,const GeneratedGeometry *geometry,unsigned column,float rise,int lip){
    GeneratedVertex a=s->corners[0],b=s->corners[3];
    int cells=cave_cells(s);
    int dx=(int)lroundf((b.x-a.x)/(cells*GENERATED_CELL_SIZE));
    int dz=(int)lroundf((b.z-a.z)/(cells*GENERATED_CELL_SIZE));
    int subdivision=n->spline_enabled[s->zone==2]?n->spline_resolution[s->zone==2]:1;
    int half_column=(int)column/subdivision;
    int gx=(int)(a.x/GENERATED_CELL_SIZE)+dx*(half_column/2);
    int gz=(int)(a.z/GENERATED_CELL_SIZE)+dz*(half_column/2);
    CaveCorner local={0};
    if(n->cave_zone_styles){
        float span=hypotf(b.x-a.x,b.z-a.z);
        if(span>0)for(int band=0;band<2;band++){
            local.x[band]=(b.z-a.z)/span;
            local.z[band]=-(b.x-a.x)/span;
        }
        local.low_rim=(-a.y==n->cave_low_height||-s->corners[1].y==n->cave_low_height);
    }
    const CaveCorner *c=n->cave_zone_styles?&local:&grid.corners[gz*grid.stride+gx];
    GeneratedVertex p={a.x+dx*(float)column*128/subdivision,a.y-rise,a.z+dz*(float)column*128/subdivision};
    if(n->cave_zone_styles){
        float t=(float)column/(cells*2*subdivision);
        p.x=a.x+(b.x-a.x)*t;p.z=a.z+(b.z-a.z)*t;
    }
    float wall_height=a.y-s->corners[1].y;
    if(open_crest(s,n)&&rise>=wall_height){
        return crest_vertex(geometry,s,n,p,fminf(1,fmaxf(0,(rise-wall_height)/n->ceiling_height[s->zone==2])));
    }
    if(!n->cave_start)return p;
    if(n->spline_enabled[s->zone==2]&&spline&&spline->plan){
        /* Only carve: all offsets lie in validated wall ribbons. The original
           floor/roof joins and the door-header planes remain anchored. */
        if(a.y< -0.01f)return p;
        float dx,dz;wall_spline_sample(spline,p.x,p.z,s->zone,&dx,&dz);
        float h=-p.y,envelope=fminf(1,fmaxf(0,h/128));
        if(c->low_rim)envelope*=fminf(1,fabsf(h-n->cave_low_height)/128);
        if(!n->cave_open_top)envelope*=fminf(1,fmaxf(0,(n->cave_high_height-h)/128));
        float rock=perlin3(p.x/410+0.31f,p.y/337+0.57f,p.z/410+0.19f,n->cave_seed);
        float rough=fminf(1,fmaxf(0.65f,0.85f+rock*0.3f));
        p.x+=dx*envelope*rough;p.z+=dz*envelope*rough;return p;
    }
    int band=-p.y>n->cave_low_height;
    float nx=c->x[band],nz=c->z[band],rim=(float)c->low_rim;
    if(column%2 && !n->cave_zone_styles){
        /* Mid-cell samples have this face's normal. The low ceiling only
           touches the full edge when the face itself meets that ceiling. */
        nx=dz;nz=-dx;
        rim=(-a.y==n->cave_low_height||-s->corners[1].y==n->cave_low_height);
    }
    if(n->cave_zone_styles && (column==0 || column==(unsigned)(cells*2*subdivision)))return p;
    float length=hypotf(nx,nz);
    if(length<0.001f)return p;
    float rock=perlin3(p.x/410+0.31f,p.y/337+0.57f,p.z/410+0.19f,n->cave_seed);
    float depth=fminf(120,fmaxf(0,n->cave_start+n->cave_range*fminf(1,fmaxf(-1,2*rock))));
    float h=-p.y,high=n->cave_high_height;
    float envelope=fminf(1,h/128);
    if(rim)envelope*=fminf(1,fabsf(h-n->cave_low_height)/128);
    if(lip && high==n->cave_low_height){
        /* Equal-height zones share a roof edge. Start the fold at that
           edge so the low-zone ceiling still meets its wall. */
        envelope=1;
        p.y+=depth*0.45f;
    }else if(open_crest(s,n))envelope*=fminf(1,fmaxf(0,(-s->corners[1].y-h)/128));
    else if(!n->cave_open_top)envelope*=fminf(1,(high-h)/128);
    else if(h>n->cave_low_height){
        /* Roll the exposed crest back into the rock, above the low roof. */
        float t=(h-n->cave_low_height)/(high-n->cave_low_height);
        if(lip)p.y+=fminf(depth*0.45f,0.22f*(high-n->cave_low_height));
        else depth*=0.65f;
        p.y+=fminf(40,0.12f*(high-n->cave_low_height))*t*t*(0.75f-rock*0.4f);
    }
    p.x+=nx/length*depth*envelope;
    p.z+=nz/length*depth*envelope;
    return p;
}


/* Cancel shared roof edges, including between separately split render records.
   The remaining edges pin each zone's recess to its original wall/roof rim. */
typedef struct { float x,z,u,v,y; int zone; } RoofEdge;
typedef struct { RoofEdge *edges; size_t count; } RoofRim;
static int roof_edge_compare(const void *a,const void *b){
    const RoofEdge *p=a,*q=b;
#define ROOF_CMP(field) if(p->field!=q->field)return p->field<q->field?-1:1
    ROOF_CMP(zone);ROOF_CMP(y);ROOF_CMP(x);ROOF_CMP(z);ROOF_CMP(u);ROOF_CMP(v);
#undef ROOF_CMP
    return 0;
}
static int roof_rim_build(RoofRim *rim,const GeneratedGeometry *g){
    size_t capacity=0;
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];if(s->kind!=GENERATED_CEILING)continue;
        for(int k=0;k<4;k++){
            GeneratedVertex a=s->corners[k],b=s->corners[(k+1)%4];
            capacity+=(size_t)ceilf(fmaxf(fabsf(a.x-b.x),fabsf(a.z-b.z))/128)+1;
        }
    }
    if(!capacity)return 1;
    rim->edges=malloc(capacity*sizeof(*rim->edges));if(!rim->edges)return 0;
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];if(s->kind!=GENERATED_CEILING)continue;
        for(int k=0;k<4;k++){
            GeneratedVertex a=s->corners[k],b=s->corners[(k+1)%4];
            if(a.x>b.x||(a.x==b.x&&a.z>b.z)){GeneratedVertex t=a;a=b;b=t;}
            float dx=b.x-a.x,dz=b.z-a.z,span=fmaxf(fabsf(dx),fabsf(dz));
            if(span<0.001f)continue;
            /* Split on world grid lines so partial shared edges cancel too. */
            float axis=fabsf(dx)>=fabsf(dz)?a.x:a.z;
            float delta=fabsf(dx)>=fabsf(dz)?dx:dz;
            float t=0;
            while(t<1){
                float at=axis+delta*t;
                float boundary=delta>0?(floorf(at/128+0.0001f)+1)*128:(ceilf(at/128-0.0001f)-1)*128;
                float end=fminf(1,(boundary-axis)/delta);
                if(end<=t)end=1;
                RoofEdge e={a.x+dx*t,a.z+dz*t,a.x+dx*end,a.z+dz*end,a.y,s->zone};
                /* Quantize arithmetic shared by long edges and short patches. */
                e.x=roundf(e.x*1024)/1024;e.z=roundf(e.z*1024)/1024;
                e.u=roundf(e.u*1024)/1024;e.v=roundf(e.v*1024)/1024;
                rim->edges[rim->count++]=e;t=end;
            }
        }
    }
    qsort(rim->edges,rim->count,sizeof(*rim->edges),roof_edge_compare);
    size_t out=0;
    for(size_t i=0;i<rim->count;){
        size_t end=i+1;while(end<rim->count&&!roof_edge_compare(&rim->edges[i],&rim->edges[end]))end++;
        if((end-i)%2)rim->edges[out++]=rim->edges[i];i=end;
    }
    rim->count=out;return 1;
}
static float roof_depth(RoofRim rim,const GeneratedSurface *s,const PortSurfaceNoise *n,float x,float z){
    int zone=s->zone==2?1:0;float height=(float)n->ceiling_height[zone],distance=1e20f;
    if(!n->ceiling_style[zone]||height<=0)return 0;
    for(size_t i=0;i<rim.count;i++){
        RoofEdge e=rim.edges[i];if(e.zone!=s->zone||e.y!=s->corners[0].y)continue;
        float dx=e.u-e.x,dz=e.v-e.z,length=dx*dx+dz*dz;
        float t=length>0?fminf(1,fmaxf(0,((x-e.x)*dx+(z-e.z)*dz)/length)):0;
        distance=fminf(distance,hypotf(x-e.x-dx*t,z-e.z-dz*t));
    }
    if(distance==1e20f)return 0;
    float dome=sinf(fminf(1,distance/256.0f)*1.57079632679f);
    if(n->ceiling_style[zone]==PORT_CEILING_DOME)return height*dome;
    /* Domain-warped rock masses change the silhouette throughout a room.
       Only the narrow rim is constrained; caves do not inherit the dome profile. */
    float warp_x=perlin3(x/937+0.19f,0.37f,z/937+0.61f,n->cave_seed+71)*320;
    float warp_z=perlin3(x/937+0.71f,0.83f,z/937+0.29f,n->cave_seed+127)*320;
    float px=x+warp_x,pz=z+warp_z;
    float broad=perlin3(px/701+0.31f,s->corners[0].y/911+0.57f,pz/701+0.19f,n->cave_seed);
    float fold=perlin3(px/307+0.73f,0.37f,pz/307+0.41f,n->cave_seed+193);
    float detail=perlin3(px/151+0.17f,0.67f,pz/151+0.83f,n->cave_seed+389);
    float masses=fminf(1,fmaxf(0,0.5f+broad*1.8f));
    float ridge=1-fminf(1,fabsf(fold*2.5f));
    float organic=fminf(1,fmaxf(0.08f,0.08f+masses*0.64f+ridge*0.25f+detail*0.18f));
    float envelope=fminf(1,distance/128);envelope=envelope*envelope*(3-2*envelope);
    return height*envelope*organic;
}
static GeneratedVertex roof_vertex(RoofRim rim,const GeneratedSurface *s,const PortSurfaceNoise *n,float u,float v){
    const GeneratedVertex *c=s->corners;
    float w[4]={(1-u)*(1-v),u*(1-v),u*v,(1-u)*v};
    GeneratedVertex p={0,c[0].y,0};
    for(int k=0;k<4;k++){p.x+=c[k].x*w[k];p.z+=c[k].z*w[k];}
    p.y-=roof_depth(rim,s,n,p.x,p.z);return p;
}
static float warp_noise(const PortSurfaceNoise *noise,float x,float y,float z,uint32_t salt){
    float amplitude=1,total=0,sum=0,frequency=1.0f/384.0f;
    for(int octave=0;octave<noise->warp_octaves;octave++){
        sum+=amplitude*perlin3(x*frequency+0.173f,y*frequency+0.319f,
                               z*frequency+0.467f,(uint32_t)noise->warp_seed+salt);
        total+=amplitude;amplitude*=noise->warp_persistence;frequency*=noise->warp_lacunarity;
    }
    return total>0?sum/total:0;
}
static void noise_displace(const PortSurfaceNoise *noise,float x,float y,float z,
                           float strength,float *dx,float *dy,float *dz){
    *dx=strength*2.5f*warp_noise(noise,x,y,z,0xA341316Cu);
    *dy=strength*2.5f*warp_noise(noise,x,y,z,0xC8013EA4u);
    *dz=strength*2.5f*warp_noise(noise,x,y,z,0xAD90777Du);
}
static uint8_t noise_color(const PortSurfaceNoise *noise,int kind,int set,
                           float x,float y,float z){
    if(!noise||kind<0||kind>=13)return 255;
    int baseline=noise->baseline[set][kind];
    if(!noise->enabled[kind]||!noise->color_range)return (uint8_t)baseline;
    float amplitude=1,total=0,sum=0,frequency=1.0f/768.0f;
    for(int octave=0;octave<noise->octaves;octave++){
        sum+=amplitude*perlin3(x*frequency+0.137f,y*frequency+0.271f,
                               z*frequency+0.413f,(uint32_t)noise->seed);
        total+=amplitude;amplitude*=noise->persistence;frequency*=noise->lacunarity;
    }
    float value=total>0?sum/total:0;
    int delta=(int)lroundf((float)noise->color_range*2.5f*value);
    if(delta< -noise->color_range)delta=-noise->color_range;
    if(delta>noise->color_range)delta=noise->color_range;
    int color=baseline+delta;
    return (uint8_t)(color<0?0:color>255?255:color);
}
static uint8_t blend_alpha(const PortSurfaceNoise *noise,int kind,
                           float x,float y,float z){
    if(noise->boundary_enabled[kind]&&noise->boundary_strength>0){
        float dx,dy,dz;
        noise_displace(noise,x,y,z,noise->boundary_strength,&dx,&dy,&dz);
        x+=dx;y+=dy;z+=dz;
    }
    float amplitude=1,total=0,sum=0,frequency=1.0f/768.0f;
    for(int octave=0;octave<noise->blend_octaves;octave++){
        sum+=amplitude*perlin3(x*frequency+0.137f,y*frequency+0.271f,
                               z*frequency+0.413f,(uint32_t)noise->blend_seed);
        total+=amplitude;amplitude*=noise->blend_persistence;frequency*=noise->blend_lacunarity;
    }
    /* Keep adjacent samples in a continuous fade. A steep multiplier made
       neighboring 128-unit patches saturate to opposite materials. */
    float mask=0.5f+(total>0?sum/total:0)*1.25f;
    if(mask<0.125f)mask=0.125f;
    if(mask>0.875f)mask=0.875f;
    return (uint8_t)lroundf(mask*128.0f); /* GS source alpha: 128 means opaque. */
}
static int rounded_i16(float f,int16_t *out){
    if(!isfinite(f)||f< -32768.0f||f>32767.0f||floorf(f)!=f)return 0;
    *out=(int16_t)f;return 1;
}
static float visual_step(const PortSurfaceNoise *noise,int kind,
                         float a,float b,int blend){
    int detailed=noise&&(blend||noise->uv_enabled[kind]||noise->boundary_enabled[kind]);
    float step=detailed&&!noise->draw_tile_256?128.0f:DRAW_TILE_SIZE;
    if(ceilf(a/step)*ceilf(b/step)>2047/(blend?2:1))step=DRAW_TILE_SIZE;
    return step;
}
int port_generated_models_write(const GeneratedGeometry *geometry,
                                const uint8_t floor_block_header[0x90],
                                const uint8_t wall_block_header[0x90],
                                uint8_t **data,size_t *size,GeneratedVertex **anchors){
    return port_generated_models_write_ceiling(geometry,floor_block_header,wall_block_header,
                                                floor_block_header,data,size,anchors);
}
int port_generated_models_write_ceiling(const GeneratedGeometry *geometry,
                                const uint8_t floor_block_header[0x90],
                                const uint8_t wall_block_header[0x90],
                                const uint8_t ceiling_block_header[0x90],
                                uint8_t **data,size_t *size,GeneratedVertex **anchors){
    uint8_t defaults[4][0x90];
    for(int i=0;i<4;i++)memcpy(defaults[i],wall_block_header,0x90);
    return port_generated_models_write_trimmings(geometry,floor_block_header,wall_block_header,
        ceiling_block_header,defaults,data,size,anchors);
}
int port_generated_models_write_trimmings(const GeneratedGeometry *geometry,
    const uint8_t floor_block_header[0x90],const uint8_t wall_block_header[0x90],
    const uint8_t ceiling_block_header[0x90],const uint8_t trim_headers[4][0x90],
    uint8_t **data,size_t *size,GeneratedVertex **anchors){
    return port_generated_models_write_noise(geometry,floor_block_header,wall_block_header,
        ceiling_block_header,trim_headers,NULL,data,size,anchors);
}
int port_generated_models_write_noise(const GeneratedGeometry *geometry,
    const uint8_t floor_block_header[0x90],const uint8_t wall_block_header[0x90],
    const uint8_t ceiling_block_header[0x90],const uint8_t trim_headers[4][0x90],
    const PortSurfaceNoise *noise,uint8_t **data,size_t *size,GeneratedVertex **anchors){
    return port_generated_models_write_blend(geometry,floor_block_header,wall_block_header,
        ceiling_block_header,trim_headers,NULL,noise,data,size,anchors);
}
static int category(const GeneratedSurface *face){
    if(face->kind==GENERATED_BEAM)return 6;
    int base=face->zone==2?7:0;
    static const int kinds[6]={0,1,2,5,4,3};
    return base+kinds[face->kind];
}
int port_generated_models_write_zone_materials(const GeneratedGeometry *geometry,
    const uint8_t primary[13][0x90],const uint8_t set_b_headers[13][0x90],
    const PortSurfaceNoise *noise,
    uint8_t **data,size_t *size,GeneratedVertex **anchors){
    PortSurfaceNoise applied_noise;
    if(noise&&geometry&&geometry->spline_applied){
        applied_noise=*noise;
        /* Keep Perlin relief, but never apply the region spline twice. */
        applied_noise.spline_enabled[0]=applied_noise.spline_enabled[1]=0;
        noise=&applied_noise;
    }
    const PortSurfaceNoise *source_noise=noise;
    static const unsigned order[4]={0,1,3,2};
    if(!data||!size||!anchors)return 0;
    *data=NULL;*size=0;*anchors=NULL;
    if(!geometry||!geometry->surfaces||!geometry->count||
       !primary||
       (noise&&(noise->octaves<1||noise->octaves>8||!isfinite(noise->persistence)||
                noise->persistence<0||noise->persistence>1||!isfinite(noise->lacunarity)||
                noise->lacunarity<1||noise->lacunarity>4||
                (set_b_headers&&(noise->blend_octaves<1||noise->blend_octaves>8||
                 !isfinite(noise->blend_persistence)||noise->blend_persistence<0||
                 noise->blend_persistence>1||!isfinite(noise->blend_lacunarity)||
                 noise->blend_lacunarity<1||noise->blend_lacunarity>4))||
                noise->warp_octaves<1||noise->warp_octaves>8||
                !isfinite(noise->warp_persistence)||noise->warp_persistence<0||noise->warp_persistence>1||
                !isfinite(noise->warp_lacunarity)||noise->warp_lacunarity<1||noise->warp_lacunarity>4||
                !isfinite(noise->uv_strength)||noise->uv_strength<0||noise->uv_strength>32||
                !isfinite(noise->boundary_strength)||noise->boundary_strength<0||
                noise->boundary_strength>256||noise->color_range<0||noise->color_range>255))||
       geometry->count>SIZE_MAX/sizeof(GeneratedVertex))return 0;
    if(noise)for(int set=0;set<2;set++)for(int kind=0;kind<13;kind++)
        if(noise->baseline[set][kind]<0||noise->baseline[set][kind]>255)return 0;
    if(noise)for(int z=0;z<2;z++)if(noise->ceiling_style[z]<PORT_CEILING_STANDARD||noise->ceiling_style[z]>PORT_CEILING_CAVE||noise->ceiling_height[z]<0||noise->ceiling_height[z]>8192)return 0;
    if(noise)for(int z=0;z<2;z++)if(noise->spline_enabled[z]&&
        (noise->spline_resolution[z]<1||noise->spline_resolution[z]>12||noise->spline_min_pull[z]<0||
         noise->spline_max_pull[z]<noise->spline_min_pull[z]||noise->spline_max_pull[z]>100))return 0;
    size_t bytes=0;
    for(size_t i=0;i<geometry->count;i++){
        const GeneratedSurface *face=&geometry->surfaces[i];
        PortSurfaceNoise zone_noise;
        const PortSurfaceNoise *noise=source_noise;
        if(noise && (noise->cave_zone_styles||noise->ceiling_open_top)){

            zone_noise=*noise;
            if(face->zone==2){zone_noise.cave_start=noise->corridor_cave_start;zone_noise.cave_range=noise->corridor_cave_range;}
            if(noise->ceiling_open_top)zone_noise.cave_zone_styles=1;
            if(geometry->spline_applied)zone_noise.cave_open_top=0;
            noise=&zone_noise;
        }
        float a=hypotf(hypotf(face->corners[1].x-face->corners[0].x,
                                   face->corners[1].y-face->corners[0].y),
                       face->corners[1].z-face->corners[0].z);
        float b=hypotf(hypotf(face->corners[3].x-face->corners[0].x,
                                   face->corners[3].y-face->corners[0].y),
                       face->corners[3].z-face->corners[0].z);
        if(!isfinite(a)||!isfinite(b)||a<=0||b<=0)return 0;
        int triangle=face->corners[2].x==face->corners[3].x&&
                     face->corners[2].y==face->corners[3].y&&
                     face->corners[2].z==face->corners[3].z;
        int type=category(face);
        int blend=set_b_headers&&noise&&noise->blend_enabled[type];
        int roof=noise&&face->kind==GENERATED_CEILING&&noise->ceiling_style[face->zone==2]&&noise->ceiling_height[face->zone==2]>0;
        float step=roof?128:visual_step(noise,type,a,b,blend);
        size_t na=triangle?1:(size_t)ceilf(a/step);
        size_t nb=triangle?1:(size_t)ceilf(b/step);
        if(roof&&triangle)na=nb=2;
        if(noise&&(noise->cave_start||open_crest(face,noise))&&face->kind==GENERATED_WALL){
            CaveTiles tiles=cave_tiles(face,noise);
            na=tiles.lower+tiles.upper+tiles.lip+tiles.crest;nb=tiles.across;
        }
        size_t stride=MODEL_BLOCK_BYTES+(blend?16:0);
        if(!na||!nb||na>2047/nb/(blend?2:1)||
           bytes>SIZE_MAX-0x40-na*nb*(blend?2:1)*stride)return 0;
        bytes+=0x40+na*nb*(blend?2:1)*stride;
    }
    uint8_t *out=calloc(1,bytes);
    GeneratedVertex *positions=calloc(geometry->count,sizeof(*positions));
    if(!out||!positions){free(out);free(positions);return 0;}
    CaveGrid grid={0};
    RoofRim roof_rim={0};WallSpline spline={0};
    if(source_noise&&(source_noise->spline_enabled[0]||source_noise->spline_enabled[1])){
        WallSplineOptions options={0};options.seed=source_noise->cave_seed;
        for(int z=0;z<2;z++){
            options.enabled[z]=source_noise->spline_enabled[z];options.min_pull[z]=source_noise->spline_min_pull[z];
            options.max_pull[z]=source_noise->spline_max_pull[z];options.resolution[z]=source_noise->spline_resolution[z]>0?source_noise->spline_resolution[z]:1;
            options.depth[z]=z?source_noise->corridor_cave_start+source_noise->corridor_cave_range:source_noise->cave_start+source_noise->cave_range;
        }
        if(!wall_spline_build(geometry,&options,&spline))goto fail;
    }
    if(noise&&(noise->ceiling_style[0]||noise->ceiling_style[1])&&!roof_rim_build(&roof_rim,geometry))goto fail;
    if(noise&&!noise->cave_zone_styles&&(noise->cave_start||noise->corridor_cave_start)&&!cave_grid_build(&grid,geometry,noise->cave_low_height))goto fail;
    int spline_retry=0;
render_again:;
    size_t offset=0;
    for(size_t i=0;i<geometry->count;i++){
        const GeneratedSurface *face=&geometry->surfaces[i];
        PortSurfaceNoise zone_noise;
        const PortSurfaceNoise *noise=source_noise;
        if(noise && (noise->cave_zone_styles||noise->ceiling_open_top)){

            zone_noise=*noise;
            if(face->zone==2){zone_noise.cave_start=noise->corridor_cave_start;zone_noise.cave_range=noise->corridor_cave_range;}
            if(noise->ceiling_open_top)zone_noise.cave_zone_styles=1;
            if(geometry->spline_applied)zone_noise.cave_open_top=0;
            noise=&zone_noise;
        }
        int type=category(face);
        const uint8_t *donor=primary[type];
        uint8_t *file=out+offset,*part=file+0x10;
        if(face->kind!=GENERATED_FLOOR&&face->kind!=GENERATED_WALL&&
           face->kind!=GENERATED_CEILING&&
           (face->kind<GENERATED_DADO||face->kind>GENERATED_BEAM))goto fail;
        positions[i]=face->corners[0];
        float u_length=hypotf(hypotf(face->corners[1].x-face->corners[0].x,
                                          face->corners[1].y-face->corners[0].y),face->corners[1].z-face->corners[0].z);
        float v_length=hypotf(hypotf(face->corners[3].x-face->corners[0].x,
                                          face->corners[3].y-face->corners[0].y),face->corners[3].z-face->corners[0].z);
        int blend=set_b_headers&&noise&&noise->blend_enabled[type];
        int roof=noise&&face->kind==GENERATED_CEILING&&noise->ceiling_style[face->zone==2]&&noise->ceiling_height[face->zone==2]>0;
        float step=roof?128:visual_step(noise,type,u_length,v_length,blend);
        unsigned nu=(unsigned)ceilf(u_length/step),nv=(unsigned)ceilf(v_length/step);
        int triangle=face->corners[2].x==face->corners[3].x&&
                     face->corners[2].y==face->corners[3].y&&
                     face->corners[2].z==face->corners[3].z;
        if(triangle)nu=nv=roof?2:1;
        int cave=noise&&(noise->cave_start||open_crest(face,noise))&&(grid.corners||noise->cave_zone_styles)&&face->kind==GENERATED_WALL;
        CaveTiles tiles={0};
        if(cave){
            tiles=cave_tiles(face,noise);
            nu=tiles.lower+tiles.upper+tiles.lip+tiles.crest;nv=tiles.across;
        }
        size_t stride=MODEL_BLOCK_BYTES+(blend?16:0);
        size_t model_size=0x40+(size_t)nu*nv*(blend?2:1)*stride;
        u32(file,(uint32_t)model_size);u16(file+4,1);u32(part+0x24,0x40);
        u16(part+0x28,(uint16_t)(nu*nv*(blend?2:1)));
        f32(part+0x18,1.0f);f32(part+0x1C,1.0f);f32(part+0x20,1.0f);
        for(int pass=0;pass<(blend?2:1);pass++){
        const uint8_t *texture=pass?set_b_headers[type]:donor;
        for(unsigned row=0;row<nv;row++)for(unsigned col=0;col<nu;col++){
        uint8_t *block=file+0x40+((size_t)pass*nu*nv+(size_t)row*nu+col)*stride,*vif=block+0x90;
        memcpy(block,texture,0x90);
        /* The donor's first UNPACK writes four GS setup qwords (including
           TEX0 at +0x40). Its following commands unpack the donor's own
           large strip and cannot be retained without that geometry. */
        memset(block+0x60,0,0x30);
        u16(block,(uint16_t)(stride/16-1));
        /* The donor's tag UNPACK is at +0x6C. The first word at +0x70 is
           also the vertex count used by ModelScreen_CutClippedTriangles.
           V4_16 expands the four 0x20-byte packed vertices at +0x90 into
           the same VU1 layout as the previous V4_32 stream. */
        u32(block+0x6C,0x6C018000);
        /* PRIM bit 3 enables Gouraud interpolation for both material passes. */
        u64(block+0x70,4ull|(1ull<<15)|(1ull<<46)|((pass?0x5Cull:0x1Cull)<<47)|(3ull<<60));
        u64(block+0x78,0x412);
        u32(block+0x8C,0x6D108001);
        float ax=face->corners[1].x-face->corners[0].x;
        float ay=face->corners[1].y-face->corners[0].y;
        float az=face->corners[1].z-face->corners[0].z;
        float bx=face->corners[3].x-face->corners[0].x;
        float by=face->corners[3].y-face->corners[0].y;
        float bz=face->corners[3].z-face->corners[0].z;
        float nx=ay*bz-az*by,ny=az*bx-ax*bz,nz=ax*by-ay*bx;
        float length=sqrtf(nx*nx+ny*ny+nz*nz);
        int16_t normal[3];
        if(!(length>0)||!rounded_i16(roundf(nx/length*4096),&normal[0])||
           !rounded_i16(roundf(ny/length*4096),&normal[1])||
           !rounded_i16(roundf(nz/length*4096),&normal[2]))goto fail;
        /* One texture repeat per 256 world units on either face axis. ST is
           ITOF12, so 4096 represents one complete texture repeat. */
        float u0=(float)col*step,u1=fminf(u0+step,u_length);
        float v0=(float)row*step,v1=fminf(v0+step,v_length);
        GeneratedVertex rock[4];
        if(cave){
            u0=cave_row(tiles,col,u_length);u1=cave_row(tiles,col+1,u_length);
            v0=v_length*row/nv;v1=v_length*(row+1)/nv;
            for(unsigned j=0;j<4;j++)
                rock[j]=cave_vertex(face,noise,grid,&spline,geometry,row+(j>=2),j%2?u1:u0,
                                    col+j%2>tiles.lower+tiles.upper);
            if(tiles.lip&&col==nu-1)u1+=64; /* texture the outer slope */
            if(noise->spline_enabled[face->zone==2]&&spline.plan&&face->corners[0].y>=-0.01f){
                /* Validate the actual rounded facets. If a clipped edge requires less
                   pull, restart the entire mesh at one shared strength to retain seams. */
                for(int j=0;j<4;j++)for(int k=j;k<4;k++)
                    if(!wall_spline_segment_safe(&spline,roundf(rock[j].x),roundf(rock[j].z),roundf(rock[k].x),roundf(rock[k].z))){
                        if(spline_retry++<13)spline.strength*=0.5f;
                        else if(spline.strength!=0)spline.strength=0;
                        else {
                            if(getenv("KF4_TRACE_SPLINE"))fprintf(stderr,"Spline flat facet rejected: zone %d face %zu (%.2f,%.2f)-(%.2f,%.2f)\n",face->zone,i,rock[j].x,rock[j].z,rock[k].x,rock[k].z);
                            goto fail;
                        }
                        goto render_again;
                    }
            }
        }
        if(roof){
            if(triangle){
                GeneratedVertex a=face->corners[0],b=face->corners[1],c=face->corners[2];
                GeneratedVertex ab={(a.x+b.x)/2,a.y,(a.z+b.z)/2};
                GeneratedVertex ac={(a.x+c.x)/2,a.y,(a.z+c.z)/2};
                GeneratedVertex bc={(b.x+c.x)/2,a.y,(b.z+c.z)/2};
                GeneratedVertex triangles[4][3]={{a,ab,ac},{ab,b,bc},{ac,bc,c},{ab,bc,ac}};
                for(unsigned j=0;j<4;j++){
                    rock[j]=triangles[row*2+col][j<3?j:2];
                    rock[j].y-=roof_depth(roof_rim,face,noise,rock[j].x,rock[j].z);
                }
            }else for(unsigned j=0;j<4;j++)
                rock[j]=roof_vertex(roof_rim,face,noise,(j%2?u1:u0)/u_length,(j>=2?v1:v0)/v_length);
        }
        if(cave||roof){
            GeneratedVertex a=rock[0],b=rock[1],c=rock[2];
            ax=b.x-a.x;ay=b.y-a.y;az=b.z-a.z;
            bx=c.x-a.x;by=c.y-a.y;bz=c.z-a.z;
            nx=ay*bz-az*by;ny=az*bx-ax*bz;nz=ax*by-ay*bx;
            length=sqrtf(nx*nx+ny*ny+nz*nz);
            if(length>0){
                normal[0]=(int16_t)lroundf(4096*nx/length);
                normal[1]=(int16_t)lroundf(4096*ny/length);
                normal[2]=(int16_t)lroundf(4096*nz/length);
            }
        }
        for(unsigned j=0;j<4;j++){
            float u=(order[j]==1||order[j]==2)?u1:u0;
            float v=(order[j]>=2)?v1:v0;
            int16_t x,y,z;
            if(cave||roof){
                if(!rounded_i16(roundf(rock[j].x)-positions[i].x,&x)||
                   !rounded_i16(roundf(rock[j].y)-positions[i].y,&y)||
                   !rounded_i16(roundf(rock[j].z)-positions[i].z,&z))goto fail;
            }else if(triangle){
                const GeneratedVertex *point=&face->corners[order[j]];
                u=(j==1)?DRAW_TILE_SIZE:0;
                v=(j>=2)?DRAW_TILE_SIZE:0;
                if(!rounded_i16(roundf(point->x-face->corners[0].x),&x)||
                   !rounded_i16(roundf(point->y-face->corners[0].y),&y)||
                   !rounded_i16(roundf(point->z-face->corners[0].z),&z))goto fail;
            }else{
                float tu=u/u_length,tv=v/v_length;
                const GeneratedVertex *c=face->corners;
                float weights[4]={(1-tu)*(1-tv),tu*(1-tv),tu*tv,(1-tu)*tv};
                if(!rounded_i16(roundf(weights[0]*(c[0].x-c[0].x)+weights[1]*(c[1].x-c[0].x)+
                                      weights[2]*(c[2].x-c[0].x)+weights[3]*(c[3].x-c[0].x)),&x)||
                   !rounded_i16(roundf(weights[1]*(c[1].y-c[0].y)+weights[2]*(c[2].y-c[0].y)+
                                      weights[3]*(c[3].y-c[0].y)),&y)||
                   !rounded_i16(roundf(weights[1]*(c[1].z-c[0].z)+weights[2]*(c[2].z-c[0].z)+
                                      weights[3]*(c[3].z-c[0].z)),&z))goto fail;
            }
            uint8_t *q=vif+j*32;
            u16(q,(uint16_t)x);u16(q+2,(uint16_t)y);
            u16(q+4,(uint16_t)z);u16(q+6,1); /* position w */
            if(roof){
                float wx=rock[j].x,wz=rock[j].z;
                float dx=(roof_depth(roof_rim,face,noise,wx+2,wz)-roof_depth(roof_rim,face,noise,wx-2,wz))/4;
                float dz=(roof_depth(roof_rim,face,noise,wx,wz+2)-roof_depth(roof_rim,face,noise,wx,wz-2))/4;
                float length=sqrtf(dx*dx+1+dz*dz);
                normal[0]=(int16_t)lroundf(dx/length*4096);
                normal[1]=(int16_t)lroundf(1/length*4096);
                normal[2]=(int16_t)lroundf(dz/length*4096);
            }
            u16(q+8,(uint16_t)normal[0]);u16(q+10,(uint16_t)normal[1]);
            u16(q+12,(uint16_t)normal[2]);u16(q+14,0);
            /* The 256-unit tiles use one texture repeat on each axis. */
            float wx=face->corners[0].x+x,wy=face->corners[0].y+y,wz=face->corners[0].z+z;
            float uv_x=0,uv_y=0,uv_z=0;
            if(noise&&noise->uv_enabled[type]&&noise->uv_strength>0)
                noise_displace(noise,wx,wy,wz,noise->uv_strength,&uv_x,&uv_y,&uv_z);
            int base_u=triangle?(j==1?4096:0):
                (int)lroundf((j==1||j==3?u1:u0)*16.0f)%4096;
            int base_v=triangle?(j>=2?4096:0):
                (int)lroundf((j>=2?v1:v0)*16.0f)%4096;
            if(!triangle&&base_u==0&&(j==1||j==3)&&u1>u0)base_u=4096;
            if(!triangle&&base_v==0&&j>=2&&v1>v0)base_v=4096;
            if(cave){
                base_u=(int)lroundf(u*16)-4096*(int)floorf(u0/256);
                base_v=(int)lroundf(v*16)-4096*(int)floorf(v0/256);
            }
            if(geometry->spline_applied&&face->kind==GENERATED_WALL&&face->corners[0].y>=-0.01f){
                float phase=face->spline_texture_offset;
                base_u=(int)lroundf((u-u0)*16)+(int)lroundf(fmodf(u0,256)*16);
                base_v=(int)lroundf((phase+v)*16)-4096*(int)floorf((phase+v0)/256);
            }
            if(roof){
                float xmin=rock[0].x,zmin=rock[0].z;
                for(int k=1;k<4;k++){xmin=fminf(xmin,rock[k].x);zmin=fminf(zmin,rock[k].z);}
                base_u=(int)lroundf(rock[j].x*16)-4096*(int)floorf(xmin/256);
                base_v=(int)lroundf(rock[j].z*16)-4096*(int)floorf(zmin/256);
            }
            u16(q+16,(uint16_t)(int16_t)lroundf(base_u+uv_x*16.0f));
            u16(q+18,(uint16_t)(int16_t)lroundf(base_v+(uv_z+uv_y)*16.0f));u16(q+20,4096);
            uint8_t shade=noise_color(noise,type,pass,face->corners[0].x+x,
                                      face->corners[0].y+y,face->corners[0].z+z);
            u16(q+24,shade);u16(q+26,shade);u16(q+28,shade);
            u16(q+30,pass?blend_alpha(noise,type,face->corners[0].x+x,
                face->corners[0].y+y,face->corners[0].z+z):255);
        }
        /* TEX0_1 and CLAMP_1 (repeat in both directions): the result must
           not depend on whatever sampler state the preceding map left. */
        uint8_t *ad=vif+128;
        u32(ad,0x6C0380A0);
        u64(ad+4,(pass?3ull:2ull)|(1ull<<15)|(1ull<<60));u64(ad+12,0xE);
        uint64_t tex0=0;memcpy(&tex0,texture+0x40,8);
        if(pass)tex0&=~(7ull<<34); /* TCC=RGB, TFX=MODULATE: vertex alpha survives. */
        u64(ad+20,tex0);u64(ad+28,6);
        u64(ad+36,pass?0x44:0);u64(ad+44,pass?0x42:8);
        /* Set B writes ALPHA_1: (Cs-Cd)*As/128+Cd. Set A resets CLAMP_1. */
        if(pass){u64(ad+52,0);u64(ad+60,0x49);} /* PABE off: sub-128 alpha must blend. */
        u32(ad+(pass?68:52),0x14000000); /* MSCAL 0: render the block */
        }
        }
        offset+=model_size;
    }
    if(getenv("KF4_TRACE_SPLINE")&&spline.plan)fprintf(stderr,"Spline walls: %zu facets, shared render strength %.3f\n",spline.count,spline.strength);
    free(grid.corners);free(roof_rim.edges);wall_spline_free(&spline);
    *data=out;*size=bytes;*anchors=positions;return 1;
fail:
    free(grid.corners);free(roof_rim.edges);wall_spline_free(&spline);
    free(out);free(positions);return 0;
}
int port_generated_models_write_blend(const GeneratedGeometry *geometry,
    const uint8_t floor_header[0x90],const uint8_t wall_header[0x90],
    const uint8_t ceiling_header[0x90],const uint8_t trim_headers[4][0x90],
    const uint8_t set_b_headers[6][0x90],const PortSurfaceNoise *noise,
    uint8_t **data,size_t *size,GeneratedVertex **anchors){
    const uint8_t *legacy[6]={floor_header,wall_header,ceiling_header,
        trim_headers[0],trim_headers[1],trim_headers[2]};
    static const int mapped[6]={0,1,2,5,4,3};
    uint8_t primary[13][0x90],blend[13][0x90];
    PortSurfaceNoise adapted;
    if(!floor_header||!wall_header||!ceiling_header||!trim_headers)return 0;
    for(int i=0;i<6;i++){
        memcpy(primary[mapped[i]],legacy[i],0x90);
        memcpy(primary[7+mapped[i]],legacy[i],0x90);
        if(set_b_headers){
            memcpy(blend[mapped[i]],set_b_headers[i],0x90);
            memcpy(blend[7+mapped[i]],set_b_headers[i],0x90);
        }
    }
    memcpy(primary[6],trim_headers[3],0x90);
    if(set_b_headers)memcpy(blend[6],trim_headers[3],0x90);
    if(noise){
        adapted=*noise;
        for(int set=0;set<2;set++)for(int i=0;i<6;i++){
            adapted.baseline[set][mapped[i]]=noise->baseline[set][i];
            adapted.baseline[set][7+mapped[i]]=noise->baseline[set][i];
        }
        for(int i=0;i<6;i++){
            int j=mapped[i];
            adapted.enabled[j]=adapted.enabled[j+7]=noise->enabled[i];
            adapted.blend_enabled[j]=adapted.blend_enabled[j+7]=noise->blend_enabled[i];
            adapted.uv_enabled[j]=adapted.uv_enabled[j+7]=noise->uv_enabled[i];
            adapted.boundary_enabled[j]=adapted.boundary_enabled[j+7]=noise->boundary_enabled[i];
        }
        adapted.enabled[6]=adapted.blend_enabled[6]=0;
        adapted.uv_enabled[6]=adapted.boundary_enabled[6]=0;
        adapted.baseline[0][6]=adapted.baseline[1][6]=255;
    }
    return port_generated_models_write_zone_materials(geometry,primary,
        set_b_headers?blend:NULL,noise?&adapted:NULL,data,size,anchors);
}

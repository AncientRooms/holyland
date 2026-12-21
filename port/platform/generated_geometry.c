#include "port/generated_geometry.h"
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

static int floor_at(const FloorPlan *p,int x,int y){
    return x>=0&&y>=0&&x<p->width&&y<p->height&&p->cells[y*p->width+x]==1;
}
static int cut_zone(const FloorPlan *p,const uint8_t *zones,int x,int y,int c){
    if(!zones||c<1||c>4)return 1;
    int side_x=x+((c==2||c==3)?1:-1);
    int side_y=y+((c==3||c==4)?1:-1);
    return (side_x>=0&&side_x<p->width&&zones[y*p->width+side_x]==2)||
           (side_y>=0&&side_y<p->height&&zones[side_y*p->width+x]==2)?2:1;
}
static int wall_side_zone(const FloorPlan *p,const uint8_t *cuts,
                          const uint8_t *zones,int x,int y){
    if(!zones||x<0||y<0||x>=p->width||y>=p->height)return 1;
    if(zones[y*p->width+x]==2)return 2;
    return cuts&&cuts[y*p->width+x]?cut_zone(p,zones,x,y,cuts[y*p->width+x]):1;
}
static int floor_side(const FloorPlan *p,const uint8_t *cuts,int x,int y,int side){
    if(x<0||y<0||x>=p->width||y>=p->height)return 0;
    if(floor_at(p,x,y))return 1;
    int c=cuts?cuts[y*p->width+x]:0;
    return (c==1&&(side==0||side==3))||(c==2&&(side==0||side==1))||
           (c==3&&(side==1||side==2))||(c==4&&(side==2||side==3));
}
typedef struct { GeneratedGeometry *out; size_t capacity; } Builder;
static int put(Builder *builder,GeneratedSurfaceKind kind,int x,int y,
               GeneratedVertex a,GeneratedVertex b,GeneratedVertex c,GeneratedVertex d){
    GeneratedGeometry *out=builder->out;
    if(out->count==builder->capacity){
        size_t capacity=builder->capacity?builder->capacity*2:32;
        GeneratedSurface *next;
        if(capacity<builder->capacity||capacity>SIZE_MAX/sizeof(*next))return 0;
        next=realloc(out->surfaces,capacity*sizeof(*next));
        if(!next)return 0;
        out->surfaces=next;builder->capacity=capacity;
    }
    GeneratedSurface *s=&out->surfaces[out->count++];
    s->kind=kind;s->cell_x=x;s->cell_y=y;
    s->corners[0]=a;s->corners[1]=b;s->corners[2]=c;s->corners[3]=d;
    s->collision_corners[0]=a;s->collision_corners[1]=b;
    s->collision_corners[2]=c;s->collision_corners[3]=d;
    s->collision_enabled=1;
    s->spline_texture_offset=0;
    s->zone=1;
    return 1;
}
int generated_geometry_build(const FloorPlan *p,float floor_y,float height,GeneratedGeometry *out){
    return generated_geometry_build_smoothed(p,NULL,floor_y,height,out);
}
int generated_geometry_build_smoothed(const FloorPlan *p,const uint8_t *cuts,
                                     float floor_y,float height,GeneratedGeometry *out){
    return generated_geometry_build_ceiling(p,cuts,floor_y,height,0,out);
}
static int build_ceiling_zones(const FloorPlan *p,const uint8_t *cuts,const uint8_t *zones,
                              float floor_y,float height,float corridor_height,int ceiling,GeneratedGeometry *out){
    int x,y,x_end,y_end,j,above,below,left,right;
    uint8_t *visited;
    Builder builder;
    if(!p||!p->cells||!out||p->width<1||p->height<1||height<=0)return 0;
    if((size_t)p->width>SIZE_MAX/(size_t)p->height)return 0;
    visited=calloc((size_t)p->width*p->height,1);
    if(!visited)return 0;
    out->plan=p;out->cuts=cuts;out->zones=zones;out->spline_applied=0;
    out->surfaces=NULL;out->count=0;builder.out=out;builder.capacity=0;
    /* Cover the open cells with nonoverlapping axis-aligned rectangles. */
    for(y=0;y<p->height;y++)for(x=0;x<p->width;x++)if(floor_at(p,x,y)&&!visited[y*p->width+x]){
        int zone=zones?zones[y*p->width+x]:1;
        for(x_end=x+1;x_end<p->width&&floor_at(p,x_end,y)&&!visited[y*p->width+x_end]&&
            (!zones||zones[y*p->width+x_end]==zone);x_end++);
        for(y_end=y+1;y_end<p->height;y_end++){
            for(j=x;j<x_end;j++)if(!floor_at(p,j,y_end)||visited[y_end*p->width+j]||
                                     (zones&&zones[y_end*p->width+j]!=zone))break;
            if(j!=x_end)break;
        }
        for(int row=y;row<y_end;row++)for(j=x;j<x_end;j++)visited[row*p->width+j]=1;
        float x0=x*GENERATED_CELL_SIZE,x1=x_end*GENERATED_CELL_SIZE;
        float z0=y*GENERATED_CELL_SIZE,z1=y_end*GENERATED_CELL_SIZE;
        if(!put(&builder,GENERATED_FLOOR,x,y,
            (GeneratedVertex){x0,floor_y,z0},(GeneratedVertex){x1,floor_y,z0},
            (GeneratedVertex){x1,floor_y,z1},(GeneratedVertex){x0,floor_y,z1}))goto fail;
    }
    /* For each vertical grid line, combine consecutive exposed edges facing the same direction. */
    for(x=0;x<=p->width;x++)for(y=0;y<p->height;){
        left=floor_side(p,cuts,x-1,y,1);right=floor_side(p,cuts,x,y,3);
        if(left==right){y++;continue;}
        int zone_x=right?x:x-1;
        int zone_y=y;
        int zone=wall_side_zone(p,cuts,zones,zone_x,zone_y);
        for(y_end=y+1;y_end<p->height&&floor_side(p,cuts,x-1,y_end,1)==left&&
            floor_side(p,cuts,x,y_end,3)==right&&
            wall_side_zone(p,cuts,zones,zone_x,y_end)==zone;y_end++);
        float xx=x*GENERATED_CELL_SIZE,z0=y*GENERATED_CELL_SIZE,z1=y_end*GENERATED_CELL_SIZE;
        float top=floor_y-(zone==2?corridor_height:height);
        if(right){
            if(!put(&builder,GENERATED_WALL,x,y,(GeneratedVertex){xx,floor_y,z1},
                (GeneratedVertex){xx,top,z1},(GeneratedVertex){xx,top,z0},(GeneratedVertex){xx,floor_y,z0}))goto fail;
        }else{
            if(!put(&builder,GENERATED_WALL,x-1,y,(GeneratedVertex){xx,floor_y,z0},
                (GeneratedVertex){xx,top,z0},(GeneratedVertex){xx,top,z1},(GeneratedVertex){xx,floor_y,z1}))goto fail;
        }
        y=y_end;
    }
    /* Horizontal grid lines: combine left-to-right runs with the same exposed side. */
    for(y=0;y<=p->height;y++)for(x=0;x<p->width;){
        above=floor_side(p,cuts,x,y-1,2);below=floor_side(p,cuts,x,y,0);
        if(above==below){x++;continue;}
        int zone_y=below?y:y-1;
        int zone=wall_side_zone(p,cuts,zones,x,zone_y);
        for(x_end=x+1;x_end<p->width&&floor_side(p,cuts,x_end,y-1,2)==above&&
            floor_side(p,cuts,x_end,y,0)==below&&
            wall_side_zone(p,cuts,zones,x_end,zone_y)==zone;x_end++);
        float zz=y*GENERATED_CELL_SIZE,x0=x*GENERATED_CELL_SIZE,x1=x_end*GENERATED_CELL_SIZE;
        float top=floor_y-(zone==2?corridor_height:height);
        if(below){
            if(!put(&builder,GENERATED_WALL,x,y,(GeneratedVertex){x0,floor_y,zz},
                (GeneratedVertex){x0,top,zz},(GeneratedVertex){x1,top,zz},(GeneratedVertex){x1,floor_y,zz}))goto fail;
        }else{
            if(!put(&builder,GENERATED_WALL,x,y-1,(GeneratedVertex){x1,floor_y,zz},
                (GeneratedVertex){x1,top,zz},(GeneratedVertex){x0,top,zz},(GeneratedVertex){x0,floor_y,zz}))goto fail;
        }
        x=x_end;
    }
    if(cuts)for(y=0;y<p->height;y++)for(x=0;x<p->width;x++){
        int c=cuts[y*p->width+x];
        if(!c)continue;
        if(c>4||floor_at(p,x,y))goto fail;
        float x0=x*GENERATED_CELL_SIZE,x1=x0+GENERATED_CELL_SIZE;
        float z0=y*GENERATED_CELL_SIZE,z1=z0+GENERATED_CELL_SIZE;
        GeneratedVertex q[4]={{x0,floor_y,z0},{x1,floor_y,z0},
                              {x1,floor_y,z1},{x0,floor_y,z1}};
        int a,b,d;
        if(c==1){a=3;b=0;d=1;}      /* NW floor half */
        else if(c==2){a=0;b=1;d=2;} /* NE */
        else if(c==3){a=1;b=2;d=3;} /* SE */
        else {a=2;b=3;d=0;}        /* SW */
        if(!put(&builder,GENERATED_FLOOR,x,y,q[a],q[b],q[d],q[d]))goto fail;
        /* The diagonal runs from the first to third triangle corner. Its
           normal points into the removed (now walkable) half. */
        GeneratedVertex u=q[a],v=q[d],floor=q[b];
        float cross=(v.x-u.x)*(floor.z-u.z)-(v.z-u.z)*(floor.x-u.x);
        if(cross<0){GeneratedVertex tmp=u;u=v;v=tmp;}
        int zone=cut_zone(p,zones,x,y,c);
        float wall_height=zone==2?corridor_height:height;
        if(!put(&builder,GENERATED_WALL,x,y,u,
                (GeneratedVertex){u.x,floor_y-wall_height,u.z},
                (GeneratedVertex){v.x,floor_y-wall_height,v.z},v))goto fail;
    }
    if(ceiling||zones){
        size_t base_count=out->count;
        for(size_t i=0;i<base_count;i++){
            GeneratedSurface s=out->surfaces[i];
            if(s.kind!=GENERATED_FLOOR)continue;
            float ceiling_height=height;
            if(zones&&s.cell_x>=0&&s.cell_y>=0&&s.cell_x<p->width&&s.cell_y<p->height&&
               zones[s.cell_y*p->width+s.cell_x]==2)ceiling_height=corridor_height;
            if(zones&&cuts&&cuts[s.cell_y*p->width+s.cell_x]&&
               cut_zone(p,zones,s.cell_x,s.cell_y,cuts[s.cell_y*p->width+s.cell_x])==2)
                ceiling_height=corridor_height;
            /* With Complete Ceiling off, cover only the zone whose ceiling
               is lower (the smaller wall height). */
            if(!ceiling&&ceiling_height!=fminf(height,corridor_height))continue;
            for(int k=0;k<4;k++)s.corners[k].y-=ceiling_height;
            /* Reverse the winding: the visible ceiling faces downward. */
            GeneratedVertex a=s.corners[0],b=s.corners[1],c=s.corners[2],d=s.corners[3];
            if(c.x==d.x&&c.z==d.z){
                if(!put(&builder,GENERATED_CEILING,s.cell_x,s.cell_y,a,c,b,b))goto fail;
            }else if(!put(&builder,GENERATED_CEILING,s.cell_x,s.cell_y,a,d,c,b))goto fail;
        }
        /* Keep the wall above a lower ceiling's entrance even when the
           higher zone has no ceiling. */
        if(zones&&height!=corridor_height)
        for(int row=0;row<p->height;row++)for(int col=0;col<p->width;col++)if(floor_at(p,col,row)){
            int here=zones[row*p->width+col]==2;
            int facing=here^(corridor_height>height); /* orient away from the higher zone */
            if(col+1<p->width&&floor_at(p,col+1,row)&&
               here!=(zones[row*p->width+col+1]==2)){
                float xx=(col+1)*GENERATED_CELL_SIZE,z0=row*GENERATED_CELL_SIZE,z1=z0+GENERATED_CELL_SIZE;
                float low=floor_y-fminf(height,corridor_height),high=floor_y-fmaxf(height,corridor_height);
                if(!put(&builder,GENERATED_WALL,col,row,
                    (GeneratedVertex){xx,low,facing?z1:z0},(GeneratedVertex){xx,high,facing?z1:z0},
                    (GeneratedVertex){xx,high,facing?z0:z1},(GeneratedVertex){xx,low,facing?z0:z1}))goto fail;
                out->surfaces[out->count-1].collision_enabled=0;
            }
            if(row+1<p->height&&floor_at(p,col,row+1)&&
               here!=(zones[(row+1)*p->width+col]==2)){
                float zz=(row+1)*GENERATED_CELL_SIZE,x0=col*GENERATED_CELL_SIZE,x1=x0+GENERATED_CELL_SIZE;
                float low=floor_y-fminf(height,corridor_height),high=floor_y-fmaxf(height,corridor_height);
                if(!put(&builder,GENERATED_WALL,col,row,
                    (GeneratedVertex){facing?x0:x1,low,zz},(GeneratedVertex){facing?x0:x1,high,zz},
                    (GeneratedVertex){facing?x1:x0,high,zz},(GeneratedVertex){facing?x1:x0,low,zz}))goto fail;
                out->surfaces[out->count-1].collision_enabled=0;
            }
        }
    }
    free(visited);
    return 1;
fail:
    free(visited);generated_geometry_free(out);return 0;
}
int generated_geometry_build_ceiling(const FloorPlan *p,const uint8_t *cuts,
                                    float floor_y,float height,int ceiling,GeneratedGeometry *out){
    return build_ceiling_zones(p,cuts,NULL,floor_y,height,height,ceiling,out);
}
/* Intersect the two inset boundary lines at a joined corner. The source wall
   surfaces remain the topology reference, including the diagonal cuts. */
typedef struct { float x,z; size_t face; int end; } WallEndpoint;
static int compare_endpoint(const void *aa,const void *bb){
    const WallEndpoint *a=aa,*b=bb;
    return a->x<b->x?-1:a->x>b->x?1:a->z<b->z?-1:a->z>b->z?1:0;
}
static GeneratedVertex inset_endpoint(const GeneratedGeometry *source,const WallEndpoint *ends,
    size_t end_count,size_t index,int end,float depth){
    const GeneratedSurface *s=&source->surfaces[index];
    GeneratedVertex point=s->corners[end?3:0];
    float dx=s->corners[3].x-s->corners[0].x;
    float dz=s->corners[3].z-s->corners[0].z;
    float len=hypotf(dx,dz),tx=dx/len,tz=dz/len;
    float nx=tz,nz=-tx;
    point.x+=nx*depth;point.z+=nz*depth;
    if(depth==0)return point;
    float best=1e30f;
    WallEndpoint key={s->corners[end?3:0].x,s->corners[end?3:0].z,0,0};
    const WallEndpoint *found=bsearch(&key,ends,end_count,sizeof(*ends),compare_endpoint);
    if(!found)return point;
    size_t first=(size_t)(found-ends);
    while(first&&compare_endpoint(&ends[first-1],&key)==0)first--;
    for(size_t k=first;k<end_count&&compare_endpoint(&ends[k],&key)==0;k++){
        size_t j=ends[k].face;
        if(j==index)continue;
        const GeneratedSurface *other=&source->surfaces[j];
        int e=ends[k].end;
            GeneratedVertex shared=other->corners[e?3:0];
            GeneratedVertex base=s->corners[end?3:0];
            if(shared.x!=base.x||shared.z!=base.z)continue;
            float ox=other->corners[3].x-other->corners[0].x;
            float oz=other->corners[3].z-other->corners[0].z;
            float ol=hypotf(ox,oz);if(ol<=0)continue;
            ox/=ol;oz/=ol;
            float determinant=tx*oz-tz*ox;
            if(fabsf(determinant)<0.1f)continue;
            float shift_x=(oz-tz)*depth,shift_z=(tx-ox)*depth;
            float travel=(shift_x*oz-shift_z*ox)/determinant;
            if(fabsf(travel)>depth*4+1||fabsf(travel)>=best)continue;
            best=fabsf(travel);
            point.x=base.x+nx*depth+tx*travel;
            point.z=base.z+nz*depth+tz*travel;
    }
    return point;
}
static int horizontal_patch(Builder *builder,GeneratedSurfaceKind kind,int cell_x,int cell_y,
    GeneratedVertex a,GeneratedVertex b,GeneratedVertex c,GeneratedVertex d){
    float area=(b.z-a.z)*(d.x-a.x)-(b.x-a.x)*(d.z-a.z);
    if(fabsf(area)<0.001f)return 1;
    if((area<0)!=(kind==GENERATED_FLOOR)){
        int triangle=c.x==d.x&&c.z==d.z;
        GeneratedVertex swap=b;b=d;d=swap;
        if(triangle)c=d;
    }
    return put(builder,kind,cell_x,cell_y,a,b,c,d);
}
static int boundary_patch(Builder *builder,const GeneratedGeometry *original,
    const WallEndpoint *ends,size_t end_count,size_t index,float depth,float y,
    GeneratedSurfaceKind kind){
    if(depth<=0)return 1;
    const GeneratedSurface *wall=&original->surfaces[index];
    GeneratedVertex a=wall->corners[0],d=wall->corners[3];
    float dx=d.x-a.x,dz=d.z-a.z,len=hypotf(dx,dz);
    if(len<=0)return 0;
    GeneratedVertex na={a.x+dz/len*depth,y,a.z-dx/len*depth};
    GeneratedVertex nd={d.x+dz/len*depth,y,d.z-dx/len*depth};
    GeneratedVertex ma=inset_endpoint(original,ends,end_count,index,0,depth);
    GeneratedVertex md=inset_endpoint(original,ends,end_count,index,1,depth);
    a.y=d.y=ma.y=md.y=y;
    /* Each edge owns its straight strip and half of each corner wedge. */
    return horizontal_patch(builder,kind,wall->cell_x,wall->cell_y,a,na,nd,d)&&
           horizontal_patch(builder,kind,wall->cell_x,wall->cell_y,a,na,ma,ma)&&
           horizontal_patch(builder,kind,wall->cell_x,wall->cell_y,d,md,nd,nd);
}
static size_t overhang_continuation(const GeneratedGeometry *g,const WallEndpoint *ends,
                                     size_t count,size_t index,int end){
    const GeneratedSurface *s=&g->surfaces[index];
    GeneratedVertex at=s->corners[end?3:0];
    WallEndpoint key={at.x,at.z,0,0};
    const WallEndpoint *found=bsearch(&key,ends,count,sizeof(*ends),compare_endpoint);
    if(!found)return SIZE_MAX;
    size_t first=(size_t)(found-ends);
    while(first&&compare_endpoint(&ends[first-1],&key)==0)first--;
    float dx=s->corners[3].x-s->corners[0].x;
    float dz=s->corners[3].z-s->corners[0].z;
    for(size_t k=first;k<count&&compare_endpoint(&ends[k],&key)==0;k++){
        if(ends[k].face==index||ends[k].end==end)continue;
        const GeneratedSurface *other=&g->surfaces[ends[k].face];
        float ox=other->corners[3].x-other->corners[0].x;
        float oz=other->corners[3].z-other->corners[0].z;
        /* A change in height, side, or winding along the same line is still
           a continuous opening edge. It must not sprout a beam at the seam. */
        if(fabsf(dx*oz-dz*ox)<0.01f&&dx*ox+dz*oz>0)return ends[k].face;
    }
    return SIZE_MAX;
}
static int overhang_collinear_neighbor(const GeneratedGeometry *g,const WallEndpoint *ends,
                                       size_t count,size_t index,int end){
    const GeneratedSurface *s=&g->surfaces[index];
    GeneratedVertex at=s->corners[end?3:0];
    WallEndpoint key={at.x,at.z,0,0};
    const WallEndpoint *found=bsearch(&key,ends,count,sizeof(*ends),compare_endpoint);
    if(!found)return 0;
    size_t first=(size_t)(found-ends);
    while(first&&compare_endpoint(&ends[first-1],&key)==0)first--;
    float dx=s->corners[3].x-s->corners[0].x,dz=s->corners[3].z-s->corners[0].z;
    for(size_t k=first;k<count&&compare_endpoint(&ends[k],&key)==0;k++){
        if(ends[k].face==index)continue;
        const GeneratedSurface *other=&g->surfaces[ends[k].face];
        float ox=other->corners[3].x-other->corners[0].x;
        float oz=other->corners[3].z-other->corners[0].z;
        if(fabsf(dx*oz-dz*ox)<0.01f&&dx*ox+dz*oz<0&&ends[k].end==end)continue;
        if(fabsf(dx*oz-dz*ox)<0.01f)return 1;
    }
    return 0;
}
static int beam_at_endpoint(const GeneratedGeometry *g,const WallEndpoint *ends,size_t count,
                            GeneratedVertex at,GeneratedVertex into){
    WallEndpoint key={at.x,at.z,0,0};
    const WallEndpoint *found=bsearch(&key,ends,count,sizeof(*ends),compare_endpoint);
    if(!found)return 0;
    size_t first=(size_t)(found-ends);
    while(first&&compare_endpoint(&ends[first-1],&key)==0)first--;
    for(size_t k=first;k<count&&compare_endpoint(&ends[k],&key)==0;k++){
        const GeneratedSurface *s=&g->surfaces[ends[k].face];
        if(overhang_collinear_neighbor(g,ends,count,ends[k].face,ends[k].end))continue;
        float dx=s->corners[3].x-s->corners[0].x;
        float dz=s->corners[3].z-s->corners[0].z;
        /* The beam projects into the overhang's inset side. A wall running
           away from that side meets its outside edge and must not be cut. */
        if((into.x-at.x)*dz-(into.z-at.z)*dx>0.01f)return 1;
    }
    return 0;
}
static void clip_wall_to_beam(GeneratedVertex a,GeneratedVertex d,float depth,
                              float width,int left,int right,
                              GeneratedVertex *start,GeneratedVertex *finish){
    float dx=d.x-a.x,dz=d.z-a.z,len=hypotf(dx,dz);
    if(left){start->x=a.x+(dx*width+dz*depth)/len;
             start->z=a.z+(dz*width-dx*depth)/len;}
    if(right){finish->x=d.x+(-dx*width+dz*depth)/len;
              finish->z=d.z+(-dz*width-dx*depth)/len;}
}
/* Collision mode: 0 visual only, 1 closed solid, 2 walkable top only.
   A low sill must not put its short vertical edges in the wall strip list:
   the player's capsule would be pushed away before it can step onto the top. */
static int beam_box(Builder *b,int cell_x,int cell_y,GeneratedVertex a,GeneratedVertex d,
                    float start,float end,float front,float back,float bottom,float top,int collision,
                    GeneratedSurfaceKind kind,int omit_front){
    float length=hypotf(d.x-a.x,d.z-a.z);
    if(length<=0||end<=start||back<=front)return 0;
    float tx=(d.x-a.x)/length,tz=(d.z-a.z)/length;
    float nx=tz,nz=-tx;
    GeneratedVertex q[4];
    q[0]=(GeneratedVertex){a.x+tx*start+nx*front,bottom,a.z+tz*start+nz*front};
    q[1]=(GeneratedVertex){a.x+tx*end+nx*front,bottom,a.z+tz*end+nz*front};
    q[2]=(GeneratedVertex){a.x+tx*end+nx*back,bottom,a.z+tz*end+nz*back};
    q[3]=(GeneratedVertex){a.x+tx*start+nx*back,bottom,a.z+tz*start+nz*back};
    for(int side=0;side<4;side++){
        if(side==0&&omit_front)continue;
        GeneratedVertex p=q[side],r=q[(side+1)%4];
        GeneratedVertex pt=p,rt=r;pt.y=rt.y=top;
        if(!put(b,kind,cell_x,cell_y,p,pt,rt,r))return 0;
        b->out->surfaces[b->out->count-1].collision_enabled=collision==1;
    }
    GeneratedVertex t[4];for(int i=0;i<4;i++){t[i]=q[i];t[i].y=top;}
    if(!put(b,kind,cell_x,cell_y,t[0],t[3],t[2],t[1]))return 0;
    b->out->surfaces[b->out->count-1].collision_enabled=collision!=0;
    if(!omit_front){
        if(!put(b,kind,cell_x,cell_y,q[0],q[1],q[2],q[3]))return 0;
        b->out->surfaces[b->out->count-1].collision_enabled=collision==1;
    }
    return 1;
}
/* A full-height post covers part of the overhang's front plane. Bias only
   its visual front by one unit to prevent coplanar wall/beam texture flicker;
   the solid collision and the clear opening retain their exact dimensions. */
static void door_post_visual_front(Builder *b,size_t first,GeneratedVertex a,GeneratedVertex d){
    float span=hypotf(d.x-a.x,d.z-a.z),nx=(d.z-a.z)/span,nz=-(d.x-a.x)/span;
    for(size_t i=first;i<b->out->count;i++)for(int k=0;k<4;k++){
        GeneratedVertex *v=&b->out->surfaces[i].corners[k];
        if(fabsf((v->x-a.x)*nx+(v->z-a.z)*nz)<0.01f){v->x-=nx;v->z-=nz;}
    }
}
/* Each door only adds to the inward beam extent; its outer edge and depth
   stay unchanged. Match original run endpoints regardless of wall direction. */
static float door_beam_extension(const GeneratedWallTrimmings *trim,GeneratedVertex endpoint,GeneratedVertex along){
    for(size_t i=0;i<trim->door_gap_count;i++){
        const GeneratedDoorGap *gap=&trim->door_gaps[i];
        if(hypotf(endpoint.x-gap->x0,endpoint.z-gap->z0)>0.01f&&
           hypotf(endpoint.x-gap->x1,endpoint.z-gap->z1)>0.01f)continue;
        float dx=gap->x1-gap->x0,dz=gap->z1-gap->z0;
        if(fabsf(dx*(along.z-endpoint.z)-dz*(along.x-endpoint.x))>0.01f)continue;
        float span=hypotf(dx,dz);
        return fmaxf(0,(span-gap->width)*0.5f);
    }
    return 0;
}
static int higher_floor(const FloorPlan *p,const uint8_t *zones,int x,int y,float height,float corridor_height,
                        float low_height){
    if(!floor_at(p,x,y))return 0;
    return (zones[y*p->width+x]==2?corridor_height:height)>low_height;
}
/* Replace only low-ceiling rectangles touching a higher zone. Split them
   into horizontal runs so a partial entrance cannot move an entire edge. */
static int inset_low_ceiling(Builder *b,const FloorPlan *p,const uint8_t *zones,
    const GeneratedSurface *s,float floor_y,float height,float corridor_height,float depth){
    if(!zones||depth<=0||s->kind!=GENERATED_CEILING||
       s->corners[0].y!=floor_y-fminf(height,corridor_height)||
       s->corners[0].x==s->corners[1].x&&s->corners[0].z==s->corners[1].z)return 0;
    int x0=(int)(s->corners[0].x/GENERATED_CELL_SIZE);
    int x1=(int)(s->corners[2].x/GENERATED_CELL_SIZE);
    int y0=(int)(s->corners[0].z/GENERATED_CELL_SIZE);
    int y1=(int)(s->corners[2].z/GENERATED_CELL_SIZE);
    float low=fminf(height,corridor_height);
    int touches=0;
    for(int y=y0;y<y1&&!touches;y++)
        touches=higher_floor(p,zones,x0-1,y,height,corridor_height,low)||
                higher_floor(p,zones,x1,y,height,corridor_height,low);
    for(int x=x0;x<x1&&!touches;x++)
        touches=higher_floor(p,zones,x,y0-1,height,corridor_height,low)||
                higher_floor(p,zones,x,y1,height,corridor_height,low);
    if(!touches)return 0;
    float yy=s->corners[0].y;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;){
        int top=higher_floor(p,zones,x,y-1,height,corridor_height,low);
        int bottom=higher_floor(p,zones,x,y+1,height,corridor_height,low);
        int end=x+1;
        while(end<x1&&top==higher_floor(p,zones,end,y-1,height,corridor_height,low)&&
              bottom==higher_floor(p,zones,end,y+1,height,corridor_height,low))end++;
        float left=x*GENERATED_CELL_SIZE,right=end*GENERATED_CELL_SIZE;
        float near=y*GENERATED_CELL_SIZE,far=near+GENERATED_CELL_SIZE;
        if(x==x0&&higher_floor(p,zones,x-1,y,height,corridor_height,low))left+=depth;
        if(end==x1&&higher_floor(p,zones,end,y,height,corridor_height,low))right-=depth;
        if(top)near+=depth;
        if(bottom)far-=depth;
        if(left<right&&near<far){
            if(!put(b,GENERATED_CEILING,s->cell_x,s->cell_y,
                (GeneratedVertex){left,yy,near},(GeneratedVertex){left,yy,far},
                (GeneratedVertex){right,yy,far},(GeneratedVertex){right,yy,near}))return -1;
            b->out->surfaces[b->out->count-1].collision_enabled=s->collision_enabled;
        }
        x=end;
    }
    return 1;
}
int generated_geometry_build_trimmings_zones(const FloorPlan *p,const uint8_t *cuts,
    const uint8_t *zones,float floor_y,float height,float corridor_height,int ceiling,
    const GeneratedWallTrimmings *trim,GeneratedGeometry *out){
    if(!build_ceiling_zones(p,cuts,zones,floor_y,height,corridor_height,ceiling,out))return 0;
    if(!trim){
        if(zones)for(size_t i=0;i<out->count;i++){
            GeneratedSurface *s=&out->surfaces[i];
            if(s->cell_x<0||s->cell_y<0||s->cell_x>=p->width||s->cell_y>=p->height)continue;
            s->zone=zones[s->cell_y*p->width+s->cell_x]==2?2:1;
            if(cuts&&cuts[s->cell_y*p->width+s->cell_x]&&
               (s->kind==GENERATED_FLOOR||s->kind==GENERATED_CEILING))
                s->zone=cut_zone(p,zones,s->cell_x,s->cell_y,cuts[s->cell_y*p->width+s->cell_x]);
            if(height!=corridor_height&&s->kind==GENERATED_WALL)
                s->zone=!s->collision_enabled?(height>corridor_height?1:2):
                    (fabsf(s->corners[0].y-s->corners[1].y-corridor_height)<0.01f?2:1);
            if(height!=corridor_height&&s->kind==GENERATED_CEILING)
                s->zone=fabsf(floor_y-s->corners[0].y-corridor_height)<0.01f?2:1;
        }
        return 1;
    }
    if(trim->door_gap_count&&!trim->door_gaps){generated_geometry_free(out);return 0;}
    if(trim->wall_depth<0||trim->wall_depth>64||trim->wall_depth%4||
       trim->corridor_wall_depth<0||trim->corridor_wall_depth>64||trim->corridor_wall_depth%4||
       trim->sill_height<0||trim->sill_height>64||trim->sill_height%4||
       trim->transom_height<0||trim->transom_height>64||trim->transom_height%4||
       trim->rail_mode<0||trim->rail_mode>2||
       trim->corridor_rail_mode<0||trim->corridor_rail_mode>2){generated_geometry_free(out);return 0;}
    int rail_mode=(trim->rail_mode==1&&!trim->trim[0].enabled)||
                  (trim->rail_mode==2&&!trim->trim[2].enabled)?0:trim->rail_mode;
    for(int t=0;t<3;t++)if(trim->trim[t].enabled&&
        (trim->trim[t].height<1||trim->trim[t].height>fmaxf(height,corridor_height)||
         trim->trim[t].depth<0||trim->trim[t].depth>64||trim->trim[t].depth%4)){generated_geometry_free(out);return 0;}
    int corridor_configured=0;
    for(int t=0;t<3;t++){
        if(trim->corridor_trim[t].height) corridor_configured=1;
        if(trim->corridor_trim[t].enabled&&
           (trim->corridor_trim[t].height<1||trim->corridor_trim[t].height>fmaxf(height,corridor_height)||
            trim->corridor_trim[t].depth<0||trim->corridor_trim[t].depth>64||
            trim->corridor_trim[t].depth%4)){generated_geometry_free(out);return 0;}
    }
    GeneratedGeometry original=*out;
    out->surfaces=NULL;out->count=0;
    WallEndpoint *ends=malloc(original.count*2*sizeof(*ends));
    WallEndpoint *overhang_ends=malloc(original.count*2*sizeof(*overhang_ends));
    if(!ends||!overhang_ends){free(ends);free(overhang_ends);free(original.surfaces);return 0;}
    size_t end_count=0,overhang_count=0;
    for(size_t i=0;i<original.count;i++)if(original.surfaces[i].kind==GENERATED_WALL)
        for(int e=0;e<2;e++){
            GeneratedVertex v=original.surfaces[i].corners[e?3:0];
            if(original.surfaces[i].collision_enabled)
                ends[end_count++]=(WallEndpoint){v.x,v.z,i,e};
            else overhang_ends[overhang_count++]=(WallEndpoint){v.x,v.z,i,e};
        }
    qsort(ends,end_count,sizeof(*ends),compare_endpoint);
    qsort(overhang_ends,overhang_count,sizeof(*overhang_ends),compare_endpoint);
    Builder b={out,0};
    for(size_t i=0;i<original.count;i++){
        GeneratedSurface s=original.surfaces[i];
        int zone=1;
        if(zones&&s.cell_x>=0&&s.cell_y>=0&&s.cell_x<p->width&&s.cell_y<p->height){
            zone=zones[s.cell_y*p->width+s.cell_x]==2?2:1;
            if(cuts&&cuts[s.cell_y*p->width+s.cell_x]&&
               (s.kind==GENERATED_FLOOR||s.kind==GENERATED_CEILING))
                zone=cut_zone(p,zones,s.cell_x,s.cell_y,cuts[s.cell_y*p->width+s.cell_x]);
            if(s.kind==GENERATED_WALL){
                float h=s.corners[0].y-s.corners[1].y;
                if(!s.collision_enabled)zone=height>corridor_height?1:2;
                else if(height!=corridor_height)zone=fabsf(h-corridor_height)<0.01f?2:1;
            }
            if(s.kind==GENERATED_CEILING&&height!=corridor_height)
                zone=fabsf(floor_y-s.corners[0].y-corridor_height)<0.01f?2:1;
        }
        GeneratedWallTrimmings corridor=*trim;
        corridor.wall_depth=trim->corridor_wall_depth;
        if(zone==2&&corridor_configured){
            memcpy(corridor.trim,trim->corridor_trim,sizeof(corridor.trim));
            corridor.rail_mode=trim->corridor_rail_mode;
        }
        const GeneratedWallTrimmings *settings=zone==2?&corridor:trim;
        rail_mode=(settings->rail_mode==1&&!settings->trim[0].enabled)||
                  (settings->rail_mode==2&&!settings->trim[2].enabled)?0:settings->rail_mode;
        size_t surface_start=out->count;
        if(s.kind!=GENERATED_WALL){
            if(s.kind==GENERATED_CEILING){
                int clipped=inset_low_ceiling(&b,p,zones,&s,floor_y,height,corridor_height,settings->wall_depth);
                if(clipped<0)goto fail;
                if(clipped){for(size_t j=surface_start;j<out->count;j++)out->surfaces[j].zone=zone;continue;}
            }
            if(!put(&b,s.kind,s.cell_x,s.cell_y,s.corners[0],s.corners[1],s.corners[2],s.corners[3]))goto fail;
            out->surfaces[out->count-1].collision_enabled=s.collision_enabled;
            out->surfaces[out->count-1].zone=zone;
            continue;
        }
        GeneratedVertex a=s.corners[0],d=s.corners[3];
        if(hypotf(d.x-a.x,d.z-a.z)<=0)goto fail;
        float wall_height=s.corners[0].y-s.corners[1].y;
        int overhang=!s.collision_enabled;
        float beam_left=0,beam_right=0;
        float beam_depth=fmaxf(trim->cave_beam_depth,fmaxf(trim->wall_depth,trim->corridor_wall_depth));
        for(int t=0;t<3;t++){
            if(trim->trim[t].enabled)beam_depth=fmaxf(beam_depth,trim->trim[t].depth);
            if(trim->corridor_trim[t].enabled)beam_depth=fmaxf(beam_depth,trim->corridor_trim[t].depth);
        }
        float wall_length=hypotf(d.x-a.x,d.z-a.z);
        if(overhang&&settings->beam_enabled&&beam_depth>0){
            float length=wall_length;
            beam_left=!overhang_collinear_neighbor(&original,overhang_ends,overhang_count,i,0)?
                fminf(beam_depth/length,0.49f):0;
            beam_right=!overhang_collinear_neighbor(&original,overhang_ends,overhang_count,i,1)?
                fminf(beam_depth/length,0.49f):0;
            float beam_top=floor_y-(settings->beam_to_low_ceiling?
                fminf(height,corridor_height):fmaxf(height,corridor_height));
            /* Door posts retain their outer edge and extend symmetrically
               into the opening. Added floor-space posts need solid collision. */
            if(beam_left>0){
                float extension=door_beam_extension(trim,a,d);size_t first=b.out->count;
                if(!beam_box(&b,s.cell_x,s.cell_y,a,d,-beam_depth,extension,
                             0,beam_depth,floor_y,beam_top,extension>0,GENERATED_BEAM,0))goto fail;
                if(extension>0&&!settings->beam_to_low_ceiling)door_post_visual_front(&b,first,a,d);
            }
            if(beam_right>0){
                float extension=door_beam_extension(trim,d,a);size_t first=b.out->count;
                if(!beam_box(&b,s.cell_x,s.cell_y,a,d,
                             length-extension,length+beam_depth,
                             0,beam_depth,floor_y,beam_top,extension>0,GENERATED_BEAM,0))goto fail;
                if(extension>0&&!settings->beam_to_low_ceiling)door_post_visual_front(&b,first,a,d);
            }
            if(beam_left&&(settings->sill_enabled&&settings->sill_height>0||
                           settings->transom_enabled&&settings->transom_height>0)){
                /* Follow one straight connected opening; emit its horizontal
                   pieces once, from the first vertical beam to the last. */
                size_t current=i,steps=0;
                GeneratedVertex last=d;
                while(steps++<overhang_count){
                    size_t next=overhang_continuation(&original,overhang_ends,overhang_count,current,1);
                    if(next==SIZE_MAX)break;
                    current=next;
                    last=original.surfaces[current].corners[3];
                }
                if(steps<=overhang_count&&
                   overhang_continuation(&original,overhang_ends,overhang_count,current,1)==SIZE_MAX){
                    float span=hypotf(last.x-a.x,last.z-a.z);
                    for(float from=0;from<span;from+=2048.0f){
                        float to=fminf(span,from+2048.0f);
                        if(settings->sill_enabled&&settings->sill_height>0&&
                           !beam_box(&b,s.cell_x,s.cell_y,a,last,from,to,0,beam_depth,
                                     floor_y,floor_y-settings->sill_height,2,GENERATED_BEAM,0))goto fail;
                        if(settings->transom_enabled&&settings->transom_height>0&&
                           !beam_box(&b,s.cell_x,s.cell_y,a,last,from,to,0,beam_depth,
                                     floor_y-fminf(height,corridor_height)+settings->transom_height,
                                     floor_y-fminf(height,corridor_height),1,GENERATED_BEAM,0))goto fail;
                    }
                }
            }
        }
        if(!overhang&&settings->beam_enabled&&beam_depth>0){
            if(beam_at_endpoint(&original,overhang_ends,overhang_count,a,d))
                beam_left=fminf(beam_depth/wall_length,0.49f);
            if(beam_at_endpoint(&original,overhang_ends,overhang_count,d,a))
                beam_right=fminf(beam_depth/wall_length,0.49f);
        }
        float segment_low=floor_y-s.corners[0].y,segment_high=segment_low+wall_height;
        float full_height=overhang?fmaxf(height,corridor_height):wall_height;
        float edge[9]={segment_low,segment_high};int n=2;
        float low[3]={0},high[3]={0};int present[3]={0};
        for(int t=0;t<3;t++)if(settings->trim[t].enabled){
            if(t==1&&((rail_mode==1&&settings->trim[0].height+settings->trim[1].height>full_height)||
                      (rail_mode==2&&settings->trim[2].height+settings->trim[1].height>full_height)))continue;
            float h=fminf(settings->trim[t].height,full_height);
            float bottom=t==0?0:t==1?(full_height-h)*0.5f+settings->trim[t].position:full_height-h;
            if(t==1&&rail_mode==1)
                bottom=fminf(full_height-h,(float)settings->trim[0].height);
            if(t==1&&rail_mode==2)
                bottom=fmaxf(0,full_height-settings->trim[2].height-h);
            if(bottom<0)bottom=0;if(bottom>full_height-h)bottom=full_height-h;
            low[t]=bottom;high[t]=bottom+h;
            present[t]=low[t]>=segment_low&&high[t]<=segment_high;
        }
        if((rail_mode==1&&!present[0])||(rail_mode==2&&!present[2]))present[1]=0;
        for(int t=0;t<3;t++)if(present[t]){edge[n++]=low[t];edge[n++]=high[t];}
        /* The adjacent high wall resumes its full, uninterrupted width
           above a shortened beam. Split the band at the lower ceiling so
           neither clipping nor beam transition faces extend above it. */
        float beam_limit=fminf(height,corridor_height);
        if(!overhang&&settings->beam_to_low_ceiling&&(beam_left||beam_right)&&
           beam_limit>segment_low&&beam_limit<segment_high)edge[n++]=beam_limit;
        for(int j=0;j<n;j++)for(int k=j+1;k<n;k++)if(edge[k]<edge[j]){
            float tmp=edge[j];edge[j]=edge[k];edge[k]=tmp;
        }
        float bottom_depth=settings->wall_depth,top_depth=settings->wall_depth;
        int collision_assigned=0;
        for(int j=0;j<n-1;j++){
            float lo=edge[j],hi=edge[j+1];if(hi<=lo)continue;
            int active=-1;
            for(int t=0;t<3;t++)if(present[t]&&lo>=low[t]&&hi<=high[t])active=t;
            float depth=active<0?settings->wall_depth:settings->trim[active].depth;
            if(lo==segment_low)bottom_depth=depth;
            if(hi==segment_high)top_depth=depth;
            GeneratedSurfaceKind kind=active<0?GENERATED_WALL:(GeneratedSurfaceKind)(GENERATED_DADO+active);
            GeneratedVertex start=inset_endpoint(&original,ends,end_count,i,0,depth);
            GeneratedVertex finish=inset_endpoint(&original,ends,end_count,i,1,depth);
            float clip_left=overhang||settings->beam_to_low_ceiling&&lo>=beam_limit?0:beam_left;
            float clip_right=overhang||settings->beam_to_low_ceiling&&lo>=beam_limit?0:beam_right;
            if(clip_left>0||clip_right>0){
                GeneratedVertex beam_start={a.x+(d.x-a.x)*beam_left,floor_y-lo,
                                            a.z+(d.z-a.z)*beam_left};
                GeneratedVertex beam_finish={d.x-(d.x-a.x)*beam_right,floor_y-lo,
                                             d.z-(d.z-a.z)*beam_right};
                clip_wall_to_beam(a,d,depth,beam_depth,clip_left>0,clip_right>0,&start,&finish);
                if(depth>0){
                    GeneratedVertex p={start.x,beam_start.y,start.z},q={finish.x,beam_finish.y,finish.z};
                    if(clip_left>0){
                        if(!put(&b,GENERATED_BEAM,s.cell_x,s.cell_y,beam_start,
                            (GeneratedVertex){beam_start.x,floor_y-hi,beam_start.z},
                            (GeneratedVertex){p.x,floor_y-hi,p.z},p))goto fail;
                        out->surfaces[out->count-1].collision_enabled=0;
                    }
                    if(clip_right>0){
                        if(!put(&b,GENERATED_BEAM,s.cell_x,s.cell_y,q,
                            (GeneratedVertex){q.x,floor_y-hi,q.z},
                            (GeneratedVertex){beam_finish.x,floor_y-hi,beam_finish.z},beam_finish))goto fail;
                        out->surfaces[out->count-1].collision_enabled=0;
                    }
                }
            }
            GeneratedVertex p0={start.x,floor_y-lo,start.z};
            GeneratedVertex p1={p0.x,floor_y-hi,p0.z};
            GeneratedVertex p2={finish.x,floor_y-hi,finish.z};
            GeneratedVertex p3={p2.x,floor_y-lo,p2.z};
            if(!put(&b,kind,s.cell_x,s.cell_y,p0,p1,p2,p3))goto fail;
            GeneratedSurface *visible=&out->surfaces[out->count-1];
            /* Default: one flat wall at the original cell boundary. */
            if(overhang)visible->collision_enabled=0;
            else if(!settings->complex_collisions){
                if(!collision_assigned){
                    for(int k=0;k<4;k++)visible->collision_corners[k]=s.corners[k];
                    collision_assigned=1;
                }else visible->collision_enabled=0;
            }
            if(active>=0){
                float lower_depth=settings->wall_depth,upper_depth=settings->wall_depth;
                if(present[1]&&present[0]&&rail_mode==1&&
                   low[1]==high[0]){
                    if(active==1&&lo==low[1])lower_depth=settings->trim[0].depth;
                    if(active==0&&hi==high[0])upper_depth=depth;
                }
                if(present[1]&&present[2]&&rail_mode==2&&
                   high[1]==low[2]){
                    if(active==2&&lo==low[2])lower_depth=depth;
                    if(active==1&&hi==high[1])upper_depth=settings->trim[2].depth;
                }
                GeneratedVertex wall_start=inset_endpoint(&original,ends,end_count,i,0,settings->wall_depth);
                GeneratedVertex wall_finish=inset_endpoint(&original,ends,end_count,i,1,settings->wall_depth);
                if(clip_left>0||clip_right>0)
                    clip_wall_to_beam(a,d,settings->wall_depth,beam_depth,
                        clip_left>0,clip_right>0,&wall_start,&wall_finish);
                GeneratedVertex q0={wall_start.x,floor_y-lo,wall_start.z};
                GeneratedVertex q1={wall_finish.x,floor_y-lo,wall_finish.z};
                if(lo>segment_low&&lower_depth!=depth){
                    GeneratedVertex lower_start=inset_endpoint(&original,ends,end_count,i,0,lower_depth);
                    GeneratedVertex lower_finish=inset_endpoint(&original,ends,end_count,i,1,lower_depth);
                    if(clip_left>0||clip_right>0)
                        clip_wall_to_beam(a,d,lower_depth,beam_depth,
                            clip_left>0,clip_right>0,&lower_start,&lower_finish);
                    q0.x=lower_start.x;q0.z=lower_start.z;
                    q1.x=lower_finish.x;q1.z=lower_finish.z;
                    if(!(depth<lower_depth?
                        put(&b,kind,s.cell_x,s.cell_y,q0,q1,p3,p0):
                        put(&b,kind,s.cell_x,s.cell_y,q0,p0,p3,q1)))goto fail;
                    if(overhang||!settings->complex_collisions)out->surfaces[out->count-1].collision_enabled=0;
                }
                q0.y=q1.y=floor_y-hi;p0.y=p3.y=floor_y-hi;
                if(hi<segment_high&&upper_depth!=depth){
                    GeneratedVertex upper_start=inset_endpoint(&original,ends,end_count,i,0,upper_depth);
                    GeneratedVertex upper_finish=inset_endpoint(&original,ends,end_count,i,1,upper_depth);
                    if(clip_left>0||clip_right>0)
                        clip_wall_to_beam(a,d,upper_depth,beam_depth,
                            clip_left>0,clip_right>0,&upper_start,&upper_finish);
                    q0.x=upper_start.x;q0.z=upper_start.z;
                    q1.x=upper_finish.x;q1.z=upper_finish.z;
                    if(!(depth<upper_depth?
                        put(&b,kind,s.cell_x,s.cell_y,p0,p3,q1,q0):
                        put(&b,kind,s.cell_x,s.cell_y,p0,q0,q1,p3)))goto fail;
                    if(overhang||!settings->complex_collisions)out->surfaces[out->count-1].collision_enabled=0;
                }
            }
        }
        size_t patch_start=out->count;
        if(!overhang&&(!boundary_patch(&b,&original,ends,end_count,i,bottom_depth,floor_y,GENERATED_FLOOR)||
           ((ceiling||(zones&&wall_height==fminf(height,corridor_height)))&&
            !boundary_patch(&b,&original,ends,end_count,i,top_depth,
                            floor_y-wall_height,GENERATED_CEILING))))goto fail;
        /* Orthogonal floor-depth strips can share a convex corner. Keep the
           collision at floor level but separate their visual planes from the
           main floor and from each other to avoid coplanar rasterization. */
        for(size_t k=patch_start;k<out->count;k++)if(out->surfaces[k].kind==GENERATED_FLOOR){
            float lift=fabsf(d.x-a.x)>fabsf(d.z-a.z)?0.5f:0.25f;
            for(int v=0;v<4;v++)out->surfaces[k].corners[v].y-=lift;
        }
        /* The original floor and ceiling already provide collision up to the
           cell boundary. These narrow fill patches are visual only when the
           wall collision stays at that boundary. */
        if(overhang||!settings->complex_collisions)
            for(size_t k=patch_start;k<out->count;k++)out->surfaces[k].collision_enabled=0;
        for(size_t k=surface_start;k<out->count;k++)
            out->surfaces[k].zone=out->surfaces[k].kind==GENERATED_BEAM?0:zone;
    }
    free(overhang_ends);free(ends);free(original.surfaces);return 1;
fail:
    free(overhang_ends);free(ends);free(original.surfaces);generated_geometry_free(out);return 0;
}
int generated_geometry_build_trimmings(const FloorPlan *p,const uint8_t *cuts,
    float floor_y,float height,int ceiling,const GeneratedWallTrimmings *trim,GeneratedGeometry *out){
    return generated_geometry_build_trimmings_zones(p,cuts,NULL,floor_y,height,height,ceiling,trim,out);
}
int generated_geometry_split_visual_surfaces(GeneratedGeometry *g,const int detailed[6]){
    if(!g||!detailed)return 0;
    GeneratedGeometry source=*g;g->surfaces=NULL;g->count=0;
    Builder builder={g,0};
    for(size_t i=0;i<source.count;i++){
        const GeneratedSurface *s=&source.surfaces[i];
        GeneratedVertex a=s->corners[0],b=s->corners[1],c=s->corners[2],d=s->corners[3];
        float width=hypotf(b.x-a.x,b.z-a.z),depth=hypotf(d.x-a.x,d.z-a.z);
        if(s->kind==GENERATED_WALL&&(detailed[1]&2)){
            float span=fmaxf(fabsf(d.x-a.x),fabsf(d.z-a.z));unsigned pieces=(unsigned)fmaxf(1,ceilf(span/256));
            for(unsigned piece=0;piece<pieces;piece++){
                float from=fminf(1,piece*256.0f/span),to=fminf(1,(piece+1)*256.0f/span);
                GeneratedSurface split=*s;
                for(int k=0;k<4;k++){
                    int right=k>=2,top=k==1||k==2;float t=right?to:from;
                    GeneratedVertex left=s->corners[top?1:0],right_v=s->corners[top?2:3];
                    split.corners[k]=(GeneratedVertex){left.x+(right_v.x-left.x)*t,left.y+(right_v.y-left.y)*t,left.z+(right_v.z-left.z)*t};
                    left=s->collision_corners[top?1:0];right_v=s->collision_corners[top?2:3];
                    split.collision_corners[k]=(GeneratedVertex){left.x+(right_v.x-left.x)*t,left.y+(right_v.y-left.y)*t,left.z+(right_v.z-left.z)*t};
                    /* Keep the source integer lattice for posed-model local vertices. */
                    if(left.x==roundf(left.x)&&right_v.x==roundf(right_v.x)&&left.z==roundf(left.z)&&right_v.z==roundf(right_v.z)){
                        split.corners[k].x=roundf(split.corners[k].x);split.corners[k].z=roundf(split.corners[k].z);
                        split.collision_corners[k].x=roundf(split.collision_corners[k].x);split.collision_corners[k].z=roundf(split.collision_corners[k].z);
                    }
                }
                if(!put(&builder,split.kind,split.cell_x,split.cell_y,split.corners[0],split.corners[1],split.corners[2],split.corners[3]))goto fail;
                g->surfaces[g->count-1]=split;
            }
            continue;
        }
        int horizontal=(s->kind==GENERATED_FLOOR||s->kind==GENERATED_CEILING);
        int axis_aligned=(b.x==a.x||b.z==a.z)&&(d.x==a.x||d.z==a.z);
        int rectangle=c.x==b.x+d.x-a.x&&c.z==b.z+d.z-a.z;
        /* The model writer permits at most 2047 draw blocks per face. Even
           without noise, divide exceptionally large merged floor regions. */
        int too_large=ceilf(width/GENERATED_CELL_SIZE)*ceilf(depth/GENERATED_CELL_SIZE)>2047;
        /* Detailed shading is sampled by the model writer's 128-unit blocks;
           collision and records can use coarser patches. */
        int is_detailed=s->kind<=GENERATED_CORNICE&&detailed[s->kind];
        const float patch_size=GENERATED_CELL_SIZE*(is_detailed?2:4);
        if((!is_detailed&&!too_large)||!horizontal||!axis_aligned||!rectangle||
           width<=patch_size&&depth<=patch_size){
            if(!put(&builder,s->kind,s->cell_x,s->cell_y,a,b,c,d))goto fail;
            g->surfaces[g->count-1]=*s;
            continue;
        }
        unsigned nx=(unsigned)ceilf(width/patch_size);
        unsigned nz=(unsigned)ceilf(depth/patch_size);
        for(unsigned z=0;z<nz;z++)for(unsigned x=0;x<nx;x++){
            float u0=fminf(1.0f,(x*patch_size)/width);
            float u1=fminf(1.0f,((x+1)*patch_size)/width);
            float v0=fminf(1.0f,(z*patch_size)/depth);
            float v1=fminf(1.0f,((z+1)*patch_size)/depth);
            GeneratedVertex q[4];float uv[4][2]={{u0,v0},{u1,v0},{u1,v1},{u0,v1}};
            for(int k=0;k<4;k++){
                float u=uv[k][0],v=uv[k][1];
                q[k]=(GeneratedVertex){a.x+(b.x-a.x)*u+(d.x-a.x)*v,a.y,
                                       a.z+(b.z-a.z)*u+(d.z-a.z)*v};
            }
            if(!put(&builder,s->kind,s->cell_x,s->cell_y,q[0],q[1],q[2],q[3]))goto fail;
            g->surfaces[g->count-1].zone=s->zone;
        }
    }
    free(source.surfaces);return 1;
fail:
    free(source.surfaces);generated_geometry_free(g);return 0;
}
int generated_geometry_build_room(const FloorPlan *p,GeneratedGeometry *out){
    return generated_geometry_build(p,GENERATED_FLOOR_Y,GENERATED_ROOM_HEIGHT,out);
}
int generated_collision_build(const GeneratedGeometry *g,GeneratedCollisionTriangle **triangles,size_t *count){
    size_t i;GeneratedCollisionTriangle *out;
    if(!g||!triangles||!count||(!g->surfaces&&g->count)||g->count>SIZE_MAX/2/sizeof(*out))return 0;
    out=malloc(2*g->count*sizeof(*out));
    if(g->count&&!out)return 0;
    for(i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];
        out[2*i].kind=out[2*i+1].kind=s->kind;
        out[2*i].corners[0]=s->corners[0];
        out[2*i].corners[1]=s->corners[1];
        out[2*i].corners[2]=s->corners[2];
        out[2*i+1].corners[0]=s->corners[0];
        out[2*i+1].corners[1]=s->corners[2];
        out[2*i+1].corners[2]=s->corners[3];
    }
    *triangles=out;*count=g->count*2;return 1;
}
void generated_collision_free(GeneratedCollisionTriangle *triangles){free(triangles);}
void generated_geometry_free(GeneratedGeometry *g){if(g){free(g->surfaces);g->surfaces=NULL;g->count=0;g->plan=NULL;g->cuts=g->zones=NULL;}}

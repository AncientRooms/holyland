#include "port/floor_zones.h"
#include <stdlib.h>
#include <string.h>
static int open_cell(const FloorPlan *p,int x,int y){
    return x>=0&&y>=0&&x<p->width&&y<p->height&&p->cells[y*p->width+x]==1;
}
int floor_zones_build(const FloorPlan *p,const uint8_t *cuts,
                      const FloorZoneOptions *o,uint8_t *zones){
    if(!p||!p->cells||!cuts||!o||!zones||p->width<1||p->height<1||
       o->point_threshold<1||o->point_threshold>p->width+p->height||
       o->size_min<1||o->size_max<o->size_min)return 0;
    size_t count=(size_t)p->width*p->height;
    if(count/(size_t)p->width!=(size_t)p->height||count>SIZE_MAX/sizeof(size_t))return 0;
    size_t *queue=malloc(count*sizeof(*queue));
    uint8_t *points=calloc(count,1),*seen=calloc(count,1),*candidate=calloc(count,1);
    if(!queue||!points||!seen||!candidate){free(queue);free(points);free(seen);free(candidate);return 0;}
    memset(zones,0,count);
    for(int y=0;y<p->height;y++)for(int x=0;x<p->width;x++)if(open_cell(p,x,y))zones[y*p->width+x]=1;
    /* Only full wall cells close a narrow span; diagonal cuts never do. */
    for(int y=0;y<p->height;y++)for(int x=0;x<p->width;){
        if(!open_cell(p,x,y)){x++;continue;}
        int start=x;while(x<p->width&&open_cell(p,x,y))x++;
        if(x-start<=o->point_threshold&&start>0&&x<p->width&&
           !cuts[y*p->width+start-1]&&!cuts[y*p->width+x])
            for(int t=start;t<x;t++)points[y*p->width+t]=1;
    }
    for(int x=0;x<p->width;x++)for(int y=0;y<p->height;){
        if(!open_cell(p,x,y)){y++;continue;}
        int start=y;while(y<p->height&&open_cell(p,x,y))y++;
        if(y-start<=o->point_threshold&&start>0&&y<p->height&&
           !cuts[(start-1)*p->width+x]&&!cuts[y*p->width+x])
            for(int t=start;t<y;t++)points[t*p->width+x]=1;
    }
    /* Bounded four-neighbor components of non-point floor are corridor spaces. */
    for(size_t root=0;root<count;root++)if(zones[root]&&!points[root]&&!seen[root]){
        size_t head=0,tail=0;queue[tail++]=root;seen[root]=1;
        while(head<tail){
            size_t v=queue[head++],x=v%(size_t)p->width,y=v/(size_t)p->width;
            size_t next[4]={x?v-1:v,x+1<(size_t)p->width?v+1:v,y?v-p->width:v,
                            y+1<(size_t)p->height?v+p->width:v};
            for(int k=0;k<4;k++){size_t n=next[k];if(n!=v&&zones[n]&&!points[n]&&!seen[n]){
                seen[n]=1;queue[tail++]=n;
            }}
        }
        if(tail<=(size_t)o->size_max)for(size_t i=0;i<tail;i++)candidate[queue[i]]=1;
    }
    for(size_t i=0;i<count;i++)if(points[i])candidate[i]=1;
    memset(seen,0,count);
    /* Join points and small spaces, then discard undersized potential zones. */
    for(size_t root=0;root<count;root++)if(candidate[root]&&!seen[root]){
        size_t head=0,tail=0;queue[tail++]=root;seen[root]=1;
        while(head<tail){
            size_t v=queue[head++],x=v%(size_t)p->width,y=v/(size_t)p->width;
            size_t next[4]={x?v-1:v,x+1<(size_t)p->width?v+1:v,y?v-p->width:v,
                            y+1<(size_t)p->height?v+p->width:v};
            for(int k=0;k<4;k++){size_t n=next[k];if(n!=v&&candidate[n]&&!seen[n]){
                seen[n]=1;queue[tail++]=n;
            }}
        }
        if(tail>=(size_t)o->size_min)for(size_t i=0;i<tail;i++)zones[queue[i]]=2;
    }
    free(queue);free(points);free(seen);free(candidate);return 1;
}

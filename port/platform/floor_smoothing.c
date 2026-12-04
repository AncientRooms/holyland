#include "port/floor_smoothing.h"
#include <stdlib.h>
#include <string.h>

static int cell(const FloorPlan *p,int x,int y){
    return x>=0&&y>=0&&x<p->width&&y<p->height?p->cells[y*p->width+x]:-1;
}
/* The removed half touches two floor sides. The retained half keeps both
   existing orthogonal wall connections, so no wall region can be split. */
static int candidate(const FloorPlan *p,int x,int y){
    if(x<1||y<1||x>=p->width-1||y>=p->height-1||cell(p,x,y)!=0)return 0;
    int n=cell(p,x,y-1),e=cell(p,x+1,y),s=cell(p,x,y+1),w=cell(p,x-1,y);
    if(n==1&&w==1)return 1; /* NW */
    if(n==1&&e==1)return 2; /* NE */
    if(s==1&&e==1)return 3; /* SE */
    if(s==1&&w==1)return 4; /* SW */
    return 0;
}
static int concave(const FloorPlan *p,const uint8_t *prior,int x,int y,int corner){
    int dy=(corner==1||corner==3)?-1:1;
    int ax=x-1,ay=y-dy,bx=x+1,by=y+dy;
    return cell(p,ax,ay)==0&&cell(p,bx,by)==0&&
           (!prior||(!prior[ay*p->width+ax]&&!prior[by*p->width+bx]));
}
int floor_smoothing_build(const FloorPlan *p,const FloorSmoothingOptions *o,uint8_t *cuts){
    if(!p||!p->cells||!cuts||p->width<1||p->height<1||
       (size_t)p->width>SIZE_MAX/(size_t)p->height)return 0;
    size_t count=(size_t)p->width*p->height;
    memset(cuts,0,count);
    if(!o||!o->enabled)return 1;
    uint8_t *eligible=calloc(count,1),*seen=calloc(count,1),*prior=calloc(count,1);
    if(!eligible||!seen||!prior){free(eligible);free(seen);free(prior);return 0;}
    for(int y=1;y<p->height-1;y++)for(int x=1;x<p->width-1;x++)
        eligible[y*p->width+x]=(uint8_t)candidate(p,x,y);
    for(int pass=0;pass<2;pass++){
        int want_concave=pass==0?!o->convex_first:o->convex_first;
        int minimum=want_concave?o->concave_min:o->convex_min;
        if(minimum<1)minimum=1;
        memset(seen,0,count);
        memcpy(prior,cuts,count); /* A pass sees the result of the previous pass, not its own edits. */
        for(int y=1;y<p->height-1;y++)for(int x=1;x<p->width-1;x++){
            int corner=eligible[y*p->width+x];
            if(!corner||cuts[y*p->width+x]||seen[y*p->width+x]||
               (want_concave?!concave(p,prior,x,y,corner):
                (pass==1&&((x>0&&cuts[y*p->width+x-1])||
                             (x+1<p->width&&cuts[y*p->width+x+1])||
                             (y>0&&cuts[(y-1)*p->width+x])||
                             (y+1<p->height&&cuts[(y+1)*p->width+x])))))continue;
            /* Both NW/SE and NE/SW halves form 45-degree stair chains. */
            int dy=(corner==1||corner==3)?-1:1;
            int start_x=x,start_y=y;
            while(start_x>1&&start_y-dy>0&&start_y-dy<p->height-1){
                int ix=start_x-1,iy=start_y-dy,id=iy*p->width+ix;
                if(eligible[id]!=corner||cuts[id]||
                   (want_concave?!concave(p,prior,ix,iy,corner):
                    (pass==1&&((ix>0&&cuts[iy*p->width+ix-1])||
                                 (iy>0&&cuts[(iy-1)*p->width+ix])))))break;
                start_x=ix;start_y=iy;
            }
            int length=0;
            for(int ix=start_x,iy=start_y;ix<p->width-1&&iy>0&&iy<p->height-1;ix++,iy+=dy){
                int id=iy*p->width+ix;
                if(eligible[id]!=corner||cuts[id]||
                   (want_concave?!concave(p,prior,ix,iy,corner):
                    (pass==1&&((ix>0&&cuts[iy*p->width+ix-1])||
                                 (ix+1<p->width&&cuts[iy*p->width+ix+1])||
                                 (iy>0&&cuts[(iy-1)*p->width+ix])||
                                 (iy+1<p->height&&cuts[(iy+1)*p->width+ix])))))break;
                seen[id]=1;length++;
            }
            if(length<minimum)continue;
            for(int j=0;j<length;j++)cuts[(start_y+j*dy)*p->width+start_x+j]=(uint8_t)corner;
        }
        if(!want_concave&&pass==0){
            /* A continuous convex staircase can end with one differently
               oriented tip. Include that tip after its full run qualifies. */
            for(int y=1;y<p->height-1;y++)for(int x=1;x<p->width-1;x++){
                int id=y*p->width+x,c=eligible[id];
                if(!c||cuts[id]||concave(p,NULL,x,y,c))continue;
                if((cuts[id-1]||cuts[id+1]||cuts[id-p->width]||cuts[id+p->width])&&
                   (cell(p,x-1,y-1)==0||cell(p,x+1,y+1)==0||
                    cell(p,x-1,y+1)==0||cell(p,x+1,y-1)==0))cuts[id]=(uint8_t)c;
            }
        }
    }
    free(eligible);free(seen);free(prior);return 1;
}

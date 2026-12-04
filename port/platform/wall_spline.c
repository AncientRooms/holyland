#include "port/wall_spline.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x,z; } P;
typedef struct { P a,b;int zone,used; } Edge;
typedef struct { int x,z,edge; } Start;
typedef struct { P p,q;int zone,pin; } Node;
static P add(P a,P b){return (P){a.x+b.x,a.z+b.z};}
static P sub(P a,P b){return (P){a.x-b.x,a.z-b.z};}
static P mul(P a,float b){return (P){a.x*b,a.z*b};}
static float dot(P a,P b){return a.x*b.x+a.z*b.z;}
static float cross(P a,P b){return a.x*b.z-a.z*b.x;}
static float length(P a){return hypotf(a.x,a.z);}
static P unit(P a){float l=length(a);return l>0?mul(a,1/l):(P){0,0};}
static P mix(P a,P b,float t){return add(a,mul(sub(b,a),t));}
static float point_dist(P p,P a,P b){P d=sub(b,a);float l=dot(d,d),t=l?fminf(1,fmaxf(0,dot(sub(p,a),d)/l)):0;return length(sub(p,add(a,mul(d,t))));}
static int floats(const void *a,const void *b){float x=*(const float*)a,y=*(const float*)b;return (x>y)-(x<y);}
static int starts(const void *a,const void *b){const Start *x=a,*y=b;return x->x!=y->x?(x->x>y->x?1:-1):(x->z>y->z)-(x->z<y->z);}
static int in_cell(const FloorPlan *p,const uint8_t *cuts,int x,int z,P a){
    if(x<0||z<0||x>=p->width||z>=p->height||p->cells[z*p->width+x])return 0;
    float u=a.x-x*256,v=a.z-z*256,eps=0.002f;
    if(u< -eps||v< -eps||u>256+eps||v>256+eps)return 0;
    int c=cuts?cuts[z*p->width+x]:0;
    return c==1?u+v>=256-eps:c==2?v>=u-eps:c==3?u+v<=256+eps:c==4?v<=u+eps:1;
}
/* Exact grid intervals and triangle half-planes, rather than vertex-only clipping.
   On a grid boundary either adjacent retained wall cell can contain the interval. */
int wall_spline_segment_solid(const FloorPlan *p,const uint8_t *cuts,float x,float z,float u,float v){
    P a={x,z},b={u,v},d=sub(b,a);float ts[2056]={0,1};int count=2;
    if(!p||!p->cells||!isfinite(x)||!isfinite(z)||!isfinite(u)||!isfinite(v))return 0;
    if(p->width>512||p->height>512)return 0;
    for(int axis=0;axis<2;axis++){
        float lo=axis?a.z:a.x,delta=axis?d.z:d.x;if(fabsf(delta)<0.00001f)continue;
        float hi=lo+delta;
        int from=(int)floorf(fminf(lo,hi)/256)+1,to=(int)ceilf(fmaxf(lo,hi)/256);
        if(to-from>1024)return 0;
        for(int k=from;k<to;k++){float t=(k*256-lo)/delta;if(t>0&&t<1)ts[count++]=t;}
    }
    qsort(ts,count,sizeof(float),floats);
    for(int i=1;i<count;i++){
        if(ts[i]-ts[i-1]<0.0000001f)continue;
        P m=mix(a,b,(ts[i]+ts[i-1])*0.5f),lo=mix(a,b,ts[i-1]),hi=mix(a,b,ts[i]);
        int cx=(int)floorf(m.x/256),cz=(int)floorf(m.z/256),okay=0;
        for(int dz=-1;dz<=1;dz++)for(int dx=-1;dx<=1;dx++)
            if(in_cell(p,cuts,cx+dx,cz+dz,m)&&in_cell(p,cuts,cx+dx,cz+dz,lo)&&in_cell(p,cuts,cx+dx,cz+dz,hi))okay=1;
        if(!okay)return 0;
    }
    return 1;
}
static int intersects(P a,P b,P c,P d){
    if(fmaxf(a.x,b.x)<fminf(c.x,d.x)-0.001f||fmaxf(c.x,d.x)<fminf(a.x,b.x)-0.001f||
       fmaxf(a.z,b.z)<fminf(c.z,d.z)-0.001f||fmaxf(c.z,d.z)<fminf(a.z,b.z)-0.001f)return 0;
    float p=cross(sub(b,a),sub(c,a)),q=cross(sub(b,a),sub(d,a));
    float r=cross(sub(d,c),sub(a,c)),s=cross(sub(d,c),sub(b,c));
    return p*q<=0.000001f&&r*s<=0.000001f;
}
static float segment_dist(P a,P b,P c,P d){
    if(intersects(a,b,c,d))return 0;
    return fminf(fminf(point_dist(a,c,d),point_dist(b,c,d)),fminf(point_dist(c,a,b),point_dist(d,a,b)));
}
int wall_spline_segment_safe(const WallSpline *s,float x,float z,float u,float v){
    return s&&s->plan&&wall_spline_segment_solid(s->plan,s->cuts,x,z,u,v);
}
static P catmull(P a,P b,P c,P d,float t){
    float u=t*t,v=u*t;
    return mul(add(add(mul(b,2),mul(sub(c,a),t)),add(mul(add(sub(mul(a,2),mul(b,5)),sub(mul(c,4),d)),u),mul(add(sub(d,a),mul(sub(b,c),3)),v))),0.5f);
}
static unsigned hash(unsigned x){x^=x>>16;x*=0x7feb352dU;x^=x>>15;x*=0x846ca68bU;return x^(x>>16);}
static float pinned(const GeneratedGeometry *g,P p){
    float distance=1e20f;
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];
        if(s->kind!=GENERATED_WALL||s->collision_enabled)continue;
        for(int k=0;k<=3;k+=3)distance=fminf(distance,length(sub(p,(P){s->corners[k].x,s->corners[k].z})));
    }
    return fminf(1,fmaxf(0,(distance-256)/256));
}
static int valid_loop(WallSpline *out,WallSplineSegment *segments,size_t count){
    for(size_t i=0;i<count;i++){
        WallSplineSegment s=segments[i];P a={s.a.x,s.a.z},b={s.b.x,s.b.z},u={s.a.u,s.a.v},v={s.b.u,s.b.v};
        P ps[4]={a,b,u,v};
        for(int j=0;j<4;j++)for(int k=j+1;k<4;k++)
            if(!wall_spline_segment_solid(out->plan,out->cuts,ps[j].x,ps[j].z,ps[k].x,ps[k].z))return 0;
        if(dot(sub(v,u),sub(b,a))<0.05f*dot(sub(b,a),sub(b,a)))return 0;
        for(size_t j=0;j<i;j++){
            if(j+1==i||(i+1==count&&j==0))continue;
            WallSplineSegment t=segments[j];if(intersects(u,v,(P){t.a.u,t.a.v},(P){t.b.u,t.b.v}))return 0;
            if(dot(sub(v,u),(P){t.b.u-t.a.u,t.b.v-t.a.v})<0&&
               segment_dist(u,v,(P){t.a.u,t.a.v},(P){t.b.u,t.b.v})<16&&
               segment_dist(a,b,(P){t.a.x,t.a.z},(P){t.b.x,t.b.z})>=16)return 0;
        }
        for(size_t j=0;j<out->count;j++){
            WallSplineSegment t=out->segments[j];if(intersects(u,v,(P){t.a.u,t.a.v},(P){t.b.u,t.b.v}))return 0;
            if(dot(sub(v,u),(P){t.b.u-t.a.u,t.b.v-t.a.v})<0&&
               segment_dist(u,v,(P){t.a.u,t.a.v},(P){t.b.u,t.b.v})<16&&
               segment_dist(a,b,(P){t.a.x,t.a.z},(P){t.b.x,t.b.z})>=16)return 0;
        }
    }
    return 1;
}
static int build_loop(WallSpline *out,const GeneratedGeometry *g,const WallSplineOptions *o,Edge *edges,int *loop,size_t count){
    Node *nodes=calloc(count*2,sizeof(*nodes));int *concave=calloc(count,sizeof(int));
    if(!nodes||!concave){free(nodes);free(concave);return 0;}
    float area=0;size_t n=0;
    for(size_t i=0;i<count;i++)area+=cross(edges[loop[i]].a,edges[loop[i]].b);
    int outside=area>0;
    for(size_t i=0;i<count;i++){
        P prev=edges[loop[(i+count-1)%count]].a,cur=edges[loop[i]].a,next=edges[loop[i]].b;
        concave[i]=cross(sub(cur,prev),sub(next,cur))*area< -0.001f;
    }
    for(size_t i=0;i<count;i++){
        Edge e=edges[loop[i]],prev=edges[loop[(i+count-1)%count]];int next_concave=concave[(i+1)%count];
        nodes[n++]=(Node){e.a,e.a,e.zone,prev.zone!=e.zone};
        /* Match the reference: green concave corners and convex edge midpoints;
           Outside Focus swaps those roles for floor-hole/border contours. */
        if(concave[i]==next_concave){P m=mix(e.a,e.b,0.5f);nodes[n++]=(Node){m,m,e.zone,0};}
    }
    int *green=calloc(n,sizeof(int));if(!green){free(nodes);free(concave);return 0;}
    size_t at=0;
    for(size_t i=0;i<count;i++){
        green[at++]=outside?!concave[i]:concave[i];
        if(concave[i]==concave[(i+1)%count])green[at++]=outside?concave[i]:!concave[i];
    }
    for(size_t i=0;i<n;i++){
        int z=nodes[i].zone==2;
        if(green[i]||nodes[i].pin||!o->enabled[z])continue;
        P p=nodes[i].p,target=p;
        if(outside){
            P in=unit(sub(p,nodes[(i+n-1)%n].p)),next=unit(sub(nodes[(i+1)%n].p,p));
            P normal=unit((P){in.z+next.z,-in.x-next.x});target=add(p,mul(normal,256*1.4f));
        }else{
            size_t a=i,b=i;
            for(size_t k=1;k<=n;k++){a=(i+n-k)%n;if(green[a])break;}
            for(size_t k=1;k<=n;k++){b=(i+k)%n;if(green[b])break;}
            target=mix(nodes[a].p,nodes[b].p,0.5f);
        }
        float weight=(hash((unsigned)o->seed^(unsigned)lroundf(p.x)*73856093U^(unsigned)lroundf(p.z)*19349663U)&65535)/65535.0f;
        float pull=(o->min_pull[z]+(o->max_pull[z]-o->min_pull[z])*weight)/100.0f;
        P d=mul(sub(target,p),pull);float depth=8192,l=length(d);
        if(l>depth)d=mul(d,depth/l);nodes[i].q=add(p,mul(d,pinned(g,p)));
    }
    size_t total=0;
    for(size_t i=0;i<n;i++){
        P d=sub(nodes[(i+1)%n].p,nodes[i].p);int z=nodes[i].zone==2;
        total+=(size_t)o->resolution[z];
    }
    WallSplineSegment *segments=calloc(total,sizeof(*segments));
    if(!segments){free(nodes);free(concave);free(green);return 0;}
    for(int attempt=0;attempt<14;attempt++){
        float strength=attempt==13?0:powf(0.5f,(float)attempt);at=0;
        for(size_t i=0;i<n;i++){
            Node a=nodes[(i+n-1)%n],b=nodes[i],c=nodes[(i+1)%n],d=nodes[(i+2)%n];int z=b.zone==2;
            P delta=sub(c.p,b.p);int steps=o->resolution[z];
            for(int j=0;j<steps;j++){
                WallSplineSegment s={0};s.zone=b.zone;
                for(int end=0;end<2;end++){
                    float t=(float)(j+end)/steps;P p=t==0?b.p:t==1?c.p:mix(b.p,c.p,t);
                    P q=t==0?b.q:t==1?c.q:catmull(a.q,b.q,c.q,d.q,t);
                    P move=sub(q,p);float max=8192,l=length(move);
                    if(l>max)move=mul(move,max/l);
                    P proposed=add(p,move);
                    if(!wall_spline_segment_solid(out->plan,out->cuts,p.x,p.z,proposed.x,proposed.z)){
                        float best=1e30f;P projected=p;
                        for(size_t k=0;k<count;k++){
                            Edge edge=edges[loop[k]];P direction=sub(edge.b,edge.a);float l2=dot(direction,direction);
                            float fraction=l2?fminf(1,fmaxf(0,dot(sub(proposed,edge.a),direction)/l2)):0;
                            P candidate=mix(edge.a,edge.b,fraction);float distance=length(sub(candidate,proposed));
                            if(distance<best){best=distance;projected=candidate;}
                        }
                        if(wall_spline_segment_solid(out->plan,out->cuts,p.x,p.z,projected.x,projected.z))move=sub(projected,p);
                        else move=(P){0,0};
                    }
                    float pin=(1-t)*(b.pin?0:1)+t*(c.pin?0:1);
                    if(!o->enabled[z])pin=0;
                    q=add(p,mul(move,strength*pin*pinned(g,p)));
                    WallSplinePoint point={roundf(p.x),roundf(p.z),roundf(q.x),roundf(q.z)};if(end)s.b=point;else s.a=point;
                }
                segments[at++]=s;
            }
        }
        if(!valid_loop(out,segments,total))continue;
        WallSplineSegment *expanded=realloc(out->segments,(out->count+total)*sizeof(*expanded));
        if(!expanded){free(nodes);free(concave);free(green);free(segments);return 0;}
        out->segments=expanded;memcpy(out->segments+out->count,segments,total*sizeof(*segments));out->count+=total;
        break;
    }
    free(nodes);free(concave);free(green);free(segments);return 1;
}
int wall_spline_build(const GeneratedGeometry *g,const WallSplineOptions *o,WallSpline *out){
    memset(out,0,sizeof(*out));if(!g||!o)return 0;
    if(!g->plan||(!o->enabled[0]&&!o->enabled[1]))return 1;
    for(int z=0;z<2;z++)if(o->resolution[z]<1||o->resolution[z]>12||o->min_pull[z]<0||o->max_pull[z]<o->min_pull[z]||o->max_pull[z]>100)return 0;
    out->strength=1;out->plan=g->plan;out->cuts=g->cuts;out->width=g->plan->width;out->height=g->plan->height;
    GeneratedGeometry raw={0};
    if(!generated_geometry_build_trimmings_zones(g->plan,g->cuts,g->zones,0,256,256,0,NULL,&raw))return 0;
    Edge *edges=calloc(raw.count,sizeof(*edges));Start *index=calloc(raw.count,sizeof(*index));int *loop=malloc(raw.count*sizeof(*loop));
    if(!edges||!index||!loop){free(edges);free(index);free(loop);generated_geometry_free(&raw);return 0;}
    size_t count=0;
    for(size_t i=0;i<raw.count;i++)if(raw.surfaces[i].kind==GENERATED_WALL){
        GeneratedSurface s=raw.surfaces[i];P a={s.corners[0].x,s.corners[0].z},b={s.corners[3].x,s.corners[3].z};
        edges[count]=(Edge){a,b,s.zone,0};index[count]=(Start){(int)lroundf(a.x),(int)lroundf(a.z),(int)count};count++;
    }
    qsort(index,count,sizeof(*index),starts);
    int okay=1;
    for(size_t start=0;start<count&&okay;start++)if(!edges[start].used){
        size_t n=0;int current=(int)start;
        do{
            if(edges[current].used)break;edges[current].used=1;loop[n++]=current;
            P at=edges[current].b;Start key={(int)lroundf(at.x),(int)lroundf(at.z),0};
            Start *next=bsearch(&key,index,count,sizeof(*index),starts);
            if(!next){current=-1;break;}
            size_t k=(size_t)(next-index);
            if((k&&starts(&index[k-1],&key)==0)||(k+1<count&&starts(&index[k+1],&key)==0)){current=-1;break;}
            current=next->edge;
        }while(current!=(int)start&&n<=count);
        if(current==(int)start&&n>=3)okay=build_loop(out,g,o,edges,loop,n);
    }
    free(edges);free(index);free(loop);generated_geometry_free(&raw);
    if(!okay){wall_spline_free(out);return 0;}
    out->heads=malloc((size_t)out->width*out->height*sizeof(int));if(!out->heads){wall_spline_free(out);return 0;}
    for(int i=0;i<out->width*out->height;i++)out->heads[i]=-1;
    size_t ref_capacity=(out->count?out->count:1)*16;
    out->refs=malloc(ref_capacity*sizeof(*out->refs));if(!out->refs){wall_spline_free(out);return 0;}
    for(size_t i=0;i<out->count;i++){
        WallSplineSegment s=out->segments[i];int x0=(int)floorf(fminf(s.a.x,s.b.x)/256)-1,x1=(int)floorf(fmaxf(s.a.x,s.b.x)/256)+1;
        int z0=(int)floorf(fminf(s.a.z,s.b.z)/256)-1,z1=(int)floorf(fmaxf(s.a.z,s.b.z)/256)+1;
        if(x0<0)x0=0;if(z0<0)z0=0;if(x1>=out->width)x1=out->width-1;if(z1>=out->height)z1=out->height-1;
        for(int z=z0;z<=z1;z++)for(int x=x0;x<=x1;x++){
            if(out->ref_count==ref_capacity){
                ref_capacity*=2;WallSplineRef *expanded=realloc(out->refs,ref_capacity*sizeof(*expanded));
                if(!expanded){wall_spline_free(out);return 0;}out->refs=expanded;
            }
            int cell=z*out->width+x;out->refs[out->ref_count]=(WallSplineRef){(int)i,out->heads[cell]};out->heads[cell]=(int)out->ref_count++;
        }
    }
    return 1;
}
void wall_spline_sample(const WallSpline *s,float x,float z,int zone,float *dx,float *dz){
    *dx=*dz=0;if(!s||!s->heads)return;
    int cx=(int)floorf(x/256),cz=(int)floorf(z/256);if(cx<0)cx=0;if(cz<0)cz=0;if(cx>=s->width)cx=s->width-1;if(cz>=s->height)cz=s->height-1;
    P p={x,z};
    for(int ref=s->heads[cz*s->width+cx];ref>=0;ref=s->refs[ref].next){
        WallSplineSegment seg=s->segments[s->refs[ref].segment];if(seg.zone!=zone)continue;
        P a={seg.a.x,seg.a.z},b={seg.b.x,seg.b.z},d=sub(b,a);float len=dot(d,d);
        float t=len?dot(sub(p,a),d)/len:0;if(t< -0.0001f||t>1.0001f||point_dist(p,a,b)>0.01f)continue;
        t=fmaxf(0,fminf(1,t));*dx=(seg.a.u-seg.a.x)*(1-t)+(seg.b.u-seg.b.x)*t;*dz=(seg.a.v-seg.a.z)*(1-t)+(seg.b.v-seg.b.z)*t;*dx*=s->strength;*dz*=s->strength;return;
    }
}
void wall_spline_free(WallSpline *s){if(s){free(s->segments);free(s->refs);free(s->heads);memset(s,0,sizeof(*s));}}

/* Replace the boundary itself and fill the newly carved footprint. */
static int spline_surface(GeneratedGeometry *g,size_t *capacity,GeneratedSurface s){
    if(g->count==*capacity){size_t next=*capacity?*capacity*2:64;GeneratedSurface *p=realloc(g->surfaces,next*sizeof(*p));if(!p)return 0;g->surfaces=p;*capacity=next;}
    memcpy(s.collision_corners,s.corners,sizeof(s.corners));s.collision_enabled=1;g->surfaces[g->count++]=s;return 1;
}
/* Clip carved caps to the world tile grid: native draw faces must stay
   small when crossing the camera near plane. Preserve polygon winding. */
static int cap_clip(const P *in,int n,P *out,int axis,float bound,int greater){
    int count=0;
    for(int i=0;i<n;i++){
        P a=in[i],b=in[(i+1)%n];float av=axis?a.z:a.x,bv=axis?b.z:b.x;
        int ai=greater?av>=bound:av<=bound,bi=greater?bv>=bound:bv<=bound;
        if(ai)out[count++]=a;
        if(ai!=bi){P q=mix(a,b,(bound-av)/(bv-av));if(axis)q.z=bound;else q.x=bound;out[count++]=q;}
    }
    return count;
}
static int tiled_cap(GeneratedGeometry *out,size_t *capacity,GeneratedSurface face,int n){
    P original[4];float xmin=1e30f,xmax=-1e30f,zmin=1e30f,zmax=-1e30f;
    for(int i=0;i<n;i++){P q={face.corners[i].x,face.corners[i].z};original[i]=q;
        xmin=fminf(xmin,q.x);xmax=fmaxf(xmax,q.x);zmin=fminf(zmin,q.z);zmax=fmaxf(zmax,q.z);}
    for(int z=(int)floorf(zmin/512);z<(int)ceilf(zmax/512);z++)
    for(int x=(int)floorf(xmin/512);x<(int)ceilf(xmax/512);x++){
        P a[16],b[16];memcpy(a,original,n*sizeof(P));int count=n;
        count=cap_clip(a,count,b,0,x*512.0f,1);
        count=cap_clip(b,count,a,0,(x+1)*512.0f,0);
        count=cap_clip(a,count,b,1,z*512.0f,1);
        count=cap_clip(b,count,a,1,(z+1)*512.0f,0);
        for(int i=0;i<count;i++){a[i].x=roundf(a[i].x);a[i].z=roundf(a[i].z);}
        for(int i=0;i<count&&count>=3;){
            if(fabsf(cross(sub(a[i],a[(i+count-1)%count]),sub(a[(i+1)%count],a[i])))<0.01f){
                for(int k=i;k+1<count;k++)a[k]=a[k+1];count--;i=0;
            }else i++;
        }
        for(int i=1;i+1<count;i++){
            if(fabsf(cross(sub(a[i],a[0]),sub(a[i+1],a[0])))<0.01f)continue;
            GeneratedSurface tile=face;P v[4]={a[0],a[i],a[i+1],a[i+1]};
            if(count==4)memcpy(v,a,sizeof(v));
            for(int k=0;k<4;k++)tile.corners[k]=(GeneratedVertex){v[k].x,face.corners[0].y,v[k].z};
            tile.cell_x=x*2;tile.cell_y=z*2;
            if(!spline_surface(out,capacity,tile))return 0;
            if(count==4)break;
        }
    }
    return 1;
}
static float edge_parameter(P p,P a,P b){P d=sub(b,a);float n=dot(d,d);return n?dot(sub(p,a),d)/n:0;}
static int roof_at(const GeneratedGeometry *g,P p,float y){
    for(size_t i=0;i<g->count;i++){
        const GeneratedSurface *s=&g->surfaces[i];if(s->kind!=GENERATED_CEILING||fabsf(s->corners[0].y-y)>0.01f)continue;
        int sign=0,okay=1;
        for(int k=0;k<4;k++){P a={s->corners[k].x,s->corners[k].z},b={s->corners[(k+1)%4].x,s->corners[(k+1)%4].z};float c=cross(sub(b,a),sub(p,a));if(fabsf(c)<0.01f)continue;int side=c>0?1:-1;if(sign&&side!=sign)okay=0;sign=side;}
        if(okay)return 1;
    }
    return 0;
}
int wall_spline_apply(GeneratedGeometry *g,const WallSplineOptions *options){
    if(!g||!options)return 0;if(!options->enabled[0]&&!options->enabled[1])return 1;
    WallSpline spline={0};if(!wall_spline_build(g,options,&spline))return 0;
    GeneratedGeometry result=*g;result.surfaces=NULL;result.count=0;size_t capacity=0;
    for(size_t i=0;i<g->count;i++){
        GeneratedSurface face=g->surfaces[i];int zone=face.zone==2;
        if(face.kind!=GENERATED_WALL||face.corners[0].y!=0||!options->enabled[zone]){
            if(!spline_surface(&result,&capacity,face))goto fail;
            result.surfaces[result.count-1]=face;continue;
        }
        P a={face.corners[0].x,face.corners[0].z},b={face.corners[3].x,face.corners[3].z};
        int emitted=0;
        for(size_t j=0;j<spline.count;j++){
            WallSplineSegment seg=spline.segments[j];if(seg.zone!=face.zone)continue;
            P c={seg.a.x,seg.a.z},d={seg.b.x,seg.b.z};
            if(fabsf(cross(sub(b,a),sub(c,a)))>0.1f||fabsf(cross(sub(b,a),sub(d,a)))>0.1f)continue;
            float start=edge_parameter(c,a,b),end=edge_parameter(d,a,b);
            if(end<=start||end<=0||start>=1)continue;
            float lo=fmaxf(0,start),hi=fminf(1,end),t0=(lo-start)/(end-start),t1=(hi-start)/(end-start);
            P old0=mix(a,b,lo),old1=mix(a,b,hi);
            P new0=mix((P){seg.a.u,seg.a.v},(P){seg.b.u,seg.b.v},t0),new1=mix((P){seg.a.u,seg.a.v},(P){seg.b.u,seg.b.v},t1);
            old0=(P){roundf(old0.x),roundf(old0.z)};old1=(P){roundf(old1.x),roundf(old1.z)};
            new0=(P){roundf(new0.x),roundf(new0.z)};new1=(P){roundf(new1.x),roundf(new1.z)};
            GeneratedSurface wall=face;float top=face.corners[1].y;
            float along=0;
            for(size_t k=0;k<j;k++)along+=hypotf(spline.segments[k].b.u-spline.segments[k].a.u,spline.segments[k].b.v-spline.segments[k].a.v);
            wall.spline_texture_offset=along+hypotf(new0.x-seg.a.u,new0.z-seg.a.v);
            wall.corners[0]=(GeneratedVertex){new0.x,0,new0.z};wall.corners[1]=(GeneratedVertex){new0.x,top,new0.z};
            wall.corners[2]=(GeneratedVertex){new1.x,top,new1.z};wall.corners[3]=(GeneratedVertex){new1.x,0,new1.z};
            if(length(sub(new1,new0))<0.01f)continue;
            if(!spline_surface(&result,&capacity,wall))goto fail;emitted=1;
            P polygon[4]={old0,old1,new1,new0};int vertices=4;
            /* Drop collinear tips before making caps; a guide can slide along
               the old edge, leaving a triangle rather than a genuine quad. */
            for(int k=0;k<vertices&&vertices>=3;){
                P prev=polygon[(k+vertices-1)%vertices],cur=polygon[k],next=polygon[(k+1)%vertices];
                if(fabsf(cross(sub(cur,prev),sub(next,cur)))<0.01f){
                    for(int q=k;q<vertices-1;q++)polygon[q]=polygon[q+1];vertices--;k=0;
                }else k++;
            }
            if(vertices<3)continue;
            int convex=vertices==4,sign=0;
            for(int k=0;k<vertices;k++){
                float turn=cross(sub(polygon[(k+1)%vertices],polygon[k]),sub(polygon[(k+2)%vertices],polygon[(k+1)%vertices]));
                int side=turn>0?1:-1;if(sign&&side!=sign)convex=0;sign=side;
            }
            float polygon_area=0;for(int k=0;k<vertices;k++)polygon_area+=cross(polygon[k],polygon[(k+1)%vertices]);
            int diagonal=0;
            if(vertices==4&&!convex){
                float one=cross(sub(polygon[1],polygon[0]),sub(polygon[2],polygon[0]));
                float two=cross(sub(polygon[2],polygon[0]),sub(polygon[3],polygon[0]));
                if(one*polygon_area<=0||two*polygon_area<=0)diagonal=1;
            }
            int pieces=vertices==3||convex?1:2;
            for(int piece=0;piece<pieces;piece++){
                P v[4];int count=convex?4:3;
                if(convex)memcpy(v,polygon,sizeof(v));
                else if(vertices==3){v[0]=polygon[0];v[1]=polygon[1];v[2]=v[3]=polygon[2];}
                else {v[0]=polygon[diagonal];v[1]=polygon[(diagonal+piece+1)%4];v[2]=v[3]=polygon[(diagonal+piece+2)%4];}
                float area=0;for(int k=0;k<count;k++)area+=cross(v[k],v[(k+1)%count]);if(fabsf(area)<0.01f)continue;
                if(area<0){P tmp=v[1];v[1]=v[count-1];v[count-1]=tmp;if(count==3)v[3]=v[2];}
                GeneratedSurface floor=face;floor.kind=GENERATED_FLOOR;
                for(int k=0;k<4;k++)floor.corners[k]=(GeneratedVertex){v[k].x,0,v[k].z};
                if(!tiled_cap(&result,&capacity,floor,count))goto fail;
                if(roof_at(g,mix(old0,old1,0.5f),top)){
                    GeneratedSurface roof=floor;roof.kind=GENERATED_CEILING;
                    GeneratedVertex tmp=roof.corners[1];roof.corners[1]=roof.corners[count-1];roof.corners[count-1]=tmp;
                    if(count==3)roof.corners[3]=roof.corners[2];
                    for(int k=0;k<4;k++)roof.corners[k].y=top;
                    if(!tiled_cap(&result,&capacity,roof,count))goto fail;
                }
            }
        }
        if(!emitted){if(!spline_surface(&result,&capacity,face))goto fail;result.surfaces[result.count-1]=face;}
    }
    free(g->surfaces);*g=result;g->spline_applied=1;wall_spline_free(&spline);return 1;
fail:
    free(result.surfaces);wall_spline_free(&spline);return 0;
}


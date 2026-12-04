#include "port/floor_plan.h"
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned char op; unsigned short born, survive; unsigned char iterations, borders, inverted; } FloorStep;
typedef struct { const char *name; unsigned start, length; } FloorConfig;
#include "floor_configs.inc"

typedef struct { int w,h; uint8_t *data; } Grid;
static int inside(Grid g,int x,int y){return x>=0&&y>=0&&x<g.w&&y<g.h;}
static int at(Grid g,int x,int y){return inside(g,x,y)?g.data[y*g.w+x]:-1;}
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
static int open_neighbors(Grid g,int x,int y){return (at(g,x+1,y)==1)+(at(g,x-1,y)==1)+(at(g,x,y+1)==1)+(at(g,x,y-1)==1);}
static int black_horizontal(Grid g,int x,int y){return (at(g,x+1,y)==0)+(at(g,x-1,y)==0);}
static int black_vertical(Grid g,int x,int y){return (at(g,x,y+1)==0)+(at(g,x,y-1)==0);}
static int corner(Grid g,int x,int y){return black_horizontal(g,x,y)==1&&black_vertical(g,x,y)==1;}
static int isolated(Grid g,int x,int y){return open_neighbors(g,x,y)==4;}
static int almost(Grid g,int x,int y){return open_neighbors(g,x,y)==3;}
static int wall(Grid g,int x,int y,int vertical){return vertical?black_vertical(g,x,y)>0:black_horizontal(g,x,y)>0;}

static void automaton(Grid g, FloorStep step){
    int iteration,x,y,dx,dy,n,cell,live;
    uint8_t *next=malloc((size_t)g.w*g.h);
    if(!next)return;
    for(iteration=0;iteration<step.iterations;iteration++){
        for(y=0;y<g.h;y++)for(x=0;x<g.w;x++){
            if(x==0||y==0||x==g.w-1||y==g.h-1) live=step.borders;
            else {
                n=0;
                for(dy=-1;dy<=1;dy++)for(dx=-1;dx<=1;dx++)if(dx||dy)
                    n+=step.inverted?at(g,x+dx,y+dy):1-at(g,x+dx,y+dy);
                cell=at(g,x,y);
                live=(cell==1?step.born:step.survive)&(1u<<n);
            }
            next[y*g.w+x]=live?0:1;
        }
        memcpy(g.data,next,(size_t)g.w*g.h);
    }
    free(next);
}

static void operation(Grid g,int op,int thickness){
    int x,y,i,v,h,bh,bv,dx,dy,n,q,old;
    uint8_t *before=malloc((size_t)g.w*g.h),*after=malloc((size_t)g.w*g.h);
    if(!before||!after){free(before);free(after);return;}
    memcpy(before,g.data,(size_t)g.w*g.h);
    memcpy(after,before,(size_t)g.w*g.h);
    Grid src={g.w,g.h,before};
    if(op==11||op==16){
        for(y=0;y<g.h-1;y++)for(x=0;x<g.w-1;x++){
            i=y*g.w+x;
            if(before[i]==before[i+g.w+1]&&before[i+1]==before[i+g.w]&&before[i]!=before[i+1])
                after[i]=after[i+1]=after[i+g.w]=after[i+g.w+1]=(op==16);
        }
    }else for(y=0;y<g.h;y++)for(x=0;x<g.w;x++){
        i=y*g.w+x;old=before[i];v=0;h=0;bh=0;bv=0;
        if(op==1)after[i]=old^1;
        if(op==12&& (x<thickness||y<thickness||x>=g.w-thickness||y>=g.h-thickness))after[i]=0;
        if(op==2&&old==1&&black_horizontal(src,x,y)+black_vertical(src,x,y)>=3)after[i]=0;
        if(op==3&&old==1){
            h=(x==0|| (at(src,x-1,y)==0&&isolated(src,x-1,y)))+
              (x==g.w-1|| (at(src,x+1,y)==0&&isolated(src,x+1,y)));
            v=(y==0|| (at(src,x,y-1)==0&&isolated(src,x,y-1)))+
              (y==g.h-1|| (at(src,x,y+1)==0&&isolated(src,x,y+1)));
            if(h==1&&v==1)after[i]=0;
        }
        if(op==4&&old==0&&open_neighbors(src,x,y)+(x==0)+(x==g.w-1)+(y==0)+(y==g.h-1)==3)after[i]=1;
        if(op==5&&old==0){
            h=(at(src,x-1,y)==1&&corner(src,x-1,y))+(at(src,x+1,y)==1&&corner(src,x+1,y));
            v=(at(src,x,y-1)==1&&corner(src,x,y-1))+(at(src,x,y+1)==1&&corner(src,x,y+1));
            if(h==1&&v==1)after[i]=1;
        }
        if((op==6||op==7||op==9||op==10)&&old==0){
            for(q=0;q<4;q++){
                dx=(q==0)-(q==1);dy=(q==2)-(q==3);
                if(at(src,x+dx,y+dy)!=0)continue;
                if(q<2){h++;if(op==6)bh+=almost(src,x+dx,y+dy);if(op==7)bh+=corner(src,x+dx,y+dy);if(op>=9)bh+=wall(src,x+dx,y+dy,op==10);}
                else{v++;if(op==6)bv+=almost(src,x+dx,y+dy);if(op==7)bv+=corner(src,x+dx,y+dy);if(op>=9)bv+=wall(src,x+dx,y+dy,op==10);}
            }
            if(op==6&&h+v==1&&bh+bv==1)after[i]=1;
            if(op==7&&h==1&&v==1&&bh==1&&bv==1)after[i]=1;
            if(op==9&&bh==0&&bv==2)after[i]=1;
            if(op==10&&bh==2&&bv==0)after[i]=1;
        }
        if(op==8){
            n=old^1;
            if((at(src,x-1,y)<0||at(src,x-1,y)==n)&&
               (at(src,x+1,y)<0||at(src,x+1,y)==n)&&
               (at(src,x,y-1)<0||at(src,x,y-1)==n)&&
               (at(src,x,y+1)<0||at(src,x,y+1)==n))after[i]=n;
        }
        if(op==15&&old==0&&((x==0&&at(src,x+1,y)==1)||(x==g.w-1&&at(src,x-1,y)==1)||
             (y==0&&at(src,x,y+1)==1)||(y==g.h-1&&at(src,x,y-1)==1)))after[i]=1;
    }
    if(op==15){int points[4][3]={{0,1,g.w},{g.w-1,g.w-2,2*g.w-1},
        {(g.h-1)*g.w,(g.h-1)*g.w+1,(g.h-2)*g.w},{g.w*g.h-1,g.w*g.h-2,g.w*(g.h-1)-1}};
        for(q=0;q<4;q++)if(after[points[q][1]]==1&&after[points[q][2]]==1)after[points[q][0]]=1;
    }
    memcpy(g.data,after,(size_t)g.w*g.h);free(before);free(after);
}

/* Open interior walls: preserve floor connectivity and boundary walls. Snapshot each pass
   so reflected layouts receive reflected repairs. Repeat because openings can expose
   another diagonal contact. Isolated floor corners on the map boundary are closed
   instead; they have no orthogonal floor neighbors. Both changes are monotonic. */
static void remove_corner_contacts(Grid g,uint8_t *next){
    int changed,x,y,dx,dy,i,j,opened;
    do{
        changed=0;memcpy(next,g.data,(size_t)g.w*g.h);
        for(y=0;y<g.h-1;y++)for(x=0;x<g.w-1;x++){
            i=y*g.w+x;
            if(g.data[i]!=g.data[i+g.w+1]||g.data[i+1]!=g.data[i+g.w]||g.data[i]==g.data[i+1])continue;
            opened=0;
            for(dy=0;dy<2;dy++)for(dx=0;dx<2;dx++){
                j=i+dy*g.w+dx;
                if(x+dx>0&&y+dy>0&&x+dx<g.w-1&&y+dy<g.h-1&&!g.data[j]){
                    next[j]=1;changed=1;opened=1;
                }
            }
            if(!opened)for(dy=0;dy<2;dy++)for(dx=0;dx<2;dx++){
                j=i+dy*g.w+dx;
                if((x+dx==0||x+dx==g.w-1)&&(y+dy==0||y+dy==g.h-1)&&g.data[j]){
                    next[j]=0;changed=1;
                }
            }
        }
        memcpy(g.data,next,(size_t)g.w*g.h);
    }while(changed);
}

static void steps(Grid g,const FloorConfig *c,int thickness){
    unsigned i;for(i=c->start;i<c->start+c->length;i++){
        FloorStep s=floor_steps[i];
        if(s.op==0)automaton(g,s);
        else if(s.op==13){FloorStep a={0,0x1c0,0x1ff,2,1,0};automaton(g,a);}
        else if(s.op==14){FloorStep a={0,0,0x1f8,2,1,0};automaton(g,a);}
        else operation(g,s.op,thickness);
    }
}

/* Four-neighbor component labels. The caller supplies a length width*height queue. */
static int regions(Grid g,int value,int *labels,int *queue,int *sizes){
    int i,head,tail,k,x,y,n,count=0,dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
    for(i=0;i<g.w*g.h;i++)labels[i]=-1;
    for(i=0;i<g.w*g.h;i++)if(g.data[i]==value&&labels[i]<0){
        head=0;tail=1;queue[0]=i;labels[i]=count;
        while(head<tail){n=queue[head++];x=n%g.w;y=n/g.w;
            for(k=0;k<4;k++)if(inside(g,x+dx[k],y+dy[k])){
                int j=(y+dy[k])*g.w+x+dx[k];
                if(g.data[j]==value&&labels[j]<0){labels[j]=count;queue[tail++]=j;}
            }
        }
        sizes[count++]=tail;
    }
    return count;
}

static void flood_small(Grid g,int threshold,int *labels,int *queue,int *sizes){
    int i,count,largest=0;
    if(threshold<=0)return;
    count=regions(g,1,labels,queue,sizes);
    for(i=1;i<count;i++)if(sizes[i]>sizes[largest])largest=i;
    for(i=0;i<g.w*g.h;i++)if(labels[i]>=0&&labels[i]!=largest&&sizes[labels[i]]<threshold)g.data[i]=0;
}

/* Multi-source breadth-first search: each region expands until its frontier meets another.
   Reconstruct the two paths, opening 2x2 passages as in the HTML. */
static unsigned symmetries(Grid g){
    unsigned detected=0;int x,y,n,tx,ty;
    for(n=0;n<(g.w==g.h?4:2);n++){
        for(y=0;y<g.h;y++)for(x=0;x<g.w;x++){
            tx=n==0?g.w-1-x:n==1?x:n==2?y:g.w-1-y;
            ty=n==0?y:n==1?g.h-1-y:n==2?x:g.h-1-x;
            if(at(g,x,y)!=at(g,tx,ty))goto next;
        }
        detected|=1u<<n;
next:   ;
    }
    return detected;
}
static void carve(Grid g,int x,int y,unsigned symmetry){
    int cells[16],head=0,tail=0,n,k,tx,ty,index,seen;
    x=clamp(x,1,g.w-2);y=clamp(y,1,g.h-2);cells[tail++]=y*g.w+x;
    while(head<tail){n=cells[head++];x=n%g.w;y=n/g.w;
        for(k=0;k<4;k++)if(symmetry&(1u<<k)){
            tx=k==0?g.w-1-x:k==1?x:k==2?y:g.w-1-y;
            ty=k==0?y:k==1?g.h-1-y:k==2?x:g.h-1-x;
            index=ty*g.w+tx;
            for(seen=0;seen<tail&&cells[seen]!=index;seen++);
            if(seen==tail&&tail<16)cells[tail++]=index;
        }
    }
    for(n=0;n<tail;n++)g.data[cells[n]]=1;
}
static void connect_all(Grid g,int *owner,int *queue,int *sizes,int *previous,int respect_symmetry){
    unsigned symmetry=respect_symmetry?symmetries(g):0;
    int count,size=g.w*g.h,head=0,tail=0,i,k,x,y,n,j,a,b,c,d,t;
    int dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
    int *parent=malloc((size_t)size*sizeof(int));
    if(!parent)return;
    /* The HTML pulls edge openings into the interior before assigning region owners. */
    for(i=0;i<size;i++)if(g.data[i]==1){x=i%g.w;y=i/g.w;
        if(x==0||y==0||x==g.w-1||y==g.h-1)carve(g,x,y,symmetry);
    }
    count=regions(g,1,owner,queue,sizes);
    for(i=0;i<size;i++){previous[i]=-1;if(owner[i]>=0)queue[tail++]=i;}
    for(i=0;i<count;i++)parent[i]=i;
    while(head<tail&&count>1){n=queue[head++];x=n%g.w;y=n/g.w;
        for(k=0;k<4;k++)if(inside(g,x+dx[k],y+dy[k])){
            j=(y+dy[k])*g.w+x+dx[k];
            if(owner[j]<0){if(x+dx[k]==0||y+dy[k]==0||x+dx[k]==g.w-1||y+dy[k]==g.h-1)continue;
                owner[j]=owner[n];previous[j]=n;queue[tail++]=j;continue;}
            a=owner[n];b=owner[j];while(parent[a]!=a)a=parent[a];while(parent[b]!=b)b=parent[b];
            if(a==b)continue;
            if(sizes[a]<sizes[b]){t=a;a=b;b=t;}parent[b]=a;sizes[a]+=sizes[b];count--;
            for(d=0;d<2;d++)for(c=d?j:n;c>=0;c=previous[c]){
                int px=c%g.w,py=c/g.w,xx,yy;
                for(yy=0;yy<2;yy++)for(xx=0;xx<2;xx++)carve(g,px+xx,py+yy,symmetry);
            }
        }
    }
    free(parent);
}

size_t floor_plan_configuration_count(void){return FLOOR_CONFIG_COUNT;}
const char *floor_plan_configuration_name(size_t i){return i<FLOOR_CONFIG_COUNT?floor_configs[i].name:NULL;}
int floor_plan_normalize_dimension(int value){return clamp(value,16,512)&~3;}
FloorPlanOptions floor_plan_village_ruins_options(int seed){
    FloorPlanOptions o={40,24,seed,50,150,0,"Xerus",1,1,2,64,1,0,0,1};return o;
}
void floor_plan_free(FloorPlan *p){if(p){free(p->cells);p->cells=NULL;p->width=p->height=0;}}

int floor_plan_generate(const FloorPlanOptions *o,FloorPlan *result){
    int fw,fh,rows_count,x,y,seed,first,i,thickness,size,w,h,open_count,*labels=NULL,*queue=NULL,*sizes=NULL,*previous=NULL;
    uint8_t *rows=NULL,*cells=NULL;
    Grid g;
    const FloorConfig *config=NULL;
    if(!o||!result||o->seed<1||o->seed>999999999||o->density<0||o->density>100||
       (o->rule!=90&&o->rule!=150)||!o->configuration)return 0;
    w=floor_plan_normalize_dimension(o->width);
    h=floor_plan_normalize_dimension(o->height);
    for(i=0;i<(int)FLOOR_CONFIG_COUNT;i++)if(strcmp(o->configuration,floor_configs[i].name)==0){config=&floor_configs[i];break;}
    if(!config)return 0;
    size=w*h;fw=w/4;fh=h/4;first=o->rule==90?0:4;
    rows_count=fh+first;
    rows=calloc((size_t)rows_count*fw,1);cells=malloc(size);
    labels=malloc((size_t)size*sizeof(int));queue=malloc((size_t)size*sizeof(int));
    sizes=malloc((size_t)size*sizeof(int));previous=malloc((size_t)size*sizeof(int));
    if(!rows||!cells||!labels||!queue||!sizes||!previous)goto fail;
    seed=o->seed;
    for(y=0;y<(o->rule==90?1:4);y++){
        for(x=0;x<fw;x++){seed=(int)((long long)seed*16807%2147483647);rows[y*fw+x]=(uint8_t)(seed*100.0/2147483647<o->density);}
        if(o->mirror)for(x=0;x<fw/2;x++)rows[y*fw+fw-1-x]=rows[y*fw+x];
    }
    for(y=o->rule==90?1:4;y<rows_count;y++)for(x=0;x<fw;x++){
        int left=x?rows[(y-1)*fw+x-1]:0,right=x<fw-1?rows[(y-1)*fw+x+1]:0;
        rows[y*fw+x]=(uint8_t)(left^right^((o->rule==90)?(y>1?rows[(y-2)*fw+x]:0):(rows[(y-1)*fw+x]^rows[(y-2)*fw+x])));
    }
    for(y=0;y<h;y++)for(x=0;x<w;x++)cells[y*w+x]=1-rows[(first+y/4)*fw+x/4];
    g=(Grid){w,h,cells};
    thickness=clamp(o->enclosure,1,8);
    /* Leave an interior cell on the shortest axis. */
    if(thickness>(w<h?w-1:h-1)/2)
        thickness=(w<h?w-1:h-1)/2;
    steps(g,config,thickness);
    if(o->finisher)steps(g,&floor_configs[FLOOR_CONFIG_COUNT+(o->finisher_type==1)],thickness);
    flood_small(g,o->flood_below,labels,queue,sizes);
    if(o->connect)connect_all(g,labels,queue,sizes,previous,o->respect_symmetry);
    if(o->aftermath){
        FloorStep shave={0,0,0x1f8,2,1,0};automaton(g,shave);
        operation(g,4,thickness);operation(g,8,thickness);operation(g,15,thickness);operation(g,12,thickness);
    }
    /* Terminus runs after all other passes to remove checkerboard wall contacts. */
    if(o->terminus)remove_corner_contacts(g,(uint8_t *)queue);
    open_count=0;
    for(i=0;i<size;i++)open_count+=cells[i]==1;
    if(open_count<4){
        /* Small or heavily enclosed plans always have one usable spawn area. */
        memset(cells,0,(size_t)size);
        x=w/2-1;y=h/2-1;
        cells[y*w+x]=cells[y*w+x+1]=1;
        cells[(y+1)*w+x]=cells[(y+1)*w+x+1]=1;
    }
    result->width=g.w;result->height=g.h;result->cells=cells;
    free(rows);free(labels);free(queue);free(sizes);free(previous);return 1;
fail:
    free(rows);free(cells);free(labels);free(queue);free(sizes);free(previous);return 0;
}

int floor_plan_wall_region_area(const FloorPlan *p,int x,int y){
    Grid g;int *labels,*queue,*sizes,count,area=0;
    if(!p||!p->cells)return 0;
    g=(Grid){p->width,p->height,p->cells};if(at(g,x,y)!=0)return 0;
    labels=malloc((size_t)g.w*g.h*sizeof(int));queue=malloc((size_t)g.w*g.h*sizeof(int));
    sizes=malloc((size_t)g.w*g.h*sizeof(int));
    if(labels&&queue&&sizes){count=regions(g,0,labels,queue,sizes);(void)count;area=sizes[labels[y*g.w+x]];}
    free(labels);free(queue);free(sizes);return area;
}

int floor_plan_wall_regions(const FloorPlan *p,FloorWallRegion *output,int capacity){
    Grid g;int *labels=NULL,*queue=NULL,*sizes=NULL,count=0,i,id,x,y;
    if(!p||!p->cells||p->width<1||p->height<1)return 0;
    g=(Grid){p->width,p->height,p->cells};
    labels=malloc((size_t)g.w*g.h*sizeof(int));queue=malloc((size_t)g.w*g.h*sizeof(int));
    sizes=malloc((size_t)g.w*g.h*sizeof(int));
    if(!labels||!queue||!sizes)goto done;
    count=regions(g,0,labels,queue,sizes);
    if(output&&capacity>0){
        if(capacity>count)capacity=count;
        for(id=0;id<capacity;id++){
            FloorWallRegion *r=&output[id];
            r->cell_count=sizes[id];r->min_x=g.w;r->min_y=g.h;r->max_x=r->max_y=0;r->touches_edge=0;
        }
        for(i=0;i<g.w*g.h;i++)if(labels[i]>=0&&labels[i]<capacity){
            FloorWallRegion *r=&output[labels[i]];x=i%g.w;y=i/g.w;
            if(x<r->min_x)r->min_x=x;if(y<r->min_y)r->min_y=y;
            if(x>r->max_x)r->max_x=x;if(y>r->max_y)r->max_y=y;
            if(x==0||y==0||x==g.w-1||y==g.h-1)r->touches_edge=1;
        }
    }
done:
    free(labels);free(queue);free(sizes);return count;
}

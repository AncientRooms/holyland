#include "port/generated_map_image.h"
#include "port/generated_geometry.h"
#include "port/generated_environment.h"
#include "port/generated_map_header.h"
#include "port/generated_map_sections.h"
#include "port/generated_model.h"
#include "port/wall_spline.h"
#include "port/platform.h"
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void w16(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void w32(uint8_t *p,uint32_t n){w16(p,n);w16(p+2,n>>16);}
static void wf(uint8_t *p,float f){uint32_t n;memcpy(&n,&f,4);w32(p,n);}
static uint16_t rd16(const uint8_t *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t rd32(const uint8_t *p){return (uint32_t)rd16(p)|(uint32_t)rd16(p+2)<<16;}
static int disc_bytes(uint32_t lsn,uint32_t size,uint32_t offset,void *dest,size_t length){
    uint8_t sector[DISC_SECTOR_SIZE];uint8_t *out=dest;
    if(offset>size||length>size-offset)return 0;
    for(size_t copied=0;copied<length;){
        uint32_t at=offset+(uint32_t)copied;
        size_t inside=at%DISC_SECTOR_SIZE,chunk=DISC_SECTOR_SIZE-inside;
        if(chunk>length-copied)chunk=length-copied;
        if(!port_disc_read(lsn+at/DISC_SECTOR_SIZE,1,sector))return 0;
        memcpy(out+copied,sector+inside,chunk);copied+=chunk;
    }
    return 1;
}
static int prize_model_from_disc(int item,uint16_t *kind,uint8_t **blob,size_t *length){
    uint32_t lsn,size;uint8_t def[0x32],header[0x80],kinds[0x40],word[4];
    *blob=NULL;*length=0;
    if(item<0||item>=380||!port_disc_find_member("param/item_nam.prm",&lsn,&size)||
       !disc_bytes(lsn,size,(uint32_t)item*0x40,def,sizeof(def)))return 0;
    *kind=rd16(def+0x30);
    for(int map=0;map<128;map++){
        char name[16];snprintf(name,sizeof(name),"%03d.map",map);
        if(!port_disc_find_member(name,&lsn,&size)||
           !disc_bytes(lsn,size,0,header,sizeof(header)))continue;
        uint64_t kinds_at=0x17c0ull+(uint64_t)rd16(header+0x3c)*0x80+
            (uint64_t)rd16(header+0x3e)*0x40+0x200+
            (uint64_t)rd16(header+0x40)*0x80+
            (uint64_t)rd16(header+0x42)*0x60+
            (uint64_t)rd16(header+0x44)*0x40;
        uint32_t cursor=rd32(header+0x20);
        if(kinds_at>UINT32_MAX||cursor<0x17c0||cursor>=size||
           !disc_bytes(lsn,size,(uint32_t)kinds_at,kinds,sizeof(kinds)))continue;
        for(int i=0;i<32&&rd16(kinds+i*2)!=0xffff;i++){
            uint32_t start=cursor;
            int valid=1;
            for(int part=0;part<2;part++){
                if(!disc_bytes(lsn,size,cursor,word,4)){valid=0;break;}
                uint32_t bytes=rd32(word);
                if(bytes<4||bytes>size-cursor){valid=0;break;}
                cursor+=bytes;
            }
            if(!valid)break;
            if(rd16(kinds+i*2)!=*kind)continue;
            *length=cursor-start;
            *blob=malloc(*length);
            if(!*blob)return 0;
            if(!disc_bytes(lsn,size,start,*blob,*length)){free(*blob);*blob=NULL;*length=0;return 0;}
            return 1;
        }
    }
    return 0;
}
static uint32_t enemy_random(uint32_t *state){
    *state ^= *state<<13; *state ^= *state>>17; *state ^= *state<<5;
    return *state;
}
static int choose_enemy(const PortEnemyWeight *list,size_t count,uint32_t *rng){
    uint64_t total=0;
    for(size_t i=0;i<count;i++)if(list[i].weight>0&&list[i].character_id>=0&&list[i].character_id<=255)
        total+=(unsigned)list[i].weight;
    if(!total)return -1;
    uint64_t roll=enemy_random(rng)%total;
    for(size_t i=0;i<count;i++)if(list[i].weight>0&&list[i].character_id>=0&&list[i].character_id<=255){
        if(roll<(unsigned)list[i].weight)return (int)i;
        roll-=(unsigned)list[i].weight;
    }
    return -1;
}
static int enemy_list_available(const PortEnemyWeight *list,size_t count){
    for(size_t i=0;i<count;i++)if(list[i].weight>0&&list[i].character_id>=0&&list[i].character_id<=255)return 1;
    return 0;
}
static double item_roll(uint32_t *rng){return (double)enemy_random(rng)/4294967296.0;}
void port_generated_npc_slots(const PortNpcChance choices[4],int seed,int unique,int out[4]){
    port_generated_npc_slots_count(choices,4,seed,unique,out);
}
void port_generated_npc_slots_count(const PortNpcChance *choices,size_t count,int seed,int unique,int out[4]){
    uint32_t mixed=(uint32_t)seed;
    mixed^=mixed>>16;mixed*=0x7feb352du;mixed^=mixed>>15;mixed*=0x846ca68bu;mixed^=mixed>>16;
    uint32_t selection=mixed^0x6d7935abu,appearance=mixed^0xe8b17439u;
    if(!selection)selection=1;if(!appearance)appearance=1;
    uint8_t used[256]={0};
    if(count>256 || !choices){for(int i=0;i<4;i++)out[i]=-1;return;}
    for(int slot=0;slot<4;slot++){
        out[slot]=-1;uint64_t total=0;
        for(size_t i=0;i<count;i++)if((!unique||!used[i])&&choices[i].weight>0)total+=(unsigned)choices[i].weight;
        if(!total)continue;
        uint64_t roll=((uint64_t)enemy_random(&selection)<<32|enemy_random(&selection))%total;
        for(size_t i=0;i<count;i++)if((!unique||!used[i])&&choices[i].weight>0){
            if(roll<(unsigned)choices[i].weight){
                used[i]=1;
                if(item_roll(&appearance)<choices[i].appearance)out[slot]=(int)i;
                break;
            }
            roll-=(unsigned)choices[i].weight;
        }
    }
}
static int item_pick(const PortItemWeight *pool,size_t count,const PortItemSpawnOptions *opts,
                     const int *used,int used_count,int exclude_owned,uint32_t *rng){
    uint64_t total=0;
    for(size_t i=0;i<count;i++){
        int id=pool[i].item_id,duplicate=0;
        for(int k=0;k<used_count;k++)if(used[k]==id)duplicate=1;
        if(!duplicate&&id>=0&&id<380&&pool[i].weight>0&&
           !(exclude_owned&&id>=150&&opts->inventory_quantities&&opts->inventory_quantities[id]))total+=(unsigned)pool[i].weight;
    }
    if(!total)return -1;
    uint64_t roll=((uint64_t)enemy_random(rng)<<32|enemy_random(rng))%total;
    for(size_t i=0;i<count;i++){
        int id=pool[i].item_id,duplicate=0;
        for(int k=0;k<used_count;k++)if(used[k]==id)duplicate=1;
        if(duplicate||id<0||id>=380||pool[i].weight<=0||
           (exclude_owned&&id>=150&&opts->inventory_quantities&&opts->inventory_quantities[id]))continue;
        if(roll<(unsigned)pool[i].weight)return (int)i;
        roll-=(unsigned)pool[i].weight;
    }
    return -1;
}
int port_generated_item_placements(const FloorPlan *plan,const uint8_t *zones,
    const PortEnemyPlacement *enemies,int enemy_count,const PortItemSpawnOptions *opts,
    PortItemPlacement out[16]){
    if(!plan||!plan->cells||!opts||!out||enemy_count<0||enemy_count>128||
       (enemy_count&&!enemies)||opts->prize_item<0||opts->prize_item>=380||
       opts->rare_count&&!opts->rare||opts->chamber_count&&!opts->chamber||
       opts->corridor_count&&!opts->corridor||opts->rare_probability<0||opts->rare_probability>1||
       opts->chamber_probability<0||opts->chamber_probability>1||
       opts->corridor_probability<0||opts->corridor_probability>1||
       opts->rare_drop_probability<0||opts->rare_drop_probability>1)return -1;
    uint32_t rng=(uint32_t)opts->seed^0xa519e6d3u;
    if(!rng)rng=1;
    int count=0,used[5],used_count=0,occupied_enemies[128]={0};
    int eligible[128],eligible_count=0;
    for(int i=0;i<enemy_count;i++)if(!enemies[i].cannot_drop_items)eligible[eligible_count++]=i;
    if(eligible_count){
        int e=eligible[enemy_random(&rng)%(unsigned)eligible_count];
        out[count++]=(PortItemPlacement){opts->prize_item,enemies[e].x,enemies[e].y,e,0,0};
        occupied_enemies[e]=1;
    }
    for(int category=1;category<=3;category++){
        const PortItemWeight *pool=category==1?opts->rare:category==2?opts->chamber:opts->corridor;
        size_t pool_count=category==1?opts->rare_count:category==2?opts->chamber_count:opts->corridor_count;
        double base=category==1?opts->rare_probability:category==2?opts->chamber_probability:opts->corridor_probability;
        double probability=1;
        for(int slot=0;slot<5;slot++){
            probability*=base;
            int selected=item_pick(pool,pool_count,opts,category==1?used:NULL,
                                   category==1?used_count:0,category==1,&rng);
            if(selected<0)continue;
            if(category==1)used[used_count++]=pool[selected].item_id;
            if(item_roll(&rng)>=probability)continue;
            int e=-1;
            if(category==1&&item_roll(&rng)<opts->rare_drop_probability){
                int choices=0;
                for(int i=0;i<enemy_count;i++)if(!enemies[i].cannot_drop_items&&!occupied_enemies[i]&&
                    enemy_random(&rng)%(unsigned)++choices==0)e=i;
            }
            if(e>=0){
                occupied_enemies[e]=1;
                out[count++]=(PortItemPlacement){pool[selected].item_id,enemies[e].x,enemies[e].y,e,category,slot};
                continue;
            }
            int choices=0,x_pick=-1,y_pick=-1;
            for(int y=0;y<plan->height;y++)for(int x=0;x<plan->width;x++){
                size_t at=(size_t)y*plan->width+x;
                if((opts->reserved_cells&&opts->reserved_cells[at])||at+1==(size_t)opts->trader_cell||plan->cells[at]!=1||category==2&&zones&&zones[at]==2||
                   category==3&&(!zones||zones[at]!=2))continue;
                int occupied=0;
                for(int i=0;i<enemy_count;i++)if(enemies[i].x==x&&enemies[i].y==y)occupied=1;
                for(int i=0;i<count;i++)if(out[i].enemy_index<0&&out[i].x==x&&out[i].y==y)occupied=1;
                if(!occupied&&enemy_random(&rng)%(unsigned)++choices==0){x_pick=x;y_pick=y;}
            }
            if(x_pick>=0)out[count++]=(PortItemPlacement){pool[selected].item_id,x_pick,y_pick,-1,category,slot};
        }
    }
    return count;
}
int port_generated_enemy_placements(const FloorPlan *plan,const uint8_t *zones,
    int spawn_x,int spawn_y,const PortEnemySpawnOptions *enemies,
    PortEnemyPlacement *placements,size_t capacity){
    if(!plan||!plan->cells||!enemies||!placements||capacity<128||
       spawn_x<0||spawn_y<0||spawn_x>=plan->width||spawn_y>=plan->height||
       enemies->entrance_radius<0||enemies->count_min<0||
       enemies->count_max<enemies->count_min||enemies->count_max>128||
       (enemies->chamber_count&&!enemies->chamber)||
       (enemies->corridor_count&&!enemies->corridor))return -1;
    uint32_t rng=(uint32_t)enemies->seed^0x9e3779b9u;
    if(!rng)rng=1;
    int target=enemies->count_min+(int)(enemy_random(&rng)%
        (unsigned)(enemies->count_max-enemies->count_min+1));
    int placed=0;
    if(enemies->trader_cell && target==128)target=127;
    for(int n=0;n<target;n++){
        size_t choices=0;
        for(int y=0;y<plan->height;y++)for(int x=0;x<plan->width;x++){
            size_t at=(size_t)y*plan->width+x;
            int zone=zones?zones[at]:1;
            const PortEnemyWeight *list=zone==2?enemies->corridor:enemies->chamber;
            size_t count=zone==2?enemies->corridor_count:enemies->chamber_count;
            if((enemies->reserved_cells&&enemies->reserved_cells[at])||at+1==(size_t)enemies->trader_cell||plan->cells[at]!=1||(abs(x-spawn_x)<=enemies->entrance_radius&&
               abs(y-spawn_y)<=enemies->entrance_radius)||!enemy_list_available(list,count))continue;
            int occupied=0;
            for(int k=0;k<placed;k++)if(placements[k].x==x&&placements[k].y==y){occupied=1;break;}
            if(occupied)continue;
            if(enemy_random(&rng)%++choices==0){placements[n].x=x;placements[n].y=y;placements[n].zone=zone;}
        }
        if(!choices)break;
        const PortEnemyWeight *list=placements[n].zone==2?enemies->corridor:enemies->chamber;
        size_t count=placements[n].zone==2?enemies->corridor_count:enemies->chamber_count;
        int selected=choose_enemy(list,count,&rng);
        if(selected<0 || !isfinite(list[selected].y_adjust))return -1;
        placements[n].character_id=list[selected].character_id;
        placements[n].cannot_drop_items=!!list[selected].cannot_drop_items;
        placements[n].y_adjust=list[selected].y_adjust;
        placed++;
    }
    return placed;
}
int port_generated_obstruction_safe(const FloorPlan *p,const uint8_t *blocked,int cell,int radius){
    if(!p||!p->cells||cell<0||cell>=p->width*p->height||radius<0)return 0;
    int x=cell%p->width,y=cell/p->width;
    if(x<1||y<1||x>=p->width-1||y>=p->height-1)return 0;
    int n=p->cells[cell-p->width]==1,s=p->cells[cell+p->width]==1;
    int e=p->cells[cell+1]==1,w=p->cells[cell-1]==1;
    if((!n&&!s)||(!e&&!w))return 0;
    int count=p->width*p->height;
    uint8_t *seen=calloc((size_t)count,1),*reached=calloc((size_t)count,1);
    int *queue=malloc((size_t)count*sizeof(int)),*region=malloc((size_t)count*sizeof(int));
    if(!seen||!reached||!queue||!region){free(seen);free(reached);free(queue);free(region);return 0;}
    int safe=1;
    for(int root=0;root<count&&safe;root++){
        if(seen[root]||p->cells[root]!=1||(blocked&&blocked[root]))continue;
        int head=0,tail=0;queue[tail++]=root;seen[root]=1;
        while(head<tail){
            int at=queue[head++],cx=at%p->width,cy=at/p->width;
            const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
            for(int d=0;d<4;d++){
                int nx=cx+dx[d],ny=cy+dy[d];
                if(nx<0||ny<0||nx>=p->width||ny>=p->height)continue;
                int next=ny*p->width+nx;
                if(!seen[next]&&p->cells[next]==1&&(!blocked||!blocked[next])){seen[next]=1;queue[tail++]=next;}
            }
        }
        int remaining=0,start=-1;
        for(int i=0;i<tail;i++){
            int at=queue[i];
            if(abs(at%p->width-x)<=radius&&abs(at/p->width-y)<=radius)continue;
            region[remaining++]=at;start=at;
        }
        if(!remaining){safe=0;break;}
        head=0;tail=0;queue[tail++]=start;reached[start]=1;
        while(head<tail){
            int at=queue[head++],cx=at%p->width,cy=at/p->width;
            const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
            for(int d=0;d<4;d++){
                int nx=cx+dx[d],ny=cy+dy[d];
                if(nx<0||ny<0||nx>=p->width||ny>=p->height||
                   (abs(nx-x)<=radius&&abs(ny-y)<=radius))continue;
                int next=ny*p->width+nx;
                if(!reached[next]&&p->cells[next]==1&&(!blocked||!blocked[next])){
                    reached[next]=1;queue[tail++]=next;
                }
            }
        }
        for(int i=0;i<remaining;i++)if(!reached[region[i]]){safe=0;break;}
    }
    free(seen);free(reached);free(queue);free(region);return safe;
}
/* A cardinal wall at the NPC's back and an open cell in front provide a reachable trading spot. */
static int trader_wall(const FloorPlan *p,const uint8_t *cuts,int cell){
    int x=cell%p->width,y=cell/p->width;
    const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
    for(int d=0;d<4;d++){
        int bx=x+dx[d],by=y+dy[d],fx=x-dx[d],fy=y-dy[d];
        if(bx<0||by<0||fx<0||fy<0||bx>=p->width||fx>=p->width||by>=p->height||fy>=p->height)continue;
        int back=by*p->width+bx,front=fy*p->width+fx;
        if(p->cells[back]!=0||(cuts&&cuts[back])||p->cells[front]!=1)continue;
        /* Require a two-cell-wide approach, excluding one-cell paths and end caps. */
        for(int side=-1;side<=1;side+=2){
            int sx=x+dy[d]*side,sy=y-dx[d]*side;
            int tx=fx+dy[d]*side,ty=fy-dx[d]*side;
            if(sx>=0&&sy>=0&&tx>=0&&ty>=0&&sx<p->width&&tx<p->width&&sy<p->height&&ty<p->height&&
               p->cells[sy*p->width+sx]==1&&p->cells[ty*p->width+tx]==1)return d;
        }
    }
    return -1;
}
int port_generated_npc_position(const FloorPlan *plan,const uint8_t *cuts,int cell,float y_adjust,float position[3],float *yaw){
    if(!plan||!plan->cells||!position||cell<1||cell>plan->width*plan->height||!isfinite(y_adjust))return 0;
    int wall=trader_wall(plan,cuts,cell-1);if(wall<0)return 0;
    const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
    const float angles[]={3.141592654f,1.570796327f,0,-1.570796327f};
    position[0]=((cell-1)%plan->width+0.5f)*GENERATED_CELL_SIZE+dx[wall]*80;
    position[1]=GENERATED_FLOOR_Y-50+y_adjust;
    position[2]=((cell-1)/plan->width+0.5f)*GENERATED_CELL_SIZE+dy[wall]*80;
    if(yaw)*yaw=angles[wall];return 1;
}
int port_generated_trader_cell(const FloorPlan *plan,const uint8_t *cuts,int entrance){
    return port_generated_trader_cell_reserved(plan,cuts,entrance,NULL);
}
int port_generated_trader_cell_reserved(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked){
    return port_generated_trader_cell_seeded(plan,cuts,entrance,blocked,(uint32_t)entrance);
}
int port_generated_story_cell(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked){
    return port_generated_trader_cell_seeded(plan,cuts,entrance,blocked,UINT32_MAX);
}
int port_generated_trader_cell_seeded(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked,uint32_t seed){
    if(!plan||!plan->cells||entrance<0||entrance>=plan->width*plan->height||plan->cells[entrance]!=1)return 0;
    int count=plan->width*plan->height,*queue=malloc((size_t)count*sizeof(int));
    uint8_t *seen=calloc((size_t)count,1);
    if(!queue||!seen){free(queue);free(seen);return 0;}
    int head=0,tail=0,result=0;queue[tail++]=entrance;seen[entrance]=1;
    /* Find the entire reachable region before choosing a wall position. */
    while(head<tail){
        int at=queue[head++],x=at%plan->width,y=at/plan->width;
        const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
        for(int d=0;d<4;d++){
            int nx=x+dx[d],ny=y+dy[d];
            if(nx<0||ny<0||nx>=plan->width||ny>=plan->height)continue;
            int next=ny*plan->width+nx;
            if(!seen[next]&&plan->cells[next]==1&&(!blocked||!blocked[next])){seen[next]=1;queue[tail++]=next;}
        }
    }
    /* A random permutation makes every eligible wall position equally likely,
       without evaluating the expensive connectivity check for every candidate. */
    if(seed!=UINT32_MAX){
    seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;seed^=seed>>16;
    if(!seed)seed=1;
    for(int i=tail-1;i>0;i--){
        int j=(int)(enemy_random(&seed)%(unsigned)(i+1));
        int swap=queue[i];queue[i]=queue[j];queue[j]=swap;
    }
    } // Story NPCs retain BFS order to choose the nearest suitable wall.
    for(head=0;head<tail;){
        int at=queue[head++],x=at%plan->width,y=at/plan->width;
        int wall=trader_wall(plan,cuts,at);
        const int back_dx[]={0,1,0,-1},back_dy[]={-1,0,1,0};
        int front=wall<0?-1:at-back_dy[wall]*plan->width-back_dx[wall];
        int access=0;
        if(wall>=0 && (!blocked||!blocked[front]))for(int side=-1;side<=1;side+=2){
            int sx=x+back_dy[wall]*side,sy=y-back_dx[wall]*side;
            int tx=sx-back_dx[wall],ty=sy-back_dy[wall];
            if(sx>=0&&sy>=0&&tx>=0&&ty>=0&&sx<plan->width&&tx<plan->width&&sy<plan->height&&ty<plan->height){
                int a=sy*plan->width+sx,b=ty*plan->width+tx;
                if(plan->cells[a]==1&&plan->cells[b]==1&&(!blocked||(!blocked[a]&&!blocked[b])))access=1;
            }
        }
        if(at!=entrance&&(!blocked||!blocked[at])&&access&&
           port_generated_obstruction_safe(plan,blocked,at,0)){result=at+1;break;}
    }
    free(queue);free(seen);return result;
}
int port_generated_portals(const FloorPlan *plan,const uint8_t *cuts,int seed,int random_positions,int *entrance,int *exit){
    if(!plan||!plan->cells||!entrance||!exit)return 0;
    int count=plan->width*plan->height,*queue=malloc((size_t)count*sizeof(int)),*distance=malloc((size_t)count*sizeof(int));
    if(!queue||!distance){free(queue);free(distance);return 0;}
    uint32_t rng=(uint32_t)seed^0xa73c918du;if(!rng)rng=1;
    int start=-1,choices=0,left=plan->width;
    for(int cell=0;cell<count;cell++)if(plan->cells[cell]==1){
        int x=cell%plan->width;
        if(!random_positions){
            if(x==0||plan->cells[cell-1]!=0||(cuts&&cuts[cell-1]))continue;
            if(x<left){left=x;choices=0;start=-1;}if(x!=left)continue;
        }
        if(enemy_random(&rng)%(unsigned)++choices==0)start=cell;
    }
    if(start<0){free(queue);free(distance);return 0;}
    for(int i=0;i<count;i++)distance[i]=-1;
    int head=0,tail=0;queue[tail++]=start;distance[start]=0;
    while(head<tail){
        int at=queue[head++],x=at%plan->width,y=at/plan->width;
        const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};
        for(int d=0;d<4;d++){
            int nx=x+dx[d],ny=y+dy[d];if(nx<0||ny<0||nx>=plan->width||ny>=plan->height)continue;
            int next=ny*plan->width+nx;
            if(plan->cells[next]==1&&distance[next]<0){distance[next]=distance[at]+1;queue[tail++]=next;}
        }
    }
    int end=-1,farthest=-1;choices=0;
    for(int i=1;i<tail;i++){
        int at=queue[i];
        if(!random_positions){if(distance[at]>farthest){farthest=distance[at];choices=0;}if(distance[at]!=farthest)continue;}
        if(enemy_random(&rng)%(unsigned)++choices==0)end=at;
    }
    free(queue);free(distance);if(end<0)return 0;*entrance=start;*exit=end;return 1;
}
/* Model DMA references must stay inside the map's game-memory allocation. */
void *port_generated_model_texture_packet(void *packet){
    uint8_t *p=packet;
    if(!p || rd32(p+8)!=0x43415435)return packet;
    uint32_t original=rd32(p+4),combined=rd32(p),offset=rd32(p+12);
    if(original>combined || !offset || (offset&15) ||
       offset<((size_t)combined+1)*16 || offset>16u*1024u*1024u)return NULL;
    uint8_t *copy=p+offset;
    if(rd32(copy)!=original)return NULL;
    return copy;
}
static uint8_t *installed_image;
static size_t installed_length;
static int installed_donor=-1;
static int pending_prize_item=-1,installed_prize_item=-1;
static int generated_visit_active;
int port_generated_map_active(int map){return generated_visit_active&&map==installed_donor;}
static int exit_enabled,exit_latched;static float exit_x,exit_z;
void port_generated_set_exit(int cell_x,int cell_y){
    exit_enabled=1;exit_latched=0;exit_x=(cell_x+0.5f)*256;exit_z=(cell_y+0.5f)*256;
}
int port_generated_exit_reached(int map,float x,float y,float z){
    if(!generated_visit_active||map!=installed_donor||!exit_enabled)return 0;
    if(fabsf(x-exit_x)>32||fabsf(z-exit_z)>32||fabsf(y-GENERATED_FLOOR_Y)>256){exit_latched=0;return 0;}
    if(exit_latched)return 0;
    exit_latched=1;return 1;
}
static uint64_t lynn_gift_weights[380],lynn_total_weight;
static uint32_t lynn_rng;
static PortLynnTrade *installed_lynn_trade;
static PortLynnTrade *extra_trades[3];
static int active_trader;
static int slot_trades_active,slot_characters[4];
static PortLynnTrade *slot_trades[4];
static PortLynnTrade *story_npc;
void port_generated_set_story_npc(PortLynnTrade *story){story_npc=story;}
int port_generated_story_vials_needed(const uint8_t quantities[380]){
    if(!generated_visit_active||!story_npc||!quantities)return 0;
    int target=story_npc->terms.story_vial_minimum,total=0;
    if(target<0)target=0;if(target>10)target=10;
    for(int id=14;id<=18;id++)total+=quantities[id];
    return total<target?target-total:0;
}
void port_generated_set_trade_slots(PortLynnTrade *const trades[4],const int characters[4],int seed){
    slot_trades_active=1;active_trader=0;
    for(int i=0;i<4;i++){slot_trades[i]=trades[i];slot_characters[i]=characters[i];}
    lynn_rng=(uint32_t)seed^0x685aced1u;if(!lynn_rng)lynn_rng=1;
}
void port_generated_select_trader_spawn(int type_id,int spawn_id){
    if(type_id==108&&spawn_id==250&&story_npc){active_trader=4;return;}
    if(slot_trades_active){
        int slot=254-spawn_id;
        active_trader=slot>=0&&slot<4&&slot_characters[slot]==type_id?slot:0;
    }else port_generated_select_trader(type_id);
}
void port_generated_set_extra_trades(PortLynnTrade *chad,PortLynnTrade *harmurah,PortLynnTrade *paul){
    slot_trades_active=0;extra_trades[0]=chad;extra_trades[1]=harmurah;extra_trades[2]=paul;active_trader=0;
}
void port_generated_select_trader(int type_id){active_trader=type_id==113?1:type_id==109?2:type_id==128?3:0;}
static PortLynnTrade *current_trade(void){
    if(active_trader==4)return story_npc;
    return slot_trades_active?slot_trades[active_trader]:active_trader ? extra_trades[active_trader-1] : installed_lynn_trade;
}
PortLynnTerms port_generated_default_lynn_terms(void){
    return (PortLynnTerms){PORT_LYNN_PAYMENT,{
        "Would you give me {offer} in exchange for a gift?",
        "Thank you. Please take {gift}.",
        "We have already traded here.",
        "I have nothing to trade.",
        "You have no room for {gift}.",
        "Press the Shortcut button (Select by default) to give {offer}."
    },1};
}
const PortLynnTrade *port_generated_active_lynn_trade(void){
    return generated_visit_active ? current_trade() : NULL;
}
int port_generated_lynn_traded(void){
    return generated_visit_active && current_trade() && current_trade()->completed;
}
void port_generated_complete_lynn_trade(int gift){
    if(generated_visit_active && current_trade()){
        current_trade()->completed=1;
        current_trade()->reserved_gift_plus_one=gift+1;
    }
}
void port_generated_set_trade_pool(PortLynnTrade *trade,const PortItemWeight *gifts,size_t count){
    if(!trade)return;
    memset(trade->gift_weights,0,sizeof(trade->gift_weights));
    for(size_t i=0;i<count;i++)
        if(gifts[i].item_id>=0 && gifts[i].item_id<380 && gifts[i].weight>0)
            trade->gift_weights[gifts[i].item_id]+=(unsigned)gifts[i].weight;
}
void port_generated_set_lynn_gifts(const PortItemWeight *gifts,size_t count,int seed,PortLynnTrade *trade){
    installed_lynn_trade=trade;active_trader=0;
    lynn_rng=(uint32_t)seed^0x685aced1u;
    if(!lynn_rng)lynn_rng=1;
    port_generated_set_trade_pool(trade,gifts,count);
}
int port_generated_is_lynn(int map,int type_id,int spawn_id){
    if(!generated_visit_active || map!=installed_donor)return 0;
    if(type_id==108&&spawn_id==250&&story_npc)return 1;
    if(slot_trades_active){int slot=254-spawn_id;return slot>=0&&slot<4&&slot_trades[slot]&&slot_characters[slot]==type_id;}
    if(type_id==104 && spawn_id==254 && installed_lynn_trade){return 1;}
    if(type_id==113 && spawn_id==253 && extra_trades[0]){return 1;}
    if(type_id==109 && spawn_id==252 && extra_trades[1]){return 1;}
    if(type_id==128 && spawn_id==251 && extra_trades[2]){return 1;}
    return 0;
}
void port_generated_crystal_weights(const uint8_t quantities[380],const uint8_t spells[6][5],int weights[7]){
    static const int progression[]={81,27,9,3,1,0};
    weights[0]=1;
    for(int element=0;element<6;element++){
        int acquired=quantities[71+element]+quantities[77+element];
        for(int slot=0;slot<5;slot++)acquired+=spells[element][slot]!=0;
        weights[element+1]=progression[acquired<5?acquired:5];
        if(weights[element+1])weights[0]=0;
    }
}
int port_generated_pick_lynn_gift(const uint8_t quantities[380],const uint8_t spells[6][5]){
    if(!generated_visit_active || !current_trade() || current_trade()->completed)return -1;
    PortLynnTrade *trade=current_trade();
    if(trade->terms.trade_system==3){
        int original=trade->terms.original_item,replacement=trade->terms.replacement_item;
        if(!quantities||original<0||original>=380||replacement<0||replacement>=380||original==replacement||
           quantities[original]<=(original==trade->terms.payment))return -1;
        return replacement;
    }
    if(trade->terms.trade_system==2 && !quantities)return -1;
    if(trade->reserved_gift_plus_one){
        int gift=trade->reserved_gift_plus_one-1;
        if(trade->terms.trade_system!=2 || !quantities[gift])return gift;
        trade->reserved_gift_plus_one=0;
    }
    memcpy(lynn_gift_weights,trade->gift_weights,sizeof(lynn_gift_weights));
    if(trade->terms.trade_system==2)
        for(int id=0;id<380;id++)if(quantities[id])lynn_gift_weights[id]=0;
    if(current_trade()->terms.trade_system==1){
        if(!quantities||!spells)return -1;
        int weights[7];
        port_generated_crystal_weights(quantities,spells,weights);
        memset(lynn_gift_weights,0,sizeof(lynn_gift_weights));
        lynn_total_weight=0;
        for(int i=0;i<7;i++){
            lynn_gift_weights[70+i]=(unsigned)weights[i];
            lynn_total_weight+=(unsigned)weights[i];
        }
    }
    lynn_total_weight=0;
    for(int id=0;id<380;id++)lynn_total_weight+=lynn_gift_weights[id];
    if(!lynn_total_weight)return -1;
    uint64_t roll=(uint64_t)enemy_random(&lynn_rng)<<32;
    roll=(roll|enemy_random(&lynn_rng))%lynn_total_weight;
    for(int id=0;id<380;id++){
        if(roll<lynn_gift_weights[id]){
            current_trade()->reserved_gift_plus_one=id+1;
            return id;
        }
        roll-=lynn_gift_weights[id];
    }
    return -1;
}
static int generated_exp_multiplier=-1,generated_max_mp_multiplier;
static int generated_durability_multiplier=-1,generated_destructible_equipment;
static int generated_durability_reduction_multiplier;
static int generated_durability_decay_step=-1;
static int generated_abrasive_wear;
static int generated_adjusted_wear_thresholds;
void port_generated_set_adjusted_wear_thresholds(int enabled){generated_adjusted_wear_thresholds=!!enabled;}
int port_generated_weapon_wear_threshold(int original){
    return generated_visit_active&&generated_adjusted_wear_thresholds?original/3+10:original;
}
void port_generated_set_abrasive_wear(int enabled){generated_abrasive_wear=!!enabled;}
int port_generated_enemy_hit_wear(float damage_percent){
    if(damage_percent<=0)return 4;
    int base=damage_percent<10.0f?2:damage_percent<100.0f?1:0;
    return base+(generated_visit_active&&generated_abrasive_wear?1:0);
}
void port_generated_set_durability_decay_step(int step){
    generated_durability_decay_step=step>=0&&step<=20?step:-1;
}
int port_generated_scale_equipment_stat(int value,int durability){
    int step=generated_visit_active?generated_durability_decay_step:-1;
    if(step<0)return (int)((int64_t)value*durability/100);
    if(durability<0)durability=0;if(durability>100)durability=100;
    return (int)((int64_t)value*(2000-(100-durability)*step)/2000);
}
static int generated_reduced_weapon_thresholds,generated_reduced_magic_thresholds;
static int generated_earth_stone_repair_mode;
void port_generated_set_earth_stone_repair_mode(int enabled){generated_earth_stone_repair_mode=!!enabled;}
int port_generated_earth_stone_repair_mode(void){return generated_visit_active&&generated_earth_stone_repair_mode;}
void port_generated_set_level_threshold_modifiers(int weapon,int magic){
    generated_reduced_weapon_thresholds=!!weapon;
    generated_reduced_magic_thresholds=!!magic;
}
int port_generated_reduced_weapon_thresholds(void){
    return generated_visit_active&&generated_reduced_weapon_thresholds;
}
int port_generated_reduced_magic_thresholds(void){
    return generated_visit_active&&generated_reduced_magic_thresholds;
}
void port_generated_set_durability_reduction_multiplier(int multiplier){
    generated_durability_reduction_multiplier=multiplier>=1&&multiplier<=10?multiplier:0;
}
int port_generated_durability_reduction_multiplier(void){
    return generated_visit_active?generated_durability_reduction_multiplier:0;
}
static int generated_recovery_step=-1,generated_ancient_water;
static int generated_ancient_base_hp=50,generated_ancient_base_mp=30;
static int generated_ancient_bonus_hp=5,generated_ancient_bonus_mp=3,generated_prevent_regen;
void port_generated_set_recovery_modifiers(int recovery_step,int ancient_water,int base_hp,int base_mp,
                                          int bonus_hp,int bonus_mp,int prevent_regen){
    generated_recovery_step=recovery_step>=0&&recovery_step<=20?recovery_step:-1;
    generated_ancient_water=!!ancient_water;
    generated_ancient_base_hp=base_hp>=0&&base_hp<=999?base_hp:50;
    generated_ancient_base_mp=base_mp>=0&&base_mp<=999?base_mp:30;
    generated_ancient_bonus_hp=bonus_hp>=0&&bonus_hp<=10?bonus_hp:5;
    generated_ancient_bonus_mp=bonus_mp>=0&&bonus_mp<=10?bonus_mp:3;
    generated_prevent_regen=!!prevent_regen;
}
int port_generated_recovery_step(void){return generated_visit_active?generated_recovery_step:-1;}
int port_generated_ancient_water(void){return generated_visit_active&&generated_ancient_water;}
int port_generated_ancient_base_hp(void){return generated_ancient_base_hp;}
int port_generated_ancient_base_mp(void){return generated_ancient_base_mp;}
int port_generated_ancient_bonus_hp(void){return generated_ancient_bonus_hp;}
int port_generated_ancient_bonus_mp(void){return generated_ancient_bonus_mp;}
int port_generated_prevent_regen(void){return generated_visit_active&&generated_prevent_regen;}
int port_generated_scale_recovery(int amount){
    int step=port_generated_recovery_step();
    if(step<0||amount<=0)return amount;
    return (amount*step+19)/20;
}
void port_generated_set_durability_modifiers(int damage_multiplier,int destructible){
    generated_durability_multiplier=damage_multiplier>=0&&damage_multiplier<=10?damage_multiplier:-1;
    generated_destructible_equipment=!!destructible;
}
int port_generated_durability_damage_multiplier(void){
    return generated_visit_active?generated_durability_multiplier:-1;
}
int port_generated_destructible_equipment(void){
    return generated_visit_active&&generated_destructible_equipment;
}
void port_generated_set_modifiers(int exp_multiplier,int max_mp_multiplier){
    generated_exp_multiplier=exp_multiplier>=0&&exp_multiplier<=10?exp_multiplier:-1;
    generated_max_mp_multiplier=max_mp_multiplier>=1&&max_mp_multiplier<=10?max_mp_multiplier:0;
}
int port_generated_exp_multiplier(void){
    return generated_visit_active?generated_exp_multiplier:-1;
}
int port_generated_max_mp_multiplier(void){
    return generated_visit_active?generated_max_mp_multiplier:0;
}
static uint8_t generated_spawn_deaths[128];
static uint8_t generated_object_states[512];
static int generated_trigger_items[256];
int port_generated_object_state(int map,int entry){
    if(!generated_visit_active||map!=installed_donor||entry<0||entry>=512)return -1;
    return generated_object_states[entry];
}
int port_generated_set_object_bit(int map,int entry,int bit,int value){
    if(port_generated_object_state(map,entry)<0||bit<0||bit>=4)return 0;
    unsigned mask=1u<<bit;
    generated_object_states[entry]=(generated_object_states[entry]&~mask)|(value?mask:0);
    return 1;
}
int port_generated_trigger_item(int map,int id,int item){
    if(!generated_visit_active||map!=installed_donor||id<0||id>=256)return -1;
    if(item>=0)generated_trigger_items[id]=item;
    return generated_trigger_items[id];
}
static uint8_t generated_dropped_items[16*0x14];
void *port_generated_drop_records(int map){
    return generated_visit_active&&map==installed_donor?generated_dropped_items:NULL;
}
int port_generated_is_prize_drop(int map,int item){
    return generated_visit_active&&map==installed_donor&&item==installed_prize_item;
}
int port_generated_spawn_death_count(int map,int entry){
    if(!generated_visit_active||map!=installed_donor||entry<0||entry>=128)return -1;
    return generated_spawn_deaths[entry];
}
int port_generated_count_spawn_death(int map,int entry){
    if(!generated_visit_active||map!=installed_donor||entry<0||entry>=128)return 0;
    if(generated_spawn_deaths[entry]<15)generated_spawn_deaths[entry]++;
    return 1;
}
int port_generated_install_image(int donor_map,uint8_t *image,size_t length){
    if(!image||length<0x17C0||donor_map<0||donor_map>127)return 0;
    /* Quick teleport clears both map slots and reloads the destination with
       Map_LoadAtOnce. It has the full 0xA80000-byte file arena and 0x200000
       work arena, not the half-size slots of neighbour streaming. Each
       record needs 0x1C0 + 0x80 + 5 work bytes; reserve ample headroom. */
    size_t records=(size_t)image[0x3C]|(size_t)image[0x3D]<<8;
    size_t rounded=(length+0x3FFFF)&~(size_t)0x3FFFF;
    if(!records||records>3000||rounded>0xA80000)return 0;
    free(installed_image);installed_image=image;installed_length=length;installed_donor=donor_map;
    installed_prize_item=pending_prize_item;
    generated_exp_multiplier=-1;generated_max_mp_multiplier=0;
    generated_durability_multiplier=-1;generated_destructible_equipment=0;
    generated_durability_reduction_multiplier=0;generated_durability_decay_step=-1;generated_abrasive_wear=0;generated_adjusted_wear_thresholds=0;
    generated_reduced_weapon_thresholds=0;generated_reduced_magic_thresholds=0;
    generated_earth_stone_repair_mode=0;
    generated_recovery_step=-1;generated_ancient_water=0;generated_prevent_regen=0;
    generated_visit_active=0;exit_enabled=0;exit_latched=0;
    installed_lynn_trade=NULL;story_npc=NULL;extra_trades[0]=extra_trades[1]=extra_trades[2]=NULL;active_trader=0;slot_trades_active=0;memset(slot_trades,0,sizeof(slot_trades));
    lynn_total_weight=0;
    memset(generated_spawn_deaths,0,sizeof(generated_spawn_deaths));
    memset(generated_object_states,4,sizeof(generated_object_states));
    memset(generated_trigger_items,0,sizeof(generated_trigger_items));
    memset(generated_dropped_items,0,sizeof(generated_dropped_items));
    return 1;
}
int port_generated_copy_map(int map,void *target,size_t capacity){
    if(!target||map!=installed_donor||!installed_image||installed_length>capacity)return 0;
    memcpy(target,installed_image,installed_length);
    generated_visit_active=1;
    return (int)installed_length;
}
void port_generated_clear_image(void){
    free(installed_image);installed_image=NULL;installed_length=0;installed_donor=-1;
    installed_prize_item=-1;
    generated_exp_multiplier=-1;generated_max_mp_multiplier=0;
    generated_durability_multiplier=-1;generated_destructible_equipment=0;
    generated_durability_reduction_multiplier=0;generated_durability_decay_step=-1;generated_abrasive_wear=0;generated_adjusted_wear_thresholds=0;
    generated_reduced_weapon_thresholds=0;generated_reduced_magic_thresholds=0;
    generated_earth_stone_repair_mode=0;
    generated_recovery_step=-1;generated_ancient_water=0;generated_prevent_regen=0;
    generated_visit_active=0;exit_enabled=0;exit_latched=0;
    installed_lynn_trade=NULL;story_npc=NULL;extra_trades[0]=extra_trades[1]=extra_trades[2]=NULL;active_trader=0;slot_trades_active=0;memset(slot_trades,0,sizeof(slot_trades));
    lynn_total_weight=0;
    memset(generated_spawn_deaths,0,sizeof(generated_spawn_deaths));
    memset(generated_object_states,4,sizeof(generated_object_states));
    memset(generated_trigger_items,0,sizeof(generated_trigger_items));
    memset(generated_dropped_items,0,sizeof(generated_dropped_items));
}
static int add_section(size_t *cursor,size_t bytes){
    if(bytes>0x7fffffffu||*cursor>0x7fffffffu-bytes-15)return 0;
    *cursor=(*cursor+bytes+15)&~(size_t)15;
    return 1;
}
static int trimming_headers_read(int donor,const GeneratedWallTrimmings *trim,
    const unsigned models[4],const uint8_t wall[0x90],uint8_t headers[4][0x90]){
    for(int i=0;i<4;i++){
        memcpy(headers[i],wall,0x90);
        if(trim&&(i==3?trim->beam_enabled:trim->trim[i].enabled)&&(!models||
           !port_generated_model_donor_read(donor,models[i],models[i],headers[i],headers[i])))return 0;
    }
    return 1;
}
static int blend_headers_read(int donor,const unsigned models[6],
    const PortSurfaceNoise *noise,uint8_t headers[6][0x90]){
    for(int i=0;i<6;i++)if(noise->blend_enabled[i]&&
        !port_generated_model_donor_read(donor,models[i],models[i],headers[i],headers[i]))return 0;
    return 1;
}
static int zone_headers_read(int donor,const GeneratedGeometry *geometry,
    const unsigned primary_models[13],const unsigned blend_models[13],
    const PortSurfaceNoise *noise,const uint8_t wall[0x90],
    uint8_t primary[13][0x90],uint8_t blend[13][0x90]){
    int used[13]={0};
    for(size_t i=0;i<geometry->count;i++){
        const GeneratedSurface *s=&geometry->surfaces[i];
        int kind=s->kind==GENERATED_BEAM?6:(s->zone==2?7:0)+
            (s->kind==GENERATED_DADO?5:s->kind==GENERATED_RAIL?4:
             s->kind==GENERATED_CORNICE?3:s->kind);
        if(kind<0||kind>=13)return 0;
        used[kind]=1;
    }
    for(int i=0;i<13;i++){
        memcpy(primary[i],wall,0x90);
        memcpy(blend[i],wall,0x90);
        if(used[i]&&!port_generated_model_donor_read(donor,primary_models[i],primary_models[i],
                primary[i],primary[i]))return 0;
        if(used[i]&&blend_models&&noise&&noise->blend_enabled[i]&&
           !port_generated_model_donor_read(donor,blend_models[i],blend_models[i],
                blend[i],blend[i]))return 0;
    }
    return 1;
}
int port_generated_map_image_build(const FloorPlan *plan,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   uint8_t **image,size_t *length){
    return port_generated_map_image_build_override(plan,donor_map,floor_model,wall_model,
                                                    spawn_x,spawn_y,wall_height,NULL,image,length);
}
int port_generated_map_image_build_override(const FloorPlan *plan,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length){
    return port_generated_map_image_build_smoothed(plan,NULL,donor_map,floor_model,wall_model,
        spawn_x,spawn_y,wall_height,atmosphere,image,length);
}
int port_generated_map_image_build_smoothed(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length){
    return port_generated_map_image_build_ceiling(plan,cuts,donor_map,floor_model,wall_model,
        0,floor_model,spawn_x,spawn_y,wall_height,atmosphere,image,length);
}
int port_generated_map_image_build_ceiling(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int ceiling_enabled,unsigned ceiling_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length){
    return port_generated_map_image_build_trimmings(plan,cuts,donor_map,floor_model,wall_model,
        ceiling_enabled,ceiling_model,NULL,NULL,spawn_x,spawn_y,wall_height,atmosphere,image,length);
}
int port_generated_map_image_build_trimmings(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    int spawn_x,int spawn_y,float wall_height,const PortAtmosphereOverride *atmosphere,
    uint8_t **image,size_t *length){
    return port_generated_map_image_build_noise(plan,cuts,donor_map,floor_model,wall_model,
        ceiling_enabled,ceiling_model,trimmings,trim_models,NULL,spawn_x,spawn_y,wall_height,
        atmosphere,image,length);
}
int port_generated_map_image_build_noise(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    const PortSurfaceNoise *noise,int spawn_x,int spawn_y,float wall_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length){
    return port_generated_map_image_build_blend(plan,cuts,donor_map,floor_model,wall_model,
        ceiling_enabled,ceiling_model,trimmings,trim_models,NULL,noise,spawn_x,spawn_y,
        wall_height,atmosphere,image,length);
}
int port_generated_map_image_build_blend(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    const unsigned set_b_models[6],const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float wall_height,const PortAtmosphereOverride *atmosphere,
    uint8_t **image,size_t *length){
    return port_generated_map_image_build_zones(plan,cuts,NULL,donor_map,floor_model,wall_model,
        ceiling_enabled,ceiling_model,trimmings,trim_models,set_b_models,noise,
        spawn_x,spawn_y,wall_height,wall_height,atmosphere,image,length);
}
static int map_image_build_zones_impl(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,unsigned floor_model,unsigned wall_model,
    int ceiling_enabled,unsigned ceiling_model,const GeneratedWallTrimmings *trimmings,
    const unsigned trim_models[4],const unsigned set_b_models[6],const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length,
    const unsigned primary_models[13],const unsigned blend_models[13],
    const PortEnemySpawnOptions *enemies,const PortItemSpawnOptions *items){
    GeneratedWallTrimmings door_trimmings;
    if(trimmings&&items&&items->prefabs){
        door_trimmings=*trimmings;
        door_trimmings.door_gaps=items->prefabs->door_gaps;
        door_trimmings.door_gap_count=items->prefabs->door_gap_count;
        trimmings=&door_trimmings;
    }
    PortSurfaceNoise roof_noise;
    if(noise){
        roof_noise=*noise;roof_noise.ceiling_open_top=!ceiling_enabled;
        roof_noise.ceiling_zone_height[0]=chamber_height;roof_noise.ceiling_zone_height[1]=corridor_height;
        noise=&roof_noise;
    }
    GeneratedGeometry geometry={0};GeneratedVertex *anchors=NULL;
    PortGeneratedEnvironment environment={0};PortGeneratedMapLayout layout={0};
    uint8_t floor_header[0x90],wall_header[0x90],ceiling_header[0x90],sky_record[0x80];
    uint8_t trim_headers[4][0x90];
    uint8_t set_b_headers[6][0x90];
    uint8_t zone_primary[13][0x90],zone_blend[13][0x90];
    int detailed[6]={0};
    uint8_t *models=NULL,*collision=NULL,*packets=NULL,*sound=NULL,*script=NULL,*out=NULL,*sky_model=NULL,*prize_model=NULL;
    size_t model_bytes=0,collision_bytes=0,packet_bytes=0,sound_bytes=0,script_bytes=0,sky_bytes=0;
    size_t cursor,record_bytes,prize_bytes=0;
    uint16_t prize_kind=0;
    PortEnemyPlacement placements[128];int placement_count=0,prize_index=-1;
    PortItemPlacement item_placements[16];int item_count=0;
    uint8_t *item_models[16]={0};size_t item_model_bytes[16]={0};
    uint16_t item_model_kinds[16]={0};int item_model_count=0;
    if(!image||!length)return 0;
    *image=NULL;*length=0;
    if(noise)for(int i=0;i<6;i++){
        int category[6]={0,1,2,5,4,3};
        detailed[i]=noise->blend_enabled[primary_models?category[i]:i]||
            noise->uv_enabled[primary_models?category[i]:i]||
            noise->boundary_enabled[primary_models?category[i]:i];
        if(primary_models)detailed[i]|=noise->blend_enabled[category[i]+7]||
            noise->uv_enabled[category[i]+7]||noise->boundary_enabled[category[i]+7];
    }
    if(noise&&(noise->ceiling_style[0]||noise->ceiling_style[1]))detailed[2]=1;
    WallSplineOptions spline_options={0};
    if(noise)for(int z=0;z<2;z++){
        spline_options.enabled[z]=noise->spline_enabled[z]&&(z?noise->corridor_cave_start:noise->cave_start)>0;
        spline_options.min_pull[z]=noise->spline_min_pull[z];spline_options.max_pull[z]=noise->spline_max_pull[z];
        spline_options.resolution[z]=noise->spline_resolution[z]>0?noise->spline_resolution[z]:1;
    }
    if(noise)spline_options.seed=noise->cave_seed;
    if(!plan||!plan->cells||!isfinite(chamber_height)||chamber_height<256.0f||chamber_height>8192.0f||
       !isfinite(corridor_height)||corridor_height<256.0f||corridor_height>8192.0f||
       spawn_x<0||spawn_y<0||spawn_x>=plan->width||spawn_y>=plan->height||
       plan->cells[(size_t)spawn_y*plan->width+spawn_x]!=1||
       !port_generated_environment_read(donor_map,&environment)||
       !generated_geometry_build_trimmings_zones(plan,cuts,zones,GENERATED_FLOOR_Y,
                        chamber_height,corridor_height,ceiling_enabled,trimmings,&geometry)||
       !wall_spline_apply(&geometry,&spline_options)||
       !generated_geometry_split_visual_surfaces(&geometry,detailed)||
       geometry.count>65535||
       !port_generated_model_donor_read(donor_map,floor_model,wall_model,floor_header,wall_header)||
       (!primary_models&&!trimming_headers_read(donor_map,trimmings,trim_models,wall_header,trim_headers))||
       (!primary_models&&set_b_models&&noise&&
        !blend_headers_read(donor_map,set_b_models,noise,set_b_headers))||
       ((ceiling_enabled||zones)&&!port_generated_model_donor_read(donor_map,ceiling_model,ceiling_model,
                                                          ceiling_header,ceiling_header))||
       (primary_models&&!(items&&items->material_primary)&&!zone_headers_read(donor_map,&geometry,primary_models,blend_models,noise,
                                           wall_header,zone_primary,zone_blend))||
       (items&&items->material_primary&&
        (memcpy(zone_primary,items->material_primary,sizeof(zone_primary)),
         memcpy(zone_blend,items->material_blend,sizeof(zone_blend)),0))||
       !(primary_models?
         port_generated_models_write_zone_materials(&geometry,zone_primary,
             blend_models?zone_blend:NULL,noise,&models,&model_bytes,&anchors):
         port_generated_models_write_blend(&geometry,floor_header,wall_header,
             (ceiling_enabled||zones)?ceiling_header:floor_header,trim_headers,
             set_b_models?set_b_headers:NULL,noise,&models,&model_bytes,&anchors))||
       !port_generated_collision_section(&geometry,&collision,&collision_bytes)||
       !port_generated_packets_from_disc(donor_map,&packets,&packet_bytes)||
       !port_generated_spawn_script_section(plan,spawn_x,spawn_y,-1,&script,&script_bytes))goto done;
    if(items&&items->material_packets){
        uint8_t *replacement=malloc(items->material_packet_bytes);
        if(!replacement)goto done;
        memcpy(replacement,items->material_packets,items->material_packet_bytes);
        free(packets);packets=replacement;packet_bytes=items->material_packet_bytes;
    }
    if(atmosphere){
        if(atmosphere->fog_distance){
            int cells=atmosphere->fog_distance_cells;
            if(cells<1||cells>512)goto done;
            /* ScriptCmd_SetMapFog stores the distance-dependent coefficient at
               +0x0c. Scaling it moves both near and far fog distances while
               retaining the donor's fog endpoints and +0x08 coefficient. */
            for(int i=0;i<32;i++){
                uint8_t *block=environment.fog_blocks[i];
                uint32_t bits=(uint32_t)block[0x0c]|(uint32_t)block[0x0d]<<8|
                              (uint32_t)block[0x0e]<<16|(uint32_t)block[0x0f]<<24;
                float coefficient;memcpy(&coefficient,&bits,sizeof(coefficient));
                coefficient*=cells/16.0f;
                if(!isfinite(coefficient))goto done;
                wf(block+0x0c,coefficient);
            }
        }
        if(atmosphere->fog){
            memcpy(environment.header+0x50,atmosphere->fog_rgb,3);
            for(int i=0;i<32;i++){
                /* FOGCOL is packed as R | G<<8 | B<<16 at block +0x10. */
                memcpy(environment.fog_blocks[i]+0x10,atmosphere->fog_rgb,3);
            }
        }
        if(atmosphere->lighting){
            for(int i=0;i<32;i++)for(int light=0;light<4;light++)
                for(int channel=0;channel<3;channel++){
                    float color=atmosphere->light_rgb[light][channel];
                    if(!isfinite(color)||color<0.0f||color>1.0f)goto done;
                    wf(environment.light_blocks[i]+0x40+light*16+channel*4,color);
                }
        }
        /* A fluid can have several scroll layers writing the same target.
           Treat each distinct active target as one fluid, preserving layers. */
        uint16_t targets[2]={0,0};
        int target_count=0;
        for(int i=0;i<16;i++){
            uint8_t *draw=environment.scroll_draw_textures+i*0x28;
            uint8_t *copy=environment.scroll_copy_textures+i*0x0c;
            uint16_t target=(uint16_t)(draw[0x1a]|(uint16_t)draw[0x1b]<<8);
            if(!target)continue;
            int fluid=0;
            while(fluid<target_count && targets[fluid]!=target)fluid++;
            if(fluid==target_count){
                if(target_count==2)continue;
                targets[target_count++]=target;
            }
            if(atmosphere->fluid[fluid].color)
                memcpy(draw+0x1c,atmosphere->fluid[fluid].rgb,3);
            if(atmosphere->fluid[fluid].alpha_enabled)
                draw[0x1f]=atmosphere->fluid[fluid].alpha;
            if(atmosphere->fluid[fluid].motion){
                int x=atmosphere->fluid[fluid].speed_x,y=atmosphere->fluid[fluid].speed_y;
                if(x<-128||x>127||y<-128||y>127)goto done;
                if(copy[0]||copy[1]){
                    copy[8]=(uint8_t)(int8_t)x;
                    copy[9]=(uint8_t)(int8_t)y;
                }
                w16(draw+0x24,(uint16_t)(int16_t)x);
                w16(draw+0x26,(uint16_t)(int16_t)y);
            }
        }
        if(atmosphere->music){
            if(atmosphere->music_id<-1||atmosphere->music_id>127)goto done;
            environment.header[0x70]=(uint8_t)(int8_t)atmosphere->music_id;
        }
    }
    /* Keep the donor backdrop metadata; the ceiling occludes it in the room. */
    if(port_generated_sky_from_disc(donor_map,sky_record,&sky_model,&sky_bytes)){
        if(geometry.count>=65535)goto done;
        layout.extra_record_count=1;
    }
    const int trader_cell=items?items->trader_cell:0;
    int trader_cells[5]={trader_cell,items?items->extra_trader_cells[0]:0,items?items->extra_trader_cells[1]:0,items?items->extra_trader_cells[2]:0,items?items->story_cell:0};
    int trader_count=0;
    for(int n=0;n<5;n++)if(trader_cells[n]){
        int cell=trader_cells[n]-1;
        if(cell<0 || cell>=plan->width*plan->height || plan->cells[cell]!=1 || trader_wall(plan,cuts,cell)<0)goto done;
        for(int j=0;j<n;j++)if(trader_cells[j]==trader_cells[n])goto done;
        trader_count++;
    }
    if(enemies){
        if(enemies->prize_item<0||enemies->prize_item>65534)goto done;
        placement_count=port_generated_enemy_placements(plan,zones,spawn_x,spawn_y,
            enemies,placements,128);
        if(placement_count<0)goto done;
        /* Legacy enemy-only calls assign the prize to the closest spawn.
           Item Spawn calls choose a random enemy independently below. */
        int nearest=INT32_MAX;
        for(int i=0;i<placement_count;i++){
            int dx=placements[i].x-spawn_x,dz=placements[i].y-spawn_y;
            int distance=dx*dx+dz*dz;
            if(!placements[i].cannot_drop_items&&distance<nearest){nearest=distance;prize_index=i;}
        }
        if(prize_index>=0&&!items&&!prize_model_from_disc(enemies->prize_item,
            &prize_kind,&prize_model,&prize_bytes))goto done;
    }
    if(placement_count>128-trader_count)placement_count=128-trader_count;
    layout.enemy_spawn_count=(uint16_t)(placement_count+trader_count);
    if(items){
        item_count=port_generated_item_placements(plan,zones,placements,placement_count,items,item_placements);
        if(item_count<0)goto done;
        for(int i=0;i<item_count;i++){
            uint16_t kind;uint8_t *blob=NULL;size_t bytes=0;
            if(!prize_model_from_disc(item_placements[i].item_id,&kind,&blob,&bytes))goto done;
            int found=0;
            for(int k=0;k<item_model_count;k++)if(item_model_kinds[k]==kind)found=1;
            if(found)free(blob);
            else{
                item_model_kinds[item_model_count]=kind;
                item_models[item_model_count]=blob;item_model_bytes[item_model_count++]=bytes;
            }
            if(item_placements[i].enemy_index<0)layout.item_count++;
        }
    }
    /* The culling path reads the current floor's 0x40-byte flag block before
       linking any record into its draw list. Every generated record is visible
       from the sole generated entry region. */
    const PortPrefabImage *prefabs=items?items->prefabs:NULL;
    if(prefabs){
        if(prefabs->count>128 || (prefabs->count&&!prefabs->placements))goto done;
        layout.object_count=prefabs->count;
        layout.plain_object_model_count=prefabs->plain_count;
        layout.skinned_object_model_count=prefabs->skinned_count;
        layout.object_collision_count=prefabs->collision_count;
        layout.object_motion_count=prefabs->motion_count;
    }
    layout.flag_block_count=1;
    record_bytes=(geometry.count+layout.extra_record_count)*0x80+0x40;
    /* fixed header, fog/light, scroll tables, records, origins, and the
       mandatory item model and group tables after the zero-count sections. */
    cursor=0x17C0;
    if(!add_section(&cursor,record_bytes+0x200+(size_t)layout.object_count*0x80+0x40+0x40+(size_t)layout.enemy_spawn_count*0x60+
                    (size_t)layout.item_count*0x40))goto done;
    uint32_t prize_offset=(uint32_t)cursor;
    if(prize_bytes&&!add_section(&cursor,prize_bytes))goto done;
    for(int k=0;k<item_model_count;k++)if(!add_section(&cursor,item_model_bytes[k]))goto done;
    layout.model_offset=(uint32_t)cursor;
    if(!add_section(&cursor,model_bytes+sky_bytes))goto done;
    layout.collision_offset=(uint32_t)cursor;
    if(!add_section(&cursor,collision_bytes))goto done;
    if(prefabs){
        layout.object_model_offset=(uint32_t)cursor;
        if(!add_section(&cursor,prefabs->plain_bytes))goto done;
        layout.skinned_object_model_offset=(uint32_t)cursor;
        if(!add_section(&cursor,prefabs->skinned_bytes))goto done;
        layout.object_collision_offset=(uint32_t)cursor;
        if(!add_section(&cursor,prefabs->collision_bytes))goto done;
        layout.object_motion_offset=(uint32_t)cursor;
        if(!add_section(&cursor,prefabs->motion_bytes))goto done;
    }
    layout.script_offset=(uint32_t)cursor;
    if(!add_section(&cursor,script_bytes))goto done;
    layout.packet_offset=(uint32_t)cursor;
    if(!add_section(&cursor,packet_bytes))goto done;
    layout.sound_offset=(uint32_t)cursor;
    if(!port_generated_sound_from_disc(donor_map,layout.sound_offset,&sound,&sound_bytes)||
       !add_section(&cursor,sound_bytes))goto done;
    layout.image_bytes=(uint32_t)cursor;
    layout.model_count=(uint16_t)(geometry.count+layout.extra_record_count);
    out=calloc(cursor,1);
    if(!out||!port_generated_header_build(out,plan,&geometry,spawn_x,spawn_y,&environment,&layout))goto done;
    if(prefabs){
        if(prefabs->plain_bytes)memcpy(out+layout.object_model_offset,prefabs->plain_models,prefabs->plain_bytes);
        if(prefabs->skinned_bytes)memcpy(out+layout.skinned_object_model_offset,prefabs->skinned_models,prefabs->skinned_bytes);
        if(prefabs->collision_bytes)memcpy(out+layout.object_collision_offset,prefabs->collisions,prefabs->collision_bytes);
        if(prefabs->motion_bytes)memcpy(out+layout.object_motion_offset,prefabs->motions,prefabs->motion_bytes);
    }
    if(prize_bytes){
        w32(out+0x20,prize_offset);
        memcpy(out+prize_offset,prize_model,prize_bytes);
        uint8_t *kinds=out+0x17C0+record_bytes+0x200+(size_t)layout.object_count*0x80+(size_t)layout.enemy_spawn_count*0x60;
        w16(kinds,prize_kind);
        memset(kinds+2,0xff,0x40-2);
    }
    if(items){
        uint8_t *defs=out+0x17C0+record_bytes+0x200+(size_t)layout.object_count*0x80+(size_t)layout.enemy_spawn_count*0x60;
        uint8_t *kinds=defs+(size_t)layout.item_count*0x40;
        uint32_t offset=prize_offset+(uint32_t)prize_bytes;
        w32(out+0x20,offset);
        for(int k=0;k<item_model_count;k++){
            w16(kinds+k*2,item_model_kinds[k]);
            memcpy(out+offset,item_models[k],item_model_bytes[k]);
            offset+=(uint32_t)item_model_bytes[k];
        }
        memset(kinds+item_model_count*2,0xff,0x40-item_model_count*2);
        memset(kinds+0x40,100,16);
        int fixed=0;
        for(int i=0;i<item_count;i++)if(item_placements[i].enemy_index<0){
            const PortItemPlacement *p=&item_placements[i];
            uint8_t *r=defs+(size_t)fixed*0x40;
            wf(r,(p->x+0.5f)*GENERATED_CELL_SIZE);
            wf(r+4,GENERATED_FLOOR_Y-16);
            wf(r+8,(p->y+0.5f)*GENERATED_CELL_SIZE);
            wf(r+0x20,1);wf(r+0x24,1);wf(r+0x28,1);
            w16(r+0x30,(unsigned)p->item_id);
            r[0x36]=0;r[0x37]=100;r[0x38]=0;r[0x3f]=(uint8_t)fixed;
            fixed++;
        }
    }
    if(atmosphere&&atmosphere->draw_distance_cells){
        if(atmosphere->draw_distance_cells<1||atmosphere->draw_distance_cells>512)goto done;
        wf(out+0x7C,(float)atmosphere->draw_distance_cells*GENERATED_CELL_SIZE);
    }
    memcpy(out+0x80,environment.fog_blocks,sizeof(environment.fog_blocks));
    memcpy(out+0x480,environment.light_blocks,sizeof(environment.light_blocks));
    memcpy(out+0x1480,environment.scroll_copy_textures,sizeof(environment.scroll_copy_textures));
    memcpy(out+0x1540,environment.scroll_draw_textures,sizeof(environment.scroll_draw_textures));
    memset(out+0x17C0+(geometry.count+layout.extra_record_count)*0x80,0xFF,0x20);
    if(prefabs&&prefabs->count)
        memcpy(out+0x17C0+record_bytes+0x200,prefabs->placements,(size_t)prefabs->count*0x80);
    uint8_t *spawn_records=out+0x17C0+record_bytes+0x200+(size_t)layout.object_count*0x80;
    for(int order=0;order<5;order++){
        int npc=order==0?4:order-1;
        if(!trader_cells[npc])continue;
        int trader_cell=trader_cells[npc];
        int x=(trader_cell-1)%plan->width,y=(trader_cell-1)/plan->width;
        uint8_t *r=spawn_records;
        float y_adjust=items?(npc==4?items->story_y_adjust:items->npc_y_adjust[npc]):0;
        float position[3],yaw;
        if(!port_generated_npc_position(plan,cuts,trader_cell,y_adjust,position,&yaw))goto done;
        for(int axis=0;axis<3;axis++)wf(r+axis*4,position[axis]);
        wf(r+0x0c,1);wf(r+0x14,yaw);
        wf(r+0x1c,1);
        for(int offset=0x20;offset<=0x2c;offset+=4)wf(r+offset,1);
        /* East Valley's stationary LynnGenne, with generated identity and no story scripts. */
        static const int characters[]={104,113,109,128,108};
        w16(r+0x30,items&&npc<4&&items->npc_characters[npc]?items->npc_characters[npc]:characters[npc]);r[0x32]=1;r[0x34]=5;
        w16(r+0x38,0xffff);r[0x3c]=(uint8_t)(PORT_LYNN_SPAWN_ID-npc);r[0x3d]=1;r[0x3f]=0x60;
        unsigned draw_cells=atmosphere&&atmosphere->draw_distance_cells?(unsigned)atmosphere->draw_distance_cells:16;
        unsigned load_range=(draw_cells*2+8)*GENERATED_CELL_SIZE;
        if(load_range>65535)load_range=65535;
        w16(r+0x48,65535);w16(r+0x54,load_range);w16(r+0x5a,load_range);
        w16(r+0x50,load_range);r[0x52]=100;
        spawn_records+=0x60;
    }
    for(int i=0;i<placement_count;i++){
        const PortEnemyPlacement *e=&placements[i];
        uint8_t *r=spawn_records+(size_t)i*0x60;
        int draw_cells=atmosphere&&atmosphere->draw_distance_cells?
            atmosphere->draw_distance_cells:16;
        unsigned wake=(unsigned)draw_cells*GENERATED_CELL_SIZE>16384u?
            16384u:(unsigned)draw_cells*GENERATED_CELL_SIZE;
        /* Preload well beyond visibility, and use the same range for actual appearance. */
        unsigned despawn=(unsigned)(draw_cells*2+8)*GENERATED_CELL_SIZE;
        if(despawn>65535u)despawn=65535u;
        unsigned vertical=65535u;
        unsigned ceiling=(unsigned)fmaxf(chamber_height,corridor_height);
        wf(r,(e->x+0.5f)*GENERATED_CELL_SIZE);
        wf(r+4,GENERATED_FLOOR_Y-50.0f+e->y_adjust);
        wf(r+8,(e->y+0.5f)*GENERATED_CELL_SIZE);
        wf(r+0x20,1);wf(r+0x24,1);wf(r+0x28,1);
        w16(r+0x30,(unsigned)e->character_id);
        /* Use dynamic pool allocation; zero forces every enemy into the same
           fixed block. A death limit of one prevents respawning while still
           allowing the initial activation (bit 60 suppresses that too). */
        r[0x34]=5;
        r[0x3c]=(uint8_t)i;
        r[0x3d]=1;
        if(items){
            for(int j=0;j<item_count;j++)if(item_placements[j].enemy_index==i){
                w16(r+0x38,(unsigned)item_placements[j].item_id);r[0x3f]=0x40;break;
            }
        }else if(i==prize_index){w16(r+0x38,(unsigned)enemies->prize_item);r[0x3f]=0x40;}
        w16(r+0x48,vertical);
        /* EntityAi_CheckFarFromSpawn squares this u16 after promotion to
           signed int. 65535 overflows and marks every mobile enemy as far
           from its spawn forever. floor(sqrt(INT32_MAX)) is 46340. */
        w16(r+0x4c,46340);
        w16(r+0x50,despawn);r[0x52]=100;
        w16(r+0x54,wake);
        w16(r+0x56,ceiling);
        w16(r+0x5a,despawn);
    }
    if(sky_model){
        memcpy(out+0x17C0,sky_record,sizeof(sky_record));
        w16(out+0x17C0+0x30,0);
        w16(out+0x17C0+0x32,0xFFFF);
        out[0x17C0+0x38]=0;
        memcpy(out+layout.model_offset,sky_model,sky_bytes);
    }
    /* A geometry record is both drawn and collided. The model and mesh have
       matching local coordinates, translated by exactly this record position. */
    for(size_t i=0;i<geometry.count;i++){
        const GeneratedSurface *face=&geometry.surfaces[i];
        uint8_t *r=out+0x17C0+(i+layout.extra_record_count)*0x80;
        float lo[3]={face->corners[0].x,face->corners[0].y,face->corners[0].z};
        float hi[3]={lo[0],lo[1],lo[2]};
        for(int j=1;j<4;j++){
            float v[3]={face->corners[j].x,face->corners[j].y,face->corners[j].z};
            for(int a=0;a<3;a++){
                if(v[a]<lo[a])lo[a]=v[a];if(v[a]>hi[a])hi[a]=v[a];
            }
        }
        /* Bounds include the player's centre when standing above the floor. */
        if(face->kind==GENERATED_FLOOR)lo[1]-=256.0f;
        if(face->kind==GENERATED_CEILING)hi[1]+=256.0f;
        if(face->kind==GENERATED_WALL||face->kind>=GENERATED_DADO){
            lo[1]=fminf(lo[1],GENERATED_FLOOR_Y-chamber_height);
            hi[1]=fmaxf(hi[1],GENERATED_FLOOR_Y);
            lo[0]-=128.0f;hi[0]+=128.0f;
            lo[2]-=128.0f;hi[2]+=128.0f;
        }
        wf(r,anchors[i].x);wf(r+4,anchors[i].y);wf(r+8,anchors[i].z);
        wf(r+0x20,1.0f);wf(r+0x24,1.0f);wf(r+0x28,1.0f);
        w16(r+0x30,(unsigned)(i+layout.extra_record_count));
        w16(r+0x32,face->collision_enabled?(unsigned)i:0xFFFF);
        for(int a=0;a<3;a++){
            wf(r+0x40+a*4,lo[a]);wf(r+0x50+a*4,hi[a]);
            wf(r+0x60+a*4,lo[a]);wf(r+0x70+a*4,hi[a]);
        }
    }
    memcpy(out+layout.model_offset+sky_bytes,models,model_bytes);
    memcpy(out+layout.collision_offset,collision,collision_bytes);
    memcpy(out+layout.script_offset,script,script_bytes);
    memcpy(out+layout.packet_offset,packets,packet_bytes);
    memcpy(out+layout.sound_offset,sound,sound_bytes);
    *image=out;*length=cursor;out=NULL;
    pending_prize_item=-1;
    if(items){for(int i=0;i<item_count;i++)if(item_placements[i].category==0)pending_prize_item=items->prize_item;}
    else if(enemies&&prize_index>=0&&prize_index<placement_count)pending_prize_item=enemies->prize_item;
done:
    free(out);free(models);free(collision);free(packets);free(sound);free(script);free(anchors);free(sky_model);free(prize_model);
    for(int k=0;k<item_model_count;k++)free(item_models[k]);
    generated_geometry_free(&geometry);
    return *image!=NULL;
}
int port_generated_map_image_build_zones(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,unsigned floor_model,unsigned wall_model,
    int ceiling_enabled,unsigned ceiling_model,const GeneratedWallTrimmings *trimmings,
    const unsigned trim_models[4],const unsigned set_b_models[6],const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length){
    return map_image_build_zones_impl(plan,cuts,zones,donor_map,floor_model,wall_model,
        ceiling_enabled,ceiling_model,trimmings,trim_models,set_b_models,noise,
        spawn_x,spawn_y,chamber_height,corridor_height,atmosphere,image,length,NULL,NULL,NULL,NULL);
}
int port_generated_map_image_build_zone_materials(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length){
    if(!primary)return 0;
    return map_image_build_zones_impl(plan,cuts,zones,donor_map,primary[0],primary[1],
        ceiling_enabled,primary[2],trimmings,NULL,NULL,noise,spawn_x,spawn_y,
        chamber_height,corridor_height,atmosphere,image,length,primary,blend,NULL,NULL);
}
int port_generated_map_image_build_enemies(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,const PortEnemySpawnOptions *enemies,
    uint8_t **image,size_t *length){
    if(!primary)return 0;
    return map_image_build_zones_impl(plan,cuts,zones,donor_map,primary[0],primary[1],
        ceiling_enabled,primary[2],trimmings,NULL,NULL,noise,spawn_x,spawn_y,
        chamber_height,corridor_height,atmosphere,image,length,primary,blend,enemies,NULL);
}
int port_generated_map_image_build_items(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,const PortEnemySpawnOptions *enemies,
    const PortItemSpawnOptions *items,uint8_t **image,size_t *length){
    if(!primary||!enemies||!items)return 0;
    return map_image_build_zones_impl(plan,cuts,zones,donor_map,primary[0],primary[1],
        ceiling_enabled,primary[2],trimmings,NULL,NULL,noise,spawn_x,spawn_y,
        chamber_height,corridor_height,atmosphere,image,length,primary,blend,enemies,items);
}

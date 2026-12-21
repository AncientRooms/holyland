#include "core/game.h"
#include "entity/npc.h"
#include "player/player.h"
#include "input/pad.h"
#include "ui/message.h"
#include "item/item.h"
#include "map/map.h"
#include "port/platform.h"
#include "port/generated_map_image.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
extern GameStatus game_status;
extern EventRunner view_ray_status;
extern MapSlot map_slots[];
extern u8 item_counts[];
extern int current_map_slot;
extern ItemCommonDef item_common_defs[];
extern GameDefinition item_name_defs[];
void Player_UseItem(void);
static int script;
static char last_text[3072];
extern PadState pad_state;
extern u16 action_button;
extern u16 shortcut_button;
extern CameraState camera_state;
void Player_ShowLynnOffer(Entity*);
void Player_UpdateLynnDialogue(void);
void GameLoop_UpdateCamera(void);
void __real_Message_OpenBox(int,int,int,int,int,int,...);
void __wrap_Message_OpenBox(int x,int y,int f,int centre,int delay,int id,...){
    assert(centre && delay && id==MSG_ENCODED_TEXT);
    va_list ap;va_start(ap,id);const u16 *p=va_arg(ap,const u16*);
    int i=0;while(i<3071 && p[i]!=0xffff){
        last_text[i]=p[i]==0x8000?'|':(char)(p[i]-0x800+32);
        i++;
    }
    last_text[i]=0;va_end(ap);
    __real_Message_OpenBox(x,y,f,centre,delay,id,p);
}
static uint32_t packet[64000];
static int packet_qwords;
void *__wrap_Packet_Alloc(int n){assert(n<16000);packet_qwords=n;return packet;}
void __wrap_Packet_AppendToChain(void* p,int n){}
void __wrap_TextureTable_QueueAll(void *p){}
void __wrap_GsDraw_QueueTexFlush(void){}
void __wrap_Widescreen_Mark(int n){}
int __wrap_Timer_GetTicks(void){return 0;}
int __wrap_Script_Start(int id,int mode){script=id;return 1;}
static void offer(int id){game_status.bit6=1;game_status.item_to_use=id;Player_UseItem();}
static void name_item(int id,const char *s){
    u16 *t=(u16*)&item_name_defs[id];while(*s)*t++=0x800+(*s++-32);*t=0xffff;
}
static void read_line(void){
    pad_state.pressed=0;
    for(int i=0;i<4096&&!Message_BoxAwaitingDismissal();i++){
        if(i%4==0)pad_state.pressed=action_button;else pad_state.pressed=0;
        Message_Update();
    }
    assert(Message_BoxAwaitingDismissal());pad_state.pressed=0;
}
static void dismiss(void){
    read_line();pad_state.pressed=action_button;Message_Update();pad_state.pressed=0;
    for(int i=0;i<8;i++)Message_Update();
    Player_UpdateLynnDialogue();assert(game_status.player_control && !game_status.camera_mode && !Message_IsBoxOpen());
}
int main(int argc,char **argv){
    uint8_t q[380]={0},levels[6][5]={{0}};int weights[7];
    const int expected[]={81,27,9,3,1,0};
    for(int element=0;element<6;element++){
        memset(q,0,sizeof(q));memset(levels,0,sizeof(levels));
        for(int n=0;n<=5;n++){
            q[71+element]=(uint8_t)n;
            port_generated_crystal_weights(q,levels,weights);
            assert(weights[element+1]==expected[n] && weights[0]==0);
        }
        q[71+element]=1;q[77+element]=1;levels[element][3]=3;
        port_generated_crystal_weights(q,levels,weights);assert(weights[element+1]==3);
        q[71+element]=0;q[77+element]=0;
        for(int slot=0;slot<5;slot++)levels[element][slot]=(slot%3)+1;
        port_generated_crystal_weights(q,levels,weights);assert(weights[element+1]==0);
    }
    for(int element=0;element<6;element++)for(int slot=0;slot<5;slot++)levels[element][slot]=1;
    port_generated_crystal_weights(q,levels,weights);assert(weights[0]==1);
    for(int i=1;i<7;i++)assert(weights[i]==0);
    uint8_t narrow_cells[64]={0};for(int y=1;y<7;y++)narrow_cells[y*8+3]=1;
    FloorPlan narrow={8,8,narrow_cells};assert(!port_generated_trader_cell(&narrow,NULL,27));
    uint8_t room_cells[64]={0},diagonal[64];memset(diagonal,1,sizeof(diagonal));
    for(int y=1;y<7;y++)for(int x=1;x<7;x++)room_cells[y*8+x]=1;
    FloorPlan room={8,8,room_cells};assert(!port_generated_trader_cell(&room,diagonal,27));
    /* Placement samples all reachable cardinal walls rather than stopping near the entrance. */
    uint8_t spread_cells[256]={0},spread_blocked[256]={0};
    for(int y=1;y<15;y++)for(int x=1;x<15;x++)spread_cells[y*16+x]=1;
    FloorPlan spread={16,16,spread_cells};int edges[4]={0},far_count=0;
    for(uint32_t seed=0;seed<256;seed++){
        int cell=port_generated_trader_cell_seeded(&spread,NULL,34,NULL,seed);assert(cell);
        assert(cell==port_generated_trader_cell_seeded(&spread,NULL,34,NULL,seed));
        int at=cell-1,x=at%16,y=at/16;
        assert(port_generated_obstruction_safe(&spread,NULL,at,0));
        if(x==1)edges[0]++;if(x==14)edges[1]++;if(y==1)edges[2]++;if(y==14)edges[3]++;
        if(abs(x-2)+abs(y-2)>=12)far_count++;
    }
    for(int i=0;i<4;i++)assert(edges[i]>30);
    assert(far_count>100);
    for(int slot=0;slot<4;slot++){
        int cell=port_generated_trader_cell_seeded(&spread,NULL,34,spread_blocked,17u+slot);assert(cell);
        assert(!spread_blocked[cell-1]&&port_generated_obstruction_safe(&spread,spread_blocked,cell-1,0));
        spread_blocked[cell-1]=1;
    }
    int portal_entrance,portal_exit,random_away_from_west=0;
    for(int seed=0;seed<64;seed++){
        assert(port_generated_portals(&spread,NULL,seed,0,&portal_entrance,&portal_exit));
        assert(portal_entrance%16==1 && portal_entrance!=portal_exit);
        int distance=abs(portal_exit%16-portal_entrance%16)+abs(portal_exit/16-portal_entrance/16);
        for(int cell=0;cell<256;cell++)if(spread_cells[cell])
            assert(abs(cell%16-portal_entrance%16)+abs(cell/16-portal_entrance/16)<=distance);
        assert(port_generated_portals(&spread,NULL,seed,1,&portal_entrance,&portal_exit));
        assert(spread_cells[portal_entrance]&&spread_cells[portal_exit]&&portal_entrance!=portal_exit);
        random_away_from_west+=portal_entrance%16!=1;
    }
    assert(random_away_from_west>30);
    /* A winding one-cell path has a single farthest endpoint by walkable distance. */
    uint8_t winding[64]={0};
    for(int x=1;x<=6;x++)winding[8+x]=winding[24+x]=winding[40+x]=1;
    winding[2*8+6]=1;winding[4*8+1]=1;
    FloorPlan maze={8,8,winding};
    assert(port_generated_portals(&maze,NULL,41,0,&portal_entrance,&portal_exit));
    int queue[64],distance[64];for(int i=0;i<64;i++)distance[i]=-1;
    int head=0,tail=0;queue[tail++]=portal_entrance;distance[portal_entrance]=0;
    while(head<tail){int at=queue[head++];int neighbors[4]={at-8,at+8,at-1,at+1};
        for(int j=0;j<4;j++){int n=neighbors[j];if(n>=0&&n<64&&winding[n]&&distance[n]<0){distance[n]=distance[at]+1;queue[tail++]=n;}}
    }
    for(int i=0;i<64;i++)assert(distance[i]<=distance[portal_exit]);
    port_disc_open(argv[1],NULL);
    uint8_t cells[64]={0},zones[64]={0};
    for(int y=1;y<7;y++)for(int x=1;x<7;x++)cells[y*8+x]=zones[y*8+x]=1;
    FloorPlan plan={8,8,cells};
    unsigned textures[13]={0};
    PortEnemyWeight enemy={0,1};
    PortEnemySpawnOptions enemies={0};enemies.chamber=&enemy;enemies.chamber_count=1;
    enemies.count_min=enemies.count_max=2;enemies.prize_item=114;
    PortItemWeight herb={6,1};
    PortItemSpawnOptions items={0};items.chamber=&herb;items.chamber_count=1;items.chamber_probability=1;
    items.prize_item=114;
    int cell=port_generated_trader_cell(&plan,NULL,27);
    enemies.trader_cell=items.trader_cell=cell;
    assert(cell>0);
    uint8_t reserved[64]={0};reserved[cell-1]=1;
    for(int n=0;n<3;n++){
        items.extra_trader_cells[n]=port_generated_trader_cell_reserved(&plan,NULL,27,reserved);
        assert(items.extra_trader_cells[n]);reserved[items.extra_trader_cells[n]-1]=1;
    }
    enemies.reserved_cells=items.reserved_cells=reserved;
    uint8_t *image=NULL;size_t length=0;
    assert(port_generated_map_image_build_items(&plan,NULL,zones,0,textures,NULL,0,NULL,NULL,3,3,512,384,NULL,&enemies,&items,&image,&length));
    assert(image[0x42]==6 && image[0x44]==5);
    size_t start=0x17c0+(*(uint16_t*)(image+0x3c))*0x80+0x40+0x200;
    EntitySpawnInfo *sp=(EntitySpawnInfo*)(image+start);
    assert(sp[0].type_id==104 && sp[0].talk_script_id==0 && sp[0].item_script_id==0);
    assert(sp[0].type_id==104);
    assert(sp[1].type_id==113 && sp[2].type_id==109 && sp[3].type_id==128);
    for(int i=0;i<4;i++)assert(sp[i].pool_size==5 && sp[i].despawn_range==40*256 && sp[i].respawn_distance==40*256 && sp[i].respawn_chance==100);
    assert(sp[1].talk_script_id==0 && sp[2].item_script_id==0);
    int prizes=0;
    for(int j=4;j<6;j++){
        assert(sp[j].pool_size==5 && sp[j].despawn_range==40*256 && sp[j].respawn_distance==40*256 && sp[j].respawn_chance==100 && sp[j].wake_distance==16*256);
        assert(sp[j].type_id==0 && (sp[j].spawn_x!=sp[0].spawn_x || sp[j].spawn_z!=sp[0].spawn_z));
        if((sp[j].spawn_flags>>62)&1){assert((uint16_t)sp[j].spawn_flags==114);prizes++;}
    }
    assert(prizes==1);
    for(int j=0;j<5;j++){
        uint8_t *item=image+start+6*0x60+j*0x40;
        assert(*(u16*)(item+0x30)==6 && (*(float*)item!=sp[0].spawn_x || *(float*)(item+8)!=sp[0].spawn_z));
    }
    assert(port_generated_install_image(0,image,length));
    PortLynnTrade chad={0},harmurah={0},paul={0};
    chad.terms=harmurah.terms=port_generated_default_lynn_terms();
    chad.terms.trade_system=harmurah.terms.trade_system=0;
    paul.terms=port_generated_default_lynn_terms();paul.terms.payment=18;paul.terms.trade_system=2;
    strcpy(paul.terms.lines[PORT_LYNN_EMPTY],"I have nothing to give.");
    PortItemWeight vial={14,1},stone={34,1},special[11];
    for(int i=0;i<11;i++)special[i]=(PortItemWeight){184+i,1};
    port_generated_set_trade_pool(&chad,&vial,1);port_generated_set_trade_pool(&harmurah,&stone,1);
    port_generated_set_trade_pool(&paul,special,11);
    port_generated_set_extra_trades(&chad,&harmurah,&paul);
    void *visit=malloc(length);assert(port_generated_copy_map(0,visit,length));
    /* Native appearance gate: an enemy 8,000 units away should appear before approach. */
    extern EntitySpawnInfo *map_spawn_infos[];
    extern PlayerState player_state;
    int EntityAi_ShouldRespawn(Entity *);
    EntitySpawnInfo proximity_spawn={0},*saved_spawn_infos=map_spawn_infos[0];Entity proximity_actor={0};
    Vector4 saved_position=player_state.position;
    player_state.position.x=player_state.position.y=player_state.position.z=0;
    proximity_spawn.spawn_x=8000;proximity_spawn.respawn_chance=100;
    ((EntitySpawnFlags *)&proximity_spawn.spawn_flags)->bytes[5]=1;
    proximity_actor.spawn_info=&proximity_spawn;ENTITY_FLAG_BITS(&proximity_actor)->bit7=1;
    map_spawn_infos[0]=&proximity_spawn;map_slots[0].tag=0;
    proximity_spawn.respawn_distance=1800;assert(!EntityAi_ShouldRespawn(&proximity_actor));
    proximity_spawn.respawn_distance=40*256;assert(EntityAi_ShouldRespawn(&proximity_actor));
    ENTITY_FLAG_BITS(&proximity_actor)->pad8=0;
    port_generated_count_spawn_death(0,0);assert(!EntityAi_ShouldRespawn(&proximity_actor));
    map_spawn_infos[0]=saved_spawn_infos;player_state.position=saved_position;
    assert(port_generated_is_lynn(0,113,253));
    port_generated_select_trader(113);assert(port_generated_pick_lynn_gift(q,levels)==14);
    port_generated_complete_lynn_trade(14);assert(chad.completed && !harmurah.completed);
    assert(port_generated_pick_lynn_gift(q,levels)==-1);
    port_generated_select_trader(109);assert(port_generated_pick_lynn_gift(q,levels)==34);
    port_generated_complete_lynn_trade(34);assert(harmurah.completed);
    port_generated_select_trader(128);
    for(int id=184;id<=194;id++)q[id]=1;
    assert(port_generated_pick_lynn_gift(q,levels)==-1);
    q[190]=0;assert(port_generated_pick_lynn_gift(q,levels)==190);
    q[190]=1;q[191]=0;assert(port_generated_pick_lynn_gift(q,levels)==191);
    q[191]=1;assert(port_generated_pick_lynn_gift(q,levels)==-1);
    memset(q,0,sizeof(q));
    /* Each editable pool and trade selector belongs to its own NPC. */
    PortItemWeight custom={12,1};port_generated_set_trade_pool(&chad,&custom,1);chad.completed=0;chad.reserved_gift_plus_one=0;
    port_generated_select_trader(113);assert(port_generated_pick_lynn_gift(q,levels)==12);
    chad.reserved_gift_plus_one=0;port_generated_set_trade_pool(&chad,&vial,1);
    free(visit);
    PortLynnTrade map_a={0};map_a.terms=port_generated_default_lynn_terms();
    assert(map_a.terms.payment==114);
    map_a.terms.trade_system=0;map_a.terms.payment=6;
    strcpy(map_a.terms.lines[PORT_LYNN_OFFER],"Bring {offer} for {gift}.");
    strcpy(map_a.terms.lines[PORT_LYNN_SUCCESS],"Here is {gift}.");
    strcpy(map_a.terms.lines[PORT_LYNN_ALREADY_TRADED],"You got {gift}.");
    strcpy(map_a.terms.lines[PORT_LYNN_FULL],"Make room for {gift}.");
    PortItemWeight crystal={71,1}, empty={71,0};
    port_generated_set_lynn_gifts(&crystal,1,31,&map_a);
    void *copy=malloc(length);assert(port_generated_copy_map(0,copy,length));
    Entity trader={0};EntityModel model={0};trader.model=&model;trader.height=200;
    EntityParams trader_params={0};trader.params=&trader_params;trader.hit_points=100;
    trader_params.far_distance=30;trader_params.attack_range=2000;
    trader_params.flags=ENTITY_PARAMS_FLAG_LOOK_AT_PART_TURNS;
    EntitySpawnInfo trader_spawn=*sp;trader.spawn_info=&trader_spawn;map_slots[0].tag=0;
    model.position[0]=300;model.position[1]=300;model.position[2]=300;
    camera_state.position[1]=150;game_status.player_control=1;
    float dialogue_position[3];memcpy(dialogue_position,camera_state.position,sizeof(dialogue_position));
    camera_state.move_to_point[0]=777;camera_state.move_speed=1000;game_status.camera_move_enabled=1;
    shortcut_button=PAD_SELECT;action_button=PAD_CROSS;view_ray_status.facing_entity=&trader;
    name_item(6,"Herb");name_item(71,"Fire Crystal");item_counts[6]=2;
    pad_state.pressed=action_button; /* same frame as pressing Talk */
    Player_ShowLynnOffer(&trader);assert(Message_IsBoxOpen() && !game_status.player_control && game_status.camera_mode==1);
    assert(trader.state==4 && !(pad_state.pressed&action_button));
    Npc_Think(&trader,0);assert(trader.state==5);
    Npc_Think(&trader,0);assert(ENTITY_FLAG_BITS(&trader)->bit9);
    Message_Update();assert(!Message_BoxAwaitingDismissal() && packet_qwords==20);
    /* First glyph's RGBAQ alpha: native progressive fade, followed by more letters. */
    assert(packet[59]>0 && packet[59]<128);
    for(int i=0;i<8;i++)Message_Update();
    assert(packet[59]==128 && packet_qwords>20 && !Message_BoxAwaitingDismissal());
    assert(strstr(last_text,"Bring Herb for Fire Crystal.") && strstr(last_text,"Shortcut"));
    assert(!game_status.camera_move_enabled && camera_state.move_to_point[0]==777 && camera_state.move_speed==1000);
    for(int i=0;i<32;i++)GameLoop_UpdateCamera();
    assert(camera_state.yaw>0.7 && camera_state.yaw<0.9);
    assert(!memcmp(dialogue_position,camera_state.position,sizeof(dialogue_position)));
    pad_state.pressed=PAD_RIGHT;Player_UpdateLynnDialogue();assert(!map_a.completed);pad_state.pressed=0;
    dismiss();assert(trader.state==6);
    assert(game_status.camera_move_enabled==1 && camera_state.move_to_point[0]==777 && camera_state.move_speed==1000);
    Npc_Think(&trader,0);assert(trader.state==0 && !ENTITY_FLAG_BITS(&trader)->bit9);
    item_counts[71]=99;offer(6);assert(!strcmp(last_text,"Make room for Fire Crystal.") && item_counts[6]==2);
    dismiss();item_counts[71]=0;offer(6);assert(item_counts[6]==1 && item_counts[71]==1 && map_a.completed);
    assert(!strcmp(last_text,"Here is Fire Crystal."));dismiss();
    Player_ShowLynnOffer(&trader);assert(!strcmp(last_text,"You got Fire Crystal."));dismiss();
    PortLynnTrade map_b={0};map_b.terms=port_generated_default_lynn_terms();map_b.terms.trade_system=0;map_b.terms.payment=151;
    port_generated_set_lynn_gifts(&empty,1,31,&map_b);Player_ShowLynnOffer(&trader);assert(strstr(last_text,"nothing"));dismiss();
    port_generated_set_lynn_gifts(&crystal,1,31,&map_b);
    memset(map_b.terms.lines[PORT_LYNN_OFFER],'A',250);map_b.terms.lines[PORT_LYNN_OFFER][250]=0;
    name_item(151,"Wooden Club");item_counts[151]=1;
    Player_ShowLynnOffer(&trader);assert(strchr(last_text,'|'));read_line();
    pad_state.pressed=PAD_RIGHT;Player_UpdateLynnDialogue();assert(!map_b.completed);
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(item_counts[151]==0 && item_counts[71]==2 && map_b.completed);dismiss();
    chad.completed=harmurah.completed=0;
    name_item(14,"Crystal Vial");name_item(34,"Earth Stone");name_item(114,"Rock of Life");
    item_counts[114]=2;item_counts[14]=item_counts[34]=0;
    trader_spawn=*(&sp[1]);
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(chad.completed && !harmurah.completed && item_counts[114]==1 && item_counts[14]==1);dismiss();
    Player_ShowLynnOffer(&trader);dismiss();assert(item_counts[114]==1 && item_counts[14]==1);
    trader_spawn=sp[2];
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(harmurah.completed && item_counts[114]==0 && item_counts[34]==1);dismiss();
    trader_spawn=sp[3];item_counts[18]=2;
    for(int id=184;id<=194;id++)item_counts[id]=1;
    Player_ShowLynnOffer(&trader);assert(strstr(last_text,"nothing to give"));dismiss();
    assert(item_counts[18]==2 && !paul.completed);
    item_counts[190]=0;name_item(190,"Rare Equipment");
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(paul.completed && item_counts[18]==1 && item_counts[190]==1);dismiss();
    Player_ShowLynnOffer(&trader);free(copy);port_generated_clear_image();Player_UpdateLynnDialogue();
    assert(game_status.player_control && !game_status.camera_mode && !Message_IsBoxOpen());
    trader_spawn.item_script_id=4500;item_counts[114]=1;offer(114);assert(script==4500);
    /* Slot rolls keep appearance separate from slot index and selection weight. */
    PortNpcChance chances[4]={{1,0.7071},{1,0.7071},{1,0.7071},{1,0.7071}};
    int slots[4],repeat_seen=0,appearances[4]={0},by_npc[4]={0};
    for(int seed=0;seed<20000;seed++){
        port_generated_npc_slots(chances,seed,0,slots);
        for(int slot=0;slot<4;slot++)if(slots[slot]>=0){
            appearances[slot]++;by_npc[slots[slot]]++;
            for(int j=0;j<slot;j++)if(slots[j]==slots[slot])repeat_seen=1;
        }
    }
    assert(repeat_seen);
    for(int i=0;i<4;i++){assert(appearances[i]>13600&&appearances[i]<14600);assert(by_npc[i]>13600&&by_npc[i]<14600);}
    for(int i=0;i<4;i++)chances[i].appearance=1;
    for(int seed=0;seed<64;seed++){
        port_generated_npc_slots(chances,seed,1,slots);
        for(int i=0;i<4;i++){assert(slots[i]>=0);for(int j=0;j<i;j++)assert(slots[i]!=slots[j]);}
    }
    chances[0].appearance=0;
    for(int seed=0;seed<64;seed++){
        port_generated_npc_slots(chances,seed,1,slots);
        for(int i=0;i<4;i++)assert(slots[i]!=0);
    }
    for(int i=0;i<4;i++)chances[i].weight=0;
    port_generated_npc_slots(chances,1,0,slots);for(int i=0;i<4;i++)assert(slots[i]==-1);
    chances[2]=(PortNpcChance){1,1};port_generated_npc_slots(chances,1,0,slots);
    for(int i=0;i<4;i++)assert(slots[i]==2);
    for(int i=0;i<4;i++){chances[i].weight=1;chances[i].appearance=0.7071;by_npc[i]=0;}
    for(int seed=0;seed<20000;seed++){
        port_generated_npc_slots(chances,seed,1,slots);
        for(int i=0;i<4;i++)if(slots[i]>=0){
            by_npc[slots[i]]++;
            for(int j=0;j<i;j++)assert(slots[j]!=slots[i]);
        }
    }
    for(int i=0;i<4;i++)assert(by_npc[i]>13600&&by_npc[i]<14600);
    for(int i=0;i<4;i++)chances[i]=(PortNpcChance){0,1};
    chances[0]=(PortNpcChance){1,0};
    port_generated_npc_slots(chances,3,1,slots);for(int i=0;i<4;i++)assert(slots[i]==-1);
    /* Arbitrary NPC slot order must preserve the right identity, dialogue and trade state. */
    PortLynnTrade kyle={0};kyle.terms=port_generated_default_lynn_terms();
    kyle.terms.trade_system=3;kyle.terms.original_item=14;kyle.terms.replacement_item=18;
    strcpy(kyle.terms.lines[PORT_LYNN_EMPTY],"No {original} to refill.");
    strcpy(kyle.terms.lines[PORT_LYNN_SUCCESS],"Your {original} are now {gift}.");
    int reordered[4]={128,104,136,109};memcpy(items.npc_characters,reordered,sizeof(reordered));
    const float npc_offsets[4]={24,-32,0,64};memcpy(items.npc_y_adjust,npc_offsets,sizeof(npc_offsets));
    uint8_t *slot_image=NULL;size_t slot_bytes=0;
    assert(port_generated_map_image_build_items(&plan,NULL,zones,0,textures,NULL,0,NULL,NULL,3,3,512,384,NULL,&enemies,&items,&slot_image,&slot_bytes));
    size_t slot_start=0x17c0+(*(uint16_t*)(slot_image+0x3c))*0x80+0x40+0x200;
    EntitySpawnInfo *slot_records=(EntitySpawnInfo*)(slot_image+slot_start);
    for(int i=0;i<4;i++){
        assert(slot_records[i].type_id==reordered[i]);
        assert(*(float*)((uint8_t*)&slot_records[i]+4)==GENERATED_FLOOR_Y-50+npc_offsets[i]);
    }
    assert(port_generated_install_image(0,slot_image,slot_bytes));
    PortLynnTrade *trade_slots[4]={&paul,&map_a,&kyle,&harmurah};
    paul.completed=0;paul.reserved_gift_plus_one=0;
    port_generated_set_trade_slots(trade_slots,reordered,17);
    void *slot_copy=malloc(slot_bytes);assert(port_generated_copy_map(0,slot_copy,slot_bytes));
    for(int i=0;i<4;i++){
        assert(port_generated_is_lynn(0,reordered[i],254-i));
        port_generated_select_trader_spawn(reordered[i],254-i);
        assert(port_generated_active_lynn_trade()==trade_slots[i]);
    }
    assert(!port_generated_is_lynn(0,104,254));
    trader_spawn=slot_records[0];trader_spawn.item_script_id=0;item_counts[18]=1;
    for(int id=184;id<=194;id++)item_counts[id]=1;item_counts[191]=0;name_item(191,"Slot Equipment");
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(paul.completed&&item_counts[18]==0&&item_counts[191]==1);dismiss();
    trader_spawn=slot_records[2];name_item(14,"Crystal Vial");name_item(18,"Poison Water");
    item_counts[114]=2;item_counts[14]=2;item_counts[18]=3;
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(kyle.completed && item_counts[114]==1 && item_counts[14]==0 && item_counts[18]==5);
    assert(strstr(last_text,"Crystal Vial") && strstr(last_text,"Poison Water"));dismiss();
    kyle.completed=0;item_counts[14]=2;item_counts[18]=98;
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(!kyle.completed && item_counts[114]==1 && item_counts[14]==2 && item_counts[18]==98);dismiss();
    item_counts[14]=0;
    Player_ShowLynnOffer(&trader);assert(strstr(last_text,"No Crystal Vial"));dismiss();
    assert(!kyle.completed && item_counts[114]==1);
    item_counts[114]=0;item_counts[14]=2;item_counts[18]=3;
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(!kyle.completed && item_counts[14]==2 && item_counts[18]==3);dismiss();
    /* All three configurable item fields determine the transaction. */
    kyle.terms.payment=7;kyle.terms.original_item=12;kyle.terms.replacement_item=6;
    name_item(12,"Mushroom");item_counts[7]=1;item_counts[12]=4;item_counts[6]=2;
    Player_ShowLynnOffer(&trader);read_line();
    pad_state.pressed=PAD_SELECT;Player_UpdateLynnDialogue();pad_state.pressed=0;
    assert(kyle.completed && item_counts[7]==0 && item_counts[12]==0 && item_counts[6]==6);dismiss();
    free(slot_copy);port_generated_clear_image();
    PortNpcChance five_npcs[5]={{1,1},{1,1},{1,1},{1,1},{1,1}};int kyle_selected=0;
    for(int seed=0;seed<128;seed++){
        port_generated_npc_slots_count(five_npcs,5,seed,1,slots);
        for(int i=0;i<4;i++){
            assert(slots[i]>=0&&slots[i]<5);if(slots[i]==4)kyle_selected++;
            for(int j=0;j<i;j++)assert(slots[i]!=slots[j]);
        }
    }
    assert(kyle_selected>0);
    /* Per-entry metadata survives weighted selection, even for duplicate character IDs. */
    PortEnemyWeight variant[2]={{0,1,1,25.0f},{0,1,0,-32.0f}};
    PortEnemySpawnOptions spawn_opts={0};spawn_opts.chamber=variant;spawn_opts.chamber_count=2;
    spawn_opts.count_min=spawn_opts.count_max=8;spawn_opts.prize_item=114;
    PortEnemyPlacement placed[128];int flagged=0,allowed=0;
    for(int seed=0;seed<16;seed++){
        spawn_opts.seed=seed;
        int n=port_generated_enemy_placements(&plan,zones,3,3,&spawn_opts,placed,128);assert(n==8);
        for(int j=0;j<n;j++){
            if(placed[j].cannot_drop_items){assert(placed[j].y_adjust==25);flagged++;}
            else {assert(placed[j].y_adjust==-32);allowed++;}
        }
        PortItemSpawnOptions loot={0};PortItemWeight rare={151,1};
        loot.prize_item=114;loot.rare=&rare;loot.rare_count=1;loot.rare_probability=1;loot.rare_drop_probability=1;
        PortItemPlacement drops[16];int drops_n=port_generated_item_placements(&plan,zones,placed,n,&loot,drops);
        assert(drops_n>0);
        for(int j=0;j<drops_n;j++)if(drops[j].enemy_index>=0)assert(!placed[drops[j].enemy_index].cannot_drop_items);
        for(int j=0;j<n;j++)placed[j].cannot_drop_items=1;
        drops_n=port_generated_item_placements(&plan,zones,placed,n,&loot,drops);
        for(int j=0;j<drops_n;j++)assert(drops[j].category!=0 && drops[j].enemy_index<0);
    }
    assert(flagged && allowed);
    PortEnemyWeight raised={0,1,1,-32};spawn_opts.chamber=&raised;spawn_opts.chamber_count=1;
    spawn_opts.count_min=spawn_opts.count_max=1;
    PortItemSpawnOptions no_loot={0};no_loot.prize_item=114;
    uint8_t *adjusted=NULL;size_t adjusted_bytes=0;
    assert(port_generated_map_image_build_items(&plan,NULL,zones,0,textures,NULL,0,NULL,NULL,3,3,512,384,NULL,&spawn_opts,&no_loot,&adjusted,&adjusted_bytes));
    size_t adjusted_start=0x17c0+(*(uint16_t*)(adjusted+0x3c))*0x80+0x40+0x200;
    assert(*(float*)(adjusted+adjusted_start+4)==GENERATED_FLOOR_Y-82.0f);
    assert(!(adjusted[adjusted_start+0x3f]&0x40));free(adjusted);
    /* Cecile is a fifth NPC, reserved before the four trader slots and independent of their rolls. */
    uint8_t story_blocked[256]={0};story_blocked[34]=story_blocked[238]=1;
    int story_cell=port_generated_story_cell(&spread,NULL,34,story_blocked);assert(story_cell);
    assert(abs((story_cell-1)%16-2)+abs((story_cell-1)/16-2)==2);
    story_blocked[story_cell-1]=1;
    PortItemSpawnOptions story_items={0};story_items.prize_item=114;story_items.story_cell=story_cell;
    for(int slot=0;slot<4;slot++){
        int cell=port_generated_trader_cell_seeded(&spread,NULL,34,story_blocked,29+slot);assert(cell);
        story_blocked[cell-1]=1;
        if(slot==0)story_items.trader_cell=cell;else story_items.extra_trader_cells[slot-1]=cell;
    }
    story_items.reserved_cells=story_blocked;
    PortEnemySpawnOptions story_enemies={0};story_enemies.prize_item=114;story_enemies.reserved_cells=story_blocked;
    uint8_t *story_image=NULL;size_t story_bytes=0;
    assert(port_generated_map_image_build_items(&spread,NULL,NULL,0,textures,NULL,0,NULL,NULL,2,2,512,384,NULL,&story_enemies,&story_items,&story_image,&story_bytes));
    assert(story_image[0x42]==5);
    size_t story_start=0x17c0+(*(uint16_t*)(story_image+0x3c))*0x80+0x40+0x200;
    EntitySpawnInfo *story_records=(EntitySpawnInfo*)(story_image+story_start);
    assert(story_records[0].type_id==108 && ((uint8_t*)&story_records[0])[0x3c]==250);
    assert(port_generated_install_image(0,story_image,story_bytes));
    PortLynnTrade cecile={0};cecile.terms=port_generated_default_lynn_terms();cecile.terms.trade_system=4;
    cecile.terms.story_vial_minimum=2;strcpy(cecile.terms.lines[PORT_LYNN_SUCCESS],"Take {gift}.");
    strcpy(cecile.terms.lines[PORT_LYNN_EMPTY],"You have enough vials.");
    port_generated_set_story_npc(&cecile);
    void *story_copy=malloc(story_bytes);assert(port_generated_copy_map(0,story_copy,story_bytes));
    assert(port_generated_is_lynn(0,108,250));
    trader_spawn=story_records[0];item_counts[114]=3;name_item(18,"Poison Water");
    for(int target=0;target<=10;target++)for(int id=14;id<=18;id++)for(int have=0;have<=11;have++){
        uint8_t quantities[380]={0};quantities[id]=have;cecile.terms.story_vial_minimum=target;
        assert(port_generated_story_vials_needed(quantities)==(have<target?target-have:0));
    }
    const int targets[]={2,2,2,2,2,10,0,2};
    const int inventories[8][5]={{0,0,0,0,0},{1,0,0,0,0},{0,0,0,0,2},{1,1,0,0,0},
        {0,0,0,2,0},{1,2,0,0,0},{0,0,0,0,0},{0,0,0,0,0}};
    const int water_after[]={2,1,2,0,0,7,0,2};
    for(int test=0;test<8;test++){
        cecile.terms.story_vial_minimum=targets[test];
        for(int id=14;id<=18;id++)item_counts[id]=inventories[test][id-14];
        Player_ShowLynnOffer(&trader);
        assert(item_counts[18]==water_after[test] && item_counts[114]==3 && !cecile.completed);
        for(int id=14;id<=17;id++)assert(item_counts[id]==inventories[test][id-14]);
        dismiss();
    }
    free(story_copy);port_generated_clear_image();assert(!port_generated_is_lynn(0,108,250));
    puts("PASS: guaranteed Cecile plus four traders; nearest safe Story NPC cell; vial top-ups 0..10 including mixed/duplicate vials; existing traders, enemies and portals.");
    return 0;
}

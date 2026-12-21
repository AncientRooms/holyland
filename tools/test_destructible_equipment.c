#include "core/game.h"
#include "player/player.h"
#include "item/item.h"
#include "sound/sound.h"
#include "port/platform.h"
#include "port/generated_map_image.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
extern PlayerState player_state;
extern GameStatus game_status;
extern PlayerItemDef weapon_defs[];
extern LevelDef *const weapon_name_defs,*const worn_name_defs;
extern LevelRecord weapon_level_records[],worn_item_level_records[];
extern u8 item_counts[];
extern int context1_buffer_half;
void Attack_WearWeapon(int,int);
void Attack_WearWornItem(int,int);
void Player_UpdateActions(u16,u16);
void GameLoop_OpenRequestedMenu(void);
static int stats,effects,loads,stopped_sound;
void Player_BounceWeapon(void);
void Player_BounceWeaponQuietly(void);
void __wrap_Sound_StopVoice(s8 channel){assert(channel==2);stopped_sound++;}
void __wrap_Player_RecomputeStats(void){stats++;}
void __wrap_Effect_FreePlayerWeaponKinds(void){effects++;}
void __wrap_Player_PickChargingMagic(void){player_state.charging_magic=0;}
void __wrap_Player_LoadArmModels(void){assert(player_state.weapon==0);loads++;}
int __wrap_File_IsLocked(void){return 0;}
void __wrap_Input_StopRumble(void){}
int main(int argc,char **argv){
    port_disc_open(argv[1],NULL);
    uint8_t cells[64]={0},zones[64]={0};for(int y=1;y<7;y++)for(int x=1;x<7;x++)cells[y*8+x]=zones[y*8+x]=1;
    FloorPlan plan={8,8,cells};unsigned texture[13]={0};uint8_t *image=NULL;size_t bytes=0;
    PortEnemySpawnOptions enemies={0};enemies.prize_item=114;
    PortItemSpawnOptions items={0};items.prize_item=114;
    assert(port_generated_map_image_build_items(&plan,NULL,zones,0,texture,NULL,0,NULL,NULL,3,3,512,384,NULL,&enemies,&items,&image,&bytes));
    assert(port_generated_install_image(0,image,bytes));void *copy=malloc(bytes);assert(port_generated_copy_map(0,copy,bytes));
    port_generated_set_adjusted_wear_thresholds(1);
    for(int threshold=0;threshold<=255;threshold++)assert(port_generated_weapon_wear_threshold(threshold)==threshold/3+10);
    weapon_defs[2].action_handler_index=0;weapon_name_defs[2].exp_per_level=40;
    weapon_level_records[2].level=100;weapon_level_records[2].exp=0;
    Attack_WearWeapon(2,22);assert(weapon_level_records[2].level==100&&weapon_level_records[2].exp==22);
    Attack_WearWeapon(2,1);assert(weapon_level_records[2].level==99&&weapon_level_records[2].exp==0);
    port_generated_set_adjusted_wear_thresholds(0);
    weapon_level_records[2].level=100;weapon_level_records[2].exp=39;
    Attack_WearWeapon(2,1);assert(weapon_level_records[2].level==99&&weapon_level_records[2].exp==0);
    const float hit_percent[]={0,0.01f,9.99f,10,99.99f,100,150};
    const int normal_wear[]={4,2,2,1,1,0,0},abrasive_wear[]={4,3,3,2,2,1,1};
    for(int enabled=0;enabled<=1;enabled++){
        port_generated_set_abrasive_wear(enabled);
        for(int i=0;i<7;i++)assert(port_generated_enemy_hit_wear(hit_percent[i])==(enabled?abrasive_wear[i]:normal_wear[i]));
    }
    /* Decay scales only the durability penalty for both weapon and worn stats. */
    extern LevelRecordDef worn_defs[];
    void Player_AddWornItemValues(u16 *,u32);
    void __real_Player_RecomputeStats(void);
    static const int none[]={ITEM_SHIELD_NONE,ITEM_HELM_NONE,ITEM_ARMOR_NONE,ITEM_GAUNTLET_NONE,
        ITEM_BOOT_NONE,ITEM_RING_NONE,ITEM_BRACELET_NONE,ITEM_AMULET_NONE};
    for(int slot=0;slot<8;slot++)player_state.equipment[slot]=ITEM_WORN_INDEX(none[slot]);
    player_state.hp_base=player_state.mp_base=100;player_state.power_base=player_state.magic_base=20;
    player_state.weapon=1;weapon_level_records[1].level=50;weapon_level_records[1].level_index=0;
    worn_item_level_records[0].level=50;
    for(int i=0;i<9;i++){
        weapon_defs[1].attack_by_level[0].values[i]=100;weapon_level_records[1].gained_values[i]=20;
        worn_defs[0].base_values[i]=100;worn_item_level_records[0].gained_values[i]=20;
    }
    const int steps[]={4,0,20,-1},expected[]={108,120,60,60};
    for(int i=0;i<4;i++){
        port_generated_set_durability_decay_step(steps[i]);
        assert(port_generated_scale_equipment_stat(100,50)==(i==0?90:i==1?100:50));
        __real_Player_RecomputeStats();
        for(int j=0;j<9;j++)assert(player_state.attack_stats.values[j]==expected[i]);
        u16 totals[9]={0};Player_AddWornItemValues(totals,0);
        for(int j=0;j<9;j++)assert(totals[j]==expected[i]);
    }
    for(int step=0;step<=20;step++){
        port_generated_set_durability_decay_step(step);
        for(int durability=0;durability<=100;durability++)
            assert(port_generated_scale_equipment_stat(2000,durability)==2000-(100-durability)*step);
    }
    port_generated_set_durability_decay_step(4);
    assert(port_generated_scale_equipment_stat(100,0)==80);
    /* Destruction still removes the item even with a reduced stat penalty. */
    port_generated_set_durability_modifiers(1,1);
    player_state.weapon=1;item_counts[ITEM_WEAPON_FIRST+1]=1;
    weapon_defs[1].action_handler_index=0;weapon_name_defs[1].exp_per_level=1;
    weapon_level_records[1].level=1;weapon_level_records[1].exp=0;
    player_state.item_action_step=4;player_state.magic1_state=1;player_state.magic2_state=2;
    player_state.magic1_asked=player_state.magic2_asked=1;player_state.power_gauge=4500;player_state.magic_gauge=3000;
    Attack_WearWeapon(1,1);
    assert(player_state.weapon==0&&item_counts[ITEM_WEAPON_FIRST+1]==0&&weapon_level_records[1].level==0);
    assert(player_state.item_action_step==0&&player_state.magic1_state==0&&player_state.magic2_state==0);
    assert(player_state.power_gauge==0&&player_state.magic_gauge==0&&player_state.charging_magic==0);
    assert(stats==1&&effects==1&&game_status.bit14&&loads==0&&stopped_sound==1);
    Player_BounceWeapon();Player_BounceWeaponQuietly();assert(player_state.item_action_step==0);
    /* New actions wait until the native safe loader consumes the refresh, without opening a menu. */
    Player_UpdateActions(0xffff,0xffff);assert(player_state.item_action_step==0&&player_state.frames_since_item_action>=2);
    context1_buffer_half=1;GameLoop_OpenRequestedMenu();assert(loads==1&&!game_status.bit14);
    /* Gauntlet loss refreshes the arm model as well as stats. */
    int gauntlet=ITEM_WORN_INDEX(ITEM_GAUNTLET_NONE)-1;
    assert(gauntlet>=0);player_state.equipment[EQUIP_GAUNTLET]=gauntlet;
    item_counts[ITEM_WORN_FIRST+gauntlet]=1;worn_name_defs[gauntlet].exp_per_level=1;
    worn_item_level_records[gauntlet].level=1;worn_item_level_records[gauntlet].exp=0;
    Attack_WearWornItem(gauntlet,1);
    assert(player_state.equipment[EQUIP_GAUNTLET]==ITEM_WORN_INDEX(ITEM_GAUNTLET_NONE));
    assert(item_counts[ITEM_WORN_FIRST+gauntlet]==0&&stats==2&&game_status.bit14);
    Player_UpdateActions(0xffff,0xffff);GameLoop_OpenRequestedMenu();assert(loads==2&&!game_status.bit14);
    /* Other armor loses its effects immediately without reloading unrelated held models. */
    int helm=ITEM_WORN_INDEX(ITEM_HELM_NONE)-1;player_state.equipment[EQUIP_HELM]=helm;
    item_counts[ITEM_WORN_FIRST+helm]=1;worn_name_defs[helm].exp_per_level=1;
    worn_item_level_records[helm].level=1;worn_item_level_records[helm].exp=0;
    Attack_WearWornItem(helm,1);assert(stats==3&&!game_status.bit14&&loads==2);
    assert(player_state.equipment[EQUIP_HELM]==ITEM_WORN_INDEX(ITEM_HELM_NONE));
    port_generated_clear_image();assert(port_generated_scale_equipment_stat(100,50)==50);assert(port_generated_enemy_hit_wear(100)==0);free(copy);
    puts("PASS: weapon destruction cancels action/magic/effects and refreshes models without menu; gauntlets refresh arms; armor updates stats immediately.");return 0;
}

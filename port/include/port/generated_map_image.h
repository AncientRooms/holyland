#ifndef PORT_GENERATED_MAP_IMAGE_H
#define PORT_GENERATED_MAP_IMAGE_H
#include <stddef.h>
#include <stdint.h>
#include "port/floor_plan.h"
#include "port/generated_geometry.h"
#include "port/generated_model.h"
typedef struct {
    int lighting, fog, music;
    int fog_distance, fog_distance_cells; /* rescale donor fog range; 16 keeps donor values */
    float light_rgb[4][3]; /* three directional colors and ambient, 0..1 */
    uint8_t fog_rgb[3];
    struct {
        int color, motion, alpha_enabled;
        uint8_t rgb[3];
        uint8_t alpha; /* MapScrollTexture.alpha, separate from RGB */
        int speed_x, speed_y; /* signed scroll steps, per donor update */
    } fluid[2]; /* first two distinct active donor fluid targets */
    int music_id; /* signed map sound bank index */
    int draw_distance_cells; /* 1..512 room cells; zero uses the 16-cell default */
} PortAtmosphereOverride;
typedef struct { int character_id, weight, cannot_drop_items; float y_adjust; } PortEnemyWeight;
typedef struct {
    const PortEnemyWeight *chamber, *corridor;
    size_t chamber_count, corridor_count;
    int entrance_radius, count_min, count_max, prize_item, seed;
    int trader_cell; /* One-based floor cell reserved for the generated trader, or zero. */
    const uint8_t *reserved_cells;
} PortEnemySpawnOptions;
typedef struct { int x, y, zone, character_id, cannot_drop_items; float y_adjust; } PortEnemyPlacement;
typedef struct { int item_id, weight; } PortItemWeight;
typedef struct { int weight; double appearance; } PortNpcChance;
/* Each output is a candidate index or -1 for an empty slot. Failed appearance rolls leave their slot empty. */
void port_generated_npc_slots(const PortNpcChance choices[4],int seed,int unique,int out[4]);
void port_generated_npc_slots_count(const PortNpcChance *choices,size_t count,int seed,int unique,int out[4]);
typedef struct {
    const uint8_t *placements,*plain_models,*skinned_models,*collisions,*motions;
    size_t plain_bytes,skinned_bytes,collision_bytes,motion_bytes;
    uint16_t count,plain_count,skinned_count,collision_count,motion_count;
    const GeneratedDoorGap *door_gaps;
    size_t door_gap_count;
} PortPrefabImage;
typedef struct {
    const PortItemWeight *rare,*chamber,*corridor;
    size_t rare_count,chamber_count,corridor_count;
    double rare_probability,chamber_probability,corridor_probability,rare_drop_probability;
    int prize_item;
    const uint8_t *inventory_quantities; /* 380 entries; NULL means no equipment owned */
    int seed;
    int trader_cell;
    int story_cell;float story_y_adjust; /* Guaranteed Story NPC, independent of trader slots. */
    float npc_y_adjust[4]; /* World units added to the selected NPC slot spawn Y. */
    int npc_characters[4]; /* zero entries preserve the legacy default character for that slot */
    int extra_trader_cells[3]; /* Slots 2 through 4; slot 1 uses trader_cell. */
    const uint8_t (*material_primary)[0x90],(*material_blend)[0x90];
    const uint8_t *material_packets;
    size_t material_packet_bytes;
    const PortPrefabImage *prefabs;
    const uint8_t *reserved_cells;
} PortItemSpawnOptions;
typedef struct { int item_id,x,y,enemy_index,category,slot; } PortItemPlacement;
/* category 0: prize, 1: rare, 2: chamber, 3: corridor; enemy_index -1 is floor. */
int port_generated_item_placements(const FloorPlan *plan,const uint8_t *zones,
    const PortEnemyPlacement *enemies,int enemy_count,const PortItemSpawnOptions *options,
    PortItemPlacement out[16]);
/* Returns the deterministic placements used by the map writer, up to capacity. */
int port_generated_enemy_placements(const FloorPlan *plan,const uint8_t *zones,
    int spawn_x,int spawn_y,const PortEnemySpawnOptions *options,
    PortEnemyPlacement *out,size_t capacity);
#ifdef __cplusplus
extern "C" {
#endif
enum { PORT_LYNN_CHARACTER = 104, PORT_LYNN_SPAWN_ID = 254, PORT_LYNN_PAYMENT = 114 };
int port_generated_obstruction_safe(const FloorPlan *plan,const uint8_t *blocked,int cell,int radius);
int port_generated_trader_cell_reserved(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked);
int port_generated_npc_position(const FloorPlan *plan,const uint8_t *cuts,int cell,float y_adjust,float position[3],float *yaw);
int port_generated_story_cell(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked);
int port_generated_trader_cell_seeded(const FloorPlan *plan,const uint8_t *cuts,int entrance,const uint8_t *blocked,uint32_t seed);
int port_generated_trader_cell(const FloorPlan *plan,const uint8_t *cuts,int entrance);
/* Zero-based cells. Default entrance: westernmost cardinal wall; exit: farthest by walkable path. */
int port_generated_portals(const FloorPlan *plan,const uint8_t *cuts,int seed,int random_positions,int *entrance,int *exit);
void port_generated_set_exit(int cell_x,int cell_y);
int port_generated_exit_reached(int map,float x,float y,float z);
/* The generated map owns this state. Keep it alive while its image is installed. */
enum { PORT_LYNN_OFFER, PORT_LYNN_SUCCESS, PORT_LYNN_ALREADY_TRADED, PORT_LYNN_EMPTY,
       PORT_LYNN_FULL, PORT_LYNN_CONFIRM, PORT_LYNN_LINE_COUNT };
typedef struct {
    int payment;
    char lines[PORT_LYNN_LINE_COUNT][256];
    int trade_system; /* 0 standard, 1 magic crystals, 2 unowned special equipment, 3 vial refill */
    int original_item,replacement_item;
    int story_vial_minimum; /* Cecile: sum IDs 14..18 and top up with item 18. */
} PortLynnTerms;
PortLynnTerms port_generated_default_lynn_terms(void);
typedef struct { int completed; PortLynnTerms terms; int reserved_gift_plus_one; uint64_t gift_weights[380]; } PortLynnTrade;
const PortLynnTrade *port_generated_active_lynn_trade(void);
void port_generated_set_lynn_gifts(const PortItemWeight *gifts,size_t count,int seed,PortLynnTrade *trade);
int port_generated_lynn_traded(void);
void port_generated_complete_lynn_trade(int gift);
int port_generated_is_lynn(int map,int type_id,int spawn_id);
void port_generated_select_trader(int type_id);
void port_generated_select_trader_spawn(int type_id,int spawn_id);
void port_generated_set_story_npc(PortLynnTrade *story);
int port_generated_story_vials_needed(const uint8_t quantities[380]);
void port_generated_set_trade_slots(PortLynnTrade *const trades[4],const int characters[4],int seed);
void port_generated_set_extra_trades(PortLynnTrade *chad,PortLynnTrade *harmurah,PortLynnTrade *paul);
void port_generated_set_trade_pool(PortLynnTrade *trade,const PortItemWeight *gifts,size_t count);
void port_generated_crystal_weights(const uint8_t quantities[380],const uint8_t spells[6][5],int weights[7]);
int port_generated_pick_lynn_gift(const uint8_t quantities[380],const uint8_t spells[6][5]);
/* Builds a self-contained generated map image using the donor's disc
   environment, graphics packets and sound. Call free(*image) afterwards.
   Donor indices pick record model blocks whose TEX0 state is used for faces. */
int port_generated_map_image_build(const FloorPlan *plan,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   uint8_t **image,size_t *length);
int port_generated_map_image_build_override(const FloorPlan *plan,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length);
int port_generated_map_image_build_smoothed(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length);
int port_generated_map_image_build_ceiling(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
                                   unsigned floor_model,unsigned wall_model,
                                   int ceiling_enabled,unsigned ceiling_model,
                                   int spawn_x,int spawn_y,float wall_height,
                                   const PortAtmosphereOverride *atmosphere,
                                   uint8_t **image,size_t *length);
int port_generated_map_image_build_trimmings(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    int spawn_x,int spawn_y,float wall_height,const PortAtmosphereOverride *atmosphere,
    uint8_t **image,size_t *length);
int port_generated_map_image_build_noise(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    const PortSurfaceNoise *noise,int spawn_x,int spawn_y,float wall_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length);
int port_generated_map_image_build_blend(const FloorPlan *plan,const uint8_t *cuts,int donor_map,
    unsigned floor_model,unsigned wall_model,int ceiling_enabled,unsigned ceiling_model,
    const GeneratedWallTrimmings *trimmings,const unsigned trim_models[4],
    const unsigned set_b_models[6],const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float wall_height,const PortAtmosphereOverride *atmosphere,
    uint8_t **image,size_t *length);
int port_generated_map_image_build_zones(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,unsigned floor_model,unsigned wall_model,
    int ceiling_enabled,unsigned ceiling_model,const GeneratedWallTrimmings *trimmings,
    const unsigned trim_models[4],const unsigned set_b_models[6],const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length);
int port_generated_map_image_build_zone_materials(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,uint8_t **image,size_t *length);
int port_generated_map_image_build_enemies(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,const PortEnemySpawnOptions *enemies,
    uint8_t **image,size_t *length);
int port_generated_map_image_build_items(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,int donor_map,const unsigned primary[13],const unsigned blend[13],
    int ceiling_enabled,const GeneratedWallTrimmings *trimmings,const PortSurfaceNoise *noise,
    int spawn_x,int spawn_y,float chamber_height,float corridor_height,
    const PortAtmosphereOverride *atmosphere,const PortEnemySpawnOptions *enemies,
    const PortItemSpawnOptions *items,uint8_t **image,size_t *length);
/* Take ownership of a validated generated image until a disc teleport clears
   it. The map loader copies it to the ordinary game map memory on entry. */
int port_generated_install_image(int donor_map,uint8_t *image,size_t length);
int port_generated_map_active(int map);
void *port_generated_model_texture_packet(void *packet);
int port_generated_copy_map(int map,void *target,size_t capacity);
void port_generated_clear_image(void);
int port_generated_object_state(int map,int entry);
int port_generated_set_object_bit(int map,int entry,int bit,int value);
int port_generated_trigger_item(int map,int id,int item); /* item -1 reads, 0 clears */
/* Per-visit spawn deaths for the image mounted in the donor map slot.
   Return -1 when normal persistent map counters should be used. */
int port_generated_spawn_death_count(int map,int entry);
int port_generated_count_spawn_death(int map,int entry);
/* NULL for a normal disc map; 16 game DroppedItemRecord slots otherwise. */
void *port_generated_drop_records(int map);
int port_generated_is_prize_drop(int map,int item);
/* Called after installation; 0 MP disables the override, -1 EXP disables it. */
void port_generated_set_modifiers(int exp_multiplier,int max_mp_multiplier);
int port_generated_exp_multiplier(void);
int port_generated_max_mp_multiplier(void);
void port_generated_set_durability_modifiers(int damage_multiplier,int destructible);
int port_generated_durability_damage_multiplier(void);
void port_generated_set_durability_reduction_multiplier(int multiplier);
int port_generated_durability_reduction_multiplier(void);
/* -1 disables the modifier; 0..20 represent magnitudes 0.00..1.00 in 0.05 steps. */
void port_generated_set_durability_decay_step(int step);
void port_generated_set_abrasive_wear(int enabled);
void port_generated_set_adjusted_wear_thresholds(int enabled);
int port_generated_weapon_wear_threshold(int original);
int port_generated_enemy_hit_wear(float damage_percent);
int port_generated_scale_equipment_stat(int value,int durability);
int port_generated_destructible_equipment(void);
void port_generated_set_recovery_modifiers(int recovery_step,int ancient_water,int base_hp,int base_mp,
                                          int bonus_hp,int bonus_mp,int prevent_regen);
int port_generated_recovery_step(void);
int port_generated_ancient_water(void);
int port_generated_ancient_base_hp(void);
int port_generated_ancient_base_mp(void);
int port_generated_ancient_bonus_hp(void);
int port_generated_ancient_bonus_mp(void);
int port_generated_prevent_regen(void);
int port_generated_scale_recovery(int amount);
void port_generated_set_level_threshold_modifiers(int weapon,int magic);
int port_generated_reduced_weapon_thresholds(void);
int port_generated_reduced_magic_thresholds(void);
void port_generated_set_earth_stone_repair_mode(int enabled);
int port_generated_earth_stone_repair_mode(void);
#ifdef __cplusplus
}
#endif
#endif

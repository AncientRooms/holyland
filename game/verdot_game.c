/* verdot_game.c: PC-only. The game as mods' scripts see it (port/include/port/verdot.h): the functions they may ask
   (port_verdot_game_functions) and what happens, told to them. The game's thread; each function runs in the EE's
   float mode, as the game's code does. */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "content.h"
#include "core/game.h"
#include "entity/entity.h"
#include "item/item.h"
#include "map/map.h"
#include "player/player.h"
#include "port/content.h"
#include "port/mods.h"
#include "port/platform.h"
#include "port/verdot.h"
#include "verdot_creature.h"
#include "verdot_game.h"

#define POOL_SLOTS 2
#define POOL_ENTITIES 0x80
#define ENTITIES (POOL_SLOTS * POOL_ENTITIES)
#define METRES 0.01f /* a game unit (map_space.gd's METRES); the game's y and z point the other way */

extern Entity entity_pool[POOL_SLOTS][POOL_ENTITIES]; /* entity/entity_pools.c */
extern int current_map_slot;
extern PlayerState player_state;
extern MapSlot map_slots[2];
extern u8 item_counts[];
extern MapObject map_slot_objects[2][0x200];
extern s32 map_object_counts[2];
extern EventRunner view_ray_status;
void MapObject_Signal(MapObject *object, int signal);
const char *Quick_WhyNotInPlay(void);

/* ---- Enemies' handles: (its life << 16) | its place in entity_pool ----------------------------------------------- */
static u16 lives[ENTITIES];   /* how many times the place has been taken */
static u8 present[ENTITIES];  /* in the active list when last looked */

static int place_of(const Entity *entity) {
    ptrdiff_t place = entity - &entity_pool[0][0]; /* (in the pool: one array of ENTITIES) */

    return place >= 0 && place < (ptrdiff_t)ENTITIES ? (int)place : -1;
}

/* Each place newly in the active list starts a new life */
static void count_lives(void) {
    u8 now[ENTITIES] = {0};
    const Entity *entity;
    int i, guard = 0;

    for (entity = active_entities_head; entity != NULL && guard < ENTITIES; entity = entity->next, guard++) {
        int place = place_of(entity);

        if (place >= 0) {
            now[place] = 1;
        }
    }
    for (i = 0; i < ENTITIES; i++) {
        if (now[i] && !present[i]) {
            lives[i] = (u16)(lives[i] == 0xFFFF ? 1 : lives[i] + 1); /* (0 is no life: tell_creatures) */
        }
        present[i] = now[i];
    }
}

int Verdot_EnemyPlace(const Entity *entity) {
    return place_of(entity);
}

int64_t Verdot_EnemyHandle(Entity *entity) {
    int place = place_of(entity);

    if (place < 0) {
        return -1;
    }
    count_lives();
    return ((int64_t)lives[place] << 16) | place;
}

/* The entity of a handle still in its life, NULL when it is gone */
static Entity *enemy_of(int64_t handle) {
    int place = (int)(handle & 0xFFFF);

    if (handle < 0 || place >= ENTITIES) {
        return NULL;
    }
    count_lives();
    return present[place] && lives[place] == (u16)(handle >> 16) ? &entity_pool[0][0] + place : NULL;
}

/* ---- Map objects' numbers: map * PORT_MODS_OBJECT_ROWS + row (port/mods.h) --------------------------------------- */
static int64_t object_number(const MapObject *object) {
    ptrdiff_t at = object - &map_slot_objects[0][0];
    int slot = (int)(at / 0x200);

    if (at < 0 || at >= 2 * 0x200 || !map_slots[slot].loaded) {
        return -1;
    }
    return (int64_t)map_slots[slot].tag * PORT_MODS_OBJECT_ROWS + at % 0x200;
}

/* The object of a number when its map is loaded, NULL when not */
static MapObject *object_of(int64_t number) {
    int slot;

    if (number < 0 || number >= port_mods_object_limit()) {
        return NULL;
    }
    for (slot = 0; slot < 2; slot++) {
        int row = (int)(number % PORT_MODS_OBJECT_ROWS);

        if (map_slots[slot].loaded && map_slots[slot].tag == number / PORT_MODS_OBJECT_ROWS && row < map_object_counts[slot]) {
            return &map_slot_objects[slot][row];
        }
    }
    return NULL;
}

/* An object's number, told only when it has a behaviour: -1 when not */
static int64_t told_object(const MapObject *object) {
    int64_t number = object != NULL ? object_number(object) : -1;

    return number >= 0 && port_mods_object_behaviour((int)number) != NULL ? number : -1;
}

/* ---- The functions ----------------------------------------------------------------------------------------------- */
static void put_int(PortVerdotValue *result, int64_t number) {
    result->type = PORT_VERDOT_INT;
    result->number = number;
}

static void put_float(PortVerdotValue *result, double real) {
    result->type = PORT_VERDOT_FLOAT;
    result->real = real;
}

static void put_bool(PortVerdotValue *result, int yes) {
    result->type = PORT_VERDOT_BOOL;
    result->number = yes != 0;
}

static void put_place(PortVerdotValue *result, f32 x, f32 y, f32 z) {
    result->type = PORT_VERDOT_VECTOR3;
    result->vector[0] = x * METRES;
    result->vector[1] = -y * METRES;
    result->vector[2] = -z * METRES;
}

static int takes_ints(const PortVerdotValue *args, int count, int wanted) {
    int i;

    if (count != wanted) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        if (args[i].type != PORT_VERDOT_INT) {
            return 0;
        }
    }
    return 1;
}

static int clamp_int(int64_t value, int low, int high) {
    return value < low ? low : value > high ? high : (int)value;
}

static const char *player_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, player_state.hp_now);
    return count == 0 ? NULL : "player_hp takes nothing";
}

static const char *player_max_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, player_state.hp_max);
    return count == 0 ? NULL : "player_max_hp takes nothing";
}

static const char *player_mp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, player_state.mp_now);
    return count == 0 ? NULL : "player_mp takes nothing";
}

static const char *player_max_mp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, player_state.mp_max);
    return count == 0 ? NULL : "player_max_mp takes nothing";
}

static const char *player_set_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes_ints(args, count, 1)) {
        return "player_set_hp takes a number";
    }
    player_state.hp_now = clamp_int(args[0].number, 0, player_state.hp_max);
    return NULL;
}

static const char *player_set_mp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes_ints(args, count, 1)) {
        return "player_set_mp takes a number";
    }
    player_state.mp_now = clamp_int(args[0].number, 0, player_state.mp_max);
    return NULL;
}

static const char *player_hurt(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes_ints(args, count, 1)) {
        return "player_hurt takes a number";
    }
    player_state.hp_now = clamp_int((int64_t)player_state.hp_now - args[0].number, 0, player_state.hp_max);
    return NULL;
}

static const char *player_position(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_place(result, player_state.position.x, player_state.position.y, player_state.position.z);
    return count == 0 ? NULL : "player_position takes nothing";
}

/* The names of what is in hand or worn, joined by commas */
static const char *player_worn(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static char names[8 * 72];
    size_t at = 0;
    int slot;

    (void)args;
    names[0] = 0;
    for (slot = 0; slot < 8; slot++) {
        int item = player_state.equipment[slot] + ITEM_WORN_FIRST;
        const char *name = port_content_item_name(item);
        char number[16];

        if (Item_Kind(item) == ITEM_KIND_NONE || item_counts[item] == 0) {
            continue;
        }
        snprintf(number, sizeof(number), "%d", item);
        at += (size_t)snprintf(names + at, sizeof(names) - at, "%s%s", at > 0 ? "," : "", name != NULL ? name : number);
        if (at >= sizeof(names)) {
            break;
        }
    }
    result->type = PORT_VERDOT_TEXT;
    result->text = names;
    return count == 0 ? NULL : "player_worn takes nothing";
}

static const char *player_weapon(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static char number[16];
    int item = player_state.weapon + ITEM_WEAPON_FIRST;
    const char *name = port_content_item_name(item);

    (void)args;
    snprintf(number, sizeof(number), "%d", item);
    result->type = PORT_VERDOT_TEXT;
    result->text = Item_IsWeapon(item) && item_counts[item] != 0 ? (name != NULL ? name : number) : "";
    return count == 0 ? NULL : "player_weapon takes nothing";
}

/* An item named by a script: its number, -1 none */
static int named_item(const PortVerdotValue *name) {
    return name->type == PORT_VERDOT_TEXT ? port_content_item_number(name->text) : -1;
}

static const char *give(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item;

    if (count != 2 || args[0].type != PORT_VERDOT_TEXT || args[1].type != PORT_VERDOT_INT) {
        return "give takes an item's name and a count";
    }
    item = named_item(&args[0]);
    put_bool(result, item >= 0);
    if (item >= 0) {
        int most = Item_IsEquipment(item) ? 1 : 99;

        item_counts[item] = (u8)clamp_int((int64_t)item_counts[item] + args[1].number, 0, most);
    }
    return NULL;
}

static const char *count_of(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item;

    if (count != 1 || args[0].type != PORT_VERDOT_TEXT) {
        return "count_of takes an item's name";
    }
    item = named_item(&args[0]);
    put_int(result, item >= 0 ? item_counts[item] : 0);
    return NULL;
}

static const char *current_map(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, map_slots[current_map_slot & 1].loaded ? map_slots[current_map_slot & 1].tag : -1);
    return count == 0 ? NULL : "map takes nothing";
}

static const char *enemy_alive(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const Entity *enemy;

    if (!takes_ints(args, count, 1)) {
        return "enemy_alive takes an enemy";
    }
    enemy = enemy_of(args[0].number);
    put_bool(result, enemy != NULL && enemy->hit_points > 0);
    return NULL;
}

/* The enemy of a handle in args[0], or NULL with the problem */
static Entity *enemy_asked(const PortVerdotValue *args, int count, int wanted, const char **problem) {
    Entity *enemy;

    if (!takes_ints(args, count, wanted)) {
        *problem = "an enemy's function takes the enemy (and a number to set)";
        return NULL;
    }
    enemy = enemy_of(args[0].number);
    *problem = enemy == NULL ? "the enemy is gone (HolylandEnemy.alive says so)" : NULL;
    return enemy;
}

static const char *enemy_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_int(result, enemy->hit_points);
    }
    return problem;
}

static const char *enemy_set_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    Entity *enemy = enemy_asked(args, count, 2, &problem);

    (void)result;
    if (enemy != NULL) {
        enemy->hit_points = (u16)clamp_int(args[1].number, 0, enemy->params->hit_points);
    }
    return problem;
}

static const char *enemy_max_hp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_int(result, enemy->params->hit_points);
    }
    return problem;
}

static const char *enemy_kind(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_int(result, enemy->spawn_info->type_id);
    }
    return problem;
}

static const char *enemy_position(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_place(result, enemy->model->position[0], enemy->model->position[1], enemy->model->position[2]);
    }
    return problem;
}

static const char *object_here(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    if (!takes_ints(args, count, 1)) {
        return "object_here takes an object";
    }
    put_bool(result, object_of(args[0].number) != NULL);
    return NULL;
}

/* The object of a number in args[0], or NULL with the problem */
static MapObject *object_asked(const PortVerdotValue *args, int count, int wanted, const char **problem) {
    MapObject *object;

    if (!takes_ints(args, count, wanted)) {
        *problem = "an object's function takes the object (and a number)";
        return NULL;
    }
    object = object_of(args[0].number);
    *problem = object == NULL ? "the object's map is not loaded (HolylandObject.here says so)" : NULL;
    return object;
}

static const char *object_position(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, 1, &problem);

    if (object != NULL) {
        put_place(result, object->model->position.x, object->model->position.y, object->model->position.z);
    }
    return problem;
}

static const char *object_signal(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, 2, &problem);

    (void)result;
    if (object != NULL) {
        MapObject_Signal(object, clamp_int(args[1].number, 0, 1));
    }
    return problem;
}

/* An order to one of a kind whose script thinks (game/verdot_creature.h): (enemy, what, a number or a place) */
static const char *enemy_order(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static const struct {
        const char *name;
        VerdotOrderKind kind;
        int takes; /* 0 nothing, 1 a number, 2 a place, 3 a place or "player" */
    } kOrders[] = {
        {"stand", VERDOT_ORDER_STAND, 0}, {"walk", VERDOT_ORDER_WALK, 3},     {"run", VERDOT_ORDER_RUN, 3},
        {"turn", VERDOT_ORDER_TURN, 3},   {"melee", VERDOT_ORDER_MELEE, 1},   {"ranged", VERDOT_ORDER_RANGED, 1},
        {"guard", VERDOT_ORDER_GUARD, 0}, {"dodge", VERDOT_ORDER_DODGE, 0},   {"act", VERDOT_ORDER_ACT, 1},
    };
    VerdotOrder order = {VERDOT_ORDER_STAND, 0, {0.0f, 0.0f, 0.0f}, 0};
    const char *problem = NULL;
    Entity *enemy;
    size_t i;

    (void)result;
    if (count < 2 || args[0].type != PORT_VERDOT_INT || args[1].type != PORT_VERDOT_TEXT) {
        return "enemy_order takes the enemy and what it is to do";
    }
    enemy = enemy_asked(args, 1, 1, &problem);
    if (enemy == NULL) {
        return problem;
    }
    if (!VerdotCreature_Is(enemy)) {
        return "only a creature of a kind whose script thinks (\"thinks\": true) takes orders";
    }
    for (i = 0; i < sizeof(kOrders) / sizeof(kOrders[0]) && strcmp(kOrders[i].name, args[1].text) != 0; i++) {
    }
    if (i == sizeof(kOrders) / sizeof(kOrders[0])) {
        return "an order is stand, walk, run, turn, melee, ranged, guard, dodge or act";
    }
    order.kind = kOrders[i].kind;
    if (kOrders[i].takes == 1 && count == 3 && args[2].type == PORT_VERDOT_INT) {
        order.number = (int)clamp_int(args[2].number, -1, 0x100);
    } else if (kOrders[i].takes == 3 && count == 3 && args[2].type == PORT_VERDOT_TEXT && strcmp(args[2].text, "player") == 0) {
        order.to_player = 1;
    } else if (kOrders[i].takes >= 2 && count == 3 && args[2].type == PORT_VERDOT_VECTOR3) {
        order.place[0] = args[2].vector[0] / METRES;
        order.place[1] = -args[2].vector[1] / METRES;
        order.place[2] = -args[2].vector[2] / METRES;
    } else if (kOrders[i].takes != 0 || count != 2) {
        return kOrders[i].takes == 1 ? "that order takes a number" : "that order takes a place (Vector3) or \"player\"";
    }
    if (!VerdotCreature_Give(enemy, &order)) {
        return order.kind == VERDOT_ORDER_ACT ? "an action is 0 to 31" : "an attack is 0 to 2";
    }
    return NULL;
}

/* An action or attack of its own running (busy), or none: (enemy) */
static const char *enemy_busy(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_bool(result, enemy->busy_flags != 0);
    }
    return problem;
}

/* How far the player is, in metres, along the ground: (enemy) */
static const char *enemy_player_distance(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_float(result, enemy->distance_to_player * METRES);
    }
    return problem;
}

/* It notices the player now (the game's kinds' senses, every 10 frames: sight in front, nearness, being hit): (enemy) */
static const char *enemy_sees_player(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const Entity *enemy = enemy_asked(args, count, 1, &problem);

    if (enemy != NULL) {
        put_bool(result, (int)((u64)enemy->flags >> 33) & 1);
    }
    return problem;
}

const PortVerdotFunction port_verdot_game_functions[] = {
    {"player_hp", player_hp},
    {"player_max_hp", player_max_hp},
    {"player_mp", player_mp},
    {"player_max_mp", player_max_mp},
    {"player_set_hp", player_set_hp},
    {"player_set_mp", player_set_mp},
    {"player_hurt", player_hurt},
    {"player_position", player_position},
    {"player_worn", player_worn},
    {"player_weapon", player_weapon},
    {"give", give},
    {"count_of", count_of},
    {"map", current_map},
    {"enemy_alive", enemy_alive},
    {"enemy_hp", enemy_hp},
    {"enemy_set_hp", enemy_set_hp},
    {"enemy_max_hp", enemy_max_hp},
    {"enemy_kind", enemy_kind},
    {"enemy_position", enemy_position},
    {"enemy_order", enemy_order},
    {"enemy_busy", enemy_busy},
    {"enemy_player_distance", enemy_player_distance},
    {"enemy_sees_player", enemy_sees_player},
    {"object_here", object_here},
    {"object_position", object_position},
    {"object_signal", object_signal},
    {NULL, NULL},
};

/* ---- Creatures of kinds with behaviours: told when they come into play and leave it ------------------------------ */
static u16 told_life[ENTITIES]; /* the life of each place last told as having come, 0: none told */

static int has_behaviour(const Entity *entity) {
    return entity->spawn_info != NULL && port_content_creature_behaviour(entity->spawn_info->type_id) != NULL;
}

static int any_behaviours(void) {
    static int any = -1; /* (the mods' content does not change once the game starts) */
    int kind;

    for (kind = 0; any < 0 && kind < port_content_creature_limit(); kind++) {
        if (port_content_creature_behaviour(kind) != NULL) {
            any = 1;
        }
    }
    any = any < 0 ? 0 : any;
    return any;
}

static void tell_creatures(void) {
    int place;

    count_lives();
    for (place = 0; place < ENTITIES; place++) {
        const Entity *entity = &entity_pool[0][0] + place;
        int now = present[place] && entity->hit_points > 0 && has_behaviour(entity);

        if (told_life[place] != 0 && (!now || told_life[place] != lives[place])) {
            int64_t gone = ((int64_t)told_life[place] << 16) | place;

            told_life[place] = 0;
            port_verdot_event(PORT_VERDOT_CREATURE_GONE, &gone, 1);
        }
        if (now && told_life[place] == 0) {
            int64_t came[2];

            came[0] = entity->spawn_info->type_id;
            came[1] = ((int64_t)lives[place] << 16) | place;
            told_life[place] = lives[place];
            port_verdot_event(PORT_VERDOT_CREATURE_APPEARED, came, 2);
        }
    }
}

/* ---- What happens ------------------------------------------------------------------------------------------------ */
void Verdot_Poll(void) {
    static uint64_t last_vblank;
    static int last_map = -1;
    uint64_t vblank = port_vblank_count();
    int64_t frames = last_vblank != 0 && vblank > last_vblank ? (int64_t)(vblank - last_vblank) : 1;
    int64_t map_now;

    last_vblank = vblank;
    if (Quick_WhyNotInPlay() != NULL) {
        return;
    }
    map_now = map_slots[current_map_slot & 1].tag;
    if (map_now != last_map) {
        last_map = (int)map_now;
        port_verdot_event(PORT_VERDOT_MAP_ENTERED, &map_now, 1);
    }
    if (any_behaviours()) {
        tell_creatures();
    }
    frames = frames > 30 ? 30 : frames; /* (after a pause or a load, a frame's worth, not the time away) */
    port_verdot_event(PORT_VERDOT_FRAME, &frames, 1);
}

void Verdot_ItemUsed(int item) {
    int64_t arg = item;

    port_verdot_event(PORT_VERDOT_ITEM_USED, &arg, 1);
}

void Verdot_EnemyHurt(Entity *enemy, int damage, int by_weapon, int magic) {
    int64_t handle = Verdot_EnemyHandle(enemy);
    int64_t hurt[4];

    hurt[0] = handle;
    hurt[1] = damage;
    hurt[2] = enemy->hit_points == 0;
    hurt[3] = by_weapon != 0;
    if (by_weapon) {
        int64_t hit[4];

        hit[0] = player_state.weapon + ITEM_WEAPON_FIRST;
        hit[1] = handle;
        hit[2] = damage;
        hit[3] = enemy->hit_points == 0;
        port_verdot_event(PORT_VERDOT_WEAPON_HIT, hit, 4);
    }
    if (magic >= 0) {
        int64_t hit[4];

        hit[0] = magic;
        hit[1] = handle;
        hit[2] = damage;
        hit[3] = enemy->hit_points == 0;
        port_verdot_event(PORT_VERDOT_MAGIC_HIT, hit, 4);
    }
    port_verdot_event(PORT_VERDOT_ENEMY_HURT, hurt, 4);
}

void Verdot_UsePressed(void) {
    const void *current = view_ray_status.current;
    int64_t number;

    if (current < (const void *)map_slot_objects || current >= (const void *)(map_slot_objects + 2)) {
        return; /* (not a map object: an event, an entity) */
    }
    number = told_object((const MapObject *)current);
    if (number >= 0) {
        port_verdot_event(PORT_VERDOT_OBJECT_USED, &number, 1);
    }
}

void Verdot_ObjectSignalled(MapObject *object, int signal) {
    int64_t args[2];

    args[0] = told_object(object);
    args[1] = signal;
    if (args[0] >= 0) {
        port_verdot_event(PORT_VERDOT_OBJECT_SIGNALLED, args, 2);
    }
}

void Verdot_ObjectStruck(MapObject *object, int magic) {
    int64_t args[2];

    args[0] = told_object(object);
    args[1] = magic;
    if (args[0] >= 0) {
        port_verdot_event(PORT_VERDOT_OBJECT_STRUCK, args, 2);
    }
}

void Verdot_MagicCast(int magic) {
    int64_t arg = magic;

    port_verdot_event(PORT_VERDOT_MAGIC_CAST, &arg, 1);
}

void Verdot_PlayerHit(int damage) {
    int64_t arg = damage;

    port_verdot_event(PORT_VERDOT_PLAYER_HIT, &arg, 1);
}

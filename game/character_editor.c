/* PC-only Developer editor. All calls run on the game thread at the overlay's vblank. */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "common.h"
#include "entity/entity.h"
#include "map/map.h"
#include "port/character_editor.h"

extern char *entity_params;
extern MapSlot map_slots[2];
extern int current_map_slot;
extern Entity entity_pool[][0x80];
extern int map_spawn_counts[2];

/* Indexed exactly like chr.prm. The unnamed tail gets its numeric ID below. */
static const char *const creature_names[] = {
    "ManEater", "RemovedReaper", "GreenSlime", "PoisonSlime", "RemovedManEater",
    "Scorpion", "Spider", "GiantSpider", "AcidCrawlerMansionEdge", "DragonFly",
    "BloodBat", "Beetle", "Critter", "Snake", "LavaLizard", "FireLord",
    "Salamander", "Widdaconda", "Phagos", "EarthBeetle", "GiantBeetle",
    "LivingStatue", "StoneGuardian", "Sentinel", "LivingArmor", "GoldenStatue",
    "Unknown(26)", "Sol", "ArrowLauncher", "WindyFace", "Watcher", "Slasher",
    "GiantClub", "GiantArm", "EarthKing", "Genean", "Fadin", "MasterFadin",
    "LavaFace", "FrostBeetle", "Makara", "AquaLizard", "BeetleRed", "SeaFang",
    "Widda", "WiddaQueen", "WiddaArcher", "Skull", "Unknown(48)", "DarkFlower",
    "SkeletonSwordShield", "SkeletonVest", "SkeletonAxeShield", "SkeletonArcher",
    "Skeleton", "FortZombie", "LivingDeadMiner", "AncientKing", "HighSkeleton",
    "MinionHellHound", "Bell", "Mummy", "AdeptMummy", "RemovedSpinalKnight",
    "GiantLeader", "Unknown(65)", "Malice", "FireElemental", "EarthElemental",
    "WindElemental", "WaterElemental", "DarkSuccubus", "DarkKnight", "DarkSoldier",
    "FireGenie", "GreaterDemon", "DarkArcher", "Unknown(77)", "DarkSorcerer",
    "Unknown(79)", "IceGolem", "Larva", "DarkPuppet", "DarkBird", "ParaStool",
    "ReaperTree", "Crow", "Stool", "AtlasStatue", "FigureHead", "FishStatue",
    "EyeSecurity", "ExpeditionArcher", "ExpeditionSoldier", "RemovedJouster(94)",
    "RemovedRedKnight(95)", "RemovedLeatherMan(96)", "ZombieLeeMaynor",
    "FatWidda", "FinalBoss", "Unknown(100)", "UnknownGirl", "ShaneLloyd",
    "DavidBunch", "LynnGenne", "SharylGenne", "SharylGenneBed",
    "DuhrinPathwarden", "CecileYeala", "HarmurahForgefistFreed",
    "Unknown(110)", "Unknown(111)", "JemarcNeely", "ChadBreshers",
    "UnknownMan", "MarcusZan", "UnknownWoman", "UnknownGuy", "OaghBurleigh",
    "HarmurahForgefistWorking", "MistaFopa", "BelrixPsytar", "LeeMaynor",
    "Dog", "Akryal", "Unknown(125)", "RamirezMartin", "Unknown(127)",
    "PaulHutchinson", "Unknown(129)", "AeineVigil", "Unknown(131)",
    "JoshuaGriffin", "JohnPark", "LyleKagata", "LyleKagataDark",
    "KyleCampbell", "Septieggo", "ForestGuardian", "Unknown(139)",
    "Unknown(140)", "Unknown(141)", "Unknown(142)", "Unknown(143)",
    "Unknown(144)", "Unknown(145)", "Unknown(146)", "Unknown(147)",
    "Unknown(148)", "Unknown(149)", "SkeletonSwordShieldSpecial",
    "GiantSpiderLate", "MiniBeetle", "Unknown(153)", "SkeletonBellRinger",
    "MutantWall", "MutantFloor", "MutantCeiling", "LavaBird", "Onyx",
    "WiddaEarly", "WiddaArcherEarly", "LynnGenneMourn", "ChadBreshersLate",
    "HighSkeletonLate", "AcidCrawler", "Unknown(166)",
    "SkeletonSwordShieldRed", "SkeletonArcherBell", "Unknown(169)",
    "EarthKingFrozen", "WiddaArcherExtra"
};

const char *port_character_name(int record) {
    static char unknown[24];
    if (record < 0 || record >= PORT_CHARACTER_COUNT) return NULL;
    if (record < (int)(sizeof(creature_names) / sizeof(creature_names[0])))
        return creature_names[record];
    snprintf(unknown, sizeof(unknown), "Unknown(%d)", record);
    return unknown;
}

typedef struct { unsigned short offset; unsigned char width, is_float; double min, max; } Field;
static const Field fields[PORT_CHR_FIELD_COUNT] = {
    {0x0A, 2, 0, 1, 65535},      /* HP */
    {0x0E, 2, 0, 0, 65535},      /* XP */
    {0x0C0, 4, 1, 0, 1000},     /* movement scale */
    {0x0D2, 1, 0, 0, 255},      /* scale byte */
    {0x0E6, 2, 0, 0, 65535},    /* physical defense */
    {0x0E8, 2, 0, 0, 65535},    /* magical defense */
    {0x230, 2, 0, 0, 65535},    /* gold */
    {0x232, 2, 0, 0, 65535},    /* first item drop (0xFFFF means none) */
    {0x236, 1, 0, 0, 100}       /* first item chance */
};

int port_character_ready(void) {
    return entity_params != NULL && map_slots[current_map_slot & 1].loaded != 0;
}

static unsigned char *field_ptr(int record, PortCharacterField field) {
    if (!port_character_ready() || record < 0 || record >= PORT_CHARACTER_COUNT ||
        field < 0 || field >= PORT_CHR_FIELD_COUNT) return NULL;
    return (unsigned char *)entity_params + record * 0x450 + fields[field].offset;
}

int port_character_get(int record, PortCharacterField field, double *value) {
    unsigned char *p = field_ptr(record, field);
    uint16_t word;
    float number;
    if (!p || !value) return 0;
    if (fields[field].is_float) {
        memcpy(&number, p, 4); *value = number;
    } else if (fields[field].width == 2) {
        memcpy(&word, p, 2); *value = word;
    } else *value = *p;
    return 1;
}

int port_character_set(int record, PortCharacterField field, double value) {
    unsigned char *p = field_ptr(record, field);
    uint16_t word;
    float number;
    if (!p || !isfinite(value) || value < fields[field].min || value > fields[field].max) return 0;
    if (fields[field].is_float) {
        number = (float)value; memcpy(p, &number, 4);
    } else {
        if (floor(value) != value) return 0;
        if (fields[field].width == 2) { word = (uint16_t)value; memcpy(p, &word, 2); }
        else *p = (unsigned char)value;
    }
    return 1;
}

int port_character_read_byte(int record, int offset, int *value) {
    if (!port_character_ready() || !value || record < 0 || record >= PORT_CHARACTER_COUNT ||
        offset < 0 || offset >= 0x450) return 0;
    *value = (unsigned char)entity_params[record * 0x450 + offset];
    return 1;
}

int port_character_write_byte(int record, int offset, int value) {
    if (!port_character_ready() || record < 0 || record >= PORT_CHARACTER_COUNT ||
        offset < 0 || offset >= 0x450 || value < 0 || value > 255) return 0;
    entity_params[record * 0x450 + offset] = (char)value;
    return 1;
}

int port_character_transfer(int source, int destination, int swap) {
    unsigned char temp[0x450];
    unsigned char *from, *to;
    if (!port_character_ready() || source < 0 || source >= PORT_CHARACTER_COUNT ||
        destination < 0 || destination >= PORT_CHARACTER_COUNT || source == destination) return 0;
    from = (unsigned char *)entity_params + source * 0x450;
    to = (unsigned char *)entity_params + destination * 0x450;
    memcpy(temp, to, sizeof(temp));
    memcpy(to, from, sizeof(temp));
    if (swap) memcpy(from, temp, sizeof(temp));
    return 1;
}

int port_character_instances(PortCharacterInstance *out, int capacity) {
    int slot = current_map_slot & 1, count = 0, i;
    if (!port_character_ready() || !out || capacity <= 0) return 0;
    for (i = 0; i < map_spawn_counts[slot] && i < 0x80 && count < capacity; ++i) {
        Entity *e = &entity_pool[slot][i];
        if (!e->spawn_info || !e->params || !e->model) continue;
        out[count].spawn_index = i;
        out[count].record_id = e->spawn_info->type_id;
        out[count].hp = e->hit_points;
        out[count].hp_max = e->params->hit_points;
        out[count].x = e->model->position[0];
        out[count].y = e->model->position[1];
        out[count].z = e->model->position[2];
        ++count;
    }
    return count;
}

int port_character_set_instance_hp(int spawn_index, int hp) {
    int slot = current_map_slot & 1;
    if (!port_character_ready() || spawn_index < 0 || spawn_index >= map_spawn_counts[slot] ||
        spawn_index >= 0x80 || hp < 0 || hp > 32767 || !entity_pool[slot][spawn_index].params) return 0;
    entity_pool[slot][spawn_index].hit_points = hp;
    return 1;
}

int port_character_move_instance(int spawn_index, float x, float y, float z) {
    int slot = current_map_slot & 1;
    Entity *e;
    if (!port_character_ready() || spawn_index < 0 || spawn_index >= map_spawn_counts[slot] ||
        spawn_index >= 0x80 || !isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
    e = &entity_pool[slot][spawn_index];
    if (!e->model) return 0;
    e->model->position[0] = x; e->model->position[1] = y; e->model->position[2] = z;
    return 1;
}

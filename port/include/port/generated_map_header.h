#ifndef PORT_GENERATED_MAP_HEADER_H
#define PORT_GENERATED_MAP_HEADER_H
#include <stdint.h>
#include "port/floor_plan.h"
#include "port/generated_geometry.h"
#include "port/generated_environment.h"

/* Offsets are measured from the start of the completed synthetic map image.
   These must come from the actual packet, collision and script writer; the
   header builder cannot invent valid sections from a floor-plan image. */
typedef struct {
    uint32_t image_bytes;
    uint32_t model_offset;
    uint32_t collision_offset;
    uint32_t object_model_offset;
    uint32_t skinned_object_model_offset;
    uint32_t object_collision_offset;
    uint32_t object_motion_offset;
    uint32_t packet_offset;
    uint32_t sound_offset;
    uint32_t script_offset;
    uint16_t model_count, flag_block_count;
    uint16_t plain_object_model_count, skinned_object_model_count;
    uint16_t object_collision_count, object_motion_count, extra_model_count;
    uint16_t object_count, enemy_spawn_count, item_count;
    uint16_t extra_record_count;
} PortGeneratedMapLayout;

/* Returns 0 if the plan, spawn, record count or required section offsets are
   invalid. One merged face currently represents one map record. */
int port_generated_header_build(uint8_t header[0x80], const FloorPlan *plan,
                                const GeneratedGeometry *geometry, int spawn_x, int spawn_y,
                                const PortGeneratedEnvironment *environment,
                                const PortGeneratedMapLayout *layout);
#endif

#ifndef PORT_GENERATED_MODEL_H
#define PORT_GENERATED_MODEL_H
#include <stddef.h>
#include <stdint.h>
#include "port/generated_geometry.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { PORT_CEILING_STANDARD=0, PORT_CEILING_DOME=1, PORT_CEILING_CAVE=2 };
typedef struct {
    int seed,octaves;
    float persistence,lacunarity;
    int enabled[13]; /* chamber floor/wall/ceiling/cornice/rail/dado, beam, corridor equivalents */
    int blend_seed,blend_octaves;
    float blend_persistence,blend_lacunarity;
    int blend_enabled[13]; /* texture set B */
    int warp_seed,warp_octaves;
    float warp_persistence,warp_lacunarity;
    float uv_strength,boundary_strength; /* world units */
    int uv_enabled[13],boundary_enabled[13];
    int baseline[2][13]; /* texture sets A and B, 0..255 */
    int color_range; /* maximum vertex color deviation, 0..255 */
    int draw_tile_256; /* use 256-unit blocks even with blending or UV effects */
    /* A nonzero starting depth enables cave wall meshes. Heights are measured from the floor. */
    int cave_start, cave_range, cave_seed, cave_open_top;
    float cave_low_height, cave_high_height;
    int cave_zone_styles; /* explicit independent zone settings */
    int corridor_cave_start, corridor_cave_range;
    int spline_enabled[2],spline_min_pull[2],spline_max_pull[2],spline_resolution[2];
    int ceiling_open_top;
    float ceiling_zone_height[2];
    int ceiling_style[2], ceiling_height[2]; /* PORT_CEILING_*; visual recess 0..8192 above zone plane */
} PortSurfaceNoise;

/* One PosedModelFile per merged face. Supply the model data setup header of
   an actual donor floor/wall block; its GS texture state is preserved.
   The returned buffer contains concatenated files, indexed by surface order.
   Each record using model i must be positioned at anchors[i] with unit scale. */
int port_generated_models_write(const GeneratedGeometry *geometry,
                                const uint8_t floor_block_header[0x90],
                                const uint8_t wall_block_header[0x90],
                                uint8_t **data, size_t *size,
                                GeneratedVertex **anchors);
int port_generated_models_write_ceiling(const GeneratedGeometry *geometry,
                                const uint8_t floor_header[0x90],const uint8_t wall_header[0x90],
                                const uint8_t ceiling_header[0x90],
                                uint8_t **data,size_t *size,GeneratedVertex **anchors);
int port_generated_models_write_trimmings(const GeneratedGeometry *geometry,
    const uint8_t floor_header[0x90],const uint8_t wall_header[0x90],
    const uint8_t ceiling_header[0x90],const uint8_t trim_headers[4][0x90],
    uint8_t **data,size_t *size,GeneratedVertex **anchors);
int port_generated_models_write_noise(const GeneratedGeometry *geometry,
    const uint8_t floor_header[0x90],const uint8_t wall_header[0x90],
    const uint8_t ceiling_header[0x90],const uint8_t trim_headers[4][0x90],
    const PortSurfaceNoise *noise,uint8_t **data,size_t *size,GeneratedVertex **anchors);
int port_generated_models_write_blend(const GeneratedGeometry *geometry,
    const uint8_t floor_header[0x90],const uint8_t wall_header[0x90],
    const uint8_t ceiling_header[0x90],const uint8_t trim_headers[4][0x90],
    const uint8_t set_b_headers[6][0x90],const PortSurfaceNoise *noise,
    uint8_t **data,size_t *size,GeneratedVertex **anchors);
int port_generated_models_write_zone_materials(const GeneratedGeometry *geometry,
    const uint8_t primary[13][0x90],const uint8_t blend[13][0x90],
    const PortSurfaceNoise *noise,uint8_t **data,size_t *size,GeneratedVertex **anchors);
/* Fetch the first textured block of each selected donor record model from
   the open disc. Model indices refer to that map's record model section. */
int port_generated_model_donor_read(int disc_map, unsigned floor_model_index,
                                    unsigned wall_model_index,
                                    uint8_t floor_header[0x90],
                                    uint8_t wall_header[0x90]);
/* Optional donor sky record: high-bit backdrop record and its posed model. */
int port_generated_sky_from_disc(int disc_map,uint8_t record[0x80],
                                 uint8_t **model,size_t *model_size);
#ifdef __cplusplus
}
#endif
#endif

#ifndef PORT_GENERATED_GEOMETRY_H
#define PORT_GENERATED_GEOMETRY_H
#include <stddef.h>
#include "port/floor_plan.h"

/* Coordinates follow the game: X and Z horizontal, Y decreases upward. */
#define GENERATED_CELL_SIZE 256.0f
#define GENERATED_ROOM_HEIGHT 1024.0f
#define GENERATED_FLOOR_Y 0.0f
typedef struct { float x,y,z; } GeneratedVertex;
typedef enum { GENERATED_FLOOR=0, GENERATED_WALL=1, GENERATED_CEILING=2,
               GENERATED_DADO=3, GENERATED_RAIL=4, GENERATED_CORNICE=5,
               GENERATED_BEAM=6 } GeneratedSurfaceKind;
typedef struct { int enabled, height, depth, position; } GeneratedTrim;
/* Original straight opening endpoints and its final clear door width. */
typedef struct { float x0,z0,x1,z1,width; } GeneratedDoorGap;
typedef struct {
    int wall_depth;
    GeneratedTrim trim[3];
    int complex_collisions;
    int beam_enabled, beam_width; /* beam_width is a legacy field; the wall depth determines beam dimensions */
    int rail_mode; /* 0: middle rail, 1: lip above dado, 2: lip below cornice */
    GeneratedTrim corridor_trim[3];
    int corridor_rail_mode;
    int beam_to_low_ceiling;
    int sill_enabled, sill_height;
    int transom_enabled, transom_height;
    int corridor_wall_depth; /* independent corridor inset */
    int cave_beam_depth;
    const GeneratedDoorGap *door_gaps; /* borrowed, only for successfully placed doors */
    size_t door_gap_count;
} GeneratedWallTrimmings;
typedef struct {
    GeneratedVertex corners[4];
    GeneratedVertex collision_corners[4];
    int collision_enabled;
    GeneratedSurfaceKind kind;
    int cell_x, cell_y;
    float spline_texture_offset; /* distance along carved wall contour */
    int zone; /* 1 chamber, 2 corridor; transition beams use 0 */
} GeneratedSurface;
typedef struct {
    GeneratedSurface *surfaces; size_t count;
    /* Borrowed topology, valid while producing render models; never modified or freed here. */
    const FloorPlan *plan;const uint8_t *cuts,*zones;
    int spline_applied;
} GeneratedGeometry;
typedef struct {
    GeneratedVertex corners[3];
    GeneratedSurfaceKind kind;
} GeneratedCollisionTriangle;

/* Covers every open cell with merged, nonoverlapping floor rectangles. Consecutive exposed
   wall edges of the same orientation form one long face. Shared geometry feeds both the
   graphics and collision builders; each face uses exactly two triangles. */
int generated_geometry_build(const FloorPlan *plan, float floor_y, float wall_height,
                             GeneratedGeometry *geometry);
int generated_geometry_build_smoothed(const FloorPlan *plan,const uint8_t *cuts,
                                     float floor_y,float wall_height,GeneratedGeometry *geometry);
int generated_geometry_build_ceiling(const FloorPlan *plan,const uint8_t *cuts,
                                    float floor_y,float wall_height,int ceiling,
                                    GeneratedGeometry *geometry);
int generated_geometry_build_trimmings(const FloorPlan *plan,const uint8_t *cuts,
    float floor_y,float wall_height,int ceiling,const GeneratedWallTrimmings *trimmings,
    GeneratedGeometry *geometry);
int generated_geometry_build_trimmings_zones(const FloorPlan *plan,const uint8_t *cuts,
    const uint8_t *zones,float floor_y,float chamber_height,float corridor_height,
    int ceiling,const GeneratedWallTrimmings *trimmings,GeneratedGeometry *geometry);
int generated_geometry_split_visual_surfaces(GeneratedGeometry *geometry,const int detailed[6]);
/* Standard generated room: floor Y=0 and walls from Y=0 to Y=-1024. */
int generated_geometry_build_room(const FloorPlan *plan, GeneratedGeometry *geometry);
/* Two collision triangles per rendered quad, copied from its exact vertices.
   The caller owns the returned array (free with generated_collision_free). */
int generated_collision_build(const GeneratedGeometry *geometry,
                              GeneratedCollisionTriangle **triangles, size_t *count);
void generated_collision_free(GeneratedCollisionTriangle *triangles);
void generated_geometry_free(GeneratedGeometry *geometry);
#endif

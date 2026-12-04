#ifndef PORT_FLOOR_PLAN_H
#define PORT_FLOOR_PLAN_H
#include <stdint.h>
#include <stddef.h>

/* Row-major cells: 0 = wall, 1 = floor. Caller owns cells (free with floor_plan_free).
   Wall cells remain intact for later region-based lava/decorative placement. */
typedef struct {
    int width, height;
    uint8_t *cells;
} FloorPlan;

typedef struct {
    int width, height;             /* normalized to multiples of 4, 16..512 */
    int seed;                      /* 1..999999999 */
    int density;                   /* 0..100 */
    int rule;                      /* 90 or 150 */
    int mirror;
    const char *configuration;     /* one of floor_plan_configuration_name() */
    int finisher, aftermath;
    int enclosure;                 /* 1..8 */
    int flood_below;               /* strictly smaller regions are filled */
    int connect;
    int respect_symmetry;
    int finisher_type;             /* 0 = Finisher, 1 = Finisher2 */
    int terminus;                  /* final corner-contact cleanup; default on */
} FloorPlanOptions;

typedef struct {
    int cell_count;
    int min_x, min_y, max_x, max_y; /* inclusive cell coordinates */
    int touches_edge;              /* excludes enclosed areas when selecting decoration */
} FloorWallRegion;

size_t floor_plan_configuration_count(void);
const char *floor_plan_configuration_name(size_t index);
/* Clamp to 16..512, then round down to a multiple of four. */
int floor_plan_normalize_dimension(int value);
FloorPlanOptions floor_plan_village_ruins_options(int seed);
int floor_plan_generate(const FloorPlanOptions *options, FloorPlan *result);
void floor_plan_free(FloorPlan *plan);
/* Returns four-neighbor wall-region area, or 0 for a floor/out-of-bounds cell. */
int floor_plan_wall_region_area(const FloorPlan *plan, int x, int y);
/* Returns total count; fills up to capacity entries (scan order) if regions is non-NULL. */
int floor_plan_wall_regions(const FloorPlan *plan, FloorWallRegion *regions, int capacity);

#endif

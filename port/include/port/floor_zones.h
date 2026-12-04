#ifndef PORT_FLOOR_ZONES_H
#define PORT_FLOOR_ZONES_H
#include <stdint.h>
#include "port/floor_plan.h"
typedef struct { int point_threshold, size_min, size_max; } FloorZoneOptions;
/* One byte per cell: 0 wall (including a smoothed half), 1 chamber, 2 corridor. */
int floor_zones_build(const FloorPlan *plan,const uint8_t *cuts,
                      const FloorZoneOptions *options,uint8_t *zones);
#endif

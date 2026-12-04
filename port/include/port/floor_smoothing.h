#ifndef PORT_FLOOR_SMOOTHING_H
#define PORT_FLOOR_SMOOTHING_H
#include "port/floor_plan.h"
/* 0 = unchanged; 1..4 = the removed NW, NE, SE, SW half of a wall cell. */
typedef struct { int enabled, convex_first, convex_min, concave_min; } FloorSmoothingOptions;
int floor_smoothing_build(const FloorPlan *plan, const FloorSmoothingOptions *options,
                          uint8_t *cuts);
#endif

#ifndef PORT_WALL_SPLINE_H
#define PORT_WALL_SPLINE_H
#include "port/generated_geometry.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int enabled[2],min_pull[2],max_pull[2],resolution[2],depth[2],seed; } WallSplineOptions;
typedef struct { float x,z,u,v; } WallSplinePoint;
typedef struct { WallSplinePoint a,b;int zone; } WallSplineSegment;
typedef struct { int segment,next; } WallSplineRef;
typedef struct {
    WallSplineSegment *segments;size_t count;
    WallSplineRef *refs;size_t ref_count;int *heads,width,height;float strength;
    const FloorPlan *plan;const uint8_t *cuts;
} WallSpline;
int wall_spline_apply(GeneratedGeometry *,const WallSplineOptions *);
int wall_spline_build(const GeneratedGeometry *,const WallSplineOptions *,WallSpline *);
void wall_spline_sample(const WallSpline *,float x,float z,int zone,float *dx,float *dz);
void wall_spline_free(WallSpline *);
int wall_spline_segment_safe(const WallSpline *,float x,float z,float u,float v);
/* Used by validation/tests; includes the retained triangle of smoothed wall cells. */
int wall_spline_segment_solid(const FloorPlan *,const uint8_t *,float x,float z,float u,float v);
#ifdef __cplusplus
}
#endif
#endif

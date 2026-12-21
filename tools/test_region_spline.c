
#include "port/wall_spline.h"
#include "port/generated_model.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
int port_disc_find_member(const char *n,uint32_t *s,uint32_t *z){return 0;}
int port_disc_read(uint32_t s,uint32_t n,void *b){return 0;}
static double area(const GeneratedGeometry *g,int kind){double total=0;for(size_t i=0;i<g->count;i++)if(g->surfaces[i].kind==kind){const GeneratedVertex *c=g->surfaces[i].corners;double a=0;for(int k=0;k<4;k++)a+=c[k].x*c[(k+1)%4].z-c[(k+1)%4].x*c[k].z;total+=fabs(a)*0.5;}return total;}
int main(void){
 uint8_t cells[24*24]={0},zones[24*24];memset(zones,1,sizeof(zones));
 for(int z=1;z<23;z++)for(int x=1;x<23;x++)cells[z*24+x]=1;
 for(int z=6;z<=17;z++)for(int x=6;x<=17;x++)cells[z*24+x]=0;
 FloorPlan p={24,24,cells};GeneratedGeometry g={0};assert(generated_geometry_build_trimmings_zones(&p,NULL,zones,0,512,384,1,NULL,&g));
 double old_area=area(&g,GENERATED_FLOOR);WallSplineOptions o={{1,1},{16,16},{32,32},{3,3},{0,0},123456};
 assert(wall_spline_apply(&g,&o));assert(g.spline_applied);
 double added=area(&g,GENERATED_FLOOR)-old_area;assert(added>10000);assert(fabs(area(&g,GENERATED_CEILING)-area(&g,GENERATED_FLOOR))<1);
 int moved=0;for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL){GeneratedSurface s=g.surfaces[i];
 assert(!memcmp(s.corners,s.collision_corners,sizeof(s.corners)));
 assert(s.corners[0].x==s.corners[1].x&&s.corners[0].z==s.corners[1].z);
 moved+=fmodf(s.corners[0].x,256)!=0&&fmodf(s.corners[0].z,256)!=0;
 assert(wall_spline_segment_solid(&p,NULL,s.corners[0].x,s.corners[0].z,s.corners[3].x,s.corners[3].z));}
 /* Carved caps are triangles confined to a 512-unit patch, including
    their collision faces. This prevents oversized near-plane draw faces. */
 int caps=0;
 for(size_t i=0;i<g.count;i++){
  GeneratedSurface *s=&g.surfaces[i];
  if((s->kind!=GENERATED_FLOOR&&s->kind!=GENERATED_CEILING)||memcmp(&s->corners[2],&s->corners[3],sizeof(GeneratedVertex)))continue;
  float xmin=1e30f,xmax=-1e30f,zmin=1e30f,zmax=-1e30f;
  for(int k=0;k<4;k++){xmin=fminf(xmin,s->corners[k].x);xmax=fmaxf(xmax,s->corners[k].x);zmin=fminf(zmin,s->corners[k].z);zmax=fmaxf(zmax,s->corners[k].z);}
  assert(xmax-xmin<=512&&zmax-zmin<=512);
  assert(!memcmp(s->corners,s->collision_corners,sizeof(s->corners)));caps++;
 }
 assert(caps>0);
 assert(moved>10);
 int details[6]={0};assert(generated_geometry_split_visual_surfaces(&g,details));
 uint8_t h[13][0x90]={0},*blob=NULL;size_t size=0;GeneratedVertex *anchors=NULL;PortSurfaceNoise noise={0};
 noise.octaves=noise.blend_octaves=noise.warp_octaves=1;noise.lacunarity=noise.blend_lacunarity=noise.warp_lacunarity=2;
 noise.spline_enabled[0]=noise.spline_enabled[1]=1;noise.spline_resolution[0]=noise.spline_resolution[1]=3;
 assert(port_generated_models_write_zone_materials(&g,h,NULL,&noise,&blob,&size,&anchors));free(blob);free(anchors);
 /* Perlin relief must remain active after the region carving stage. */
 noise.cave_zone_styles=1;noise.cave_start=noise.corridor_cave_start=60;
 noise.cave_range=noise.corridor_cave_range=60;noise.cave_low_height=384;noise.cave_high_height=512;
 blob=NULL;anchors=NULL;size_t rough_size=0;
 assert(port_generated_models_write_zone_materials(&g,h,NULL,&noise,&blob,&rough_size,&anchors));
 assert(rough_size>size);free(blob);free(anchors);
 printf("PASS: actual carved wall footprint, %.0f square units of added walkable floor, matching ceiling and wall collisions, and model encoding.\n",added);
 generated_geometry_free(&g);
 /* A one-cell wall neck must remain connected after both sides are carved. */
 memset(cells,0,sizeof(cells));for(int z=1;z<23;z++)for(int x=1;x<23;x++)cells[z*24+x]=1;
 for(int z=8;z<=12;z++)for(int x=4;x<=17;x++)if(x<=8||x>=13)cells[z*24+x]=0;
 for(int x=9;x<=12;x++)cells[10*24+x]=0;
 assert(generated_geometry_build_trimmings_zones(&p,NULL,zones,0,512,384,1,NULL,&g));assert(wall_spline_apply(&g,&o));
 float low=1e20f,high=-1e20f,plane=10.5f*256;int crossings=0;
 for(size_t i=0;i<g.count;i++)if(g.surfaces[i].kind==GENERATED_WALL){
  GeneratedVertex a=g.surfaces[i].corners[0],b=g.surfaces[i].corners[3];
  if((a.x>plane)==(b.x>plane))continue;float z=a.z+(b.z-a.z)*(plane-a.x)/(b.x-a.x);
  if(z>=10*256&&z<=11*256){low=fminf(low,z);high=fmaxf(high,z);crossings++;}
 }
 assert(crossings==2&&high-low>=15);generated_geometry_free(&g);
 puts("PASS: one-cell wall neck survives carving.");return 0;
}

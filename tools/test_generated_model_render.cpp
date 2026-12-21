#include "port/generated_model.h"
#include "port/render.h"
#include <cassert>
#include <cstdlib>
extern "C" int port_disc_find_member(const char *,uint32_t *,uint32_t *){return 0;}
extern "C" int port_disc_read(uint32_t,uint32_t,void *){return 0;}
int main(){
  GeneratedSurface surface={};surface.kind=GENERATED_FLOOR;
  surface.corners[0]={0,0,0};surface.corners[1]={256,0,0};
  surface.corners[2]={256,0,256};surface.corners[3]={0,0,256};
  GeneratedGeometry geometry={&surface,1};
  uint8_t donor[0x90]={0};uint8_t *bytes=nullptr;size_t size=0;GeneratedVertex *anchors=nullptr;
  assert(port_generated_models_write(&geometry,donor,donor,&bytes,&size,&anchors));
  assert(rd_mesh_from_block(bytes+0x40+0x10,20,1,RD_GEN_HASH,RD_VF_PACKED16)!=0);
  free(bytes);free(anchors);
}

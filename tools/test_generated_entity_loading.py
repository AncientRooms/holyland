from pathlib import Path
src=Path('out/windows-clang/decomp_src/src/game/entity/entity_pool.c').read_text()
src+='''
#include "port/platform.h"
#include <stdlib.h>
#undef NDEBUG
#include <assert.h>
void __wrap_Entity_SetSpawnedFlags(Entity *entity){}
void __wrap_Effect_FreeForOwner(void *entity){}
int main(int argc,char **argv){
    port_disc_open(argv[1],NULL);
    uint8_t cells[64]={0};for(int y=1;y<7;y++)for(int x=1;x<7;x++)cells[y*8+x]=1;
    FloorPlan plan={8,8,cells};unsigned textures[13]={0};
    PortEnemySpawnOptions enemies={0};enemies.prize_item=114;
    PortItemSpawnOptions items={0};items.prize_item=114;
    uint8_t *image=NULL;size_t bytes=0;
    assert(port_generated_map_image_build_items(&plan,NULL,NULL,0,textures,NULL,0,NULL,NULL,3,3,512,384,NULL,&enemies,&items,&image,&bytes));
    assert(port_generated_install_image(0,image,bytes));void *copy=malloc(bytes);assert(port_generated_copy_map(0,copy,bytes));
    assert(port_generated_map_active(0)&&!port_generated_map_active(1));
    entity_pool_area_size=0x280000+ENTITY_MODEL_WORK_AREA_COUNT*ENTITY_MODEL_WORK_AREA_SIZE;
    entity_pool_area=calloc(1,entity_pool_area_size);assert(entity_pool_area);Entity_ResetAllLists();
    map_slots[0].tag=0;map_slots[1].tag=-1;player_state[0]=player_state[1]=player_state[2]=0;
    Entity entities[6]={0};EntitySpawnInfo spawn[6]={0};EntityParams params[6]={0};
    const int types[6]={54,104,108,0,11,113};const float distances[6]={15000,600,800,100,200,400};
    for(int i=0;i<6;i++){
        spawn[i].type_id=types[i];spawn[i].spawn_x=distances[i];spawn[i].despawn_range=4608;spawn[i].pool_size=5;
        entities[i].spawn_info=&spawn[i];entities[i].params=&params[i];entities[i].pool_slot_index=-1;
        if(types[i]==108)((EntitySpawnFlags *)&spawn[i].spawn_flags)->bytes[4]=250;
        Entity_AppendToWaiting(&entities[i]);
    }
    assert(Entity_PrioritizeGeneratedWaiting());
    assert(waiting_entities_head==&entities[2]);
    assert(entities[2].next==&entities[3]&&entities[3].next==&entities[4]);
    assert(waiting_entities_tail==&entities[0]&&waiting_entity_count==6);
    Entity_StartLoadsInRange();
    assert(loading_entity_count==5&&waiting_entity_count==1&&waiting_entities_head==&entities[0]);
    assert(entities[2].pool_slot_index==0);
    for(int i=1;i<6;i++){
        assert(entities[i].pool_slot_index>=0&&entities[i].pool_slot_index<ENTITY_POOL_SLOT_COUNT);
        for(int j=1;j<i;j++)assert(entities[j].pool_slot_index!=entities[i].pool_slot_index);
    }
    assert(entities[0].pool_slot_index==-1); /* Distant enemy cannot consume a nearby character's model block. */
    /* Releasing a distant active enemy lets a waiting Story NPC acquire that block. */
    Entity_ResetAllLists();
    for(int i=0;i<5;i++){entity_pool_slots[i].head.fields.kind=ENTITY_POOL_READING;entity_pool_slots[i].head.bits.flag_200=1;}
    entity_pool_slots[0].head.word=0;entity_pool_slots[0].head.fields.kind=ENTITY_POOL_READY;
    entity_pool_slots[0].head.fields.unk2=54;entity_pool_slots[0].entity_count=1;
    entities[0].pool_slot_index=0;entities[0].work_area_index=0;Entity_AppendToActive(&entities[0]);
    entities[2].pool_slot_index=-1;Entity_AppendToWaiting(&entities[2]);
    EntityModel chased_model={0};entities[0].model=&chased_model;chased_model.position[0]=100;
    Entity_DespawnOutOfRange();assert(active_entity_count==1); /* Keep a nearby chasing enemy despite its distant spawn. */
    chased_model.position[0]=15000;
    Entity_DespawnOutOfRange();assert(active_entity_count==0&&waiting_entity_count==2&&entity_pool_slots[0].entity_count==0);
    assert(entities[0].pool_slot_index==-1);
    entity_pool_slots[0].reuse_delay=0; /* Native two-frame reuse delay has elapsed. */
    Entity_PrioritizeGeneratedWaiting();Entity_StartLoadsInRange();assert(entities[2].pool_slot_index==0);
    /* On a disc map, the queue retains its native record order. */
    port_generated_clear_image();Entity_ResetAllLists();
    entities[0].pool_slot_index=entities[2].pool_slot_index=-1;
    Entity_AppendToWaiting(&entities[0]);Entity_AppendToWaiting(&entities[2]);
    assert(!Entity_PrioritizeGeneratedWaiting()&&waiting_entities_head==&entities[0]);
    free(copy);free(entity_pool_area);entity_pool_area=NULL;
    puts("PASS: generated-only Story/nearby priority; five distinct dynamic character types queue together; distant enemy exclusion and block reuse; disc queue unchanged.");return 0;
}
'''
Path('out/generated_entity_loading_test.c').write_bytes(src.encode())
import subprocess as sp,json
r=Path.cwd();d=r/'out/windows-clang'
cmd=next(c['command'] for c in json.loads((d/'compile_commands.json').read_text()) if c['file'].endswith('/entity_pool.c'))
sp.run(cmd[:cmd.rindex(' -o ')]+' -o ../generated_entity_loading_test.obj -c ../generated_entity_loading_test.c',cwd=d,check=True)
lines=(d/'build.ninja').read_text().splitlines();i=next(i for i,l in enumerate(lines) if l.startswith('build kf4.exe ') or l.startswith('build kf4.exe:'))
objs=lines[i].split(': ',1)[1].split(' | ')[0].split()[1:];libs=next(l.split(' = ',1)[1] for l in lines[i+1:i+12] if 'LINK_LIBRARIES =' in l)
objs=[o for o in objs if not o.endswith('/entity_pool.c.obj')]
main=next(o for o in objs if o.endswith('/main_host.c.obj'))
sp.run(['llvm-objcopy','--redefine-sym','main=kf4_host_main',main,'../loading_host.obj'],cwd=d,check=True);objs[objs.index(main)]='../loading_host.obj'
rsp=d/'entity_loading_link.rsp';rsp.write_text(' '.join(objs)+' ../generated_entity_loading_test.obj '+libs+' -Wl,--wrap=Entity_SetSpawnedFlags,--wrap=Effect_FreeForOwner -o generated_entity_loading_test.exe')
sp.run(['clang++','@entity_loading_link.rsp'],cwd=d,check=True)
sp.run([str(d/'generated_entity_loading_test.exe'),str(r.parent/'KingsFieldTAC')],cwd=d,check=True)

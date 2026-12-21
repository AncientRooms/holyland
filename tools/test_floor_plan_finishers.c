/* Standalone: clang -Iport/include tools/test_floor_plan_finishers.c -o out/test_floor_plan_finishers.exe */
#include "../port/platform/floor_plan.c"
#include <assert.h>
#include <stdio.h>

static void assert_no_contacts(Grid g){
    for(int y=0;y<g.h-1;y++)for(int x=0;x<g.w-1;x++){
        int i=y*g.w+x;
        assert(!(g.data[i]==g.data[i+g.w+1] && g.data[i+1]==g.data[i+g.w] && g.data[i]!=g.data[i+1]));
    }
}
int main(void){
    uint8_t a[4]={0,1,1,0},b[4]={1,0,0,1};
    operation((Grid){2,2,a},16,1);operation((Grid){2,2,b},16,1);
    for(int i=0;i<4;i++)assert(a[i]==1&&b[i]==1);
    /* Cascading contacts, reflected repairs, unchanged boundary and existing floors. */
    uint8_t cells[64],before[64],scratch[64];
    for(int y=0;y<8;y++)for(int x=0;x<8;x++)cells[y*8+x]=(x&&y&&x<7&&y<7)?(x+y)%2:0;
    memcpy(before,cells,64);Grid g={8,8,cells};remove_corner_contacts(g,scratch);assert_no_contacts(g);
    for(int y=0;y<8;y++)for(int x=0;x<8;x++){
        int i=y*8+x;
        assert(cells[i]>=before[i]);
        if(!x||!y||x==7||y==7)assert(!cells[i]);
        assert(cells[i]==cells[(7-y)*8+7-x]);
    }
    memcpy(before,cells,64);remove_corner_contacts(g,scratch);assert(!memcmp(before,cells,64));
    const unsigned expected[]={12,11,16,13,2,14,4,8};
    const FloorConfig *f=&floor_configs[FLOOR_CONFIG_COUNT+1];
    assert(f->length==8);
    for(int i=0;i<8;i++)assert(floor_steps[f->start+i].op==expected[i]);
    /* The original Mike seed reproduces contacts only when Terminus is disabled. */
    FloorPlanOptions toggle=floor_plan_village_ruins_options(13);
    assert(toggle.terminus==1);toggle.configuration="Mike";toggle.terminus=0;
    FloorPlan raw={0},cleaned={0};assert(floor_plan_generate(&toggle,&raw));
    int contacts=0;
    for(int y=0;y<raw.height-1;y++)for(int x=0;x<raw.width-1;x++){
        int i=y*raw.width+x;uint8_t *a=raw.cells;
        contacts+=a[i]==a[i+raw.width+1]&&a[i+1]==a[i+raw.width]&&a[i]!=a[i+1];
    }
    assert(contacts>0);toggle.terminus=1;assert(floor_plan_generate(&toggle,&cleaned));
    assert_no_contacts((Grid){cleaned.width,cleaned.height,cleaned.cells});
    floor_plan_free(&raw);floor_plan_free(&cleaned);
    int count=0;
    for(size_t c=0;c<floor_plan_configuration_count();c++)for(int type=-1;type<2;type++)
    for(int rule=90;rule<=150;rule+=60)for(int mode=0;mode<4;mode++)for(int seed=1;seed<=2;seed++){
        FloorPlanOptions o=floor_plan_village_ruins_options(seed==1?123456:777777);
        FloorPlan p={0};o.configuration=floor_plan_configuration_name(c);o.finisher=type>=0;o.finisher_type=type;o.rule=rule;
        o.aftermath=mode&1;o.connect=(mode>>1)&1;o.respect_symmetry=seed==2;o.mirror=seed==2;
        assert(floor_plan_generate(&o,&p));assert_no_contacts((Grid){p.width,p.height,p.cells});
        for(int y=0;y<p.height;y++)for(int x=0;x<p.width;x++)
            if(o.finisher&&(!x||!y||x==p.width-1||y==p.height-1))assert(!p.cells[y*p.width+x]);
        floor_plan_free(&p);count++;
    }
    puts("PASS: undiagonal orientations, exact Finisher2 sequence, boundary/symmetry/idempotence, and corner-free generated layouts.");
    printf("Checked %d layouts across all configurations and both finishers.\n",count);
    return 0;
}

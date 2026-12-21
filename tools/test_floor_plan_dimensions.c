#include "port/floor_plan.h"
#include <assert.h>
#include <limits.h>

int main(void){
    FloorPlanOptions options=floor_plan_village_ruins_options(123456);
    FloorPlan plan={0};
    assert(floor_plan_normalize_dimension(INT_MIN)==16);
    assert(floor_plan_normalize_dimension(15)==16);
    assert(floor_plan_normalize_dimension(19)==16);
    assert(floor_plan_normalize_dimension(20)==20);
    assert(floor_plan_normalize_dimension(513)==512);
    assert(floor_plan_normalize_dimension(INT_MAX)==512);
    options.width=19;options.height=23;
    assert(floor_plan_generate(&options,&plan));
    assert(plan.width==16&&plan.height==20);
    floor_plan_free(&plan);
    options.width=15;options.height=15;options.enclosure=8;
    assert(floor_plan_generate(&options,&plan));
    assert(plan.width==16&&plan.height==16);
    int x=plan.width/2-1,y=plan.height/2-1;
    for(int row=0;row<plan.height;row++)for(int col=0;col<plan.width;col++)
        assert(plan.cells[row*plan.width+col]==
               ((row==y||row==y+1)&&(col==x||col==x+1)));
    floor_plan_free(&plan);
    return 0;
}

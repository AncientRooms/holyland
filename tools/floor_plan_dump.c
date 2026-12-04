/* Developer parity helper: clang -Iport/include tools/floor_plan_dump.c port/platform/floor_plan.c -o floor_plan_dump */
#include "port/floor_plan.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
    FloorPlan p={0};FloorPlanOptions o=floor_plan_village_ruins_options(123456);
    int i;
    if(argc>1)o.configuration=argv[1];
    if(argc>2)o.seed=atoi(argv[2]);
    if(argc>3)o.rule=atoi(argv[3]);
    if(argc>4){o.finisher=atoi(argv[4]);o.aftermath=atoi(argv[5]);o.flood_below=atoi(argv[6]);o.connect=atoi(argv[7]);}
    if(argc>8){o.mirror=atoi(argv[8]);o.respect_symmetry=atoi(argv[9]);}
    if(argc>11){o.width=atoi(argv[10]);o.height=atoi(argv[11]);}
    if(argc>12)o.enclosure=atoi(argv[12]);
    if(argc>13)o.finisher_type=atoi(argv[13]);
    if(argc>14)o.terminus=atoi(argv[14]);
    if(!floor_plan_generate(&o,&p))return 1;
    for(i=0;i<p.width*p.height;i++)putchar('0'+p.cells[i]);
    putchar('\n');floor_plan_free(&p);return 0;
}

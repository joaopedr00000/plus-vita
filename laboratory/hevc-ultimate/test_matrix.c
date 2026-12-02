#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "matrix.h"
int main(void){
    static LabCase a[PV_ULT_CASES];unsigned counts[4]={0};
    assert(lab_matrix(a,PV_ULT_CASES-1)==0);
    assert(lab_matrix(a,PV_ULT_CASES)==PV_ULT_CASES);
    for(unsigned i=0;i<PV_ULT_CASES;i++){
        LabCase *c=&a[i];assert(c->family<4&&c->profile<30&&c->frames<=3600&&c->clock<=12);
        assert(c->frames==c->fps*(c->family==2?60:4));
        counts[c->family]++;
        for(unsigned j=0;j<i;j++)assert(strcmp(c->fixture,a[j].fixture)||c->w!=a[j].w||c->h!=a[j].h||c->fps!=a[j].fps||c->kbps!=a[j].kbps||c->profile!=a[j].profile||c->family!=a[j].family||c->repeat!=a[j].repeat||c->clock!=a[j].clock);
    }
    assert(counts[0]==450&&counts[1]==30&&counts[2]==72&&counts[3]==96);
    int v[4];lab_clock(1,v);assert(v[0]==333&&v[1]==166&&v[2]==166);
    lab_clock(12,v);assert(v[0]==500&&v[1]==222&&v[2]==222);
    puts("648 unique cases, valid clock matrix");
}

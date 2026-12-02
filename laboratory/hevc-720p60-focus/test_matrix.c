#include <assert.h>
#include <string.h>
#include "matrix.h"
int main(void){
    LabCase a[PV_ULT_CASES];
    assert(lab_matrix(a,PV_ULT_CASES-1)==0);
    assert(lab_matrix(a,PV_ULT_CASES)==8);
    const unsigned p[]={0,1,0,2,3,4,5,6};
    for(unsigned i=0;i<8;i++){
        assert(a[i].w==1280&&a[i].h==720&&a[i].fps==60&&a[i].kbps==2000&&a[i].clock==0);
        assert(a[i].frames==(i<2?240:3600)&&a[i].profile==p[i]);
        assert(!strcmp(a[i].fixture,i<2?"stress":"soak"));
    }
    return 0;
}

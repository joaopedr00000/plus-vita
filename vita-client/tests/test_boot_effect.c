#include "../src/app/boot_effect.h"
#include <assert.h>
#include <stdlib.h>
int main(void){
    assert(pv_boot_highlight(480,200,0)==pv_boot_highlight(480,200,2400000));
    uint32_t *p=calloc(960u*544u,sizeof(*p));assert(p);
    p[200*960+480]=0xff0000ffu;
    p[0]=0xff123456u;
    pv_boot_sheen(p,960,1200000u);
    assert(p[0]==0xff123456u);
    assert((p[200*960+480]&255u)==255u);
    free(p);return 0;
}

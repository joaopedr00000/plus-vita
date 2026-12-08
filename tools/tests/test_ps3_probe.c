// SPDX-License-Identifier: AGPL-3.0-only
#include "../remoteplay/pv_ps3_probe.h"
#include <assert.h>
int main(void){
    uint8_t r[156]={0};memcpy(r,"RESP",4);
    assert(pv_ps3_response(r,sizeof(r)));
    assert(!pv_ps3_response(r,155));assert(!pv_ps3_response(0,156));
    r[0]='X';assert(!pv_ps3_response(r,sizeof(r)));
    assert(pv_ps3_private_ip((unsigned[]){192,168,1,100}));
    assert(pv_ps3_private_ip((unsigned[]){10,0,0,1}));
    assert(pv_ps3_private_ip((unsigned[]){172,31,0,1}));
    assert(!pv_ps3_private_ip((unsigned[]){172,32,0,1}));
    assert(!pv_ps3_private_ip((unsigned[]){8,8,8,8}));
    assert(!pv_ps3_private_ip((unsigned[]){192,168,256,1}));
    return 0;
}

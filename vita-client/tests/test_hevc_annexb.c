// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/hevc_annexb.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const uint8_t header[]={0,0,0,1,64,1,0x80,0,0,1,66,1,0x80,0,0,1,68,1,0x80};
    const uint8_t idr[]={0,0,1,38,1,0x80};
    const uint8_t p[]={0,0,1,2,1,0x80};
    const uint8_t bad[]={0,0,1,38,0,0x80};
    const uint8_t mixed[]={0,0,1,38,1,0x80,0,0,1,2,1,0x80};
    PvHevcNal t;
    assert(pv_hevc_header(header,sizeof(header)));
    assert(!pv_hevc_header(header,sizeof(header)-1));
    assert(pv_hevc_annexb(idr,sizeof(idr),&t)&&t.vcl&&t.idr);
    assert(pv_hevc_annexb(p,sizeof(p),&t)&&t.vcl&&!t.idr);
    assert(!pv_hevc_annexb(bad,sizeof(bad),&t));
    assert(!pv_hevc_annexb(mixed,sizeof(mixed),&t));
    assert(!pv_hevc_header(p,sizeof(p)));
    puts("HEVC Annex B classification passed");return 0;
}

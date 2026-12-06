// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/remote_account_link.h"
#include <assert.h>
#include "../src/app/remoteplay_text.h"
int main(void){
    assert(pv_rp_decimal_id("1"));
    assert(pv_rp_decimal_id("18446744073709551615"));
    assert(!pv_rp_decimal_id("18446744073709551616"));
    assert(!pv_rp_decimal_id("0001"));
    assert(!pv_rp_decimal_id("0"));
    assert(!pv_rp_decimal_id(NULL));
    assert(!pv_rp_decimal_id("123abc"));
    assert(!pv_rp_decimal_id("1e10"));
    assert(!pv_rp_decimal_id("-3"));
    assert(!pv_rp_decimal_id(" 123"));
    assert(!pv_rp_decimal_id("123\n"));
    assert(pv_rp_link_fresh(1700000300,1700000000));
    assert(!pv_rp_link_fresh(1700000301,1700000000));
    assert(!pv_rp_link_fresh(1699999999,1700000000));
    assert(!pv_rp_link_fresh(300,0));
    assert(pv_rp_link_can_import(false,false,false));
    assert(!pv_rp_link_can_import(true,false,false));
    assert(!pv_rp_link_can_import(false,true,false));
    assert(!pv_rp_link_can_import(false,false,true));
    for(unsigned l=0;l<PV_RP_LANGS;l++){
        for(unsigned k=0;k<PV_RP_EXTRA_KEYS;k++)assert(pv_rp_extra[l][k]&&pv_rp_extra[l][k][0]);
        for(unsigned k=0;k<PV_RP_EXTRA_KEYS;k++){
            const char *s=pv_rp_translate(l,pv_rp_extra[0][k]);
            const char *p=strchr(s,'%');
            if(k<2)assert(p&&p[1]=='s'&&!strchr(p+2,'%'));
            else if(k==6||k==7)assert(p&&p[1]=='d'&&!strchr(p+2,'%'));
            else assert(!p);
        }
    }
    return 0;
}

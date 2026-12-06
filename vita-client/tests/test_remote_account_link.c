// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/remote_account_link.h"
#include <assert.h>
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
    return 0;
}

// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/cloud_recovery.h"
#include <assert.h>
int main(void){
    assert(pv_recovery_route(true,true,true,false,404,0));
    assert(pv_recovery_route(true,true,true,true,200,410));
    assert(!pv_recovery_route(false,true,true,false,404,0));
    assert(!pv_recovery_route(true,false,true,false,404,0));
    assert(!pv_recovery_route(true,true,false,false,404,0));
    assert(!pv_recovery_route(true,true,true,false,403,0));
    assert(!pv_recovery_route(true,true,true,false,401,0));
    assert(!pv_recovery_route(true,true,true,true,200,403));
    assert(!pv_recovery_route(true,true,true,true,200,0));
    assert(!pv_recovery_route(true,true,true,true,200,503));
    assert(pv_recovery_empty(true,true,true,true,true,0));
    assert(!pv_recovery_empty(false,true,true,true,true,0));
    assert(!pv_recovery_empty(true,true,true,true,false,0));
    assert(!pv_recovery_empty(true,true,false,true,true,0));
    assert(!pv_recovery_empty(true,true,true,true,true,1));
    assert(!pv_recovery_success(true,0));
    assert(!pv_recovery_success(false,5));
    assert(pv_recovery_success(true,5));
    assert(pv_recovery_psnow_row("psnow","ps4","streamable","UP0000-CUSA00000_00-TEST",false,true,false));
    assert(pv_recovery_psnow_row("psnow","ps3","owned","TEST-PS3-00001",true,false,false));
    assert(!pv_recovery_psnow_row("psnow","ps4","purchaseable","TEST-PS4-00001",true,true,true));
    assert(!pv_recovery_psnow_row("pscloud","ps5","streamable","TEST-PS5-00001",true,true,true));
    assert(!pv_recovery_psnow_row("psnow","ps4","streamable","TEST-PS4-00001",false,false,false));
    assert(!pv_recovery_psnow_row("psnow","ps4","streamable","https://invalid",true,true,true));
    assert(!pv_recovery_psnow_row("psnow","ps4","streamable",NULL,true,true,true));
    char long_id[65];memset(long_id,'A',64);long_id[64]=0;
    assert(!pv_recovery_psnow_row("psnow","ps4","streamable",long_id,true,true,true));
    struct json_object *r=json_object_new_object();
    json_object_object_add(r,"streamingSupported",json_object_new_string("true"));
    assert(!pv_recovery_json_true(r,"streamingSupported"));
    json_object_object_add(r,"streamingSupported",json_object_new_boolean(1));
    assert(pv_recovery_json_true(r,"streamingSupported"));
    json_object_put(r);
    return 0;
}

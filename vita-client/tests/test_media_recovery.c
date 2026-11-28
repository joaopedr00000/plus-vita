// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/media_recovery.h"
#include <assert.h>
int main(void){
    assert(pv_media_recoverable(true,false,true));
    assert(!pv_media_recoverable(false,false,true));
    assert(!pv_media_recoverable(true,true,true));
    assert(!pv_media_recoverable(true,false,false));
    return 0;
}

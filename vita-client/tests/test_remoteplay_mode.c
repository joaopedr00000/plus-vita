// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/app/app.h"
#include <assert.h>
static PlusVitaAppEffect tap(PlusVitaApp *a,PlusVitaAppAction id){
    PlusVitaAppView v=plus_vita_app_view(a);
    for(size_t i=0;i<v.action_count;i++)if(v.actions[i].id==id)
        return plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH,.x=v.actions[i].x+20,.y=v.actions[i].y+20});
    assert(0);return (PlusVitaAppEffect){0};
}
static PlusVitaApp *start(void){
    PlusVitaApp *a=plus_vita_app_create();assert(a);
    PlusVitaAppEffect e=plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_START,.log_available=true});
    assert(e.kind==PLUS_VITA_EFFECT_NONE);
    PlusVitaAppView v=plus_vita_app_view(a);
    assert(v.screen==PLUS_VITA_APP_MODE_SELECT&&v.action_count==6&&!v.operation);
    assert(v.actions[0].id==PLUS_VITA_ACTION_CLOUD_MODE&&v.actions[1].id==PLUS_VITA_ACTION_REMOTEPLAY);
    assert(v.actions[1].x>=v.actions[0].x+v.actions[0].width);
    assert(v.actions[2].id==PLUS_VITA_ACTION_CATALOGUE&&v.actions[3].id==PLUS_VITA_ACTION_SETTINGS);
    return a;
}
int main(void){
    PlusVitaApp *a=start();
    plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_DOWN});
    assert(plus_vita_app_view(a).selected==1);
    PlusVitaAppEffect e=plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_ACTIVATE});
    assert(e.kind==PLUS_VITA_EFFECT_REMOTEPLAY&&!e.operation);
    assert(plus_vita_app_view(a).screen==PLUS_VITA_APP_CLOSED);
    plus_vita_app_destroy(a);
    a=start();
    for(unsigned i=1;i<19;i++){e=tap(a,PLUS_VITA_ACTION_LANGUAGE);assert(e.kind==PLUS_VITA_EFFECT_NONE&&plus_vita_app_view(a).ui_language==i);}
    e=tap(a,PLUS_VITA_ACTION_LANGUAGE);assert(plus_vita_app_view(a).ui_language==0);
    e=tap(a,PLUS_VITA_ACTION_CLOUD_MODE);
    assert(e.kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT&&e.operation);
    assert(plus_vita_app_view(a).screen==PLUS_VITA_APP_AUTHORIZING);
    plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_BACK});
    assert(plus_vita_app_view(a).screen==PLUS_VITA_APP_WELCOME);
    e=tap(a,PLUS_VITA_ACTION_CHANGE_MODE);
    assert(e.kind==PLUS_VITA_EFFECT_MODE_SELECT);
    plus_vita_app_destroy(a);
    a=start();e=tap(a,PLUS_VITA_ACTION_REMOTEPLAY);
    assert(e.kind==PLUS_VITA_EFFECT_REMOTEPLAY&&!e.operation);
    plus_vita_app_destroy(a);
    a=start();e=tap(a,PLUS_VITA_ACTION_SETTINGS);
    assert(e.kind==PLUS_VITA_EFFECT_NONE&&plus_vita_app_view(a).screen==PLUS_VITA_APP_SETTINGS);
    plus_vita_app_dispatch(a,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_BACK});
    assert(plus_vita_app_view(a).screen==PLUS_VITA_APP_MODE_SELECT);
    e=tap(a,PLUS_VITA_ACTION_CATALOGUE);
    assert(e.kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT&&e.operation);
    plus_vita_app_destroy(a);
    a=start();e=tap(a,PLUS_VITA_ACTION_EXIT);
    assert(e.kind==PLUS_VITA_EFFECT_EXIT);
    plus_vita_app_destroy(a);
    return 0;
}

// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/app/app.h"
#include <assert.h>
#include <string.h>
static PlusVitaAppEffect click(PlusVitaApp *app,PlusVitaAppAction action){
    PlusVitaAppView v=plus_vita_app_view(app);
    for(size_t j=0;j<v.action_count;j++)if(v.actions[j].id==action)
        return plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH,.x=v.actions[j].x+12,.y=v.actions[j].y+10});
    assert(0);return (PlusVitaAppEffect){0};
}
int main(void){
    PlusVitaApp *app=plus_vita_app_create();assert(app);
    assert(plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_START}).kind==PLUS_VITA_EFFECT_NONE);
    PlusVitaAppEffect load=click(app,PLUS_VITA_ACTION_RESTORE);assert(load.kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT);
    const char json[]="{\"npsso\":\"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"}";
    PlusVitaAppEffect auth=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_ACCOUNT_LOADED,.operation=load.operation,.data=json,.data_size=sizeof(json)-1,.vault_present=true,.vault_mode=3});
    assert(auth.kind==PLUS_VITA_EFFECT_AUTHORIZE);
    PlusVitaCatalogEntry titles[]={{.name="Synthetic PS5",.id="FAKEPPSA1",.platform="PS5",.ps5_stream_id="FAKE-ENTITLEMENT",.launch_id_valid=true},{.name="Browse only",.platform="PS5",.launch_id_valid=false}};
    PlusVitaAppEffect e=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_AUTHORIZED,.operation=auth.operation,.entries=titles,.entry_count=2,.store_country="US",.store_language="en",.language="en-US"});
    assert(e.kind==PLUS_VITA_EFFECT_NONE);
    assert(plus_vita_app_view(app).list_total==1);
    click(app,PLUS_VITA_ACTION_GAME);
    e=click(app,PLUS_VITA_ACTION_PLAY);assert(e.kind==PLUS_VITA_EFFECT_PLAY&&!e.datacenter[0]);
    e=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_ENDED,.operation=e.operation,.status=PLUS_VITA_RESULT_REJECTED});
    assert(e.kind==PLUS_VITA_EFFECT_NONE&&plus_vita_app_view(app).screen==PLUS_VITA_APP_LAB_RESULT);
    e=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_ACTIVATE});assert(e.kind==PLUS_VITA_EFFECT_NONE);
    plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_LAB_REPORT,.data="Log saved: test.log"});
    assert(strstr(plus_vita_app_view(app).body,"test.log"));
    e=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_ACTIVATE});assert(e.kind==PLUS_VITA_EFFECT_EXIT);
    plus_vita_app_destroy(app);
    app=plus_vita_app_create();assert(app);plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_START});
    load=click(app,PLUS_VITA_ACTION_RESTORE);
    e=plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_ACCOUNT_LOADED,.operation=load.operation,.status=PLUS_VITA_RESULT_MISSING});
    assert(e.kind==PLUS_VITA_EFFECT_NONE&&plus_vita_app_view(app).screen==PLUS_VITA_APP_SETUP);
    e=click(app,PLUS_VITA_ACTION_LAN_LOGIN);assert(e.kind==PLUS_VITA_EFFECT_LAN_LOGIN);
    plus_vita_app_destroy(app);return 0;
}

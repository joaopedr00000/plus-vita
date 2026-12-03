#include <assert.h>
#include "../src/platform/portal_lab.h"
int main(void){
    PvLabLocal r=pv_lab_local(NULL);assert(r.passed==PV_LAB_CASES&&r.failed==0);
    char text[1024];PvLabRun run={.local=r,.online=true,.account_ok=true,.account_attempted=true,.error=1};
    PlusVitaStreamDiagnostic d={.phase=6,.http=401,.oauth_mask=3,.auth_ready=15,.component=2,.preflight=204};
    pv_lab_summary(text,sizeof(text),run,d,"ux0:data/test.log",true);
    assert(strstr(text,"ACCESS REFUSED")&&strstr(text,"2/2")&&strstr(text,"HTTP: 401")&&strstr(text,"ux0:data/test.log")&&strstr(text,"Timeline: INCOMPLETE"));
    run.allocated=true;run.video=true;pv_lab_summary(text,sizeof(text),run,d,"test.log",true);assert(strstr(text,"VIDEO OUTPUT CONFIRMED"));
    run.video=false;pv_lab_summary(text,sizeof(text),run,d,"test.log",false);assert(strstr(text,"SESSION ALLOCATED")&&strstr(text,"Log incomplete"));
    return 0;
}

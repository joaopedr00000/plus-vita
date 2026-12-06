// SPDX-License-Identifier: AGPL-3.0-only
#include "ui_vita.h"
#if PLUS_VITA_ADAPTIVE_STREAM && !PLUS_VITA_REMOTEPLAY_BETA
#include "../platform/updater_vita.h"
#endif
#include <psp2/kernel/processmgr.h>
#if PLUS_VITA_REMOTEPLAY_BETA
#include <psp2/appmgr.h>
#endif

int main(void)
{
	int result;
#if PLUS_VITA_ADAPTIVE_STREAM && !PLUS_VITA_REMOTEPLAY_BETA
	if(pv_update_is_helper())result=pv_update_run_helper();
	else
#endif
	{
#if PLUS_VITA_DIRECT_UPDATER && !PLUS_VITA_REMOTEPLAY_BETA
        if(!pv_direct_recover_startup()) {sceKernelExitProcess(1);return 1;}
#endif
        result=plus_vita_app_run();
#if PLUS_VITA_DIRECT_UPDATER && !PLUS_VITA_REMOTEPLAY_BETA
        if(pv_direct_commit_pending())result=0;
#endif
    }
#if PLUS_VITA_REMOTEPLAY_BETA
    if(result==73||result==74){
        sceAppMgrLoadExec(result==73?"app0:remoteplay/remoteplay.self":"app0:eboot.bin",NULL,NULL);
        result=1;
    }
#endif
	sceKernelExitProcess(result);
	return result;
}

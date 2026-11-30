// SPDX-License-Identifier: AGPL-3.0-only
#include "ui_vita.h"
#include "../../../migration_screen.h"
#include <psp2/kernel/processmgr.h>

int main(void)
{
	if(!fork_migration_screen("ux0:data/vitaplus-fork","PLVT00001","VTPL00001","ux0:data/plus-vita","ux0:data/plus-vita-auth.json")) return 0;
	int result = plus_vita_app_run();
	sceKernelExitProcess(result);
	return result;
}

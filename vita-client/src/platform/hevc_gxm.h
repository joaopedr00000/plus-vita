// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_HEVC_GXM_H
#define PV_HEVC_GXM_H
#include "hevc_sw.h"
typedef struct PvHevcGxm PvHevcGxm;
PvHevcGxm *pv_hevc_gxm_open(void);
int pv_hevc_gxm_present(PvHevcGxm *,const PvHevcPicture *);
int pv_hevc_gxm_close(PvHevcGxm *);
#endif

#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Apply a narrow, reproducible delta to the pinned VitaRPS5 source."""
import pathlib, subprocess, sys
root=pathlib.Path(sys.argv[1])
pin="e0a2fe8da71779c3c9ccb7f7d59a68b4a53c013d"
assert subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD"],text=True).strip()==pin
def edit(path,old,new):
    p=root/path
    s=p.read_text()
    if s.count(old)!=1: raise RuntimeError(f"upstream anchor changed: {path}: {old[:80]}")
    p.write_text(s.replace(old,new,1))
for p in list((root/"vita/src").rglob("*.c"))+list((root/"vita/include").rglob("*.h")):
    s=p.read_text()
    t=s.replace("ux0:/data/vita-chiaki","ux0:/data/VitaPlusRemotePlay").replace("ux0:data/vita-chiaki","ux0:data/VitaPlusRemotePlay").replace("ur0:/data/vita-chiaki","ur0:/data/VitaPlusRemotePlay").replace("ur0:data/vita-chiaki","ur0:data/VitaPlusRemotePlay").replace("app0:/assets/","app0:/remoteplay/assets/").replace("app0:assets/","app0:remoteplay/assets/")
    if t!=s:p.write_text(t)
edit("vita/src/config.c","cfg->fps = CHIAKI_VIDEO_FPS_PRESET_30;","cfg->fps = CHIAKI_VIDEO_FPS_PRESET_60;")
edit("vita/src/config.c","cfg->latency_mode = VITA_LATENCY_MODE_MAX;","cfg->latency_mode = VITA_LATENCY_MODE_BALANCED;")
edit("vita/src/psn_auth.c","return context.config.psn_remoteplay_enabled;","return false; /* Local pairing beta, no PSN OAuth */")
# Preserve consumer-owned ring slot. Reject incoming AU, report failure upstream.
edit("vita/src/video.c",'''    /* Still full after timeout — drop the oldest slot to make room. */
    LOGD("VIDEO: decode queue full, dropping oldest frame (drops=%u)", decode_queue_drops + 1);
    decode_queue_drops++;
    decode_q_head = (decode_q_head + 1) % DECODE_QUEUE_DEPTH;''','''    /* Do not retire the consumer-owned slot: decoder is using it without
     * the queue mutex. Reject incoming AU instead and recover the chain. */
    LOGD("VIDEO: decode queue full, rejecting incoming frame (drops=%u)", decode_queue_drops + 1);
    decode_queue_drops++;
    chiaki_mutex_unlock(&decode_q_mtx);
    return 1;''')
edit("lib/src/videoreceiver.c",'''			CHIAKI_LOGW(video_receiver->log, "Video callback did not process frame successfully.");''','''			CHIAKI_LOGW(video_receiver->log, "Video callback did not process frame successfully.");
			video_receiver_maybe_request_idr(video_receiver, submit_end_ms, "local_decode_rejected");''')
# Reduce initial and catch-up queue targets; keep alignment and hardware block rules.
edit("vita/include/audio.h","#define AUDIO_CATCHUP_BOUND_MS 100","#define AUDIO_CATCHUP_BOUND_MS 80")
edit("vita/include/audio.h","#define AUDIO_REFILL_CUSHION_MS 30","#define AUDIO_REFILL_CUSHION_MS 20")
# Return from idle home, not while an active session or a connect worker owns resources.
edit("vita/src/ui.c",'''    // --- RP_IN_USE single auto-retry (armed by host_handle_quit_event in''','''    if (screen == UI_SCREEN_TYPE_MAIN && !context.stream.session_init &&
        !context.stream.is_streaming && !context.stream.session_finalize_pending &&
        !context.stream.recovery_active && !ui_state_connection_thread_active()) {
      SceCtrlData pv_back = {0};
      if (sceCtrlPeekBufferPositive(0, &pv_back, 1) > 0 &&
          (pv_back.buttons & (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_START)) ==
          (SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_START))
        return;
    }
    // --- RP_IN_USE single auto-retry (armed by host_handle_quit_event in''')
edit("vita/src/main.c","#include <psp2/apputil.h>","#include <psp2/apputil.h>\n#include <psp2/appmgr.h>\n#include \"logging.h\"")
edit("vita/src/main.c",'  LOGD("Finalization mutex destroyed");','''  LOGD("Finalization mutex destroyed");
  vita_log_module_shutdown();
  sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL);
  sceKernelExitProcess(1);''')
edit("vita/src/main.c","  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, 1);\n}","  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, 1);\n  return 0;\n}")
edit("vita/src/main.c","  vita_init();","  if (vita_init() != 0) return 1;")
print("Pinned local Remote Play patch applied")

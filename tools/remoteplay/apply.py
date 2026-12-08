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
    t=s.replace("ux0:/data/vita-chiaki","ux0:/data/VitaPlusRemotePlay").replace("ux0:data/vita-chiaki","ux0:data/VitaPlusRemotePlay").replace("ur0:/data/vita-chiaki","ur0:/data/VitaPlusRemotePlay").replace("ur0:data/vita-chiaki","ur0:data/VitaPlusRemotePlay").replace("app0:/assets/","app0:/branding/remoteplay/assets/").replace("app0:assets/","app0:branding/remoteplay/assets/")
    if t!=s:p.write_text(t)
edit("vita/src/config.c","cfg->fps = CHIAKI_VIDEO_FPS_PRESET_30;","cfg->fps = CHIAKI_VIDEO_FPS_PRESET_60;")
edit("vita/src/config.c","cfg->latency_mode = VITA_LATENCY_MODE_MAX;","cfg->latency_mode = VITA_LATENCY_MODE_BALANCED;")
edit("vita/src/psn_auth.c","return context.config.psn_remoteplay_enabled;","return false; /* Local pairing beta, no PSN OAuth */")
# GreenVita B429 burst headroom; eight occupied slots at requested 60 FPS,
# retain the original three at 30 FPS. No added startup buffering or feed wait.
# The consumer-owned slot remains counted until decode finishes.
edit("vita/src/video.c","#define DECODE_QUEUE_DEPTH 4", "#define DECODE_QUEUE_DEPTH 9")
edit("vita/src/video.c","static size_t decode_q_tail = 0;", """static size_t decode_q_tail = 0;
static bool pv_decode_queue_full(void) {
  size_t occupied=(decode_q_tail+DECODE_QUEUE_DEPTH-decode_q_head)%DECODE_QUEUE_DEPTH;
  size_t limit=context.config.fps==CHIAKI_VIDEO_FPS_PRESET_60?8u:3u;
  return occupied>=limit;
}""")
p=root/"vita/src/video.c"
s=p.read_text()
anchor="((decode_q_tail + 1) % DECODE_QUEUE_DEPTH) == decode_q_head"
assert s.count(anchor)==2
p.write_text(s.replace(anchor,"pv_decode_queue_full()"))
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
# VitaPlus charcoal/gold visual identity in all of the existing remote screens.
theme_file=root/"vita/src/ui/ui_theme.c"
theme=theme_file.read_text()
theme=theme.replace('#include "context.h"','#include "context.h"\n#include <stdio.h>\n#include <string.h>')
start=theme.index("const UiTheme *ui_theme_current(void) {")
theme=theme[:start]+'''const UiTheme *ui_theme_current(void) {
  /* One stable palette pointer, matching the cloud UI's charcoal / gold.
   * Read only the shared theme file; no accounts or other settings. */
  static UiTheme pv;
  static bool initialized=false;
  if(!initialized){
    pv=THEMES[VITA_THEME_GRAPHITE];
    pv.wave_top=(UiRgb){12,12,14};pv.wave_mid=(UiRgb){18,18,20};
    pv.wave_bottom=(UiRgb){25,25,27};
    pv.ink=(UiRgb){10,10,12};pv.wash=(UiRgb){16,16,18};
    pv.deep=(UiRgb){29,30,33};pv.deep_edge=(UiRgb){85,85,91};
    pv.glyph_bg_a=pv.wave_top;pv.glyph_bg_b=pv.wave_bottom;
    UiRgb primary={255,207,64},secondary={185,137,44};
    FILE *f=fopen("ux0:data/VitaPlus/Settings/theme.cfg","rb");
    if(f){
      unsigned mode=0,p=0,s=0;char a[8]={0},b[8]={0},extra;
      int n=fscanf(f,"%u %7s %7s %c",&mode,a,b,&extra);fclose(f);
      const char *hex="0123456789abcdefABCDEF";
      if(n==3&&mode==1&&strlen(a)==6&&strlen(b)==6&&
          strspn(a,hex)==6&&strspn(b,hex)==6&&sscanf(a,"%x",&p)==1&&sscanf(b,"%x",&s)==1){
        primary=(UiRgb){p>>16,(p>>8)&255,p&255};
        secondary=(UiRgb){s>>16,(s>>8)&255,s&255};
      }
    }
    pv.accent=primary;pv.accent_hi=primary;pv.halo=primary;
    pv.ribbon_1=secondary;pv.ribbon_2=secondary;pv.ribbon_3=primary;pv.horizon=secondary;
    initialized=true;
  }
  return &pv;
}
'''
theme_file.write_text(theme)
edit("vita/src/config.c","cfg->theme = VITA_THEME_OCEAN;","cfg->theme = VITA_THEME_GRAPHITE;") if False else None
# Use shared visual palette, preserve upstream geometry/interaction.
edit("vita/src/ui/ui_top_bar.c",'''  if (!vita_rps5_logo)
    return 0;
  const float scale = (float)UI_TOPBAR_H / (float)vita2d_texture_get_height(vita_rps5_logo);
  vita2d_draw_texture_tint_scale(vita_rps5_logo, (float)UI_MARGIN_X, (float)UI_TOP_Y, scale, scale,
''','''  ui_text_draw_face_centered_v(UI_FACE_T28, UI_MARGIN_X, UI_TOP_Y, UI_TOPBAR_H, UI_TEXT, "VitaPlus");
  return 145;
#if 0
  const float scale = (float)UI_TOPBAR_H / (float)vita2d_texture_get_height(vita_rps5_logo);
  vita2d_draw_texture_tint_scale(vita_rps5_logo, (float)UI_MARGIN_X, (float)UI_TOP_Y, scale, scale,
''')
edit("vita/src/ui/ui_top_bar.c","  return (int)((float)vita2d_texture_get_width(vita_rps5_logo) * scale + 0.5f);","  return (int)((float)vita2d_texture_get_width(vita_rps5_logo) * scale + 0.5f);\n#endif")
edit("vita/src/ui/ui_top_bar.c","void ui_top_bar_draw(const char *banner_reason) {",'''void ui_top_bar_draw(const char *banner_reason) {
  vita2d_draw_rectangle(0,0,960,64,RGBA8(16,16,18,255));
  vita2d_draw_rectangle(0,63,960,1,RGBA8(105,105,109,255));''')
edit("vita/src/ui/ui_hint_row.c","void ui_hint_row_draw(const UiHintLayout *layout) {",'''void ui_hint_row_draw(const UiHintLayout *layout) {
  vita2d_draw_rectangle(0,497,960,47,RGBA8(10,10,12,255));
  vita2d_draw_rectangle(0,497,960,1,RGBA8(105,105,109,255));''')
# Early boot logging before discovery and UI. Failures return to the existing selector.
edit("vita/src/main.c","static int vita_init() {",'''static void pv_boot_trace(const char *stage,int rc){
  sceIoMkdir("ux0:data/VitaPlusRemotePlay",0777);
  FILE *f=fopen("ux0:data/VitaPlusRemotePlay/RemotePlay-Boot.log","a");
  if(f){fprintf(f,"%s code=0x%08X\\n",stage,(unsigned)rc);fflush(f);fclose(f);}
}
static int vita_init() {''')
edit("vita/src/main.c","  if (vita_init() != 0) return 1;",'''  pv_boot_trace("engine.enter",0);
  int init_result=vita_init();
  pv_boot_trace("engine.init",init_result);
  if(init_result!=0){
    int rc=sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);
    pv_boot_trace("selector.return",rc);
    return 1;
  }''')
edit("vita/src/main.c","  vita_chiaki_init_context();",'''  if(!vita_chiaki_init_context()){
    pv_boot_trace("context.failed",1);
    sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);
    return 1;
  }
  pv_boot_trace("context.ready",0);''')
edit("vita/src/main.c","      sceKernelExitProcess(err);",'''      pv_boot_trace("discovery.failed",err);
      /* Keep the UI available for manual IP entry and discovery retry. */''')
edit("vita/src/main.c",'  LOGD("Starting to draw UI");','  pv_boot_trace("ui.enter",0);\n  LOGD("Starting to draw UI");')
edit("vita/src/main.c","  config_writer_flush();","  stop_discovery();\n  config_writer_flush();")
# Shared locale catalogue and selected locale, read-only on engine entry.
import shutil
source=pathlib.Path(__file__).resolve().parents[2]/"vita-client/src/app"
shutil.copyfile(source/"remoteplay_text.h",root/"vita/include/ui/remoteplay_text.h")
shutil.copyfile(source/"i18n.h",root/"vita/include/ui/pv_i18n.h")
edit("vita/src/ui/ui_text.c",'#include "ui/ui_theme.h"', '''#include "ui/ui_theme.h"
#include "ui/pv_i18n.h"
#include <stdio.h>
static unsigned pv_ui_language(void){
  static unsigned lang=0;static bool loaded=false;
  if(!loaded){
    FILE *f=fopen("ux0:data/VitaPlus/Settings/stream.cfg","rb");
    if(f){unsigned p,h,r,l;if(fscanf(f,"%u %u %u %u",&p,&h,&r,&l)==4&&l<PV_LANG_COUNT)lang=l;fclose(f);}
    loaded=true;
  }
  return lang;
}
static const char *pv_ui_text(const char *s){return pv_translate(pv_ui_language(),s);}''')
edit("vita/src/ui/ui_text.c",'(unsigned int)UI_FACE_TABLE[face].pt_size, s));','(unsigned int)UI_FACE_TABLE[face].pt_size, pv_ui_text(s)));')
edit("vita/src/ui/ui_text.c",'(unsigned int)UI_FACE_TABLE[face].pt_size, s);','(unsigned int)UI_FACE_TABLE[face].pt_size, pv_ui_text(s));')
# A visible, tappable Circle hint on the normal Remote Play home, not in popups.
edit("vita/src/ui/ui_home.c",'static bool popup_open(void) {','bool pv_remote_return_requested=false;\nstatic bool popup_open(void) {')
edit("vita/src/ui/ui_home.c",'''  out[n++] =
      (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_CATEGORY, .low_priority = true};''','''  if(n<UI_HINT_MAX_ITEMS)
    out[n++] = (UiHintItem){.action=UI_BTN_CANCEL,.label="Change streaming mode"};
  if(n<UI_HINT_MAX_ITEMS)out[n++] =
      (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_CATEGORY, .low_priority = true};''')
edit("vita/src/ui/ui_home.c","  if (pair_row_just_above()) {","  if (n<UI_HINT_MAX_ITEMS && pair_row_just_above()) {")
edit("vita/src/ui/ui_home.c",'''  if (ui_category_bar_input(&s_bar, in) == UI_EVENT_MOVED) {''','''  if(in->pressed & UI_BTN_CANCEL){
    pv_remote_return_requested=true;
    return UI_SCREEN_TYPE_MAIN;
  }
  if (ui_category_bar_input(&s_bar, in) == UI_EVENT_MOVED) {''')
edit("vita/src/ui.c",'#include "ui/ui_home.h"','#include "ui/ui_home.h"\nextern bool pv_remote_return_requested;')
edit("vita/src/ui.c",'''      UI_WORK_NOTE("popup_freeze", freeze_start_us);
    } else {''','''      UI_WORK_NOTE("popup_freeze", freeze_start_us);
      if(pv_remote_return_requested){
        pv_remote_return_requested=false;
        if(screen==UI_SCREEN_TYPE_MAIN&&!context.stream.session_init&&
           !context.stream.is_streaming&&!context.stream.session_finalize_pending&&
           !context.stream.recovery_active&&!ui_state_connection_thread_active())
          return;
      }
    } else {''')
# GreenVita-inspired bounded pressure. Do not make every profile aggressive.
edit("vita/src/audio.c",'''  size_t bound =
      (size_t)(AUDIO_CATCHUP_BOUND_MS * (uint64_t)rate / (AUDIO_MS_PER_SECOND * frame_size));''','''  unsigned ms=context.config.latency_mode<=VITA_LATENCY_MODE_LOW?60:
      context.config.latency_mode==VITA_LATENCY_MODE_BALANCED?80:100;
  size_t bound =
      (size_t)(ms * (uint64_t)rate / (AUDIO_MS_PER_SECOND * frame_size));''')
edit("vita/src/audio.c",'''  size_t cushion_frames =
      (size_t)(AUDIO_REFILL_CUSHION_MS * (uint64_t)rate / (AUDIO_MS_PER_SECOND * frame_size));''','''  unsigned cushion_ms=context.config.latency_mode<=VITA_LATENCY_MODE_LOW?15:
      context.config.latency_mode==VITA_LATENCY_MODE_BALANCED?20:30;
  size_t cushion_frames =
      (size_t)(cushion_ms * (uint64_t)rate / (AUDIO_MS_PER_SECOND * frame_size));''')
edit("vita/src/video.c","    chiaki_cond_timedwait(&decode_q_cond, &decode_q_mtx, 10);","    unsigned wait_ms=context.config.latency_mode<=VITA_LATENCY_MODE_LOW?4:10;\n    chiaki_cond_timedwait(&decode_q_cond, &decode_q_mtx, wait_ms);")
edit("vita/src/video.c",'''    decode_queue_drops++;
    return 0;
  }

  /* PIPE/SPS''','''    decode_queue_drops++;
    return 1; /* Request reference recovery upstream, not silent success. */
  }

  /* PIPE/SPS''')
# One-use, non-secret identifier handoff from a successful cloud sign-in.
shutil.copyfile(source.parent/"platform/remote_account_link.h",root/"vita/include/remote_account_link.h")
edit("vita/src/main.c",'#include "config_writer.h"','#include "config_writer.h"\n#include "remote_account_link.h"\n#include "psn_account_id.h"')
edit("vita/src/main.c",'  pv_boot_trace("context.ready",0);','''  pv_boot_trace("context.ready",0);
  char cloud_id[PV_RP_ID_CAP]={0};
  if(pv_rp_link_take(cloud_id)){
    char b64[PSN_ACCOUNT_ID_B64_BUF_SIZE]={0};
    if(psn_account_id_parse(cloud_id,b64,sizeof(b64))==PSN_ACCOUNT_ID_PARSE_OK){
      VitaChiakiConfig *cfg=&context.config;
      const char *current=config_psn_account_id_in_use(cfg,NULL);
      if(current&&psn_account_id_b64_is_valid(current)&&!strcmp(current,b64)){
        pv_boot_trace("account.link.same",1);
      }else if(pv_rp_link_can_import(cfg->num_registered_hosts!=0,
                    cfg->psn_account_id_source==PSN_ACCOUNT_ID_SOURCE_MANUAL,
                    psn_account_id_b64_is_valid(cfg->psn_account_id_manual))){
        char *value=malloc(sizeof(b64));
        if(value){
          memcpy(value,b64,sizeof(b64));
          char *old=cfg->psn_account_id_manual;
          PsnAccountIdSource previous=cfg->psn_account_id_source;
          cfg->psn_account_id_manual=value;
          cfg->psn_account_id_source=PSN_ACCOUNT_ID_SOURCE_MANUAL;
          if(config_serialize(cfg)){free(old);pv_boot_trace("account.link.saved",1);}
          else{cfg->psn_account_id_manual=old;cfg->psn_account_id_source=previous;free(value);pv_boot_trace("account.link.storage_error",1);}
        }
      }else pv_boot_trace("account.link.preserved_existing",1);
    }
  }
  memset(cloud_id,0,sizeof(cloud_id));''')
# Translate formatted messages at their origin so device names are preserved.
edit("vita/src/ui/ui_text.c","static const char *pv_ui_text(const char *s)","const char *pv_ui_text(const char *s)")
for f in ["vita/src/ui/ui_pin.c","vita/src/ui/ui_pair_popup.c","vita/src/ui/ui_home.c"]:
    edit(f,'#include "ui/ui_text.h"','#include "ui/ui_text.h"\nextern const char *pv_ui_text(const char *s);')
edit("vita/src/ui/ui_pin.c","sizeof(s_title), TITLE_FORMAT, model","sizeof(s_title), pv_ui_text(TITLE_FORMAT), model")
edit("vita/src/ui/ui_pin.c","sizeof(s_prompt), PROMPT_FORMAT, model","sizeof(s_prompt), pv_ui_text(PROMPT_FORMAT), model")
edit("vita/src/ui/ui_pair_popup.c","sizeof(count), COUNT_FORMAT, s_total","sizeof(count), pv_ui_text(COUNT_FORMAT), s_total")
edit("vita/src/ui/ui_home.c","sizeof(s_pair_status), PAIR_STATUS_MANY_FORMAT, found","sizeof(s_pair_status), pv_ui_text(PAIR_STATUS_MANY_FORMAT), found")
# Show account import result on the first usable Home frame; no account ID displayed.
edit("vita/src/main.c","static void pv_boot_trace(const char *stage,int rc){","int pv_remote_account_notice=0;\nstatic void pv_boot_trace(const char *stage,int rc){")
edit("vita/src/main.c",'pv_boot_trace("account.link.same",1);','pv_boot_trace("account.link.same",1);pv_remote_account_notice=1;')
edit("vita/src/main.c",'free(old);pv_boot_trace("account.link.saved",1);','free(old);pv_boot_trace("account.link.saved",1);pv_remote_account_notice=1;')
edit("vita/src/main.c",'else pv_boot_trace("account.link.preserved_existing",1);','else {pv_boot_trace("account.link.preserved_existing",1);pv_remote_account_notice=2;}')
edit("vita/src/ui.c",'extern bool pv_remote_return_requested;','extern bool pv_remote_return_requested;\nextern int pv_remote_account_notice;\nextern const char *pv_ui_text(const char *s);')
edit("vita/src/ui.c",'''      render_debug_menu();
      /* A freeze belongs''','''      if(screen==UI_SCREEN_TYPE_MAIN&&!ui_splash_active()&&!frozen){
        if(pv_remote_account_notice){
          ui_toast_show(pv_ui_text(pv_remote_account_notice==1?"VitaPlus account ready":"Existing Remote Play account kept"),
                        pv_remote_account_notice==1?UI_TOAST_OK:UI_TOAST_PLAIN);
          pv_remote_account_notice=0;
        }
        ui_toast_draw();
      }
      render_debug_menu();
      /* A freeze belongs''')
# B15 PREMO discovery lab, compiled directly into the existing RPS5 SELF.
for name in ("pv_ps3_probe.h","pv_ps3_lab_ui.h"):
    shutil.copyfile(pathlib.Path(__file__).resolve().parent/name,root/"vita/include"/name)
edit("vita/src/ui.c",'#include "ui/ui_text.h"','#include "ui/ui_text.h"\n#include "pv_ps3_lab_ui.h"')
edit("vita/src/ui.c",'''      SceCtrlData pv_back = {0};''','''      SceCtrlData pv_back = {0};
      if(!ui_splash_active()&&!ui_freeze_is_ready()&&!context.ui_state.debug_menu_active&&
         !context.stream.rp_in_use_retry_pending&&!context.stream.reconnect_overlay_active&&
         sceCtrlPeekBufferPositive(0,&pv_back,1)>0&&
         (pv_back.buttons&SCE_CTRL_SELECT)&&
         !(pv_back.buttons&(SCE_CTRL_LTRIGGER|SCE_CTRL_RTRIGGER|SCE_CTRL_START))){
        pv_ps3_lab_run();
        block_inputs_for_transition();
        continue;
      }''')
edit("vita/src/ui.c",'''          next_screen = ui_screen_draw_main();''','''          next_screen = ui_screen_draw_main();
          if(!splash_live&&!frozen&&!context.stream.session_init&&!ui_state_connection_thread_active())
            ui_text_draw_face(UI_FACE_T14,650,38,RGBA8(225,190,105,255),"SELECT: PS3 Remote Play Lab");''')
print("Pinned local Remote Play patch applied")

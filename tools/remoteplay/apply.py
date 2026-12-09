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
''','''  static vita2d_texture *pv_brand=NULL;
  static bool pv_brand_attempted=false;
  if(!pv_brand_attempted){pv_brand_attempted=true;pv_brand=ui_load_png_linear("app0:/sce_sys/icon0.png");}
  if(pv_brand)vita2d_draw_texture_tint_scale(pv_brand,(float)UI_MARGIN_X,(float)UI_TOP_Y,0.25f,0.25f,ui_layer_color(UI_TEXT));
  ui_text_draw_face_centered_v(UI_FACE_T28, UI_MARGIN_X+40, UI_TOP_Y, UI_TOPBAR_H, UI_TEXT, "VitaPlus");
  return 185;
#if 0
  const float scale = (float)UI_TOPBAR_H / (float)vita2d_texture_get_height(vita_rps5_logo);
  vita2d_draw_texture_tint_scale(vita_rps5_logo, (float)UI_MARGIN_X, (float)UI_TOP_Y, scale, scale,
''')
edit("vita/src/ui/ui_top_bar.c","  return (int)((float)vita2d_texture_get_width(vita_rps5_logo) * scale + 0.5f);","  return (int)((float)vita2d_texture_get_width(vita_rps5_logo) * scale + 0.5f);\n#endif")
edit("vita/src/ui/ui_top_bar.c","void ui_top_bar_draw(const char *banner_reason) {",'''void ui_top_bar_draw(const char *banner_reason) {
  vita2d_draw_rectangle(0,0,960,64,RGBA8(12,12,14,255));
  vita2d_draw_rectangle(0,63,960,1,RGBA8(105,105,109,255));''')
edit("vita/src/ui/ui_hint_row.c","void ui_hint_row_draw(const UiHintLayout *layout) {",'''void ui_hint_row_draw(const UiHintLayout *layout) {
  vita2d_draw_rectangle(0,497,960,47,RGBA8(12,12,14,255));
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
# Modern photo gallery, real host identity/status and original pairing/connection callbacks.
edit("vita/src/ui/ui_home.c",'static UIScreenType update_list(const UiInput *in) {', '''static int pv_gallery_first(void) {
  const int lead=ui_console_rows_lead(s_filter_row);
  const int index=s_list.focus>=lead?s_list.focus-lead:0;
  return lead+(index/3)*3;
}
static UiRect pv_gallery_rect(int row) {
  if(row==UI_CONSOLE_ROW_PAIR)return (UiRect){20,146,300,42};
  if(s_filter_row&&row==UI_CONSOLE_ROW_FILTER)return (UiRect){332,146,608,42};
  int slot=row-pv_gallery_first();
  if(slot<0||slot>=3)return (UiRect){0,0,0,0};
  return (UiRect){20+slot*312,202,296,278};
}
static UIScreenType update_list(const UiInput *in) {
  if(s_bar.focus==HOME_CAT_CONSOLES){
    int row=s_list.focus;
    if((in->repeat&(UI_BTN_LEFT|UI_BTN_UP))&&row>0)row--;
    else if((in->repeat&(UI_BTN_RIGHT|UI_BTN_DOWN))&&row+1<s_list.count)row++;
    bool activate=(in->pressed&UI_BTN_CONFIRM)!=0;
    if(ui_touch_tap(in)){
      for(int i=0;i<s_list.count;i++){
        UiRect hit=pv_gallery_rect(i);
        if(hit.w&&ui_rect_contains(hit,in->touch.x,in->touch.y)){
          activate=i==s_list.focus||in->touch.y>=432||i<ui_console_rows_lead(s_filter_row);
          row=i;break;
        }
      }
    }
    if(row!=s_list.focus)ui_xmb_list_set_focus(&s_list,row);
    if(focused_console_index()>=0)ui_cards_set_selected_index(focused_console_index());
    if(activate){
      if(pair_row_focused())open_pair_popup();
      else if(filter_row_focused())ui_cards_edit_filter();
      else if(focused_card())return connect_console(focused_card()->host,false);
    }
    return UI_SCREEN_TYPE_MAIN;
  }''')
# L/R still switches categories; left/right in the console gallery select a card.
edit("vita/src/ui/ui_home.c",'''  if (ui_category_bar_input(&s_bar, in) == UI_EVENT_MOVED) {''','''  UiInput category_input=*in;
  if(s_bar.focus==HOME_CAT_CONSOLES)
    category_input.repeat&=~(UI_BTN_LEFT|UI_BTN_RIGHT);
  if (ui_category_bar_input(&s_bar, &category_input) == UI_EVENT_MOVED) {''')
# The new gallery uses its own hit rectangles for long-press options.
edit("vita/src/ui/ui_home.c",'''  for (int i = s_list.focus; i < s_list.count; i++) {
    if (!ui_rect_contains(s_list.hit[i], in->touch.x, in->touch.y))
      continue;''','''  for (int i = 0; i < s_list.count; i++) {
    UiRect hit=pv_gallery_rect(i);
    if (!hit.w || !ui_rect_contains(hit, in->touch.x, in->touch.y))
      continue;''')
edit("vita/src/ui/ui_home.c",'''static void draw_empty_state(void) {
  if (ui_cards_get_count() > 0)
    return;
  const bool no_match = ui_cards_is_filter_active() && ui_cards_get_total_count() > 0;
  const int rows_below_focus = ui_console_rows_lead(s_filter_row) - s_list.focus;
  const int y = UI_LIST_FOCUS_Y + UI_LIST_FOCUS_GAP + rows_below_focus * UI_LIST_ROW_H;
  ui_text_draw_face_centered_v(UI_FACE_T20, UI_LIST_TEXT_X, y, UI_LIST_ROW_H, UI_TEXT_2,
                               no_match ? EMPTY_NO_MATCH : EMPTY_NO_PAIRED);
}''','''static vita2d_texture *pv_console_photo[3];
static bool pv_photos_loaded=false;
static void pv_photo(int model,int x,int y) {
  if(!pv_photos_loaded){
    pv_photos_loaded=true;
    pv_console_photo[0]=ui_load_png_linear("app0:/branding/remoteplay/assets/modern/ps3.png");
    pv_console_photo[1]=ui_load_png_linear("app0:/branding/remoteplay/assets/modern/ps4.png");
    pv_console_photo[2]=ui_load_png_linear("app0:/branding/remoteplay/assets/modern/ps5.png");
  }
  vita2d_texture *tex=pv_console_photo[model];
  if(tex)vita2d_draw_texture_tint_scale(tex,(float)x,(float)y,1.0f,1.0f,ui_layer_color(UI_TEXT));
}
static void pv_gallery_panel(UiRect r,bool focused) {
  ui_draw_rounded_rect(r.x,r.y,r.w,r.h,12,focused?UI_ACCENT:UI_PANEL_EDGE);
  ui_draw_rounded_rect(r.x+2,r.y+2,r.w-4,r.h-4,10,focused?UI_ACCENT_ZONE:UI_PANEL);
}
static void pv_gallery_name(const char *name,int x,int y,int width) {
  char buf[96];snprintf(buf,sizeof(buf),"%s",name?name:"");
  while(buf[0]&&ui_text_face_width(UI_FACE_T20,buf)>width){
    size_t n=strlen(buf);do{--n;}while(n&&((unsigned char)buf[n]&0xc0)==0x80);buf[n]=0;
  }
  ui_text_draw_face_centered_v(UI_FACE_T20,x,y,30,UI_TEXT,buf);
}
static void pv_draw_gallery(void) {
  const int lead=ui_console_rows_lead(s_filter_row);
  for(int i=0;i<lead&&i<s_list.count;i++){
    UiRect r=pv_gallery_rect(i);pv_gallery_panel(r,i==s_list.focus);
    ui_text_draw_face_centered_v(UI_FACE_T20,r.x+16,r.y,r.h,UI_TEXT,s_items[i].name);
  }
  if(ui_cards_get_count()==0){
    const char *const models[]={"PS3","PS4","PS5"};
    for(int i=0;i<3;i++){
      UiRect r={20+i*312,202,296,278};pv_gallery_panel(r,false);
      pv_photo(i,r.x+24,r.y+4);
      ui_text_draw_face_centered_v(UI_FACE_T28,r.x+16,r.y+194,36,UI_TEXT,models[i]);
      ui_text_draw_face_centered_v(UI_FACE_T16,r.x+16,r.y+234,28,UI_TEXT_3,i==0?"Not supported by this engine":"Pair a console");
    }
    ui_text_draw_face_centered_v(UI_FACE_T16,350,146,42,UI_TEXT_3,
        ui_cards_is_filter_active()?EMPTY_NO_MATCH:EMPTY_NO_PAIRED);
    return;
  }
  for(int i=pv_gallery_first();i<s_list.count&&i<pv_gallery_first()+3;i++){
    UiRect r=pv_gallery_rect(i);const ConsoleCardInfo *card=ui_cards_get_card(i-lead);
    if(!card)continue;
    const bool selected=i==s_list.focus;
    pv_gallery_panel(r,selected);
    pv_photo(card->host&&chiaki_target_is_ps5(card->host->target)?2:1,r.x+24,r.y+4);
    pv_gallery_name(s_items[i].name,r.x+16,r.y+194,r.w-32);
    ui_draw_circle(r.x+22,r.y+232,4,s_items[i].status_color);
    ui_text_draw_face_centered_v(UI_FACE_T16,r.x+34,r.y+218,28,s_items[i].status_color,s_items[i].status?s_items[i].status:"");
    ui_draw_rounded_rect(r.x+14,r.y+248,r.w-28,26,6,selected?UI_ACCENT:UI_PANEL_EDGE);
    ui_text_draw_face_centered_v(UI_FACE_T16,r.x+32,r.y+248,26,UI_TEXT,"Connect");
  }
}''')
edit("vita/src/ui/ui_home.c",'''  ui_xmb_list_draw(&s_list);
  ui_home_detail_draw((UiHomeDetailSource)s_bar.focus, &s_list, consoles && s_filter_row);
  if (consoles)
    draw_empty_state();''','''  if(consoles)pv_draw_gallery();
  else{
    ui_xmb_list_draw(&s_list);
    ui_home_detail_draw((UiHomeDetailSource)s_bar.focus,&s_list,false);
  }''')
print("Pinned local Remote Play patch applied")

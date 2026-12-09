// SPDX-License-Identifier: AGPL-3.0-only
#include "ui_vita.h"
#include "app.h"
#include "account_vita.h"
#if PLUS_VITA_ACCOUNT_VAULT
#include "i18n.h"
#include "../platform/account_vault.h"
#endif
#include "font_vita.h"
#include "ui_flow.h"
#include "play_vita.h"
#include "attempt_log.h"
#include "../platform/cloud_experimental.h"
#if PLUS_VITA_QR_PAIRING
#include "qr_pair_vita.h"
#if PLUS_VITA_LAN_LOGIN
#include "lan_login_vita.h"
#endif
#endif
#if PLUS_VITA_FONT_COMPARISON
#include "comparison_capture.h"
#endif
#include <psp2/ctrl.h>
#if PLUS_VITA_REMOTEPLAY_BETA
#include <psp2/appmgr.h>
#include <psp2/io/stat.h>
#include "../platform/remote_account_link.h"
#include "orbis_background.h"
#endif
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include "../platform/credential_ime.h"
#include "../platform/storage_paths.h"
#include "../platform/storage_migration.h"
#include "../platform/updater_vita.h"
#include "../platform/diagnostic_log.h"
#include "../platform/latency_clock.h"
#include "../platform/network.h"
#include "../platform/request_cancel.h"
#include "../platform/recovery_vita.h"
#include "../platform/controller_vita.h"
#include <curl/curl.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>
#if PLUS_VITA_ADAPTIVE_STREAM
#include <psp2/rtc.h>
#include <psp2/power.h>
#include <psp2/net/netctl.h>
#include "../platform/cover_download.h"
#include "library_logo.h"
#include "custom_theme.h"
#endif
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define WIDTH 960
#define HEIGHT 544
#define PITCH 1024
#define FRAME_BYTES ((PITCH * HEIGHT * 4u + 0x3ffffu) & ~0x3ffffu)
#include "theme.h"
#define RGB(r,g,b) (0xff000000u | ((uint32_t)(b)<<16) | ((uint32_t)(g)<<8) | (r))

_Static_assert((unsigned)PLUS_VITA_MENU_CROSS == (unsigned)SCE_CTRL_CROSS, "Menu Cross bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_CIRCLE == (unsigned)SCE_CTRL_CIRCLE, "Menu Circle bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_TRIANGLE == (unsigned)SCE_CTRL_TRIANGLE, "Menu Triangle bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_SQUARE == (unsigned)SCE_CTRL_SQUARE, "Menu Square bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_UP == (unsigned)SCE_CTRL_UP, "Menu Up bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_DOWN == (unsigned)SCE_CTRL_DOWN, "Menu Down bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_LEFT == (unsigned)SCE_CTRL_LEFT, "Menu Left bit must match VitaSDK");
_Static_assert((unsigned)PLUS_VITA_MENU_RIGHT == (unsigned)SCE_CTRL_RIGHT, "Menu Right bit must match VitaSDK");

typedef struct {
	SceUID blocks[2];
	uint32_t *pixels[2];
	unsigned back;
	SceDisplayFrameBuf saved;
	bool displayed;
	PlusVitaFont *font;
	PlusVitaFont *alternative;
	PlusVitaBranding *branding;
#if PLUS_VITA_REMOTEPLAY_BETA
    uint32_t *transition_snapshot;
    uint64_t transition_snapshot_started;
    bool transition_snapshot_valid;
#endif
#if PLUS_VITA_ADAPTIVE_STREAM
	uint32_t *library_logo;
	unsigned menu_language;
#endif
} UiDisplay;

/* Never release a buffer until scanout has moved away from it. */
static bool display_close(UiDisplay *display)
{
	if(display->displayed)
	{
		const SceDisplayFrameBuf *restore = display->saved.base ? &display->saved : NULL;
		if(sceDisplaySetFrameBuf(restore, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0
			|| sceDisplayWaitSetFrameBuf() < 0) return false;
	}
	for(unsigned i = 0; i < 2; i++)
		if(display->blocks[i] >= 0) sceKernelFreeMemBlock(display->blocks[i]);
	/* The base font owns PGF; close its alternative's PVF fallback first. */
	plus_vita_font_free(display->alternative);
	plus_vita_font_free(display->font);
	plus_vita_branding_free(display->branding);
#if PLUS_VITA_REMOTEPLAY_BETA
    free(display->transition_snapshot);
#endif
#if PLUS_VITA_ADAPTIVE_STREAM
	free(display->library_logo);
#endif
	return true;
}

static bool display_open(UiDisplay *display)
{
	memset(display, 0, sizeof(*display));
	display->blocks[0] = display->blocks[1] = -1;
	display->saved.size = sizeof(display->saved);
	if(sceDisplayGetFrameBuf(&display->saved, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0)
		display->saved.base = NULL;
	for(unsigned i = 0; i < 2; i++)
	{
		display->blocks[i] = sceKernelAllocMemBlock("PlusVitaUI", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, FRAME_BYTES, NULL);
		if(display->blocks[i] < 0 || sceKernelGetMemBlockBase(display->blocks[i], (void **)&display->pixels[i]) < 0)
		{
			display_close(display);
			return false;
		}
		memset(display->pixels[i], 0, FRAME_BYTES);
	}
	/* B was the second, preferred device comparison; preserve A/B in the
	 * explicit comparison profile while making B the normal renderer. */
#if PLUS_VITA_FONT_DEFAULT_FREETYPE && !PLUS_VITA_FONT_COMPARISON
	display->font = plus_vita_font_create_alternative("app0:/fonts/NotoSans-Regular.ttf");
#else
	display->font = plus_vita_font_create();
#endif
	if(!display->font) { display_close(display); return false; }
	display->branding=plus_vita_branding_load("app0:/branding");
#if PLUS_VITA_ADAPTIVE_STREAM
	display->library_logo=malloc(128u*128u*sizeof(uint32_t));
	bool logo_ok=false;
#if PLUS_VITA_REMOTEPLAY_BETA
    if(display->library_logo){
        FILE *f=fopen("app0:/branding/modern-icon.jpg","rb");
        if(f){
            unsigned char bytes[16384];size_t count=fread(bytes,1,sizeof(bytes),f);
            if(count>0&&count<sizeof(bytes)&&!ferror(f)&&fgetc(f)==EOF)
                logo_ok=plus_vita_cover_decode(bytes,count,display->library_logo);
            fclose(f);
        }
    }
#else
    if(display->library_logo)logo_ok=plus_vita_cover_decode(pv_library_logo_jpeg,sizeof(pv_library_logo_jpeg),display->library_logo);
#endif
    if(display->library_logo&&!logo_ok){
		free(display->library_logo);display->library_logo=NULL;
	}
#endif
#if PLUS_VITA_FONT_COMPARISON
	display->alternative=plus_vita_font_create_alternative("app0:/fonts/NotoSans-Regular.ttf");
#endif
	return true;
}

#if PLUS_VITA_ADAPTIVE_STREAM
static void library_status(PlusVitaUiFlow *flow)
{
	SceDateTime clock={0};
	bool cv=sceRtcGetCurrentClockLocalTime(&clock)>=0 && clock.hour<24 && clock.minute<60;
	int battery=scePowerGetBatteryLifePercent(),state=0;
	bool bv=battery>=0 && battery<=100;
	bool nk=sceNetCtlInetGetState(&state)>=0, nc=nk&&state==SCE_NETCTL_STATE_CONNECTED;
	if(flow->clock_valid!=cv || (cv&&(flow->clock_hour!=clock.hour||flow->clock_minute!=clock.minute))
		|| flow->battery_valid!=bv || (bv&&flow->battery_percent!=(unsigned)battery)
		|| flow->network_known!=nk || flow->network_connected!=nc)flow->dirty=true;
	flow->clock_valid=cv;flow->clock_hour=cv?clock.hour:0;flow->clock_minute=cv?clock.minute:0;
	flow->battery_valid=bv;flow->battery_percent=bv?(unsigned)battery:0;
	flow->network_known=nk;flow->network_connected=nc;
}
#endif
static bool draw(UiDisplay *display, PlusVitaUiFlow *flow)
{
	uint64_t started = plus_vita_latency_now_us();
	PlusVitaAppView view=plus_vita_app_view(flow->app);
#if PLUS_VITA_REMOTEPLAY_BETA
    flow->transition_previous=NULL;
    if(flow->transition_active && display->displayed && !view.operation && view.screen!=PLUS_VITA_APP_FONT_COMPARISON){
        if(!display->transition_snapshot_valid || display->transition_snapshot_started!=flow->transition_started_us){
            if(!display->transition_snapshot)display->transition_snapshot=malloc(WIDTH*HEIGHT*sizeof(uint32_t));
            if(display->transition_snapshot){
                for(int y=0;y<HEIGHT;y++)memcpy(display->transition_snapshot+y*WIDTH,display->pixels[display->back^1u]+y*PITCH,WIDTH*sizeof(uint32_t));
                display->transition_snapshot_started=flow->transition_started_us;display->transition_snapshot_valid=true;
            }
        }
        if(display->transition_snapshot_valid)flow->transition_previous=display->transition_snapshot;
    }else{
        free(display->transition_snapshot);display->transition_snapshot=NULL;display->transition_snapshot_valid=false;
    }
#endif
	if(view.screen==PLUS_VITA_APP_FONT_COMPARISON && view.alternative_font && !display->alternative) {
		view.subtitle="B: FREETYPE UNAVAILABLE";
		view.body="The comparison font could not be loaded.\nA remains available. This is not a successful B result.";
		plus_vita_app_paint(display->font,display->pixels[display->back],PITCH,&view); flow->dirty=false;
	} else plus_vita_ui_flow_paint(flow,view.screen==PLUS_VITA_APP_FONT_COMPARISON && view.alternative_font ? display->alternative : display->font,
		display->pixels[display->back],PITCH);
	uint64_t painted = plus_vita_latency_now_us();
	if(painted >= started) plus_vita_diagnostic_ui_sample(PLUS_VITA_UI_DRAW, painted-started);
#if PLUS_VITA_REMOTEPLAY_BETA
    if(!view.operation&&painted>=started&&flow->background_period_us){
        unsigned next=pv_orbis_period(painted-started);
        if(!next||next>flow->background_period_us)flow->background_period_us=next;
    }
#endif
	if(view.screen==PLUS_VITA_APP_FONT_COMPARISON && painted>=started && (!view.alternative_font || display->alternative))
		plus_vita_diagnostic_ui_sample(view.alternative_font ? PLUS_VITA_UI_FONT_B_DRAW : PLUS_VITA_UI_FONT_A_DRAW,painted-started);
	SceDisplayFrameBuf frame = {
		.size = sizeof(frame), .base = display->pixels[display->back], .pitch = PITCH,
		.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, .width = WIDTH, .height = HEIGHT
	};
	if(sceDisplaySetFrameBuf(&frame, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0) return false;
	display->displayed = true;
	if(sceDisplayWaitSetFrameBuf() < 0) return false;
	uint64_t presented = plus_vita_latency_now_us();
	if(presented >= painted) plus_vita_diagnostic_ui_sample(PLUS_VITA_UI_PRESENT, presented-painted);
	display->back ^= 1u;
	return true;
}

#if PLUS_VITA_QR_PAIRING
static bool pair_frame(void *context,const char *heading,const char *message,const unsigned char *qr,int n,const uint32_t *camera)
{
	UiDisplay *d=context;uint32_t *p=d->pixels[d->back];
#if PLUS_VITA_ADAPTIVE_STREAM
    PlusVitaUiFlow status={0};library_status(&status);
    /* The pairing callbacks advertise their permitted actions in the message.
     * No button hint on automatic return or system keyboard screens. */
    bool cross=message&&strstr(message,"X "),circle=message&&strstr(message,"O ");
    PlusVitaAppView chrome={.screen=PLUS_VITA_APP_SETUP_GUIDE,.title=heading,.subtitle="VitaPlus",.body="",
        .hint=cross&&circle?"X  Select     O  Cancel":circle?"O  Cancel":"",
        .ui_language=d->menu_language,.library_logo=d->library_logo,
        .clock_valid=status.clock_valid,.clock_hour=status.clock_hour,.clock_minute=status.clock_minute,.battery_valid=status.battery_valid,.battery_percent=status.battery_percent,
        .network_known=status.network_known,.network_connected=status.network_connected};
    plus_vita_app_paint(d->font,p,PITCH,&chrome);
#else
    for(int y=0;y<HEIGHT;y++) for(int x=0;x<WIDTH;x++) p[y*PITCH+x]=VP_QR_BG;
    plus_vita_font_draw(d->font,p,PITCH,heading,(PlusVitaTextBox){32,14,896,54},30,false,VP_GOLD);
#endif
	plus_vita_font_draw(d->font,p,PITCH,message,(PlusVitaTextBox){32,76,qr?540:896,qr?410:camera?58:410},20,true,VP_BODY);
	if(qr && n>0 && n<=53) {
		int scale=340/(n+8),size=(n+8)*scale;
		for(int y=0;y<size;y++)for(int x=0;x<size;x++){
			int qx=x/scale-4,qy=y/scale-4;
			bool dark=qx>=0&&qy>=0&&qx<n&&qy<n&&qr[qy*n+qx];
			p[(100+y)*PITCH+600+x]=dark?RGB(0,0,0):RGB(255,255,255);
		}
	}
	if(camera)for(int y=0;y<360;y++)for(int x=0;x<640;x++)p[((PLUS_VITA_ADAPTIVE_STREAM?136:150)+y)*PITCH+160+x]=camera[y*640+x]|0xff000000u;
	SceDisplayFrameBuf fb={.size=sizeof(fb),.base=p,.pitch=PITCH,.pixelformat=SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,.width=WIDTH,.height=HEIGHT};
	if(sceDisplaySetFrameBuf(&fb,SCE_DISPLAY_SETBUF_NEXTFRAME)<0)return false;
	d->displayed=true;
	if(sceDisplayWaitSetFrameBuf()<0)return false;
	d->back^=1u;return true;
}
#endif
#if PLUS_VITA_ADAPTIVE_STREAM
static void performance_hud(void *context,uint32_t *pixels,const char *line)
{
	UiDisplay *d=context;
	for(unsigned y=0;y<24;y++)for(unsigned x=0;x<960;x++)pixels[y*1024+x]=VP_HUD_BG;
	plus_vita_font_draw(d->font,pixels,1024,line,(PlusVitaTextBox){6,1,948,22},14,false,RGB(255,255,255));
}
#endif
static bool handle_input(PlusVitaUiFlow *flow, PlusVitaAccount *account,
	PlusVitaPlay *play, PlusVitaAppEvent event)
{
	bool changed = plus_vita_ui_flow_event(flow, event, plus_vita_latency_now_us());
	if(flow->cancel_account) {
		plus_vita_account_cancel(account);
		plus_vita_play_cancel(play);
	}
	return changed;
}
#if PLUS_VITA_ACCOUNT_VAULT
static bool ask_vault(PlusVitaCredential *p,unsigned lang,const char *prompt)
{
	PlusVitaCredentialImeResult r={0};
	plus_vita_vault_password_read(p,&r,pv_translate(lang,prompt));
	return r.initialized&&r.accepted&&r.validated&&pv_vault_password(p->value,p->length);
}
static bool prepare_vault(PlusVitaAppEffect *e,int kind,unsigned lang)
{
	if(kind<0)return false;
	if(e->kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT)return kind!=2||ask_vault(&e->vault_password,lang,"Unlock saved token (local password)");
	if(e->kind!=PLUS_VITA_EFFECT_SAVE_ACCOUNT)return true;
	unsigned target=e->vault_target?e->vault_target:kind>=2?(unsigned)kind:3;
	e->vault_target=target;
	if(kind==2&&target==2&&!e->vault_change)return ask_vault(&e->vault_password,lang,"Unlock saved token (local password)");
	if(kind==2){
		e->vault_change=true;
		if(!ask_vault(&e->vault_previous,lang,"Unlock saved token (local password)"))return false;
	}
	if(target==3)return true;
	PlusVitaCredential again={0};
	bool ok=ask_vault(&e->vault_password,lang,"Create local password (12-64 characters)")
		&&ask_vault(&again,lang,"Confirm local password")
		&&again.length==e->vault_password.length&&!memcmp(again.value,e->vault_password.value,again.length);
	plus_vita_credential_clear(&again);return ok;
}
#endif

static bool storage_effect(PlusVitaAppEffectKind kind)
{
	return kind == PLUS_VITA_EFFECT_LOAD_ACCOUNT || kind == PLUS_VITA_EFFECT_SAVE_ACCOUNT
		|| kind == PLUS_VITA_EFFECT_DELETE_ACCOUNT || kind == PLUS_VITA_EFFECT_ENABLE_AUTO;
}

static PlusVitaAppEventKind completion(PlusVitaAppEffectKind kind)
{
	switch(kind) {
		case PLUS_VITA_EFFECT_LOAD_ACCOUNT: return PLUS_VITA_EVENT_ACCOUNT_LOADED;
		case PLUS_VITA_EFFECT_SAVE_ACCOUNT: return PLUS_VITA_EVENT_ACCOUNT_SAVED;
		case PLUS_VITA_EFFECT_DELETE_ACCOUNT: return PLUS_VITA_EVENT_ACCOUNT_DELETED;
		case PLUS_VITA_EFFECT_ENABLE_AUTO: return PLUS_VITA_EVENT_AUTO_ENABLED;
		case PLUS_VITA_EFFECT_READ_IMPORT: return PLUS_VITA_EVENT_IMPORT_READ;
		default: return PLUS_VITA_EVENT_AUTHORIZED;
	}
}

/* Keep Circle responsive while the cloud transport is connecting. The stream
 * takes over the display and input only after this stage has completed. */
static bool play_connect_pump(void *user)
{
	PlusVitaController *controller=user;
	SceCtrlData pad={0};
	if(plus_vita_recovery_poll()!=PLUS_VITA_RECOVERY_NONE) return false;
	return plus_vita_controller_read(controller,&pad) <= 0
		|| !(pad.buttons & SCE_CTRL_CIRCLE);
}

static int menu_read(PlusVitaController *controller,SceCtrlData *pad)
{
	int count=plus_vita_controller_read(controller,pad);
	if(count>0 && !controller->ready) *pad=(SceCtrlData){.lx=128,.ly=128,.rx=128,.ry=128};
	return count;
}

#if PLUS_VITA_ADAPTIVE_STREAM
#include "../platform/region_policy.h"
#include "i18n.h"
#define PV_THEME_PREFS PV_THEME_FILE
static void theme_load(PlusVitaApp *app){
    FILE *file=fopen(PV_THEME_PREFS,"rb");if(!file)return;
    char p[8]={0},s[8]={0},extra;unsigned mode=0;uint32_t primary,secondary;
    int n=fscanf(file,"%u %7s %7s %c",&mode,p,s,&extra);fclose(file);
    if(n==3&&mode<=1&&pv_theme_hex(p,strlen(p),&primary)&&pv_theme_hex(s,strlen(s),&secondary))
        plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_THEME_LOADED,.theme_custom=mode!=0,.theme_primary=primary,.theme_secondary=secondary});
}
static bool theme_save(PlusVitaAppView v){
    FILE *file=fopen(PV_THEME_PREFS ".tmp","wb");if(!file)return false;
    bool ok=fprintf(file,"%u %06X %06X\n",(unsigned)v.theme_custom,(unsigned)v.theme_primary,(unsigned)v.theme_secondary)>0;
    if(fflush(file)!=0)ok=false;
    if(fclose(file)!=0)ok=false;
    if(ok&&rename(PV_THEME_PREFS ".tmp",PV_THEME_PREFS)==0)return true;
    remove(PV_THEME_PREFS ".tmp");return false;
}
#define PV_STREAM_PREFS PV_STREAM_FILE
#define PV_AUDIO_OPTIONS_FILE PV_STREAM_OPTIONS_FILE ".portal-v3"
#define PV_PREVIOUS_OPTIONS_FILE PV_STREAM_OPTIONS_FILE ".audio-v2"
static bool stream_options_save(unsigned flags){
    FILE *f=fopen(PV_AUDIO_OPTIONS_FILE ".tmp","wb");if(!f)return false;
    bool ok=fprintf(f,"1 %u\n",flags)>0;if(fclose(f)!=0)ok=false;
    if(ok&&rename(PV_AUDIO_OPTIONS_FILE ".tmp",PV_AUDIO_OPTIONS_FILE)==0)return true;
    remove(PV_AUDIO_OPTIONS_FILE ".tmp");return false;
}
static bool stream_options_read(const char *path,unsigned *flags){
    char buf[80]={0};FILE *f=fopen(path,"rb");
    if(!f)return false;
    size_t n=fread(buf,1,sizeof(buf)-1,f);
    bool ok=n<sizeof(buf)-1&&feof(f)&&!ferror(f)&&pv_options_parse(buf,flags);
    fclose(f);return ok;
}
static bool stream_options_load(PlusVitaApp *app){
    unsigned flags=PV_OPT_DEFAULT;
    bool saved=stream_options_read(PV_AUDIO_OPTIONS_FILE,&flags);
    if(!saved){
        if(stream_options_read(PV_PREVIOUS_OPTIONS_FILE,&flags))flags=pv_portal_migrate_options(flags);
        else if(stream_options_read(PV_STREAM_OPTIONS_FILE,&flags))flags=pv_portal_migrate_options(pv_audio_migrate_options(flags));
        saved=stream_options_save(flags);
    }
    plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_STREAM_OPTIONS,.stream_options=flags});
    return saved;
}
static void stream_prefs_load(PlusVitaApp *app)
{
	unsigned profile=15000,hud=0,region=0,lang=0;char extra=0;
	FILE *f=fopen(PV_STREAM_PREFS,"rb");
	if(f){unsigned p=0,h=0,r=0,l=0;int n=fscanf(f,"%u %u %u %u %c",&p,&h,&r,&l,&extra);if((n>=2&&n<=4)&&pv_profile_cap(p)==p&&h<=1&&pv_region_mode(r)==r&&pv_language(l)==l){profile=p;hud=h;region=r;lang=l;}fclose(f);}
	plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_STREAM_SETTINGS,.stream_profile=profile,.stream_hud=hud!=0,.region_mode=region,.ui_language=lang});
}
static void stream_prefs_save(unsigned profile,bool hud,unsigned region,unsigned lang)
{
	FILE *f=fopen(PV_STREAM_PREFS ".tmp","wb");if(!f)return;
	bool ok=fprintf(f,"%u %u %u %u\n",profile,(unsigned)hud,region,lang)>0;
	if(fclose(f)!=0)ok=false;
	if(!ok||rename(PV_STREAM_PREFS ".tmp",PV_STREAM_PREFS)!=0)remove(PV_STREAM_PREFS ".tmp");
}
#endif
#if PLUS_VITA_ADAPTIVE_STREAM
static int migration_failed(void)
{
    UiDisplay *d=calloc(1,sizeof(*d));if(!d)return 1;
    if(!display_open(d)){free(d);return 1;}
    PlusVitaAppView v={.screen=PLUS_VITA_APP_ERROR,.title="Storage migration paused",.subtitle="VitaPlus",
        .body="A storage error or conflicting file was found. Different files were not overwritten. Back up the VitaPlus and plus-vita data folders on ux0 and ur0 with VitaShell. Restart to retry.",.hint="X / O  Exit"};
    v.library_logo=d->library_logo;
    plus_vita_app_paint(d->font,d->pixels[0],PITCH,&v);
    SceDisplayFrameBuf fb={.size=sizeof(fb),.base=d->pixels[0],.pitch=PITCH,.pixelformat=SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,.width=WIDTH,.height=HEIGHT};
    if(sceDisplaySetFrameBuf(&fb,SCE_DISPLAY_SETBUF_NEXTFRAME)>=0){
        d->displayed=true;
        if(sceDisplayWaitSetFrameBuf()>=0){
            SceCtrlData pad={0};bool released=false;
            for(;;){
                if(sceCtrlPeekBufferPositive(0,&pad,1)>0){
                    if(!(pad.buttons&(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE)))released=true;
                    else if(released)break;
                }
                sceKernelDelayThread(20000);
            }
        }
    }
    if(display_close(d))free(d);
    return 1;
}
#endif
#if PLUS_VITA_REMOTEPLAY_BETA
/* Keep the last scanout allocated until the OS replaces this process.
 * A failed restoration is NOT a reason to skip LoadExec. In case LoadExec
 * returns, the same working display can show an actionable error. */
static void rp_trace(const char *stage,int code){
    FILE *f=fopen(PV_ROOT "/Logs/RemotePlay-Handoff.log","a");
    if(f){fprintf(f,"%s code=0x%08X\n",stage,(unsigned)code);fflush(f);fclose(f);}
}
static int rp_switch(UiDisplay *d,PlusVitaAppView v,bool remote,bool workers_closed){
    bool retry_remote=remote&&workers_closed;
    int code=0;
    rp_trace("handoff.begin",(remote?1:0)|(workers_closed?2:0));
    for(;;){
        if(retry_remote){
            /* AppMgr rejected the nested SELF in B12 (0x8080201E).
             * Prefer a root-level SELF and only retry the slash spelling
             * when AppMgr specifically rejects the path. */
            SceIoStat st={0};
            code=sceIoGetstat("app0:remoteplay.self",&st);
            rp_trace("remote.root.stat",code);
            if(code>=0&&st.st_size>0){
                rp_trace("remote.root.loadexec",0);
                code=sceAppMgrLoadExec("app0:remoteplay.self",NULL,NULL);
                rp_trace("remote.root.loadexec.return",code);
                if((unsigned)code==0x8080201Eu){
                    rp_trace("remote.root.slash.loadexec",0);
                    code=sceAppMgrLoadExec("app0:/remoteplay.self",NULL,NULL);
                    rp_trace("remote.root.slash.loadexec.return",code);
                }
            }else if(code>=0)code=-1;
        }else if(workers_closed||!remote){
            rp_trace("selector.loadexec",0);
            code=sceAppMgrLoadExec("app0:eboot.bin",NULL,NULL);
            rp_trace("selector.loadexec.return",code);
        }else code=-2;
        char body[320];
        snprintf(body,sizeof(body),"Remote Play could not start.\nError: 0x%08X\nX: retry  /  O: return to mode selection\nLog: VitaPlus/Logs/RemotePlay-Handoff.log",(unsigned)code);
        v.screen=PLUS_VITA_APP_ERROR;v.title="Remote Play";v.subtitle="VITAPLUS";v.body=body;
        v.hint="X  Select     O  Back";v.detail=NULL;v.diagnostic=NULL;v.operation=0;
        v.action_count=0;v.list_total=v.list_count=0;v.selected=0;v.library_logo=d->library_logo;
        plus_vita_app_paint(d->font,d->pixels[d->back],PITCH,&v);
        SceDisplayFrameBuf fb={.size=sizeof(fb),.base=d->pixels[d->back],.pitch=PITCH,.pixelformat=SCE_DISPLAY_PIXELFORMAT_A8B8G8R8,.width=WIDTH,.height=HEIGHT};
        if(sceDisplaySetFrameBuf(&fb,SCE_DISPLAY_SETBUF_NEXTFRAME)>=0){d->displayed=true;sceDisplayWaitSetFrameBuf();d->back^=1u;}
        bool released=false;
        for(;;){
            SceCtrlData pad={0};
            if(sceCtrlPeekBufferPositive(0,&pad,1)>0){
                if(!(pad.buttons&(SCE_CTRL_CROSS|SCE_CTRL_CIRCLE)))released=true;
                else if(released){
                    if(pad.buttons&SCE_CTRL_CIRCLE){remote=false;retry_remote=false;workers_closed=true;}
                    else if(!workers_closed){remote=false;retry_remote=false;workers_closed=true;}
                    break;
                }
            }
            sceKernelDelayThread(20000);
        }
    }
    return 1; /* Defensive fallback; the retry loop normally never returns. */
}
#endif
int plus_vita_app_run(void)
{
#if PLUS_VITA_ADAPTIVE_STREAM
    if(!pv_storage_migrate("ux0:data")||!pv_key_storage_migrate("ur0:data"))return migration_failed();
#endif
	plus_vita_diagnostic_ui_begin();
	bool log_available = plus_vita_diagnostic_persistence_ok();
	UiDisplay *display = calloc(1, sizeof(*display));
	PlusVitaApp *app = plus_vita_app_create();
	PlusVitaStreamInput session_input={0};
	plus_vita_control_layout_defaults(&session_input.layout);
	plus_vita_control_layout_load(PLUS_VITA_CONTROLS_PATH,&session_input.layout);
	if(app) plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_CONTROLS_LOADED,.controls=session_input.layout});
	PlusVitaAccount *account = plus_vita_account_create();
	PlusVitaAccount *storage = plus_vita_account_create();
	PlusVitaPlay *play = plus_vita_play_create();
	PlusVitaCovers *covers = NULL;
	if(!display || !app || !account || !storage || !play)
	{ free(display); plus_vita_app_destroy(app); plus_vita_account_close(account); plus_vita_account_close(storage); plus_vita_play_close(play); plus_vita_covers_close(covers); plus_vita_diagnostic_ui_end(); return 1; }
	if(!display_open(display))
	{ free(display); plus_vita_app_destroy(app); plus_vita_account_close(account); plus_vita_account_close(storage); plus_vita_play_close(play); plus_vita_covers_close(covers); plus_vita_diagnostic_ui_end(); return 1; }
#if PLUS_VITA_DIRECT_UPDATER
    bool direct_confirmed=false;
#endif
	/* Keep a process-lifetime reference while account HTTP and artwork overlap.
	 * Individual account requests balance their own curl reference as before. */
	bool network_owned = !plus_vita_network_is_initialized();
	bool network_ready = plus_vita_network_init() == CHIAKI_ERR_SUCCESS;
	bool curl_ready = network_ready && curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
	bool recovery_ready = plus_vita_recovery_init();
#if PLUS_VITA_ADAPTIVE_STREAM
	PvUpdater *updater=pv_updater_create();
    bool update_checked=false;
#endif
	if(curl_ready) covers = PLUS_VITA_ADAPTIVE_STREAM ? plus_vita_covers_create_cached(PV_COVER_DIR) : plus_vita_covers_create();
	SceCtrlPadInputMode previous_mode = SCE_CTRL_MODE_DIGITAL;
	bool restore_mode = sceCtrlGetSamplingMode(&previous_mode) == 0;
	sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
	int previous_extended_mode=sceCtrlSetSamplingModeExt(SCE_CTRL_MODE_ANALOG);
	PlusVitaController menu_controller={0};
	SceTouchSamplingState previous_touch = SCE_TOUCH_SAMPLING_STATE_STOP;
	bool restore_touch = sceTouchGetSamplingState(SCE_TOUCH_PORT_FRONT, &previous_touch) == 0;
	SceTouchPanelInfo panel = { 0 };
	bool touch_ready = sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &panel) == 0
		&& panel.maxAaX > panel.minAaX && panel.maxAaY > panel.minAaY
		&& sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START) == 0;
	bool touched = false;
	unsigned touch_id=0;
	int touch_x=0,touch_y=0;
#if PLUS_VITA_FONT_COMPARISON
	uint32_t capture_buttons=0;
#endif
	PlusVitaUiFlow flow = { .app = app, .dirty = true, .covers = covers, .branding=display->branding, .background_period_us=100000u };
	uint64_t artwork_epoch = UINT64_MAX;
	unsigned reported_play_stage=0;
	bool metadata_reported=false;
	PlusVitaAppScreen reported_screen=PLUS_VITA_APP_CLOSED;
	#if PLUS_VITA_ADAPTIVE_STREAM
	stream_prefs_load(app);bool options_loaded=stream_options_load(app);theme_load(app);
	PlusVitaAppView saved_prefs=plus_vita_app_view(app);
 	flow.library_logo=display->library_logo;
	uint64_t last_status=0,theme_retry=0;
	PlusVitaAppView saved_theme=saved_prefs;
	unsigned saved_profile=saved_prefs.stream_profile,saved_region=saved_prefs.region_mode,saved_lang=saved_prefs.ui_language;bool saved_hud=saved_prefs.stream_hud;
    unsigned saved_options=options_loaded?saved_prefs.stream_options:~0u;uint64_t options_retry=0;
#endif
	plus_vita_ui_flow_start(&flow,display->branding,plus_vita_latency_now_us(),log_available);
	int result = 0;
#if PLUS_VITA_REMOTEPLAY_BETA
    PlusVitaAppEffectKind switch_kind=PLUS_VITA_EFFECT_NONE;
    char rp_account_id[PV_RP_ID_CAP]={0};
    uint64_t rp_account_epoch=0;
#endif
	uint64_t previous_poll = 0, last_report = plus_vita_latency_now_us();
	while(plus_vita_app_view(app).screen != PLUS_VITA_APP_CLOSED)
	{
#if PLUS_VITA_ADAPTIVE_STREAM
		PlusVitaAppView prefs=plus_vita_app_view(app);
		uint64_t theme_now=plus_vita_latency_now_us();
		if((prefs.theme_custom!=saved_theme.theme_custom||prefs.theme_primary!=saved_theme.theme_primary||prefs.theme_secondary!=saved_theme.theme_secondary)&&theme_now>=theme_retry){
			if(theme_save(prefs))saved_theme=prefs;
			else theme_retry=theme_now+2000000u;
		}
		if(prefs.stream_options!=saved_options&&theme_now>=options_retry){
            if(stream_options_save(prefs.stream_options))saved_options=prefs.stream_options;else options_retry=theme_now+2000000u;
        }
		if(prefs.stream_profile!=saved_profile||prefs.stream_hud!=saved_hud||prefs.region_mode!=saved_region||prefs.ui_language!=saved_lang){
			saved_profile=prefs.stream_profile;saved_hud=prefs.stream_hud;saved_region=prefs.region_mode;saved_lang=prefs.ui_language;stream_prefs_save(saved_profile,saved_hud,saved_region,saved_lang);
		}
#endif
		plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
		bool workers_idle=plus_vita_account_idle(account) && !plus_vita_play_busy(play);
		if(plus_vita_attempt_log_prepare(&flow,workers_idle)) {
			log_available=plus_vita_diagnostic_persistence_ok();
			reported_screen=PLUS_VITA_APP_CLOSED;
		}
		PlusVitaAppView current=plus_vita_app_view(app);
#if PLUS_VITA_ADAPTIVE_STREAM
        display->menu_language=current.ui_language;
        PvUpdateReport update_report;
        if(pv_updater_poll(updater,&update_report)){
            plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_UPDATE_REPORT,.update_report=&update_report},0);
            flow.dirty=true;current=plus_vita_app_view(app);
            if(current.screen==PLUS_VITA_APP_CLOSED)break;
        }
        if(!update_checked&&curl_ready&&!flow.splash_active&&workers_idle&&plus_vita_account_idle(storage)&&!current.operation&&(current.screen==PLUS_VITA_APP_WELCOME||current.screen==PLUS_VITA_APP_CATALOGUE)){
            update_checked=true;
            if(pv_updater_automatic(updater))pv_updater_command(updater,PV_UP_CMD_CHECK,current.ui_language);
        }
		uint64_t status_now=plus_vita_latency_now_us();
		if(!last_status||status_now-last_status>=5000000u||reported_screen!=current.screen){
			library_status(&flow);last_status=status_now;
		}
#endif
		if(current.screen!=reported_screen) {
			plus_vita_diagnostic_event("ui.stage",(int)current.screen);
			reported_screen=current.screen;
		}
		PlusVitaRecovery interruption=plus_vita_recovery_poll();
		if(interruption==PLUS_VITA_RECOVERY_SLEEP
			|| (interruption!=PLUS_VITA_RECOVERY_NONE && current.operation)) {
			plus_vita_diagnostic_event(interruption==PLUS_VITA_RECOVERY_SLEEP ? "recovery.sleep" : "recovery.wifi",0);
			handle_input(&flow,account,play,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_INTERRUPTED,
				.status=interruption==PLUS_VITA_RECOVERY_SLEEP ? PLUS_VITA_RESULT_SLEEP : PLUS_VITA_RESULT_NETWORK_ERROR});
			if(flow.cancel_account && workers_idle) plus_vita_diagnostic_event("attempt.end",0);
			plus_vita_recovery_acknowledge();
			current=plus_vita_app_view(app);
		}
		if(current.account_epoch!=artwork_epoch) {
			artwork_epoch=current.account_epoch; metadata_reported=false;
			plus_vita_diagnostic_artwork_metadata(current.artwork_metadata);
		}
		if(current.account_connected && !metadata_reported) {
			plus_vita_diagnostic_artwork_metadata(current.artwork_metadata); metadata_reported=true;
		}
		if(flow.artwork_completed) {
			flow.artwork_completed=false;
			plus_vita_diagnostic_artwork_result(plus_vita_covers_last_result(covers)); flow.dirty=true;
		}
		if(flow.dirty)
		{
			if(!draw(display, &flow)) { result = 1; break; }
#if PLUS_VITA_DIRECT_UPDATER
            if(!direct_confirmed){pv_direct_confirm();direct_confirmed=true;}
#endif
			uint64_t shown = plus_vita_latency_now_us();
			if(flow.input_since && shown >= flow.input_since) plus_vita_diagnostic_ui_sample(PLUS_VITA_UI_INPUT_PRESENT, shown-flow.input_since);
			flow.input_since = 0;
			flow.dirty = false;
		}
		SceCtrlData pad = { 0 };
		uint64_t polled = plus_vita_latency_now_us();
		if(previous_poll && polled >= previous_poll) plus_vita_diagnostic_ui_sample(PLUS_VITA_UI_POLL_GAP, polled-previous_poll);
		previous_poll = polled;
		bool input_changed = false;
		if(menu_read(&menu_controller,&pad) > 0)
		{
			plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_CONTROL_DEVICE,.device=menu_controller.device},0);
			input_changed = handle_input(&flow, account, play, (PlusVitaAppEvent){ .kind = PLUS_VITA_EVENT_PAD,
				.pad = { .buttons = pad.buttons, .left_x = pad.lx, .left_y = pad.ly, .time_us = sceKernelGetProcessTimeWide() } });
#if PLUS_VITA_FONT_COMPARISON
			if(!input_changed && current.screen==PLUS_VITA_APP_FONT_COMPARISON
				&& (pad.buttons & ~capture_buttons & SCE_CTRL_SQUARE)) {
				const char *path=current.alternative_font
					? (current.comparison_page ? PV_CAPTURE_DIR "plus-vita-font-B-tiles.ppm" : PV_CAPTURE_DIR "plus-vita-font-B-setup.ppm")
					: (current.comparison_page ? PV_CAPTURE_DIR "plus-vita-font-A-tiles.ppm" : PV_CAPTURE_DIR "plus-vita-font-A-setup.ppm");
				bool saved=plus_vita_comparison_capture(display->pixels[display->back^1u],PITCH,path);
				plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_FONT_CAPTURED,
					.status=saved ? PLUS_VITA_RESULT_OK : PLUS_VITA_RESULT_STORAGE_ERROR},0);
				previous_poll=flow.input_since=0;
			}
#endif
#if PLUS_VITA_FONT_COMPARISON
			capture_buttons=pad.buttons;
#endif
		}
		SceTouchData touch = { 0 };
		if(touch_ready && sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0) {
			if(touch.reportNum) {
				bool began=!touched;
				if(began) touch_id=touch.report[0].id;
				unsigned contact=0;
				while(contact<touch.reportNum && contact<SCE_TOUCH_MAX_REPORT && touch.report[contact].id!=touch_id) contact++;
				if(contact<touch.reportNum && contact<SCE_TOUCH_MAX_REPORT) {
					touch_x=((int)touch.report[contact].x-panel.minAaX)*(WIDTH-1)/(panel.maxAaX-panel.minAaX);
					touch_y=((int)touch.report[contact].y-panel.minAaY)*(HEIGHT-1)/(panel.maxAaY-panel.minAaY);
					input_changed|=handle_input(&flow,account,play,(PlusVitaAppEvent){
						.kind=began ? PLUS_VITA_EVENT_TOUCH_DOWN : PLUS_VITA_EVENT_TOUCH_MOVE,.x=touch_x,.y=touch_y});
				}
				if(touch.reportNum!=1 || contact>=touch.reportNum || contact>=SCE_TOUCH_MAX_REPORT)
					input_changed|=handle_input(&flow,account,play,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH_CANCEL});
				touched=true;
			} else if(touched) {
				input_changed|=handle_input(&flow,account,play,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH_UP,.x=touch_x,.y=touch_y});
				touched=false;
			}
		} else if(touched)
			input_changed|=handle_input(&flow,account,play,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH_CANCEL});
		flow.dirty = flow.dirty || input_changed;
#if PLUS_VITA_REMOTEPLAY_BETA
        if(flow.pending.kind==PLUS_VITA_EFFECT_REMOTEPLAY||flow.pending.kind==PLUS_VITA_EFFECT_MODE_SELECT){
            switch_kind=flow.pending.kind;
            rp_trace("mode.selected",(int)switch_kind);
            break;
        }
#endif
		if(input_changed && !flow.input_since) flow.input_since = polled;
		if(!input_changed && !flow.splash_active && flow.pending.kind != PLUS_VITA_EFFECT_NONE
			&& (!storage_effect(flow.pending.kind) || plus_vita_account_idle(storage)))
		{
			PlusVitaAppEffect effect = plus_vita_ui_flow_take(&flow);
#if PLUS_VITA_REMOTEPLAY_BETA
            if(effect.kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT||effect.kind==PLUS_VITA_EFFECT_AUTHORIZE||effect.kind==PLUS_VITA_EFFECT_DELETE_ACCOUNT){
                pv_rp_link_clear();memset(rp_account_id,0,sizeof(rp_account_id));
            }
#endif
			if(effect.operation && effect.operation == plus_vita_app_view(app).operation)
			{
#if PLUS_VITA_ADAPTIVE_STREAM
                if(effect.kind==PLUS_VITA_EFFECT_UPDATE){
                    if(updater&&((effect.update_command!=PV_UP_CMD_CHECK&&effect.update_command!=PV_UP_CMD_DOWNLOAD)||curl_ready))
                        pv_updater_command(updater,effect.update_command,effect.ui_language);
                    else {
                        PvUpdateReport failed={.state=PV_UP_ERROR,.automatic=true};
                        plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_UPDATE_REPORT,.update_report=&failed},0);
                    }
                    flow.dirty=true;
                }else
#endif
				if(effect.kind == PLUS_VITA_EFFECT_PREPARE_SETUP)
					plus_vita_ui_flow_event(&flow, (PlusVitaAppEvent){ .kind = PLUS_VITA_EVENT_SETUP_READY, .operation = effect.operation },0);
				#if PLUS_VITA_LAN_LOGIN
				else if(effect.kind==PLUS_VITA_EFFECT_LAN_LOGIN){
					char json[80]={0};
					PlusVitaAppResult status=plus_vita_account_idle(account)&&!plus_vita_play_busy(play)?plus_vita_lan_login(pair_frame,display,json,sizeof(json),plus_vita_app_view(app).ui_language):PLUS_VITA_RESULT_BUSY;
					plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_IMPORT_READ,.operation=effect.operation,.status=status,.data=json,.data_size=strlen(json)},0);
					volatile char *wipe=json;for(size_t i=0;i<sizeof(json);i++)wipe[i]=0;
					SceCtrlData after={0};menu_read(&menu_controller,&after);
					plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad={.buttons=after.buttons,.left_x=after.lx,.left_y=after.ly,.time_us=sceKernelGetProcessTimeWide()}});
					touched=true;previous_poll=flow.input_since=0;
				}
				#elif PLUS_VITA_QR_PAIRING
				else if(effect.kind==PLUS_VITA_EFFECT_SONY_LOGIN||effect.kind==PLUS_VITA_EFFECT_TOKEN_LOGIN){
					char json[80]={0};
					PlusVitaCredential token={0};PlusVitaCredentialImeResult keyboard={0};
					PlusVitaAppResult status=plus_vita_account_idle(account)&&!plus_vita_play_busy(play)?
						plus_vita_sony_login(pair_frame,display,effect.kind==PLUS_VITA_EFFECT_SONY_LOGIN):PLUS_VITA_RESULT_BUSY;
					if(status==PLUS_VITA_RESULT_OK){
						plus_vita_credential_ime_read_masked(&token,&keyboard);
						status=!keyboard.initialized?PLUS_VITA_RESULT_UNSUPPORTED:!keyboard.accepted?PLUS_VITA_RESULT_CANCELLED:!keyboard.validated?PLUS_VITA_RESULT_STORAGE_ERROR:PLUS_VITA_RESULT_OK;
						if(status==PLUS_VITA_RESULT_OK && (token.length!=64||snprintf(json,sizeof(json),"{\"npsso\":\"%s\"}",token.value)!=76))status=PLUS_VITA_RESULT_STORAGE_ERROR;
					}
					plus_vita_credential_clear(&token);
					plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_IMPORT_READ,.operation=effect.operation,.status=status,.data=json,.data_size=strlen(json)},0);
					volatile char *wipe=json;for(size_t i=0;i<sizeof(json);i++)wipe[i]=0;
					SceCtrlData after={0};menu_read(&menu_controller,&after);
					plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad={.buttons=after.buttons,.left_x=after.lx,.left_y=after.ly,.time_us=sceKernelGetProcessTimeWide()}});
					touched=true;previous_poll=flow.input_since=0;
				}
				else if(effect.kind==PLUS_VITA_EFFECT_QR_PAIR||effect.kind==PLUS_VITA_EFFECT_REVERSE_QR) {
					char json[80]={0};
					PlusVitaAppResult status=plus_vita_account_idle(account)&&!plus_vita_play_busy(play)?(effect.kind==PLUS_VITA_EFFECT_REVERSE_QR?plus_vita_qr_reverse(pair_frame,display,json,sizeof(json)):plus_vita_qr_pair(pair_frame,display,json,sizeof(json))):PLUS_VITA_RESULT_BUSY;
					plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_IMPORT_READ,.operation=effect.operation,.status=status,.data=json,.data_size=strlen(json)},0);
					volatile char *wipe=json;for(size_t i=0;i<sizeof(json);i++)wipe[i]=0;
					SceCtrlData after={0};menu_read(&menu_controller,&after);
					plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad={.buttons=after.buttons,.left_x=after.lx,.left_y=after.ly,.time_us=sceKernelGetProcessTimeWide()}});
					touched=true;previous_poll=flow.input_since=0;
				}
				#endif
				else if(effect.kind == PLUS_VITA_EFFECT_EDIT_LABEL || effect.kind == PLUS_VITA_EFFECT_EDIT_SEARCH || effect.kind==PLUS_VITA_EFFECT_EDIT_PRIMARY || effect.kind==PLUS_VITA_EFFECT_EDIT_SECONDARY)
				{
					char label[129]; PlusVitaCredentialImeResult keyboard;
					if(effect.kind==PLUS_VITA_EFFECT_EDIT_SEARCH) plus_vita_catalogue_search_read(label,&keyboard);
					else if(effect.kind==PLUS_VITA_EFFECT_EDIT_PRIMARY||effect.kind==PLUS_VITA_EFFECT_EDIT_SECONDARY)plus_vita_theme_color_read(label,&keyboard);
					else plus_vita_account_label_read(label, &keyboard);
					plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
					PlusVitaAppResult status = !keyboard.initialized ? PLUS_VITA_RESULT_STORAGE_ERROR
						: !keyboard.accepted ? PLUS_VITA_RESULT_CANCELLED : !keyboard.validated ? PLUS_VITA_RESULT_STORAGE_ERROR : PLUS_VITA_RESULT_OK;
					plus_vita_ui_flow_event(&flow, (PlusVitaAppEvent){ .kind = effect.kind==PLUS_VITA_EFFECT_EDIT_SEARCH ? PLUS_VITA_EVENT_SEARCH_ENTERED : (effect.kind==PLUS_VITA_EFFECT_EDIT_PRIMARY||effect.kind==PLUS_VITA_EFFECT_EDIT_SECONDARY)?PLUS_VITA_EVENT_THEME_ENTERED:PLUS_VITA_EVENT_LABEL_ENTERED,
						.operation = effect.operation, .status = status, .data = label, .data_size = strlen(label) }, 0);
					memset(label, 0, sizeof(label));
					SceCtrlData after = {0};
					menu_read(&menu_controller,&after);
					plus_vita_app_dispatch(app, (PlusVitaAppEvent){ .kind = PLUS_VITA_EVENT_PAD_RESET,
						.pad = { .buttons = after.buttons, .left_x = after.lx, .left_y = after.ly, .time_us = sceKernelGetProcessTimeWide() } });
					touched = true;
					previous_poll = flow.input_since = 0; /* Human keyboard time is not menu latency. */
				}
				else if(effect.kind==PLUS_VITA_EFFECT_SAVE_CONTROLS) {
					bool saved=plus_vita_control_layout_save(PLUS_VITA_CONTROLS_PATH,&effect.controls);
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_CONTROLS_SAVED,
						.operation=effect.operation,.status=saved ? PLUS_VITA_RESULT_OK : PLUS_VITA_RESULT_STORAGE_ERROR},0);
				}
				else if(effect.kind==PLUS_VITA_EFFECT_PLAY)
				{
					session_input.layout=effect.controls;
					session_input.profile_kbps=effect.profile_kbps;session_input.options=effect.stream_options;session_input.hud=effect.hud;session_input.playback_started=false;
#if PLUS_VITA_ADAPTIVE_STREAM
					session_input.paint_hud=performance_hud;session_input.hud_context=display;
#endif
					if(plus_vita_play_busy(play) || !plus_vita_account_idle(account))
						plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_ENDED,
							.operation=effect.operation,.status=PLUS_VITA_RESULT_BUSY},0);
					else {
						plus_vita_recovery_acknowledge();
						reported_play_stage=0;
						plus_vita_diagnostic_stream_reset();
						if(!network_ready || !curl_ready || !recovery_ready || !plus_vita_play_start(play,&effect)) {
							plus_vita_diagnostic_event("allocation.complete",(int)CHIAKI_ERR_NETWORK);
							plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_ENDED,
								.operation=effect.operation,.status=!recovery_ready ? PLUS_VITA_RESULT_SERVICE_ERROR : PLUS_VITA_RESULT_NETWORK_ERROR,
								.stream_diagnostic={.valid=true,.native_error=CHIAKI_ERR_NETWORK}},0);
							plus_vita_diagnostic_event("attempt.end",0);
						}
					}
				}
				#if PLUS_VITA_ACCOUNT_VAULT
				else if(effect.kind==PLUS_VITA_EFFECT_LOAD_ACCOUNT||effect.kind==PLUS_VITA_EFFECT_SAVE_ACCOUNT){
					int kind=plus_vita_account_file_kind();
					if(!prepare_vault(&effect,kind,plus_vita_app_view(app).ui_language)){
						plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=completion(effect.kind),.operation=effect.operation,
							.status=kind<0?PLUS_VITA_RESULT_STORAGE_ERROR:PLUS_VITA_RESULT_CANCELLED,.vault_present=kind>=2,.vault_mode=kind>=2?(unsigned)kind:0,.legacy_plain=kind==1},0);
					}else if(!plus_vita_account_start(storage,&effect)){
						plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=completion(effect.kind),.operation=effect.operation,.status=PLUS_VITA_RESULT_STORAGE_ERROR},0);
					}
					SceCtrlData after={0};menu_read(&menu_controller,&after);
					plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad={.buttons=after.buttons,.left_x=after.lx,.left_y=after.ly,.time_us=sceKernelGetProcessTimeWide()}});
					touched=true;previous_poll=flow.input_since=0;
				}
				#endif
				else if((!storage_effect(effect.kind) && plus_vita_play_busy(play))
					|| !plus_vita_account_start(storage_effect(effect.kind) ? storage : account, &effect))
				{
					plus_vita_ui_flow_event(&flow, (PlusVitaAppEvent){
						.kind = completion(effect.kind), .operation = effect.operation,
						.status = storage_effect(effect.kind) ? PLUS_VITA_RESULT_STORAGE_ERROR : PLUS_VITA_RESULT_BUSY }, 0);
				}
			}
			plus_vita_credential_clear(&effect.credential);
			plus_vita_credential_clear(&effect.vault_password);plus_vita_credential_clear(&effect.vault_previous);
			flow.dirty = true;
		}
		PlusVitaAccount *workers[] = {account, storage};
		for(unsigned i = 0; i < 2; i++) {
			PlusVitaAppEvent service_result;
			if(plus_vita_account_poll(workers[i], &service_result)) {
				plus_vita_diagnostic_event("account.complete",(int)service_result.status);
#if PLUS_VITA_REMOTEPLAY_BETA
                bool accepted_auth=service_result.kind==PLUS_VITA_EVENT_AUTHORIZED&&service_result.operation&&
                    service_result.operation==plus_vita_app_view(app).operation;
#endif
				plus_vita_ui_flow_event(&flow, service_result, 0);
#if PLUS_VITA_REMOTEPLAY_BETA
                if(accepted_auth){
                    memset(rp_account_id,0,sizeof(rp_account_id));
                    PlusVitaAppView av=plus_vita_app_view(app);
                    if(service_result.status==PLUS_VITA_RESULT_OK&&av.account_connected&&pv_rp_decimal_id(service_result.remote_account_id)){
                        memcpy(rp_account_id,service_result.remote_account_id,sizeof(rp_account_id));
                        rp_account_epoch=av.account_epoch;
                    }
                    rp_trace("account.numeric_id_available",rp_account_id[0]?1:0);
                }
#endif
				plus_vita_account_release_result(workers[i]);
				flow.dirty = true;
			}
		}
		if(plus_vita_play_ready(play)) {
			ChiakiCloudProvisionResult provision={0};
			ChiakiErrorCode allocation_error=CHIAKI_ERR_UNKNOWN;
			uint64_t operation=0;
			plus_vita_play_take(play,&provision,&allocation_error,&operation);
			if(operation && operation==plus_vita_app_view(app).operation) {
				#if PLUS_VITA_PS5_EXPERIMENTAL
				/* Discovery deliberately stops before allocation. Only names are retained by the UI. */
				if(allocation_error==CHIAKI_ERR_CANCELED && provision.datacenter_pings
					&& provision.error_message && !strcmp(provision.error_message,PLUS_VITA_DC_LIST_READY)) {
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_ENDED,
						.operation=operation,.status=PLUS_VITA_RESULT_DATACENTERS,.data=provision.datacenter_pings,
						.stream_diagnostic=plus_vita_diagnostic_stream_snapshot()},0);
					plus_vita_diagnostic_event("attempt.end",0);
					plus_vita_play_result_clear(&provision);
					flow.dirty=true;
					continue;
				}
				#endif
				bool user_stopped=false;
				bool collecting_sample=allocation_error==CHIAKI_ERR_SUCCESS
					&& plus_vita_stream_probe_collects_sample(&provision);
				ChiakiErrorCode stream_error=allocation_error;
				if(allocation_error==CHIAKI_ERR_SUCCESS) {
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_PROGRESS,
						.operation=operation,.play_stage=collecting_sample ? PLUS_VITA_PLAY_STAGE_PS3_SAMPLE : 5},0);
					if(!draw(display,&flow)) { result=1; plus_vita_play_result_clear(&provision); break; }
					session_input.controller=menu_controller;
					stream_error=plus_vita_play_stream(&provision,
						&user_stopped,play_connect_pump,&session_input.controller,&session_input);
					menu_controller=session_input.controller;
				}
				PlusVitaRecovery stopped=plus_vita_recovery_poll();
				plus_vita_ui_flow_tick(&flow,plus_vita_latency_now_us());
				if(stopped!=PLUS_VITA_RECOVERY_NONE) {
					plus_vita_diagnostic_event(stopped==PLUS_VITA_RECOVERY_SLEEP ? "recovery.sleep" : "recovery.wifi",0);
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_INTERRUPTED,
						.status=stopped==PLUS_VITA_RECOVERY_SLEEP ? PLUS_VITA_RESULT_SLEEP : PLUS_VITA_RESULT_NETWORK_ERROR},0);
					plus_vita_recovery_acknowledge();
				} else {
					PlusVitaStreamDiagnostic diag=plus_vita_diagnostic_stream_snapshot();
					diag.valid=true;diag.native_error=(int)stream_error;
					if(allocation_error==CHIAKI_ERR_HTTP_NONOK&&!diag.http)diag.http=401;
					plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_ENDED,
					.stream_diagnostic=diag,.operation=operation,.data=allocation_error!=CHIAKI_ERR_SUCCESS ? provision.datacenter_pings : NULL,.playback_started=session_input.playback_started,.status=stream_error==CHIAKI_ERR_SUCCESS && user_stopped
						? PLUS_VITA_RESULT_OK : stream_error==CHIAKI_ERR_CANCELED
						? PLUS_VITA_RESULT_CANCELLED : allocation_error!=CHIAKI_ERR_SUCCESS
					? plus_vita_play_failure(allocation_error,&provision) : collecting_sample
					? (stream_error==CHIAKI_ERR_SUCCESS ? PLUS_VITA_RESULT_SAMPLE_SAVED : PLUS_VITA_RESULT_SAMPLE_INCOMPLETE)
					: (PLUS_VITA_ADAPTIVE_STREAM && session_input.playback_started && !user_stopped && (stream_error==CHIAKI_ERR_TIMEOUT||stream_error==CHIAKI_ERR_NETWORK||stream_error==CHIAKI_ERR_HOST_UNREACH||stream_error==CHIAKI_ERR_DISCONNECTED)) ? PLUS_VITA_RESULT_NETWORK_ERROR : PLUS_VITA_RESULT_STREAM_STOPPED},0);
				}
				SceCtrlData released={0};
				menu_read(&menu_controller,&released);
				plus_vita_app_dispatch(app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,
					.pad={.buttons=released.buttons,.left_x=released.lx,.left_y=released.ly,
						.time_us=sceKernelGetProcessTimeWide()}});
				previous_poll=flow.input_since=0;
				touched=true;
				plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_TOUCH_CANCEL},0);
				flow.dirty=true;
			}
			/* Keep all attempts in this launch's log. The writer flushes each record. */
			plus_vita_diagnostic_event("attempt.end",0);
			plus_vita_diagnostic_ui_flush();
			plus_vita_play_result_clear(&provision);
		} else if(play && plus_vita_app_view(app).operation) {
			unsigned stage=plus_vita_play_stage(play);
			if(stage && stage!=reported_play_stage) {
				reported_play_stage=stage;
				plus_vita_ui_flow_event(&flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PLAY_PROGRESS,
					.operation=plus_vita_app_view(app).operation,.play_stage=stage},0);
			}
		}
		uint64_t now = plus_vita_latency_now_us();
		if(now >= last_report && now-last_report >= 1000000u) {
			plus_vita_diagnostic_ui_flush(); last_report = now;
			bool current_log = plus_vita_diagnostic_persistence_ok();
			if(current_log != log_available) {
				log_available = current_log;
				plus_vita_ui_flow_event(&flow, (PlusVitaAppEvent){ .kind = PLUS_VITA_EVENT_LOG_STATUS,
					.log_available = log_available }, 0);
			}
		}
		sceDisplayWaitVblankStart();
	}
#if PLUS_VITA_ADAPTIVE_STREAM
	pv_updater_destroy(updater);
#endif
	if(restore_touch) sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, previous_touch);
	if(restore_mode) sceCtrlSetSamplingMode(previous_mode);
	if(previous_extended_mode>=0) sceCtrlSetSamplingModeExt((SceCtrlPadInputMode)previous_extended_mode);
	plus_vita_credential_clear(&flow.pending.credential);
	bool account_closed = plus_vita_account_close(account);
	bool storage_closed = plus_vita_account_close(storage);
	bool play_closed = plus_vita_play_close(play);
	bool covers_closed = plus_vita_covers_close(covers);
	if(account_closed && storage_closed && play_closed && covers_closed) {
		if(curl_ready) curl_global_cleanup();
		if(network_ready && network_owned) plus_vita_network_fini();
	} /* A live cancelled worker retains its resources until process exit. */
#if PLUS_VITA_REMOTEPLAY_BETA
    if(switch_kind==PLUS_VITA_EFFECT_REMOTEPLAY||switch_kind==PLUS_VITA_EFFECT_MODE_SELECT){
        PlusVitaAppView switch_view=plus_vita_app_view(app);
        stream_prefs_save(switch_view.stream_profile,switch_view.stream_hud,switch_view.region_mode,switch_view.ui_language);
        bool closed=account_closed&&storage_closed&&play_closed&&covers_closed;
        if(switch_kind==PLUS_VITA_EFFECT_MODE_SELECT){
            pv_rp_link_clear();
            bool linked=closed&&switch_view.account_connected&&rp_account_epoch==switch_view.account_epoch&&pv_rp_link_write(rp_account_id);
            rp_trace("account.handoff_written",linked?1:0);
        }
        memset(rp_account_id,0,sizeof(rp_account_id));
        rp_trace("workers.closed",(account_closed?1:0)|(storage_closed?2:0)|(play_closed?4:0)|(covers_closed?8:0));
        plus_vita_app_destroy(app);
        if(recovery_ready)plus_vita_recovery_fini();
        plus_vita_diagnostic_ui_end();
        return rp_switch(display,switch_view,switch_kind==PLUS_VITA_EFFECT_REMOTEPLAY,closed);
    }
#endif
#if PLUS_VITA_REMOTEPLAY_BETA
    pv_rp_link_clear();memset(rp_account_id,0,sizeof(rp_account_id));
#endif
	plus_vita_app_destroy(app);
	if(recovery_ready) plus_vita_recovery_fini();
	bool display_closed=display_close(display);
    if(display_closed) free(display);
#if PLUS_VITA_DIRECT_UPDATER
    if(!account_closed||!storage_closed||!play_closed||!covers_closed||!display_closed)pv_direct_cancel_pending();
#endif
	plus_vita_diagnostic_ui_end();
	/* On failed scanout restoration leave its buffers alive until process exit. */
	return result;
}

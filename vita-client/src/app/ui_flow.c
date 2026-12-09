// SPDX-License-Identifier: AGPL-3.0-only
#include "ui_flow.h"
#include "../platform/adaptive_stream.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
/* Twelve native screen pixels distinguish a deliberate drag from a tap. */
#define TOUCH_DRAG_PIXELS 12
#if PLUS_VITA_REMOTEPLAY_BETA
#define MENU_TRANSITION_US 240000u
#else
#define MENU_TRANSITION_US 120000u
#endif

static bool inside(const PlusVitaAppButton *button,int x,int y)
{
	return x>=button->x && x<button->x+button->width
		&& y>=button->y && y<button->y+button->height;
}

static bool capture_current(const PlusVitaUiFlow *flow,const PlusVitaAppView *view)
{
	if(!flow->touch_captured || view->screen!=flow->touch_screen
		|| view->operation!=flow->touch_operation || flow->touch_index>=view->action_count) return false;
	const PlusVitaAppButton *current=&view->actions[flow->touch_index];
	return current->id==flow->touch_target.id && current->x==flow->touch_target.x
		&& current->y==flow->touch_target.y && current->width==flow->touch_target.width
		&& current->height==flow->touch_target.height;
}

/* All artwork policy lives here so production and controlled-clock journeys agree. */
static bool artwork_tick(PlusVitaUiFlow *flow)
{
PlusVitaAppView view=plus_vita_app_view(flow->app);
	bool changed=false;
	if(!flow->artwork_initialized || view.account_epoch!=flow->artwork_epoch) {
		plus_vita_covers_reset(flow->covers);flow->artwork_epoch=view.account_epoch;
		flow->artwork_initialized=true;flow->preview_valid=false;changed=true;
	}
	const PlusVitaCatalogEntry *game=NULL;
	if(view.screen==PLUS_VITA_APP_DETAILS && !view.operation)game=view.detail;
	if(view.screen==PLUS_VITA_APP_CATALOGUE && !view.operation &&
		(PLUS_VITA_ADAPTIVE_STREAM || view.selected<view.list_count))game=view.detail;
	bool same=game && flow->preview_valid && !strcmp(flow->preview_id,game->id)
		&& !strcmp(flow->preview_name,game->name) && !strcmp(flow->preview_url,game->cover_url);
	bool dragging=flow->touch_dragging;
	if(!same || dragging || flow->preview_dragging) {
		plus_vita_covers_request(flow->covers,NULL,0);
		flow->preview_eligible=false;flow->preview_requested=false;
		flow->preview_since=flow->now_us;changed|=flow->preview_valid || game!=NULL;
		flow->preview_valid=game!=NULL;
		if(game) {
			snprintf(flow->preview_id,sizeof(flow->preview_id),"%s",game->id);
			snprintf(flow->preview_name,sizeof(flow->preview_name),"%s",game->name);
			snprintf(flow->preview_url,sizeof(flow->preview_url),"%s",game->cover_url);
		}
	}
	if(plus_vita_covers_poll(flow->covers)) { flow->artwork_completed=true;changed=true; }
	if(game && !dragging) {
		const PlusVitaCoverImage *cached=plus_vita_covers_find(flow->covers,game->cover_url);
		bool details_return=same && flow->preview_screen==PLUS_VITA_APP_DETAILS
			&& cached && cached->state==PLUS_VITA_COVER_READY;
		if(flow->now_us<flow->preview_since) flow->preview_since=flow->now_us;
		bool memory_ready=PLUS_VITA_ADAPTIVE_STREAM && cached && cached->state==PLUS_VITA_COVER_READY;
		const uint64_t dwell=PLUS_VITA_ADAPTIVE_STREAM ? 150000u : 3000000u;
		if(view.screen==PLUS_VITA_APP_DETAILS || details_return || memory_ready
			|| flow->now_us-flow->preview_since>=dwell) {
			if(!flow->preview_eligible) { flow->preview_eligible=true;changed=true; }
			if(!flow->preview_requested) {
				plus_vita_covers_retry(flow->covers,game->cover_url);flow->preview_requested=true;
			}
			const char *urls[8]={game->cover_url};
			size_t count=1;
			/* Only prefetch visible thumbnails after a stable focus. The single
			 * worker stays cancellable; the focused cover is always first. */
			if(PLUS_VITA_ADAPTIVE_STREAM && view.screen==PLUS_VITA_APP_CATALOGUE &&
				flow->now_us-flow->preview_since>=600000u){
				for(size_t i=0;i<view.list_count && count<8;i++)
					if(view.games[i] && strcmp(view.games[i]->cover_url,game->cover_url))
						urls[count++]=view.games[i]->cover_url;
			}
			plus_vita_covers_request(flow->covers,urls,count);
		}
	}
	if(PLUS_VITA_ADAPTIVE_STREAM&&view.screen==PLUS_VITA_APP_CATALOGUE&&game&&!dragging&&strlen(game->name)>38&&flow->now_us>=flow->preview_since+2000000u){
        /* Redraw at marquee steps only, without affecting focus or network. */
        static const uint64_t period=240000u;
        if(flow->now_us/period!=flow->marquee_tick){flow->marquee_tick=flow->now_us/period;changed=true;}
    }
    flow->preview_screen=view.screen;flow->preview_dragging=dragging;
	flow->dirty|=changed;return changed;
}

void plus_vita_ui_flow_start(PlusVitaUiFlow *flow,PlusVitaBranding *branding,uint64_t now_us,bool log_available)
{
	if(flow->startup_started) return;
	flow->startup_started=true;
	flow->branding=branding;
	flow->splash_active=plus_vita_branding_splash(branding)!=NULL;
	flow->splash_started_us=now_us;
	flow->dirty=true;
	plus_vita_ui_flow_event(flow,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_START,.log_available=log_available},0);
}
static void finish_splash(PlusVitaUiFlow *flow)
{
	flow->splash_active=false;
	flow->splash_release=true;
	plus_vita_branding_release_splash(flow->branding);
	flow->dirty=true;
}
bool plus_vita_ui_flow_tick(PlusVitaUiFlow *flow,uint64_t now_us)
{
	flow->now_us=now_us;
	bool changed=false;
	if(flow->splash_active && now_us>=flow->splash_started_us
		&& now_us-flow->splash_started_us>=1000000u) { finish_splash(flow);changed=true; }
	if(flow->transition_active) {
		if(now_us<flow->transition_started_us) flow->transition_started_us=now_us;
		if(now_us-flow->transition_started_us>=MENU_TRANSITION_US) flow->transition_active=false;
		flow->dirty=true;changed=true;
	}
	#if PLUS_VITA_ADAPTIVE_STREAM
    if(!flow->splash_active){
        PlusVitaAppView v=plus_vita_app_view(flow->app);
#if PLUS_VITA_REMOTEPLAY_BETA
        /* Idle menus only; do not add redraws while a request, gesture or
         * active streaming session owns the UI. Animation time is retained. */
        if(!v.operation&&!flow->touch_held&&!flow->transition_active&&v.screen!=PLUS_VITA_APP_CLOSED&&v.screen!=PLUS_VITA_APP_FONT_COMPARISON){
            unsigned period=flow->background_period_us;
            if(period&&(now_us<flow->background_last_us||now_us-flow->background_last_us>=period)){
                flow->background_last_us=now_us;flow->background_ms=(uint32_t)((now_us-flow->splash_started_us)/1000u);
                flow->dirty=true;changed=true;
            }
        }
#endif
        if(v.screen==PLUS_VITA_APP_AUTHORIZING||v.screen==PLUS_VITA_APP_PREPARING){
            uint64_t tick=now_us/41667u;
            if(tick!=flow->spinner_tick){flow->spinner_tick=tick;flow->dirty=true;changed=true;}
        }
    }
#endif
    return artwork_tick(flow) || changed;
}

static bool flow_event(PlusVitaUiFlow *flow, PlusVitaAppEvent event, uint64_t sampled_us)
{
	flow->cancel_account=false;
	if(sampled_us>flow->now_us) flow->now_us=sampled_us;
	if(flow->transition_active && event.kind==PLUS_VITA_EVENT_PAD) {
		plus_vita_app_dispatch(flow->app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad=event.pad});
		return false;
	}
	PlusVitaAppView touch_view=plus_vita_app_view(flow->app);
	if(event.kind==PLUS_VITA_EVENT_TOUCH_DOWN) {
		if(flow->touch_held) { flow->touch_captured=false;flow->touch_list=false;flow->dirty=true;return false; }
		flow->touch_held=true;
		flow->touch_dragging=false;flow->touch_list=false;
		flow->touch_start_x=event.x;flow->touch_start_y=event.y;
		flow->touch_first=touch_view.list_first;
		if(flow->transition_active) return false;
		if(flow->splash_active) { finish_splash(flow);return true; }
		for(size_t i=0;i<touch_view.action_count;i++) if(inside(&touch_view.actions[i],event.x,event.y)) {
			flow->touch_captured=true;flow->touch_index=i;
			flow->touch_target=touch_view.actions[i];flow->touch_screen=touch_view.screen;
			flow->touch_operation=touch_view.operation;
			flow->touch_list=i<touch_view.list_count;
#if PLUS_VITA_REMOTEPLAY_BETA
            if(touch_view.screen==PLUS_VITA_APP_MODE_SELECT||touch_view.screen==PLUS_VITA_APP_THEME)flow->touch_list=false;
#endif
            flow->dirty=true;return true;
		}
		return false;
	}
	if(event.kind==PLUS_VITA_EVENT_TOUCH_MOVE && flow->touch_held && flow->touch_list) {
		if(touch_view.screen!=flow->touch_screen || touch_view.operation!=flow->touch_operation) {
			flow->touch_list=false;flow->touch_captured=false;return false;
		}
		int dy=flow->touch_start_y-event.y;
#if PLUS_VITA_REMOTEPLAY_BETA
        if(touch_view.screen==PLUS_VITA_APP_CATALOGUE)dy=flow->touch_start_x-event.x;
#endif
		if(abs(dy)>=TOUCH_DRAG_PIXELS || abs(event.x-flow->touch_start_x)>=TOUCH_DRAG_PIXELS)
			flow->touch_dragging=true;
		if(flow->touch_dragging) {
			flow->touch_captured=false;
			int rows=dy/(touch_view.row_step ? touch_view.row_step : 44);
			int desired=(int)flow->touch_first+rows;
			plus_vita_app_dispatch(flow->app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_SCROLL,
				.y=desired-(int)touch_view.list_first});
			flow->dirty=true;return true;
		}
	}
	if(event.kind==PLUS_VITA_EVENT_TOUCH_MOVE || event.kind==PLUS_VITA_EVENT_TOUCH_CANCEL) {
		if(event.kind==PLUS_VITA_EVENT_TOUCH_CANCEL) flow->touch_list=false;
		if(flow->touch_captured && (event.kind==PLUS_VITA_EVENT_TOUCH_CANCEL
			|| !capture_current(flow,&touch_view) || !inside(&flow->touch_target,event.x,event.y))) {
			flow->touch_captured=false;flow->dirty=true;return true;
		}
		return false;
	}
	if(event.kind==PLUS_VITA_EVENT_TOUCH_UP) {
		bool activate=flow->touch_held && capture_current(flow,&touch_view)
			&& inside(&flow->touch_target,event.x,event.y);
		bool repaint=flow->touch_captured;
		flow->touch_held=false;flow->touch_captured=false;flow->touch_list=false;flow->touch_dragging=false;flow->dirty|=repaint;
		if(!activate) return repaint;
		event.kind=PLUS_VITA_EVENT_TOUCH;
	}
	if(flow->transition_active && (event.kind==PLUS_VITA_EVENT_TOUCH || event.kind==PLUS_VITA_EVENT_ACTIVATE
		|| event.kind==PLUS_VITA_EVENT_UP || event.kind==PLUS_VITA_EVENT_DOWN
		|| event.kind==PLUS_VITA_EVENT_BACK || event.kind==PLUS_VITA_EVENT_SEARCH || event.kind==PLUS_VITA_EVENT_PLATFORM_FILTER)) return false;
	if(event.kind==PLUS_VITA_EVENT_PAD && (flow->splash_active || flow->splash_release)) {
		plus_vita_app_dispatch(flow->app,(PlusVitaAppEvent){.kind=PLUS_VITA_EVENT_PAD_RESET,.pad=event.pad});
		if(flow->splash_active && (event.pad.buttons&PLUS_VITA_MENU_CROSS)) { finish_splash(flow);return true; }
		if(!event.pad.buttons && event.pad.left_x>=76 && event.pad.left_x<=180
			&& event.pad.left_y>=76 && event.pad.left_y<=180) flow->splash_release=false;
		return false;
	}
	if(flow->splash_active && (event.kind==PLUS_VITA_EVENT_TOUCH || event.kind==PLUS_VITA_EVENT_ACTIVATE)) {
		finish_splash(flow);return true;
	}
	if(flow->splash_active && (event.kind==PLUS_VITA_EVENT_BACK || event.kind==PLUS_VITA_EVENT_UP
		|| event.kind==PLUS_VITA_EVENT_DOWN || event.kind==PLUS_VITA_EVENT_SEARCH || event.kind==PLUS_VITA_EVENT_PLATFORM_FILTER)) return false;
	if(flow->splash_active && event.kind==PLUS_VITA_EVENT_INTERRUPTED && event.status==PLUS_VITA_RESULT_SLEEP)
		finish_splash(flow);
	if(event.kind==PLUS_VITA_EVENT_INTERRUPTED || event.kind==PLUS_VITA_EVENT_PAD_RESET) {
		flow->touch_list=false;flow->touch_captured=false;flow->touch_dragging=false;
	}
	PlusVitaAppView before = plus_vita_app_view(flow->app);
	PlusVitaAppEffect effect = plus_vita_app_dispatch(flow->app, event);
	PlusVitaAppView after = plus_vita_app_view(flow->app);
	flow->cancel_account = before.operation && after.operation != before.operation;
	bool changed = effect.kind != PLUS_VITA_EFFECT_NONE || memcmp(&before, &after, sizeof(before)) != 0;
	if(flow->touch_captured && (changed || event.kind==PLUS_VITA_EVENT_INTERRUPTED)) {
		flow->touch_captured=false;flow->touch_list=false;flow->touch_dragging=false;flow->dirty=true;
	}
	if(before.screen!=after.screen && !flow->splash_active && !flow->splash_release
		&& after.screen!=PLUS_VITA_APP_CLOSED) {
		flow->touch_list=false;flow->touch_dragging=false;
		flow->transition_active=true;flow->transition_started_us=flow->now_us;
	}
	if(effect.kind != PLUS_VITA_EFFECT_NONE) {
		plus_vita_credential_clear(&flow->pending.credential);
		flow->pending = effect;
	}
	plus_vita_credential_clear(&effect.credential);
	flow->dirty = flow->dirty || changed;
	if(changed && sampled_us && !flow->input_since) flow->input_since = sampled_us;
	return changed;
}

bool plus_vita_ui_flow_event(PlusVitaUiFlow *flow,PlusVitaAppEvent event,uint64_t sampled_us)
{
	bool changed=flow_event(flow,event,sampled_us);
	/* Sleep and context replacement cancel a settled interval even without a screen change. */
	if(event.kind==PLUS_VITA_EVENT_INTERRUPTED) {
		plus_vita_covers_request(flow->covers,NULL,0);flow->preview_valid=false;
	}
	return artwork_tick(flow) || changed;
}

PlusVitaAppEffect plus_vita_ui_flow_take(PlusVitaUiFlow *flow)
{
	if(flow->splash_active) return (PlusVitaAppEffect){0};
	PlusVitaAppEffect effect = flow->pending;
	plus_vita_credential_clear(&flow->pending.credential);
	flow->pending.kind = PLUS_VITA_EFFECT_NONE;
	if(!effect.operation || effect.operation != plus_vita_app_view(flow->app).operation) {
		plus_vita_credential_clear(&effect.credential);
		return (PlusVitaAppEffect){0};
	}
	return effect;
}

bool plus_vita_ui_flow_paint(PlusVitaUiFlow *flow, PlusVitaFont *font, uint32_t *pixels, int pitch)
{
	if(!flow->dirty) return false;
	const uint32_t *splash=flow->splash_active ? plus_vita_branding_splash(flow->branding) : NULL;
	if(splash) {
		for(unsigned y=0;y<544;y++) memcpy(pixels+y*pitch,splash+y*960,960*sizeof(*pixels));
		flow->dirty=false;return true;
	}
	PlusVitaAppView view = plus_vita_app_view(flow->app);
	view.library_logo=flow->library_logo;
	view.clock_valid=flow->clock_valid;view.clock_hour=flow->clock_hour;view.clock_minute=flow->clock_minute;
	view.battery_valid=flow->battery_valid;view.battery_percent=flow->battery_percent;
	view.network_known=flow->network_known;view.network_connected=flow->network_connected;
	view.preview_eligible=flow->preview_eligible;
    view.spinner_phase=(unsigned)((flow->now_us/41667u)%24u);
    view.background_ms=flow->background_ms;
#if PLUS_VITA_ADAPTIVE_STREAM
    if(view.screen==PLUS_VITA_APP_CATALOGUE&&view.detail&&strlen(view.detail->name)>38&&flow->now_us>=flow->preview_since+2000000u){
        unsigned chars=0;for(const unsigned char *p=(const unsigned char *)view.detail->name;*p;p++)if((*p&0xc0u)!=0x80u)chars++;
        unsigned shift=chars>30?chars-30:0;
        if(shift)view.preview_title_offset=(unsigned)((flow->now_us-flow->preview_since-2000000u)/240000u)%(shift+9u);
        if(view.preview_title_offset>shift)view.preview_title_offset=shift;
    }
#endif
	view.touch_pressed=capture_current(flow,&view);
	view.pressed_index=flow->touch_index;
	plus_vita_app_paint_with_resources(font, pixels, pitch, &view, flow->covers, flow->branding);
	if(flow->transition_active) {
		uint64_t elapsed=flow->now_us>=flow->transition_started_us ? flow->now_us-flow->transition_started_us : 0;
		unsigned opacity=elapsed>=MENU_TRANSITION_US ? 255 : (unsigned)(elapsed*255/MENU_TRANSITION_US);
        bool old=false;
#if PLUS_VITA_REMOTEPLAY_BETA
        if(flow->transition_previous){
            const unsigned half=MENU_TRANSITION_US/2;
            old=elapsed<half;
            opacity=old?(unsigned)((half-elapsed)*255u/half):elapsed>=MENU_TRANSITION_US?255u:(unsigned)((elapsed-half)*255u/half);
            opacity=(opacity*opacity*(765u-2u*opacity)+32512u)/65025u;
        }
#endif
		for(int y=0;y<544;y++) for(int x=0;x<960;x++) {
			uint32_t source=old?flow->transition_previous[y*960+x]:pixels[y*pitch+x], blended=0xff000000u;
			for(unsigned shift=0;shift<24;shift+=8) blended|=(((source>>shift)&255)*opacity/255)<<shift;
			pixels[y*pitch+x]=blended;
		}
	}
	flow->dirty = false;
	return true;
}

// SPDX-License-Identifier: AGPL-3.0-only
#include "play_vita.h"
#include "../platform/diagnostic_log.h"
#include "../platform/request_cancel.h"
#include "../platform/cloud_experimental.h"
#include "../platform/stream_options.h"
#if defined(__vita__) && PLUS_VITA_PS5_EXPERIMENTAL
extern void plus_vita_set_portal_envelope(int enabled);
#endif
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct plus_vita_play_t {
	pthread_mutex_t mutex;
	pthread_t thread;
	atomic_bool cancelled;
	bool running, complete;
	unsigned stage, phase;
	PlusVitaAppEffect job;
	ChiakiCloudProvisionResult provision;
	ChiakiErrorCode error;
};

static void wipe(void *memory, size_t size)
{
	volatile unsigned char *p=memory;
	while(size--) *p++=0;
}

PlusVitaAppResult plus_vita_play_failure(ChiakiErrorCode error, const ChiakiCloudProvisionResult *result)
{
	if(error==CHIAKI_ERR_CANCELED) return PLUS_VITA_RESULT_CANCELLED;
	/* The Vita-generated preflight reserves HTTP_NONOK for confirmed 401. */
	if(error==CHIAKI_ERR_HTTP_NONOK) return PLUS_VITA_RESULT_REJECTED;
	if(error==CHIAKI_ERR_NETWORK || error==CHIAKI_ERR_TIMEOUT
		|| error==CHIAKI_ERR_CONNECTION_REFUSED || error==CHIAKI_ERR_HOST_DOWN
		|| error==CHIAKI_ERR_HOST_UNREACH) return PLUS_VITA_RESULT_NETWORK_ERROR;
	const char *detail=result ? result->error_message : NULL;
	if(detail && (!strcmp(detail,"PS_PLUS_SUBSCRIPTION_REQUIRED")
		|| strstr(detail,"noGameForEntitlementId")
		|| !strncmp(detail,"GAME_NOT_FREE:",14) || !strncmp(detail,"Game not found:",15)))
		return PLUS_VITA_RESULT_UNSUPPORTED;
	return PLUS_VITA_RESULT_SERVICE_ERROR;
}

void plus_vita_play_result_clear(ChiakiCloudProvisionResult *result)
{
	if(!result) return;
	char *private_values[]={result->handshake_key,result->launch_spec,
		result->session_id,result->datacenter_pings,result->error_message};
	for(unsigned i=0;i<sizeof(private_values)/sizeof(private_values[0]);i++)
		if(private_values[i]) wipe(private_values[i],strlen(private_values[i]));
	chiaki_cloud_provision_result_fini(result);
	wipe(result,sizeof(*result));
}

static unsigned fixed_stage(const char *stage)
{
	if(!stage) return 0;
	if(strstr(stage,"Cloud Auth") || strstr(stage,"Authorizing")
		|| strstr(stage,"Getting Client") || strstr(stage,"Getting Configuration")
		|| strstr(stage,"Getting Tokens")) return 1;
	if(strstr(stage,"Resolving Game") || strstr(stage,"License")) return 2;
	if(strstr(stage,"Datacenter") || strstr(stage,"Pinging")) return 3;
	if(strstr(stage,"Starting Session") || strstr(stage,"Creating Session") || strstr(stage,"Locking Session")) return 2;
	if(strstr(stage,"Allocating")) return 4;
	return 0;
}

/* Only fixed phase numbers are emitted; no remote strings or identifiers. */
static unsigned fixed_phase(const char *stage)
{
	if(!stage) return 0;
	static const char *const names[]={"Getting Client","Getting Configuration","Starting Session",
		"Getting Tokens","Getting Server Tokens","Authorizing Session","Locking Session",
		"Getting Datacenters","Pinging","Selecting Datacenter","Allocating Streaming Slot"};
	for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++)
		if(!strncmp(stage,names[i],strlen(names[i]))) return i+1;
	return 0;
}

static void progress(const char *stage, void *context)
{
	PlusVitaPlay *play=context;
	unsigned next=fixed_stage(stage), phase=fixed_phase(stage);
	pthread_mutex_lock(&play->mutex);
	if(phase && phase!=play->phase) {play->phase=phase;plus_vita_diagnostic_event("allocation.phase",(int)phase);}
	if(next && next!=play->stage) {
		play->stage=next;
		plus_vita_diagnostic_event("allocation.stage",(int)next);
	}
	pthread_mutex_unlock(&play->mutex);
}

static bool cancelled(void *context)
{
	return atomic_load(&((PlusVitaPlay *)context)->cancelled);
}

static void *allocate(void *context)
{
	PlusVitaPlay *play=context;
	const PlusVitaAppEffect *job=&play->job;
	#if PLUS_VITA_PS5_EXPERIMENTAL
	const bool ps5=job->game.ps5_stream_id[0]!=0;
	#else
	const bool ps5=false;
	#endif
	const bool owned_psnow=!ps5&&job->game.in_library&&!job->game.psnow_entitlement_conflict&&
		(pv_cloud_enum_equal(job->game.platform,"ps3")||pv_cloud_enum_equal(job->game.platform,"ps4"))&&
		plus_vita_cloud_identifier_valid(job->game.psnow_owned_entitlement);
	ChiakiCloudProvisionConfig config={
		.service_type=ps5 ? "pscloud" : "psnow",
		.game_identifier=ps5 ? job->game.ps5_stream_id : job->game.id,
		.game_name="", .npsso=job->credential.value,
		.store_country=job->store_country,
		.store_lang=job->store_language,
		.owned_entitlement_id=owned_psnow ? job->game.psnow_owned_entitlement : "",
		.owned_platform=owned_psnow ? (pv_cloud_enum_equal(job->game.platform,"ps3") ? "ps3" : "ps4") : "",
		.catalog_is_foreign=false, .skip_account_attr_check=true,
		.forced_datacenter=job->datacenter[0] ? job->datacenter : "Auto", .prior_datacenters_json="",
		.game_language=job->language, .resolution=720, .bitrate_kbps=job->bitrate_kbps ? (int)job->bitrate_kbps : 8000,
		.progress=progress, .is_cancelled=cancelled, .user=play
	};
#if PLUS_VITA_HEVC_GXM && PLUS_VITA_HEVC_REQUEST
    /* B11.3: controlled provisioning comparison using the upstream
     * Pylux/CloudPad 720p preset. Keep bitrate and decoder/profile
     * selection unchanged; the service determines offered profiles.
     * Do not retry or alter authorization on a service refusal. */
    if(ps5){config.resolution=720;config.bitrate_kbps=2000;}
#endif
	ChiakiLog log;
	chiaki_log_init(&log,CHIAKI_LOG_INFO | CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR,
		plus_vita_diagnostic_chiaki_log,NULL);
	plus_vita_diagnostic_event("allocation.begin",0);
	plus_vita_diagnostic_event("allocation.psnow_owned",owned_psnow?1:0);
    plus_vita_diagnostic_event("video.request_kbps",config.bitrate_kbps);
    plus_vita_diagnostic_event("video.request_height",config.resolution);
    if(ps5)plus_vita_diagnostic_event("video.target_fps",60); /* Target, not negotiated FPS. */
    const unsigned mode=pv_cloud_client_mode(ps5,job->stream_options);
#if defined(__vita__) && PLUS_VITA_PS5_EXPERIMENTAL
    plus_vita_set_portal_envelope(mode==2u);
#endif
    plus_vita_diagnostic_event("allocation.client_mode",(int)mode);
	plus_vita_diagnostic_event("allocation.phase",0);
	ChiakiErrorCode error=chiaki_cloud_provision_session(&config,&play->provision,&log);
	#if PLUS_VITA_PS5_EXPERIMENTAL
	/* Distinguish intentional discovery from cancellation or a failed allocation. */
	if(!strcmp(job->datacenter,PLUS_VITA_DC_DISCOVER) && error==CHIAKI_ERR_CANCELED
		&& play->provision.datacenter_pings && !cancelled(play)) {
		free(play->provision.error_message);
		play->provision.error_message=strdup(PLUS_VITA_DC_LIST_READY);
	}
	#endif
	plus_vita_diagnostic_event("allocation.complete",(int)error);
	pthread_mutex_lock(&play->mutex);
	play->error=error;
	play->complete=true;
	pthread_mutex_unlock(&play->mutex);
	return NULL;
}

PlusVitaPlay *plus_vita_play_create(void)
{
	PlusVitaPlay *play=calloc(1,sizeof(*play));
	if(!play) return NULL;
	if(pthread_mutex_init(&play->mutex,NULL)!=0) { free(play); return NULL; }
	atomic_init(&play->cancelled,false);
	return play;
}

bool plus_vita_play_start(PlusVitaPlay *play,const PlusVitaAppEffect *effect)
{
	if(!play || play->running || !effect || effect->kind!=PLUS_VITA_EFFECT_PLAY
		|| !effect->game.launch_id_valid || !effect->store_country[0]
		|| !effect->store_language[0] || !effect->language[0]
		|| !effect->credential.length) return false;
	#if PLUS_VITA_PS5_EXPERIMENTAL
    if((effect->game.ps5_stream_id[0]||pv_cloud_enum_equal(effect->game.platform,"PS5"))&&!plus_vita_cloud_identifier_valid(effect->game.ps5_stream_id))return false;
	if((strcmp(effect->datacenter,PLUS_VITA_DC_DISCOVER) && !plus_vita_manual_dc_valid(effect->datacenter))
		|| !plus_vita_bitrate_valid(effect->bitrate_kbps)) return false;
	#endif
	play->job=*effect;
	play->stage=0;play->phase=0;
	play->complete=false;
	atomic_store(&play->cancelled,false);
	plus_vita_request_cancel_set(false);
	pthread_attr_t attr;
	bool ready=pthread_attr_init(&attr)==0;
	int error=ready ? pthread_attr_setstacksize(&attr,512*1024) : -1;
	if(!error) error=pthread_create(&play->thread,&attr,allocate,play);
	if(ready) pthread_attr_destroy(&attr);
	if(error) { wipe(&play->job,sizeof(play->job)); return false; }
	play->running=true;
	return true;
}

bool plus_vita_play_busy(const PlusVitaPlay *play)
{
	return play && play->running;
}

void plus_vita_play_cancel(PlusVitaPlay *play)
{
	if(!play || !play->running) return;
	atomic_store(&play->cancelled,true);
	plus_vita_request_cancel_set(true);
}

unsigned plus_vita_play_stage(PlusVitaPlay *play)
{
	if(!play || !play->running) return 0;
	pthread_mutex_lock(&play->mutex);
	unsigned stage=play->stage;
	pthread_mutex_unlock(&play->mutex);
	return stage;
}

bool plus_vita_play_ready(PlusVitaPlay *play)
{
	if(!play || !play->running) return false;
	pthread_mutex_lock(&play->mutex);
	bool ready=play->complete;
	pthread_mutex_unlock(&play->mutex);
	return ready;
}

bool plus_vita_play_take(PlusVitaPlay *play,ChiakiCloudProvisionResult *result,
	ChiakiErrorCode *error,uint64_t *operation)
{
	if(!plus_vita_play_ready(play)) return false;
	pthread_join(play->thread,NULL);
	*result=play->provision;
	memset(&play->provision,0,sizeof(play->provision));
	*error=play->error;
	*operation=play->job.operation;
	wipe(&play->job,sizeof(play->job));
	play->running=false;
	return true;
}

ChiakiErrorCode plus_vita_play_stream(const ChiakiCloudProvisionResult *provision,
	bool *user_stopped, bool (*connect_pump)(void *), void *pump_user,
	PlusVitaStreamInput *input)
{
	ChiakiLog log;
	chiaki_log_init(&log, CHIAKI_LOG_INFO | CHIAKI_LOG_WARNING | CHIAKI_LOG_ERROR,
		plus_vita_diagnostic_chiaki_log, NULL);
	plus_vita_diagnostic_event("stream_probe.begin", 0);
	ChiakiErrorCode error = plus_vita_stream_probe_with_pump(provision, &log, user_stopped,
		connect_pump, pump_user, input);
	plus_vita_diagnostic_event("stream_probe.complete", (int)error);
	return error;
}

bool plus_vita_play_close(PlusVitaPlay *play)
{
	if(!play) return true;
	plus_vita_play_cancel(play);
	if(play->running) {
		ChiakiCloudProvisionResult result={0};
		ChiakiErrorCode error;
		uint64_t operation;
		if(!plus_vita_play_take(play,&result,&error,&operation)) return false;
		plus_vita_play_result_clear(&result);
	}
	pthread_mutex_destroy(&play->mutex);
	wipe(play,sizeof(*play));
	free(play);
	return true;
}

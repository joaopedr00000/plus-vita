// SPDX-License-Identifier: AGPL-3.0-only
#include "diagnostic_log.h"
#include "build_identity.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static bool blocked, entered, fail;
static atomic_bool produced;
static bool fail_create;
static bool fail_open;
FILE *__real_fopen(const char *,const char *);
FILE *__wrap_fopen(const char *path,const char *mode)
{
	if(fail_open) { errno=ENOSPC; return NULL; }
	return __real_fopen(path,mode);
}
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*run)(void *), void *user)
{
	if(fail_create) return EAGAIN;
	return __real_pthread_create(thread, attr, run, user);
}
int __real_fflush(FILE *f);
int __wrap_fflush(FILE *f)
{
	pthread_mutex_lock(&gate);
	if(blocked) { entered = true; pthread_cond_broadcast(&changed); }
	while(blocked) pthread_cond_wait(&changed, &gate);
	bool failing = fail;
	pthread_mutex_unlock(&gate);
	if(failing) { errno = EIO; return EOF; }
	return __real_fflush(f);
}
static void *produce(void *unused)
{
	(void)unused;
	for(unsigned i = 0; i < 2000; i++)
		plus_vita_diagnostic_chiaki_log(CHIAKI_LOG_INFO, "Stream probe synthetic queued", NULL);
	plus_vita_diagnostic_event("allocation.phase",8);
	plus_vita_diagnostic_event("allocation.complete", -1);
	plus_vita_diagnostic_chiaki_log(CHIAKI_LOG_INFO, "Stream probe access_token=synthetic-secret", NULL);
	atomic_store(&produced, true);
	return NULL;
}
static void *stop_sink(void *unused) { (void)unused; plus_vita_diagnostic_end(); return NULL; }
static void privacy_entrypoints(void)
{
	assert(plus_vita_diagnostic_begin());
	static const char *const canaries[]={
		"unmarked-canary-credential", "private-label-canary", "192.0.2.42:4242",
		"https://example.invalid/canary?private=1", "Takion arbitrary-canary",
		"Stream probe remote-canary", "allocation.complete\npayload-canary",
		"NPSSO=synthetic-token-canary", "Cookie: synthetic-cookie-canary"
	};
	for(unsigned i=0;i<sizeof(canaries)/sizeof(canaries[0]);i++) {
		plus_vita_diagnostic_event(canaries[i],123456789);
		plus_vita_diagnostic_progress(canaries[i]);
		plus_vita_diagnostic_chiaki_log(CHIAKI_LOG_ERROR,canaries[i],NULL);
		PlusVitaLatencyStats stats={.count=1,.total_us=2,.max_us=2};
		plus_vita_diagnostic_metric(canaries[i],&stats);
		plus_vita_diagnostic_counter(canaries[i],123456789);
	}
	char oversized[8192]; memset(oversized,'Q',sizeof(oversized)-1); oversized[sizeof(oversized)-1]=0;
	plus_vita_diagnostic_event(oversized,123456789);
	plus_vita_diagnostic_progress(oversized);
	plus_vita_diagnostic_chiaki_log(CHIAKI_LOG_WARNING,oversized,NULL);
	plus_vita_diagnostic_event("allocation.complete",-1);
	plus_vita_diagnostic_event("allocation.oauth_callback_reason",4);
	plus_vita_diagnostic_event("allocation.oauth_callback_reason",123456789);
	plus_vita_diagnostic_event("allocation.component",2);
	plus_vita_diagnostic_event("allocation.component",123456789);
	plus_vita_diagnostic_stream_startup(PLUS_VITA_STREAM_STARTUP_PS3_FEEDBACK);
	plus_vita_diagnostic_counter("decrypted_video_packets", 0);
	plus_vita_diagnostic_counter("decrypted_audio_packets", 0);
	plus_vita_diagnostic_counter("capture_frames", 0);
	plus_vita_diagnostic_counter("heartbeats_sent", 59);
	plus_vita_diagnostic_counter("feedback_state_sends", 299);
	plus_vita_diagnostic_counter("replay_submitted", 300);
	plus_vita_diagnostic_counter("replay_displayed", 300);
	plus_vita_diagnostic_counter("replay_drained", 3);
	plus_vita_diagnostic_counter("replay_drain_empty", 1);
	plus_vita_diagnostic_counter("replay_submitted-canary", 123456789);
	plus_vita_diagnostic_event("replay.input_validated", 0);
	plus_vita_diagnostic_event("replay.decoder_ready", 0);
	plus_vita_diagnostic_event("replay.drain_begin", 0);
	plus_vita_diagnostic_event("stream.video.slice_guard_rejected", CHIAKI_ERR_INVALID_DATA);
	plus_vita_diagnostic_event("stream.video.slice_guard_rejected-canary", 0);
	plus_vita_diagnostic_slice_guard_rejected("FRAME_NUM_GAP");
	plus_vita_diagnostic_slice_guard_rejected("FRAME_NUM_GAP\nNPSSO=synthetic-token-canary");
	plus_vita_diagnostic_end();
	FILE *f=fopen(plus_vita_diagnostic_path(),"rb"); assert(f);
	char line[2048]; bool complete=false;
	const char *const expected[]={
		"code=4 allocation.oauth_callback_reason", "code=0 allocation.oauth_callback_reason",
		"code=2 allocation.component", "code=0 allocation.component",
		"code=20 stream.startup.ps3_feedback_started", "final counter=decrypted_video_packets count=0",
		"final counter=decrypted_audio_packets count=0", "final counter=capture_frames count=0",
		"final counter=heartbeats_sent count=59", "final counter=feedback_state_sends count=299",
		"final counter=replay_submitted count=300", "final counter=replay_displayed count=300",
		"final counter=replay_drained count=3", "final counter=replay_drain_empty count=1",
		"code=0 replay.input_validated", "code=0 replay.decoder_ready", "code=0 replay.drain_begin",
		"code=11 stream.video.slice_guard_rejected\n",
		"code=11 stream.video.slice_guard_rejected reason=FRAME_NUM_GAP\n",
		"code=11 stream.video.slice_guard_rejected reason=UNKNOWN\n"
	};
	unsigned next=0;
	while(fgets(line,sizeof(line),f)) {
		for(unsigned i=0;i<sizeof(canaries)/sizeof(canaries[0]);i++) assert(!strstr(line,canaries[i]));
		assert(!strstr(line,"canary") && !strstr(line,"QQQQ") && !strstr(line,"123456789"));
		if(strstr(line,"allocation.complete")) complete=true;
		if(next < sizeof(expected)/sizeof(expected[0]) && strstr(line,expected[next])) next++;
	}
	assert(!ferror(f)); fclose(f);
	assert(complete && next==sizeof(expected)/sizeof(expected[0]));
}
static void stream_snapshot(void)
{
	/* Snapshot remains available without a log or successful persistence. */
	plus_vita_diagnostic_stream_reset();
	plus_vita_diagnostic_event("allocation.begin",0);
	plus_vita_diagnostic_event("allocation.phase",7);
	plus_vita_diagnostic_event("allocation.http",403);
	plus_vita_diagnostic_event("allocation.reason",1);
	PlusVitaStreamDiagnostic s=plus_vita_diagnostic_stream_snapshot();
	assert(s.valid&&s.phase==7&&s.http==403&&s.reason==1&&!s.startup);
	plus_vita_diagnostic_stream_startup(PLUS_VITA_STREAM_STARTUP_DECODER_INIT_FAILED);
	s=plus_vita_diagnostic_stream_snapshot();assert(s.startup==PLUS_VITA_STREAM_STARTUP_DECODER_INIT_FAILED+1);
	plus_vita_diagnostic_event("allocation.http",200);
	s=plus_vita_diagnostic_stream_snapshot();assert(s.http==200&&!s.reason);
	plus_vita_diagnostic_event("allocation.phase",8);
	s=plus_vita_diagnostic_stream_snapshot();assert(s.phase==8&&!s.http&&!s.reason);
	plus_vita_diagnostic_event("allocation.http",400);
	plus_vita_diagnostic_event("allocation.reason",21);
	s=plus_vita_diagnostic_stream_snapshot();assert(s.http==400&&s.reason==21);
	plus_vita_diagnostic_event("allocation.begin",0);
	s=plus_vita_diagnostic_stream_snapshot();assert(!s.valid&&!s.phase&&!s.http&&!s.reason&&!s.startup);
	plus_vita_diagnostic_event("allocation.http",999);
	plus_vita_diagnostic_event("allocation.reason",999);
	s=plus_vita_diagnostic_stream_snapshot();assert(!s.http&&!s.reason);
	plus_vita_diagnostic_stream_reset();
}
static void legacy_cleanup(void)
{
	static const char *const old[]={
		"plus-vita-allocation.log","plus-vita-v0.0.1.log",
		"plus-vita-catalog-r2.log","plus-vita-catalog-r3.log",
		"plus-vita-ps3-replay-53.log","VitaPlus.log",
		"VitaPlus-Diagnostic-01-01-2000-00-00.log","VitaPlus-Diagnostic-02-02-2001-01-01.log"
	};
	static const char *const keep[]={"other-app.log","plus-vita-custom.log","plus-vita-auth.json","account.json","account.key","VitaPlus-Diagnostic-not-a-date.log","VitaPlus-Diagnostic-01-01-2000-00-00.txt","VitaPlus-Diagnostic-01-01-2000-00-00.log.bak"};
	for(size_t i=0;i<sizeof(old)/sizeof(old[0]);i++){
		FILE *f=fopen(old[i],"wb");assert(f);assert(fputs("old diagnostic",f)>=0);assert(!fclose(f));
	}
	for(size_t i=0;i<sizeof(keep)/sizeof(keep[0]);i++){
		FILE *f=fopen(keep[i],"wb");assert(f);assert(fputs("untouched",f)>=0);assert(!fclose(f));
	}
	/* Failed new file initialization must not delete old evidence. */
	fail_open=true;assert(plus_vita_diagnostic_begin());plus_vita_diagnostic_end();fail_open=false;
	for(size_t i=0;i<sizeof(old)/sizeof(old[0]);i++)assert(access(old[i],F_OK)==0);
	assert(plus_vita_diagnostic_ui_begin());plus_vita_diagnostic_ui_end();
	const char *current=plus_vita_diagnostic_path();
	int day,month,year,hour,minute,used=0;
	assert(sscanf(current,"VitaPlus-Diagnostic-%2d-%2d-%4d-%2d-%2d.log%n",&day,&month,&year,&hour,&minute,&used)==5);
	assert(used==(int)strlen(current)&&day>=1&&day<=31&&month>=1&&month<=12&&year>=2000&&hour>=0&&hour<=23&&minute>=0&&minute<=59);
	assert(access(current,F_OK)==0);
	for(size_t i=0;i<sizeof(old)/sizeof(old[0]);i++)assert(access(old[i],F_OK)!=0&&errno==ENOENT);
	for(size_t i=0;i<sizeof(keep)/sizeof(keep[0]);i++){
		FILE *f=fopen(keep[i],"rb");assert(f);char content[32]={0};assert(fread(content,1,sizeof(content)-1,f)==9);assert(!fclose(f));assert(!strcmp(content,"untouched"));assert(!unlink(keep[i]));
	}
	/* An empty directory named like an old log must also survive. */
	assert(!mkdir(old[0],0700));
	assert(!mkdir("VitaPlus-Diagnostic-03-03-2002-02-02.log",0700));
	assert(plus_vita_diagnostic_ui_begin());plus_vita_diagnostic_ui_end();
	struct stat st;assert(!stat(old[0],&st)&&S_ISDIR(st.st_mode));assert(!rmdir(old[0]));
	assert(!stat("VitaPlus-Diagnostic-03-03-2002-02-02.log",&st)&&S_ISDIR(st.st_mode));
	assert(!rmdir("VitaPlus-Diagnostic-03-03-2002-02-02.log"));
}
static void session_reset(void)
{
	assert(plus_vita_diagnostic_ui_begin());
	plus_vita_diagnostic_event("attempt.begin",0);
	plus_vita_diagnostic_event("recovery.sleep",0);
	plus_vita_diagnostic_event("attempt.end",0);
	plus_vita_diagnostic_event("attempt.begin",0);
	plus_vita_diagnostic_event("recovery.wifi",0);
	plus_vita_diagnostic_ui_end();
	FILE *f=fopen(plus_vita_diagnostic_path(),"rb");assert(f);
	char line[2048];bool header=false,sleep=false,wifi=false;unsigned attempts=0;
	while(fgets(line,sizeof(line),f)){
		if(strstr(line,"session_start_utc=")){header=true;assert(strchr(line,'T')&&strchr(line,'Z'));}
		unsigned long seq;if(sscanf(line,"%lu",&seq)==1)assert(strstr(line," utc=")&&strstr(line,"Z "));
		if(strstr(line,"recovery.sleep"))sleep=true;
		if(strstr(line,"recovery.wifi"))wifi=true;
		if(strstr(line,"attempt.begin"))attempts++;
	}
	fclose(f);assert(header&&sleep&&wifi&&attempts==2);
	assert(plus_vita_diagnostic_ui_begin());
	plus_vita_diagnostic_event("app.stop",0);plus_vita_diagnostic_ui_end();
	f=fopen(plus_vita_diagnostic_path(),"rb");assert(f);bool stop=false;
	while(fgets(line,sizeof(line),f)){
		assert(!strstr(line,"recovery.sleep")&&!strstr(line,"recovery.wifi")&&!strstr(line,"attempt.begin"));
		if(strstr(line,"app.stop"))stop=true;
	}
	fclose(f);assert(stop);
}
static void audio_privacy(void){
    assert(plus_vita_diagnostic_begin());
    PvAudioDiagnostic v={.arrived=100,.decoded=96,.dropped=3,.concealed=1,.refill_count=2,.target_ms=50,.queue_age_avg_us=12345,.trimmed_pcm_samples=24};
    plus_vita_diagnostic_audio(&v,false);
    plus_vita_diagnostic_chiaki_log(CHIAKI_LOG_INFO,"final audio token=synthetic-secret",NULL);
    plus_vita_diagnostic_audio(&v,true);
    plus_vita_diagnostic_end();
    FILE *f=fopen(plus_vita_diagnostic_path(),"rb");assert(f);char line[2048];bool ok=false;
    while(fgets(line,sizeof(line),f)){assert(!strstr(line,"synthetic-secret"));if(strstr(line,"final audio arrived=100 decoded=96")&&strstr(line,"refill_count=2")&&strstr(line,"queue_age_avg_us=12345"))ok=true;}
    fclose(f);assert(ok);
}
static void bounded_file(void)
{
	assert(plus_vita_diagnostic_begin());
	PlusVitaLatencyStats stats={.count=3,.total_us=321,.max_us=123};
	/* Flush batches so this measures the whole file, not only queue capacity. */
	for(unsigned batch=0;batch<3000;batch++) {
		for(unsigned i=0;i<8;i++) plus_vita_diagnostic_metric("submitted_first_packet_to_present",&stats);
		struct timespec delay={.tv_nsec=1000000}; nanosleep(&delay,NULL);
	}
	plus_vita_diagnostic_metric("decode",&stats);
	plus_vita_diagnostic_event("stream_probe.complete",6);
	plus_vita_diagnostic_end();
	FILE *f=fopen(plus_vita_diagnostic_path(),"rb"); assert(f);
	assert(!fseek(f,0,SEEK_END)); long length=ftell(f);
	assert(length>0 && length<=PLUS_VITA_DIAGNOSTIC_MAX_BYTES);
	rewind(f); char line[2048]; bool final=false,metric=false,limited=false;
	unsigned long records=0,reported_persisted=0;
	while(fgets(line,sizeof(line),f)) {
		unsigned long sequence;
		if(sscanf(line,"%lu",&sequence)==1) records++;
		char *persisted_field=strstr(line," persisted=");
		if(persisted_field) assert(sscanf(persisted_field," persisted=%lu",&reported_persisted)==1);
		if(strstr(line,"stream_probe.complete")) final=true;
		if(strstr(line,"metric=decode count=3 total_us=321 max_us=123")) metric=true;
		if(strstr(line,"budget_dropped=") && !strstr(line,"budget_dropped=0")) limited=true;
	}
	fclose(f); assert(final && metric && limited && records==reported_persisted);
}
int main(void)
{
	privacy_entrypoints();
    audio_privacy();
	stream_snapshot();
	legacy_cleanup();
	session_reset();
	bounded_file();
	assert(plus_vita_diagnostic_begin());
	plus_vita_diagnostic_stream_timing_begin();
	pthread_mutex_lock(&gate); blocked = true; pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_progress("synthetic writer gate");
	pthread_mutex_lock(&gate);
	while(!entered) pthread_cond_wait(&changed, &gate);
	pthread_mutex_unlock(&gate);
	pthread_t producer;
	assert(!pthread_create(&producer, NULL, produce, NULL));
	/* The actual entrypoints must finish even while persistence is blocked. */
	for(unsigned i = 0; i < 1000 && !atomic_load(&produced); i++) {
		struct timespec delay = { .tv_nsec = 1000000 }; nanosleep(&delay, NULL);
	}
	assert(atomic_load(&produced));
	assert(!pthread_join(producer, NULL));
	pthread_mutex_lock(&gate); blocked = false; pthread_cond_broadcast(&changed); pthread_mutex_unlock(&gate);
	PlusVitaLatencyStats writes, waits;
	plus_vita_diagnostic_stream_timing_end(&writes, &waits);
	plus_vita_diagnostic_end();
	FILE *f = fopen(plus_vita_diagnostic_path(), "r"); assert(f);
	char line[2048]; unsigned long last = 0; bool critical = false, redacted = false, overflow = false;
	while(fgets(line, sizeof(line), f)) {
		assert(!strstr(line, "synthetic-secret"));
		unsigned long sequence;
		if(sscanf(line, "%lu", &sequence) == 1) { assert(sequence > last); last = sequence; }
		if(strstr(line, "allocation.complete")) critical = true;
		if(strstr(line, "library.info")) redacted = true;
		if(strstr(line, "regular_dropped=")) overflow = true;
	}
	fclose(f); assert(critical && redacted && overflow);
	assert(plus_vita_diagnostic_persistence_ok());
	assert(plus_vita_diagnostic_ui_begin());
	const unsigned artwork[]={2,3,4,5};
	plus_vita_diagnostic_artwork_metadata(artwork);
	plus_vita_diagnostic_artwork_result(PLUS_VITA_ARTWORK_OK);
	plus_vita_diagnostic_artwork_result(PLUS_VITA_ARTWORK_DNS);
	plus_vita_diagnostic_artwork_result((PlusVitaArtworkResult)999999);
	for(unsigned i=0;i<500;i++) {
		plus_vita_diagnostic_ui_sample(PLUS_VITA_UI_DRAW, 123);
		plus_vita_diagnostic_ui_sample((PlusVitaUiTiming)999, 999999);
		plus_vita_diagnostic_ui_flush();
	}
	plus_vita_diagnostic_ui_end();
	f = fopen(plus_vita_diagnostic_path(), "r"); assert(f);
	bool ui_build=false, ui_timing=false, artwork_summary=false; size_t bytes=0;
	while(fgets(line,sizeof(line),f)) {
		bytes+=strlen(line);
		assert(!strstr(line,"allocation.complete") && !strstr(line,"999999"));
		if(strstr(line," BUILD    code=0 build=" PLUS_VITA_APP_BUILD " profile=" PLUS_VITA_DIAGNOSTIC_PROFILE))
			ui_build=true;
		if(strstr(line,"draw count=500")) ui_timing=true;
		if(strstr(line,"metadata_missing=2 available=3 unsupported=4 rejected=5 loaded=1 dns=1")) artwork_summary=true;
	}
	fclose(f); assert(ui_build && ui_timing && artwork_summary && bytes < 65536);
	/* Full critical reserve keeps the latest final records, with explicit loss;
	 * producer entrypoints remain callable during a blocked stop/drain. */
	assert(plus_vita_diagnostic_begin());
	pthread_mutex_lock(&gate); blocked = true; entered = false; pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_progress("second gate");
	pthread_mutex_lock(&gate);
	while(!entered) pthread_cond_wait(&changed, &gate);
	pthread_mutex_unlock(&gate);
	char large[2048]; memset(large, 'x', sizeof(large)-1); large[sizeof(large)-1] = 0;
	plus_vita_diagnostic_event(large, 0);
	for(unsigned i = 0; i < 100; i++) plus_vita_diagnostic_event("allocation.complete", -1);
	plus_vita_diagnostic_event("stream_probe.complete", 0);
	pthread_t stopper; assert(!pthread_create(&stopper, NULL, stop_sink, NULL));
	atomic_store(&produced, false);
	assert(!pthread_create(&producer, NULL, produce, NULL));
	for(unsigned i = 0; i < 1000 && !atomic_load(&produced); i++) {
		struct timespec delay = { .tv_nsec = 1000000 }; nanosleep(&delay, NULL);
	}
	assert(atomic_load(&produced)); assert(!pthread_join(producer, NULL));
	pthread_mutex_lock(&gate); blocked = false; pthread_cond_broadcast(&changed); pthread_mutex_unlock(&gate);
	assert(!pthread_join(stopper, NULL));
	f = fopen(plus_vita_diagnostic_path(), "r"); assert(f);
	bool latest = false, accounted = false;
	while(fgets(line, sizeof(line), f)) {
		if(strstr(line, "stream_probe.complete")) latest = true;
		if(strstr(line, "sink deferred") && !strstr(line, "critical_dropped=0")
			&& strstr(line, "truncated=0")) accounted = true;
	}
	fclose(f); assert(latest && accounted);
	/* A device call that never finishes cannot keep end waiting indefinitely.
	 * Its worker retains ownership until that call returns; restart is safe. */
	assert(plus_vita_diagnostic_begin());
	pthread_mutex_lock(&gate); blocked = true; entered = false; pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_event("allocation.begin", -1);
	pthread_mutex_lock(&gate);
	while(!entered) pthread_cond_wait(&changed, &gate);
	pthread_mutex_unlock(&gate);
	struct timespec before, after; clock_gettime(CLOCK_MONOTONIC, &before);
	plus_vita_diagnostic_end(); clock_gettime(CLOCK_MONOTONIC, &after);
	double elapsed = (after.tv_sec - before.tv_sec) + (after.tv_nsec - before.tv_nsec) / 1e9;
	assert(elapsed >= 1.9 && elapsed < 3.0);
	assert(!plus_vita_diagnostic_persistence_ok());
	plus_vita_diagnostic_event("late producer returns during stuck writer", 0);
	pthread_mutex_lock(&gate); blocked = false; pthread_cond_broadcast(&changed); pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_end();
	fail_create = true; assert(!plus_vita_diagnostic_begin()); fail_create = false;
	plus_vita_diagnostic_event("ignored after failed thread init", 0);
	plus_vita_diagnostic_end();
	assert(plus_vita_diagnostic_begin());
	pthread_mutex_lock(&gate); fail = true; pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_event("allocation.complete", -1);
	plus_vita_diagnostic_end();
	assert(!plus_vita_diagnostic_persistence_ok());
	pthread_mutex_lock(&gate); fail = false; pthread_mutex_unlock(&gate);
	assert(plus_vita_diagnostic_begin());
	plus_vita_diagnostic_event("allocation.begin", 0);
	plus_vita_diagnostic_end();
	assert(plus_vita_diagnostic_persistence_ok());
	/* Unavailable/full storage fails closed, including during initial open. */
	fail_open=true;assert(plus_vita_diagnostic_begin());plus_vita_diagnostic_end();
	assert(!plus_vita_diagnostic_persistence_ok());fail_open=false;
	/* Startup I/O is deferred too. A stuck header cannot block begin or
	 * let reset reuse its file/buffers while the old writer still owns them. */
	pthread_mutex_lock(&gate);blocked=true;entered=false;pthread_mutex_unlock(&gate);
	clock_gettime(CLOCK_MONOTONIC,&before);
	assert(plus_vita_diagnostic_begin());
	clock_gettime(CLOCK_MONOTONIC,&after);
	elapsed=(after.tv_sec-before.tv_sec)+(after.tv_nsec-before.tv_nsec)/1e9;
	assert(elapsed<1.0);
	pthread_mutex_lock(&gate);while(!entered)pthread_cond_wait(&changed,&gate);pthread_mutex_unlock(&gate);
	assert(!plus_vita_diagnostic_persistence_ok());
	assert(!plus_vita_diagnostic_begin());
	plus_vita_diagnostic_event("recovery.sleep",0);
	pthread_mutex_lock(&gate);blocked=false;pthread_cond_broadcast(&changed);pthread_mutex_unlock(&gate);
	plus_vita_diagnostic_end();assert(plus_vita_diagnostic_begin());
	plus_vita_diagnostic_event("allocation.begin",0);plus_vita_diagnostic_end();
	f=fopen(plus_vita_diagnostic_path(),"rb");assert(f);bool first=false;
	while(fgets(line,sizeof(line),f)) {
		assert(!strstr(line,"recovery.sleep"));
		if(strstr(line,"000001 elapsed_ms=") && strstr(line,"BUILD")) first=true;
	}
	fclose(f);assert(first && plus_vita_diagnostic_persistence_ok());
	puts("deferred log: real producers return during blocked I/O; overflow, ordering, reserved errors, redaction, failed writer and restart passed");
}

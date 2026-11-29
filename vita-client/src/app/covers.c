// SPDX-License-Identifier: AGPL-3.0-only
#include "covers.h"
#include "../platform/cover_download.h"
#include "../platform/cover_policy.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <dirent.h>
#define COVER_DISK_SLOTS 64u /* legacy read fallback */
#define COVER_DISK_LIMIT UINT64_C(300000000)
#define COVER_RAM_SLOTS 12u
#define COVER_CACHE_MAGIC UINT64_C(0x5056434f56455231)
struct plus_vita_covers_t {
	PlusVitaCoverImage slots[COVER_RAM_SLOTS], output;
	pthread_t thread;
	atomic_bool complete,cancel;
	bool running;
	unsigned next, generation, job_generation;
	PlusVitaArtworkResult last_result;
	char directory[256];
    uint64_t disk_bytes;
    bool disk_scanned,disk_disabled;
};
/* A fixed-size direct-mapped cache, private to this device. Fingerprints
 * identify public URLs without writing the URL, account data or query string.
 * They are cache keys/checksums, not an authentication or encryption scheme.
 * Unique filenames avoid direct-map collisions. Disk is capped at 300 MB;
 * the 12-slot RAM cache remains unchanged. */
static uint64_t cache_hash(const void *data,size_t bytes,bool reverse)
{
	const unsigned char *p=data;
	uint64_t hash=reverse?UINT64_C(0x84222325cbf29ce4):UINT64_C(0xcbf29ce484222325);
	for(size_t i=0;i<bytes;i++){
		hash^=p[reverse?bytes-1-i:i];
		hash*=UINT64_C(0x100000001b3);
	}
	return hash;
}
static bool cache_path(const PlusVitaCovers *covers,char path[320],uint64_t keys[4])
{
	if(!covers->directory[0] || !plus_vita_cover_url_allowed(covers->output.url))return false;
	if(mkdir(covers->directory,0700)!=0 && errno!=EEXIST)return false;
	size_t len=strlen(covers->output.url);
	keys[0]=COVER_CACHE_MAGIC;
	keys[1]=cache_hash(covers->output.url,len,false);
	keys[2]=cache_hash(covers->output.url,len,true);
	keys[3]=0;
	int n=snprintf(path,320,"%s/%016llx-%016llx.pvc",covers->directory,(unsigned long long)keys[1],(unsigned long long)keys[2]);
	return n>0 && n<320;
}
/* Only our exact legacy or fingerprint filenames are eligible for cleanup. */
static bool cache_name(const char *s,bool *tmp)
{
    size_t n=strlen(s);*tmp=n>4&&!strcmp(s+n-4,".tmp");if(*tmp)n-=4;
    if(n<4||memcmp(s+n-4,".pvc",4))return false;
    n-=4;
    if(n==2)return s[0]>='0'&&s[0]<='6'&&s[1]>='0'&&s[1]<='9'&&(s[0]!='6'||s[1]<='3');
    if(n!=33||s[16]!='-')return false;
    for(size_t i=0;i<n;i++)if(i!=16&&!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
static bool cache_scan(PlusVitaCovers *covers,bool purge)
{
    DIR *dir=opendir(covers->directory);if(!dir)return false;
    struct dirent *item;uint64_t bytes=0;bool ok=true;
    while((item=readdir(dir))){
        bool tmp=false;if(!cache_name(item->d_name,&tmp))continue;
        char path[336];int n=snprintf(path,sizeof(path),"%s/%s",covers->directory,item->d_name);
        if(n<=0||(size_t)n>=sizeof(path)){ok=false;continue;}
        struct stat st;if(stat(path,&st)!=0){ok=false;continue;}
        if(!S_ISREG(st.st_mode)||st.st_size<0)continue;
        if(purge||tmp){if(remove(path)!=0){ok=false;bytes+=(uint64_t)st.st_size;}}
        else bytes+=(uint64_t)st.st_size;
    }
    closedir(dir);covers->disk_bytes=bytes;return ok;
}
static bool cache_prepare(PlusVitaCovers *covers)
{
    if(covers->disk_disabled)return false;
    if(!covers->disk_scanned){
        covers->disk_scanned=true;
        if(!cache_scan(covers,false)||(covers->disk_bytes>=COVER_DISK_LIMIT&&!cache_scan(covers,true))){
            covers->disk_disabled=true;return false;
        }
    }
    return true;
}
static bool cache_read(PlusVitaCovers *covers)
{
	char path[320];uint64_t expected[4],actual[4];
	if(!cache_path(covers,path,expected)||!cache_prepare(covers))return false;
	FILE *f=fopen(path,"rb");
    if(!f){int n=snprintf(path,sizeof(path),"%s/%02u.pvc",covers->directory,(unsigned)(expected[1]%COVER_DISK_SLOTS));if(n<=0||(size_t)n>=sizeof(path))return false;f=fopen(path,"rb");}
    if(!f)return false;
	bool ok=fread(actual,sizeof(actual),1,f)==1 &&
		!memcmp(actual,expected,3*sizeof(uint64_t)) &&
		fread(covers->output.pixels,sizeof(covers->output.pixels),1,f)==1 &&
		fgetc(f)==EOF && !ferror(f) &&
		actual[3]==cache_hash(covers->output.pixels,sizeof(covers->output.pixels),false);
	fclose(f);return ok;
}
static void cache_write(PlusVitaCovers *covers)
{
	char path[320],temporary[336];uint64_t keys[4];
	if(atomic_load(&covers->cancel) || !cache_path(covers,path,keys)||!cache_prepare(covers))return;
    const uint64_t entry=sizeof(keys)+sizeof(covers->output.pixels);
    /* Include the in-flight temporary file in the cap, then start fresh. */
    if(covers->disk_bytes>=COVER_DISK_LIMIT-entry){if(!cache_scan(covers,true)){covers->disk_disabled=true;return;}}
    struct stat old;uint64_t previous=stat(path,&old)==0&&S_ISREG(old.st_mode)&&old.st_size>0?(uint64_t)old.st_size:0;
	int n=snprintf(temporary,sizeof(temporary),"%s.tmp",path);
	if(n<=0 || (size_t)n>=sizeof(temporary))return;
	keys[3]=cache_hash(covers->output.pixels,sizeof(covers->output.pixels),false);
	FILE *f=fopen(temporary,"wb");if(!f)return;
	bool ok=fwrite(keys,sizeof(keys),1,f)==1 &&
		fwrite(covers->output.pixels,sizeof(covers->output.pixels),1,f)==1;
	if(fflush(f)!=0)ok=false;
	if(fclose(f)!=0)ok=false;
	if(ok && !atomic_load(&covers->cancel)){
		/* Some Vita filesystems cannot rename over an existing cache slot. */
		bool written=rename(temporary,path)==0;
        if(!written){remove(path);written=rename(temporary,path)==0;}
        if(written)covers->disk_bytes=(covers->disk_bytes>=previous?covers->disk_bytes-previous:0)+entry;
        else {covers->disk_scanned=false;}
	}
	remove(temporary);
}
static void *load_cover(void *context)
{
	PlusVitaCovers *covers=context; unsigned char *data=NULL; size_t size=0;
	bool ok=!atomic_load(&covers->cancel) && cache_read(covers);
	if(ok)covers->output.result=PLUS_VITA_ARTWORK_OK;
	else if(!atomic_load(&covers->cancel)){
		ok=plus_vita_cover_download(covers->output.url,&data,&size,&covers->cancel,&covers->output.result);
		if(ok && !atomic_load(&covers->cancel) && !plus_vita_cover_decode(data,size,covers->output.pixels)){
			ok=false;covers->output.result=PLUS_VITA_ARTWORK_DECODE;
		}
		if(ok && !atomic_load(&covers->cancel))cache_write(covers);
	}
	if(atomic_load(&covers->cancel)){ok=false;covers->output.result=PLUS_VITA_ARTWORK_CANCELLED;}
	free(data); covers->output.state=ok ? PLUS_VITA_COVER_READY : PLUS_VITA_COVER_FAILED;
	atomic_store(&covers->complete,true); return NULL;
}
PlusVitaCovers *plus_vita_covers_create_cached(const char *directory)
{
	PlusVitaCovers *covers=calloc(1,sizeof(*covers));
	if(covers){
		atomic_init(&covers->complete,false);atomic_init(&covers->cancel,false);
		if(directory && strlen(directory)<sizeof(covers->directory))strcpy(covers->directory,directory);
	}
	return covers;
}
PlusVitaCovers *plus_vita_covers_create(void){return plus_vita_covers_create_cached(NULL);}
const PlusVitaCoverImage *plus_vita_covers_find(const PlusVitaCovers *covers,const char *url)
{
	if(!covers || !url || !*url) return NULL;
	for(unsigned i=0;i<COVER_RAM_SLOTS;i++) if(strcmp(covers->slots[i].url,url)==0) return &covers->slots[i];
	return NULL;
}
bool plus_vita_covers_poll(PlusVitaCovers *covers)
{
	if(!covers || !covers->running || !atomic_load(&covers->complete)) return false;
	pthread_join(covers->thread,NULL); covers->running=false;
	covers->last_result=atomic_load(&covers->cancel) || covers->generation!=covers->job_generation
		? PLUS_VITA_ARTWORK_CANCELLED : covers->output.result;
	if(covers->generation==covers->job_generation)
		for(unsigned i=0;i<COVER_RAM_SLOTS;i++) if(strcmp(covers->slots[i].url,covers->output.url)==0) {
			if(atomic_load(&covers->cancel)) memset(&covers->slots[i],0,sizeof(covers->slots[i]));
			else covers->slots[i]=covers->output;
		}
	return true;
}
PlusVitaArtworkResult plus_vita_covers_last_result(const PlusVitaCovers *covers)
{ return covers ? covers->last_result : PLUS_VITA_ARTWORK_UNAVAILABLE; }
void plus_vita_covers_request(PlusVitaCovers *covers,const char *const *urls,size_t count)
{
	if(!covers) return;
	bool visible=false;
	for(size_t i=0;i<count;i++) if(urls[i] && strcmp(urls[i],covers->output.url)==0) visible=true;
	if(covers->running) { if(!visible) atomic_store(&covers->cancel,true); return; }
	for(size_t i=0;i<count;i++) {
		const char *url=urls[i];
		if(!plus_vita_cover_url_allowed(url) || plus_vita_covers_find(covers,url)) continue;
		/* Keep artwork for the visible request set rather than evicting it
         * when moving through a long library. Prefer empty slots first. */
        PlusVitaCoverImage *slot=NULL;
        for(unsigned j=0;j<COVER_RAM_SLOTS;j++)if(!covers->slots[j].url[0]){slot=&covers->slots[j];break;}
        if(!slot)for(unsigned j=0;j<COVER_RAM_SLOTS;j++){
            PlusVitaCoverImage *candidate=&covers->slots[covers->next++ % COVER_RAM_SLOTS];
            bool keep=false;
            for(size_t k=0;k<count;k++)if(urls[k]&&!strcmp(candidate->url,urls[k])){keep=true;break;}
            if(!keep){slot=candidate;break;}
        }
        if(!slot)return;
		memset(slot,0,sizeof(*slot)); strcpy(slot->url,url); slot->state=PLUS_VITA_COVER_LOADING;
		memset(&covers->output,0,sizeof(covers->output)); strcpy(covers->output.url,url);
		covers->job_generation=covers->generation; atomic_store(&covers->complete,false); atomic_store(&covers->cancel,false);
		pthread_attr_t attr; bool ready=pthread_attr_init(&attr)==0;
		int result=ready ? pthread_attr_setstacksize(&attr,512*1024) : -1;
		if(!result) result=pthread_create(&covers->thread,&attr,load_cover,covers);
		if(ready) pthread_attr_destroy(&attr);
		covers->running=result==0;
		if(result) slot->state=PLUS_VITA_COVER_FAILED;
		return;
	}
}
void plus_vita_covers_retry(PlusVitaCovers *covers,const char *url)
{
	if(!covers || !url) return;
	for(unsigned i=0;i<COVER_RAM_SLOTS;i++) if(covers->slots[i].state==PLUS_VITA_COVER_FAILED
		&& strcmp(covers->slots[i].url,url)==0) memset(&covers->slots[i],0,sizeof(covers->slots[i]));
}
void plus_vita_covers_reset(PlusVitaCovers *covers)
{
	if(!covers) return;
	atomic_store(&covers->cancel,true); covers->generation++;
	memset(covers->slots,0,sizeof(covers->slots));
}
bool plus_vita_covers_close(PlusVitaCovers *covers)
{
	if(!covers) return true;
	atomic_store(&covers->cancel,true); plus_vita_covers_poll(covers);
	if(covers->running) return false; /* Live worker retains bounded ownership until process exit. */
	free(covers); return true;
}

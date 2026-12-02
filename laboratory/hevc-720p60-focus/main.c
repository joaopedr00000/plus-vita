// SPDX-License-Identifier: AGPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <libavutil/cpu.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
#include <libavcodec/avcodec.h>
#include <libavutil/log.h>
#include "hevc_annexb.h"
#ifdef __vita__
#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <debugScreen.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#else
#include <time.h>
#endif
#include "../hevc4/affinity.h"
#include "ui.h"
#include "journal.h"
typedef struct {const char *name;unsigned threads,frame,pin,buffers,preload,display,async,verify,pace,reduce,no_clear,no_neon,vsync,jitter,load,buffered;} Profile;
/* Fixed 720p60 / 2 Mbps / FRAME4 / NEON / all-core comparison.
 * P0 exactly reproduces Ultimate P7; P1 reproduces Ultimate P9. */
static const Profile profiles[]={
 {"FRAME4 BASELINE",4,1,2,2,1,1,0,0,0,0,1,0,0,0,0,0},
 {"FRAME4 PACED HASH",4,1,2,2,1,1,0,1,1,0,0,0,0,0,0,0},
 {"FRAME4 PACED NO CLEAR HASH",4,1,2,2,1,1,0,1,1,0,1,0,0,0,0,0},
 {"FRAME4 PACED NO CLEAR",4,1,2,2,1,1,0,0,1,0,1,0,0,0,0,0},
 {"FRAME4 STORAGE",4,1,2,2,0,1,0,0,1,0,1,0,0,0,0,0},
 {"FRAME4 BUFFERED IO",4,1,2,2,0,1,0,0,1,0,1,0,0,0,0,1},
 {"FRAME4 TRIPLE",4,1,2,3,1,1,0,0,1,0,1,0,0,0,0,0}
};
#include "matrix.h"
_Static_assert(sizeof(profiles)/sizeof(profiles[0]) == 7,"profile count changed");
#define NPROFILES (sizeof(profiles)/sizeof(profiles[0]))
static FILE *out;
static unsigned done,total,failed,skipped,completed_before,quarantined_before;static int cpu_flags;static int cancelled;
static char current[64],last[80]="READY";
#ifdef __vita__
static SDL_Window *win;static SDL_Renderer *renderer;
static int orig_gpu,driver_index=-1,renderer_vsync=-1;
static int original_clocks[4];
static SDL_Texture *pool[3];static unsigned pool_w,pool_h,pool_n;
static unsigned heartbeat,watch_active,watch_case;
static SceUID watchdog=-1;
#endif
static void pulse(void){
#ifdef __vita__
    __atomic_store_n(&heartbeat,sceKernelGetProcessTimeLow(),__ATOMIC_RELEASE);
#endif
}
static void checkpoint(const char *stage){pulse();fprintf(out,"STAGE %s\n",stage);fflush(out);}
static void memory_snapshot(const char *stage){
#ifdef __vita__
    SceKernelFreeMemorySizeInfo info={.size=sizeof(info)};
    int rc=sceKernelGetFreeMemorySize(&info);
    fprintf(out,"MEM stage=%s rc=%d user=%d cdram=%d phycont=%d\n",stage,rc,info.size_user,info.size_cdram,info.size_phycont);fflush(out);
#else
    (void)stage;
#endif
}
#ifdef __vita__
static int watchdog_main(SceSize args,void *arg){
    (void)args;(void)arg;
    for(;;){
        sceKernelDelayThread(250000);
        if(__atomic_load_n(&watch_active,__ATOMIC_ACQUIRE)){
            unsigned last_tick=__atomic_load_n(&heartbeat,__ATOMIC_ACQUIRE);
            if((uint32_t)(sceKernelGetProcessTimeLow()-last_tick)>45000000u){
                FILE *f=fopen("ux0:data/VitaPlus-HEVC-720p60-Focus-watchdog.log","a");
                if(f){fprintf(f,"WATCHDOG case=%u no_main_progress_us=45000000\n",__atomic_load_n(&watch_case,__ATOMIC_ACQUIRE));fclose(f);}
                // Never free decoder or GPU resources while a stuck thread may own them.
                sceKernelExitProcess(61);return 0;
            }
        }
    }
}
static void watchdog_start(void){
    watchdog=sceKernelCreateThread("PVHEVCFOCUSWatch",watchdog_main,0x10000100,0x10000,0,0x10000,NULL);
    int rc=watchdog<0?(int)watchdog:sceKernelStartThread(watchdog,0,NULL);
    fprintf(out,"WATCHDOG_INIT thread=%d rc=%d\n",watchdog,rc);fflush(out);
    if(rc<0&&watchdog>=0){sceKernelDeleteThread(watchdog);watchdog=-1;}
}
static void pool_clear(void){
    for(unsigned i=0;i<3;i++){if(pool[i])SDL_DestroyTexture(pool[i]);pool[i]=NULL;}
    pool_w=pool_h=pool_n=0;
}
static int pool_prepare(unsigned w,unsigned h,unsigned count){
    if(count<2||count>3)return -21;
    if(pool[0]&&pool[1]&&pool_n==count&&pool_w==w&&pool_h==h)return 0;
    checkpoint("gpu.pool_release");pool_clear();
    for(unsigned i=0;i<count;i++){
        checkpoint("gpu.texture.create");
        pool[i]=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_IYUV,SDL_TEXTUREACCESS_STREAMING,w,h);
        if(!pool[i]){pool_clear();return -21;}
        SDL_SetTextureBlendMode(pool[i],SDL_BLENDMODE_NONE);
    }
    pool_w=w;pool_h=h;pool_n=count;checkpoint("gpu.pool_ready");return 0;
}
static int renderer_mode(int vsync){
    if(renderer&&renderer_vsync==vsync)return 0;
    checkpoint("gpu.mode_change");pool_clear();
    if(renderer)SDL_DestroyRenderer(renderer);
    renderer=NULL;renderer_vsync=-1;
    if(!win||driver_index<0)return -20;
    renderer=SDL_CreateRenderer(win,driver_index,SDL_RENDERER_ACCELERATED|(vsync?SDL_RENDERER_PRESENTVSYNC:0));
    if(!renderer)return -20;
    SDL_RendererInfo x={0};int yuv=0;
    if(SDL_GetRendererInfo(renderer,&x)==0&&(x.flags&SDL_RENDERER_ACCELERATED))
        for(unsigned i=0;i<x.num_texture_formats;i++)if(x.texture_formats[i]==SDL_PIXELFORMAT_IYUV)yuv=1;
    int actual=!!(x.flags&SDL_RENDERER_PRESENTVSYNC);
    fprintf(out,"RENDER_MODE requested_vsync=%d reported_vsync=%d native_iyuv=%d flags=%u\n",vsync,actual,yuv,(unsigned)x.flags);fflush(out);
    if(!yuv||actual!=vsync){SDL_DestroyRenderer(renderer);renderer=NULL;return -20;}
    renderer_vsync=vsync;return 0;
}
static void clocks_read(int v[4]){
    v[0]=scePowerGetArmClockFrequency();v[1]=scePowerGetBusClockFrequency();
    v[2]=scePowerGetGpuClockFrequency();v[3]=scePowerGetGpuXbarClockFrequency();
}
static int clocks_set(const int want[4]){
    int rc[4],actual[4];
    rc[0]=scePowerSetArmClockFrequency(want[0]);rc[1]=scePowerSetBusClockFrequency(want[1]);
    rc[2]=scePowerSetGpuClockFrequency(want[2]);rc[3]=scePowerSetGpuXbarClockFrequency(want[3]);clocks_read(actual);
    fprintf(out,"CLOCK requested=%d,%d,%d,%d actual=%d,%d,%d,%d rc=%d,%d,%d,%d\n",want[0],want[1],want[2],want[3],actual[0],actual[1],actual[2],actual[3],rc[0],rc[1],rc[2],rc[3]);fflush(out);
    for(unsigned i=0;i<4;i++)if(rc[i]<0||actual[i]!=want[i])return -20;
    return 0;
}
static int clocks_restore(void){
    int actual[4];clocks_read(actual);
    if(!memcmp(actual,original_clocks,sizeof(actual)))return 0;
    return clocks_set(original_clocks);
}
#endif
static int stopped(void){
#ifdef __vita__
    SDL_Event e;while(SDL_PollEvent(&e)){}
    SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE)cancelled=1;return cancelled;
#else
    return 0;
#endif
}
static uint64_t now(void){
#ifdef __vita__
    return sceKernelGetProcessTimeWide();
#else
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000u;
#endif
}
static void sleep_us(uint64_t us){
#ifdef __vita__
    sceKernelDelayThread((unsigned)us);
#else
    struct timespec t={(time_t)(us/1000000u),(long)(us%1000000u)*1000};while(nanosleep(&t,&t)<0&&errno==EINTR){}
#endif
}
static void progress(void){
#ifdef __vita__
    if(renderer){dashboard(renderer,done,total,current,last,"CIRCLE CANCELS - LOG SAVED");sceKernelDelayThread(1000000);}
    else psvDebugScreenPrintf("%u/%u %s %s\n",done,total,current,last);
#endif
}
static int u32(FILE *f,unsigned *v){unsigned char b[4];if(fread(b,1,4,f)!=4)return -1;*v=(unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);return 0;}
static enum AVPixelFormat pixfmt(AVCodecContext *ctx,const enum AVPixelFormat *f){(void)ctx;for(;*f!=AV_PIX_FMT_NONE;f++)if(*f==AV_PIX_FMT_YUV420P)return *f;return AV_PIX_FMT_NONE;}
typedef struct {
    const Profile *p;AVCodecContext *ctx;AVPacket *pkt;AVFrame *frame;AVPacket **cached;
    unsigned w,h,n,submitted,decoded,shown,active,first_output,fps,tw,th,late_frames,submit_late,over_budget;
    struct SwsContext *scale; AVFrame *scaled; uint64_t scale_us,wait_us,arrival_late_max,upload_bytes;
    uint64_t *arrival_at,*end_to_end,*gaps;unsigned end_n,gap_n,gap_late;uint64_t previous_present,hud_us;
    uint64_t dec,upload,present,io,hash,start,first_us,preload_us,bytes,hash_us,first_present_us,producer_wait,consumer_wait;
    uint64_t *submitted_at,*latency; unsigned lat_n,queue_peak;
    pthread_mutex_t lock; pthread_cond_t readable,writable; AVFrame *queue[3]; unsigned head,count; int finished,producer_rc,abort; FILE *input;
#ifdef __vita__
    SDL_Texture *tex[3];
#endif
} Case;
static void dispose(Case *s){
#ifdef __vita__
    // Texture ownership belongs to the persistent renderer pool, not to each case.
    checkpoint("cleanup.texture_refs");
#endif
    checkpoint("cleanup.scaler");sws_freeContext(s->scale);av_frame_free(&s->scaled);
    checkpoint("cleanup.frame_packet");av_frame_free(&s->frame);av_packet_free(&s->pkt);
    checkpoint("cleanup.decoder_begin");avcodec_free_context(&s->ctx);checkpoint("cleanup.decoder_end");
    checkpoint("cleanup.cached_packets");if(s->cached){for(unsigned i=0;i<s->n;i++)av_packet_free(&s->cached[i]);free(s->cached);}
    free(s->arrival_at);free(s->end_to_end);free(s->submitted_at);free(s->latency);free(s->gaps);
    checkpoint("cleanup.affinity");affinity_end();checkpoint("cleanup.done");
}
static int read_packet(FILE *f,AVPacket *pkt,unsigned idx,uint64_t *bytes){
    unsigned n;av_packet_unref(pkt);
    if(u32(f,&n)||!n||n>2u*1024u*1024u||*bytes+n>64u*1024u*1024u||av_new_packet(pkt,(int)n)<0||fread(pkt->data,1,n,f)!=n)return -3;
    PvHevcNal nal;if(!pv_hevc_annexb(pkt->data,n,&nal)||!nal.vcl)return -4;
    pkt->pts=idx;pkt->dts=idx;*bytes+=n;return 0;
}
static int init(Case *s){
    checkpoint("init.find_decoder");const AVCodec *c=avcodec_find_decoder(AV_CODEC_ID_HEVC);if(!c)return -10;
    checkpoint("init.alloc");s->ctx=avcodec_alloc_context3(c);s->pkt=av_packet_alloc();s->frame=av_frame_alloc();
    if(!s->ctx||!s->pkt||!s->frame)return -11;
    s->ctx->width=s->w;s->ctx->height=s->h;s->ctx->max_pixels=1280LL*736;s->ctx->thread_count=s->p->threads;
    s->ctx->thread_type=s->p->frame?FF_THREAD_FRAME:FF_THREAD_SLICE;
    if(!s->p->frame)s->ctx->flags|=AV_CODEC_FLAG_LOW_DELAY;
    s->ctx->get_format=pixfmt;s->ctx->err_recognition=AV_EF_EXPLODE;
    checkpoint("init.avcodec_open_begin");int rc=avcodec_open2(s->ctx,c,NULL);affinity_opened();
    checkpoint("init.avcodec_open_end");if(rc<0)return rc;
    s->active=s->ctx->active_thread_type;
    s->tw=s->w;s->th=s->h;
    if(s->p->reduce&&s->h>540){
        checkpoint("init.scaler");s->tw=960;s->th=540;
        s->scaled=av_frame_alloc();if(!s->scaled)return -40;
        s->scaled->format=AV_PIX_FMT_YUV420P;s->scaled->width=s->tw;s->scaled->height=s->th;
        if(av_frame_get_buffer(s->scaled,32)<0)return -40;
        s->scale=sws_getContext(s->w,s->h,AV_PIX_FMT_YUV420P,s->tw,s->th,AV_PIX_FMT_YUV420P,SWS_FAST_BILINEAR,NULL,NULL,NULL);
        if(!s->scale)return -40;
    }
#ifdef __vita__
    if(s->p->display){
        if(renderer_mode((int)s->p->vsync)<0)return -20;
        int grc=pool_prepare(s->tw,s->th,s->p->buffers);if(grc<0)return grc;
        for(unsigned i=0;i<s->p->buffers;i++)s->tex[i]=pool[i];
    }
#endif
    return 0;
}
static int render_frame(Case *s,AVFrame *f){
    pulse();
    AVFrame *image=f;
    if(s->scale){
        uint64_t t=now();
        if(sws_scale(s->scale,(const uint8_t *const*)f->data,f->linesize,0,s->h,s->scaled->data,s->scaled->linesize)!=(int)s->th)return -41;
        s->scale_us+=now()-t;image=s->scaled;
    }
    s->upload_bytes+=(uint64_t)s->tw*s->th*3/2;
#ifdef __vita__
    if(s->p->display){
        SDL_Texture *tex=s->tex[s->shown%s->p->buffers];
        if(s->shown==0)checkpoint("first_upload");
        uint64_t t=now();
        int rc=SDL_UpdateYUVTexture(tex,NULL,image->data[0],image->linesize[0],image->data[1],image->linesize[1],image->data[2],image->linesize[2]);
        s->upload+=now()-t;if(rc<0)return -22;
        if(s->shown==0)checkpoint("first_present");
        t=now();if((!s->p->no_clear&&SDL_RenderClear(renderer)<0)||SDL_RenderCopy(renderer,tex,NULL,NULL)<0)return -23;
        /* Tiny two-bar progress HUD only on the long runs. Short reference
         * retains the exact prior render path. Charge HUD cost separately. */
        if(s->n>240){
            uint64_t ht=now();
            SDL_SetRenderDrawColor(renderer,12,12,12,255);
            SDL_Rect bg={0,0,960,8};SDL_RenderFillRect(renderer,&bg);
            SDL_SetRenderDrawColor(renderer,65,220,160,255);
            SDL_Rect bar={0,0,(int)(960u*(s->shown+1)/s->n),5};SDL_RenderFillRect(renderer,&bar);
            SDL_SetRenderDrawColor(renderer,95,165,255,255);
            SDL_Rect overall={0,5,(int)(960u*(completed_before+quarantined_before+done)/(PV_ULT_CASES)),3};
            if(overall.w>960)overall.w=960;
            SDL_RenderFillRect(renderer,&overall);
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            uint64_t hd=now()-ht;s->hud_us+=hd;t+=hd;
        }
        SDL_RenderPresent(renderer);s->present+=now()-t;s->shown++;
        if(s->shown==1)checkpoint("first_present_ok");
    }
#endif
    (void)image;
    pulse();uint64_t t_done=now();
    if(!s->first_present_us)s->first_present_us=t_done-s->start;
    if(s->previous_present&&s->gap_n<s->n){uint64_t gap=t_done-s->previous_present;s->gaps[s->gap_n++]=gap;if(gap>1500000u/s->fps)s->gap_late++;}
    s->previous_present=t_done;
    if(f->pts>=0&&f->pts<(int64_t)s->n&&s->lat_n<s->n&&s->submitted_at[f->pts]){
        uint64_t service=t_done-s->submitted_at[f->pts];s->latency[s->lat_n++]=service;
        if(service>1000000u/s->fps)s->over_budget++;
        if(s->p->pace&&s->end_n<s->n){
            uint64_t delay=t_done-s->arrival_at[f->pts];s->end_to_end[s->end_n++]=delay;
            // Allow intrinsic decoder reordering delay; count extra full frame of delay.
            uint64_t budget=(uint64_t)(s->p->frame?s->p->threads+1:2)*1000000u/s->fps;
            if(delay>budget)s->late_frames++;
        }
    }
    return 0;
}
static int output(Case *s){
    AVFrame *f=s->frame; uint64_t hash_start=now();
    if(f->width!=(int)s->w||f->height!=(int)s->h||f->format!=AV_PIX_FMT_YUV420P||f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT))return -14;
    for(unsigned i=0;i<3;i++){unsigned w=i?s->w/2:s->w,h=i?s->h/2:s->h;
        if(!f->data[i]||f->linesize[i]<(int)w)return -14;
        if(s->p->verify)for(unsigned y=0;y<h;y+=17)for(unsigned x=0;x<w;x+=19)s->hash=s->hash*1099511628211ULL^f->data[i][(size_t)y*f->linesize[i]+x];}
    s->hash_us+=now()-hash_start;
    s->decoded++;
    if(s->decoded==1){s->first_output=s->submitted;s->first_us=now()-s->start;}
    if(!s->p->async)return render_frame(s,f);
    AVFrame *copy=av_frame_clone(f);if(!copy)return -12;
    pthread_mutex_lock(&s->lock);
    uint64_t t=now();while(s->count==s->p->buffers&&!__atomic_load_n(&s->abort,__ATOMIC_ACQUIRE))pthread_cond_wait(&s->writable,&s->lock);
    s->producer_wait+=now()-t;
    if(__atomic_load_n(&s->abort,__ATOMIC_ACQUIRE)){pthread_mutex_unlock(&s->lock);av_frame_free(&copy);return -2;}
    s->queue[(s->head+s->count)%s->p->buffers]=copy;s->count++;
    if(s->count>s->queue_peak)s->queue_peak=s->count;
    pthread_cond_signal(&s->readable);pthread_mutex_unlock(&s->lock);return 0;
}
static int receive(Case *s,int final){
    for(;;){uint64_t t=now();int rc=avcodec_receive_frame(s->ctx,s->frame);s->dec+=now()-t;
        if(rc==AVERROR_EOF)return final?0:-17;
        if(rc==AVERROR(EAGAIN))return final?-18:0;
        if(rc<0)return rc;
        rc=output(s);av_frame_unref(s->frame);if(rc<0)return rc;
    }
}
static int decode_loop(Case *s){
    int rc; FILE *f=s->input;
    for(unsigned i=0;i<s->n;i++){
        if((!s->p->async&&stopped())||__atomic_load_n(&s->abort,__ATOMIC_ACQUIRE)||now()-s->start>300000000u)return -2;
        uint64_t t=now();AVPacket *pkt=s->cached?s->cached[i]:s->pkt;
        if(!s->cached){rc=read_packet(f,pkt,i,&s->bytes);if(rc<0)return rc;}s->io+=now()-t;
        if(s->p->pace){
            uint64_t due=s->start+(uint64_t)i*1000000u/s->fps;s->arrival_at[i]=due;
            if(s->p->jitter){due+=(i%11==0?12000u:0u)+(i%89==40?120000u:0u);}
            uint64_t before=now(),cur=before;
            while(cur<due){
                if(__atomic_load_n(&s->abort,__ATOMIC_ACQUIRE))return -2;
                uint64_t wait=due-cur;sleep_us(wait>2000?2000:wait);cur=now();
            }
            s->wait_us+=cur-before;
            uint64_t late=cur-due;
            if(late>1000000u/s->fps)s->submit_late++;
            if(late>s->arrival_late_max)s->arrival_late_max=late;
        }
        s->submitted_at[i]=now();t=now();rc=avcodec_send_packet(s->ctx,pkt);s->dec+=now()-t;
        if(!s->cached)av_packet_unref(pkt);if(rc<0)return rc;s->submitted++;
        rc=receive(s,0);if(rc<0)return rc;
    }
    uint64_t t=now();rc=avcodec_send_packet(s->ctx,NULL);s->dec+=now()-t;
    return rc<0?rc:receive(s,1);
}
static void *produce(void *arg){
    Case *s=arg;int rc=decode_loop(s);
    pthread_mutex_lock(&s->lock);s->producer_rc=rc;s->finished=1;pthread_cond_broadcast(&s->readable);pthread_mutex_unlock(&s->lock);
    return NULL;
}
static int pipeline(Case *s){
    pthread_t worker;int rc=0;
    if(pthread_mutex_init(&s->lock,NULL))return -30;
    if(pthread_cond_init(&s->readable,NULL)){pthread_mutex_destroy(&s->lock);return -30;}
    if(pthread_cond_init(&s->writable,NULL)){pthread_cond_destroy(&s->readable);pthread_mutex_destroy(&s->lock);return -30;}
    checkpoint("pipeline.worker_create");if(pthread_create(&worker,NULL,produce,s)){rc=-31;goto cleanup;}
    checkpoint("pipeline.worker_started");
    for(;;){
        pthread_mutex_lock(&s->lock);uint64_t t=now();
        while(!s->count&&!s->finished)pthread_cond_wait(&s->readable,&s->lock);
        s->consumer_wait+=now()-t;
        if(!s->count&&s->finished){rc=s->producer_rc;pthread_mutex_unlock(&s->lock);break;}
        AVFrame *f=s->queue[s->head];s->queue[s->head]=NULL;s->head=(s->head+1)%s->p->buffers;s->count--;
        pthread_cond_signal(&s->writable);pthread_mutex_unlock(&s->lock);
        rc=stopped()?-2:render_frame(s,f);av_frame_free(&f);
        if(rc<0){pthread_mutex_lock(&s->lock);__atomic_store_n(&s->abort,1,__ATOMIC_RELEASE);pthread_cond_broadcast(&s->writable);pthread_mutex_unlock(&s->lock);break;}
    }
    checkpoint("pipeline.join_begin");pthread_join(worker,NULL);checkpoint("pipeline.join_end");
cleanup:
    for(unsigned i=0;i<3;i++)av_frame_free(&s->queue[i]);
    pthread_cond_destroy(&s->writable);pthread_cond_destroy(&s->readable);pthread_mutex_destroy(&s->lock);return rc;
}
static int cmp_u64(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static uint64_t percentile(Case *s,unsigned pct){return s->lat_n?s->latency[(s->lat_n*pct+99)/100-1]:0;}
typedef struct {pthread_t thread;unsigned stop,started;uint32_t *mem;uint64_t ops;} Load;
static void *load_worker(void *arg){
    Load *l=arg;uint32_t x=0x72ab531u;uint64_t n=0;
    while(!__atomic_load_n(&l->stop,__ATOMIC_ACQUIRE)){
        for(unsigned i=0;i<65536;i++){x^=x<<13;x^=x>>17;x^=x<<5;l->mem[i]^=x;}
        n+=65536;sleep_us(1000);
    }
    l->ops=n;return NULL;
}
static int load_start(Load *l){
    l->mem=calloc(65536,sizeof(*l->mem));if(!l->mem)return -12;
    if(pthread_create(&l->thread,NULL,load_worker,l)){free(l->mem);l->mem=NULL;return -31;}
    l->started=1;return 0;
}
static void load_end(Load *l){
    if(l->started){__atomic_store_n(&l->stop,1,__ATOMIC_RELEASE);pthread_join(l->thread,NULL);l->started=0;}
    free(l->mem);l->mem=NULL;
}
static int run(const char *path,unsigned w,unsigned h,unsigned fps,unsigned frames,unsigned bitrate,unsigned profile){
    Profile effective=profiles[profile]; /* deliberately permit bounded long preload */
    const Profile *p=&effective;Case s={.p=p,.w=w,.h=h,.fps=fps};FILE *f=NULL;char *readbuf=NULL;unsigned fw,fh;int rc=-1;uint64_t elapsed=0;Load load={0};
    snprintf(current,sizeof(current),"%uP %uFPS %s",h,fps,p->name);progress();
    fprintf(out,"BEGIN w=%u h=%u fps=%u frames=%u target_kbps=%u profile=%u\n",w,h,fps,frames,bitrate,profile);fflush(out);
    memory_snapshot("before_case");checkpoint("init.affinity_begin");rc=affinity_begin(p->pin);checkpoint("init.affinity_end");if(rc<0)goto finish;
    checkpoint("init.fixture_open");f=fopen(path,"rb");if(!f){rc=-3;goto finish;}
    if(p->buffered){
        readbuf=malloc(256u*1024u);
        if(!readbuf||setvbuf(f,readbuf,_IOFBF,256u*1024u)!=0){rc=-12;goto finish;}
    }
    if(u32(f,&s.n)||u32(f,&fw)||u32(f,&fh)||fw!=w||fh!=h||s.n!=frames||s.n>3600||!s.n){rc=-3;goto finish;}
    if(p->preload){
        if(fseek(f,0,SEEK_END)!=0){rc=-3;goto finish;}
        long len=ftell(f);
        if(len<12||len>24L*1024L*1024L||fseek(f,12,SEEK_SET)!=0){rc=-3;goto finish;}
    }
    s.input=f;
    s.arrival_at=calloc(s.n,sizeof(uint64_t));s.end_to_end=calloc(s.n,sizeof(uint64_t));s.submitted_at=calloc(s.n,sizeof(uint64_t));s.latency=calloc(s.n,sizeof(uint64_t));s.gaps=calloc(s.n,sizeof(uint64_t));
    if(!s.arrival_at||!s.end_to_end||!s.submitted_at||!s.latency||!s.gaps){rc=-12;goto finish;}
    checkpoint("init.cpu_flags");av_force_cpu_flags(p->no_neon?(cpu_flags&~AV_CPU_FLAG_NEON):cpu_flags);
    rc=init(&s);if(rc<0)goto finish;
    checkpoint("decoder_ready");
    if(p->preload){
        checkpoint("init.preload_begin");uint64_t t=now();s.cached=calloc(s.n,sizeof(*s.cached));if(!s.cached){rc=-12;goto finish;}
        for(unsigned i=0;i<s.n;i++){s.cached[i]=av_packet_alloc();if(!s.cached[i]){rc=-12;goto finish;}rc=read_packet(f,s.cached[i],i,&s.bytes);if(rc<0)goto finish;}
        s.preload_us=now()-t;checkpoint("init.preload_end");
    }
    if(p->load){checkpoint("load.start");rc=load_start(&load);if(rc<0)goto finish;}
    checkpoint("run.begin");s.start=now();
    rc=p->async?pipeline(&s):decode_loop(&s);
    if(rc<0)goto timing;
    rc=s.decoded==s.n&&fgetc(f)==EOF?0:-5;
    if(rc==0&&!affinity_valid(p->frame?p->threads:p->threads-1))rc=-24;
    if(rc==0&&(s.lat_n!=s.n||(p->pace&&s.end_n!=s.n)))rc=-25;
#ifdef __vita__
    if(rc==0&&p->display&&s.shown!=s.n)rc=-6;
#endif
timing: elapsed=now()-s.start;
finish:
    load_end(&load);
    affinity_opened();
    fprintf(out,"CASE w=%u h=%u input_fps=%u frames=%u target_kbps=%u profile=%u threads=%u frame=%u affinity_policy=%u buffers=%u preload=%u display=%u active_thread_type=%u submitted=%u decoded=%u shown=%u rc=%d decode_us=%llu upload_us=%llu present_us=%llu input_us=%llu preload_us=%llu elapsed_us=%llu first_output_packets=%u first_output_us=%llu bytes=%llu checksum=%016llx",
        w,h,fps,frames,bitrate,profile,p->threads,p->frame,p->pin,p->buffers,p->preload,p->display,s.active,s.submitted,s.decoded,s.shown,rc,
        (unsigned long long)s.dec,(unsigned long long)s.upload,(unsigned long long)s.present,(unsigned long long)s.io,(unsigned long long)s.preload_us,(unsigned long long)elapsed,s.first_output,(unsigned long long)s.first_us,(unsigned long long)s.bytes,(unsigned long long)s.hash);
#ifdef __vita__
    fprintf(out," arm_mhz=%d bus_mhz=%d gpu_mhz=%d xbar_mhz=%d",scePowerGetArmClockFrequency(),scePowerGetBusClockFrequency(),scePowerGetGpuClockFrequency(),scePowerGetGpuXbarClockFrequency());
#endif
    if(s.lat_n)qsort(s.latency,s.lat_n,sizeof(s.latency[0]),cmp_u64);
    fprintf(out," async=%u queue_peak=%u producer_wait_us=%llu consumer_wait_us=%llu hash_us=%llu first_present_us=%llu latency_samples=%u service_p50_us=%llu service_p95_us=%llu service_p99_us=%llu service_max_us=%llu",p->async,s.queue_peak,(unsigned long long)s.producer_wait,(unsigned long long)s.consumer_wait,(unsigned long long)s.hash_us,(unsigned long long)s.first_present_us,s.lat_n,(unsigned long long)percentile(&s,50),(unsigned long long)percentile(&s,95),(unsigned long long)percentile(&s,99),(unsigned long long)percentile(&s,100));
    if(s.end_n)qsort(s.end_to_end,s.end_n,sizeof(s.end_to_end[0]),cmp_u64);
    fprintf(out," verify=%u paced=%u texture_w=%u texture_h=%u reduce=%u no_clear=%u neon=%d scale_us=%llu nominal_upload_bytes=%llu pace_wait_us=%llu submit_late=%u arrival_late_max_us=%llu service_over_frame=%u arrival_late_frames=%u arrival_samples=%u arrival_p95_us=%llu arrival_max_us=%llu",p->verify,p->pace,s.tw,s.th,p->reduce,p->no_clear,!!(av_get_cpu_flags()&AV_CPU_FLAG_NEON),(unsigned long long)s.scale_us,(unsigned long long)s.upload_bytes,(unsigned long long)s.wait_us,s.submit_late,(unsigned long long)s.arrival_late_max,s.over_budget,s.late_frames,s.end_n,(unsigned long long)(s.end_n?s.end_to_end[(s.end_n*95+99)/100-1]:0),(unsigned long long)(s.end_n?s.end_to_end[s.end_n-1]:0));
    if(s.gap_n)qsort(s.gaps,s.gap_n,sizeof(s.gaps[0]),cmp_u64);
    fprintf(out," vsync=%u jitter=%u synthetic_load=%u load_ops=%llu cadence_samples=%u cadence_p95_us=%llu cadence_p99_us=%llu cadence_max_us=%llu cadence_late=%u output_millifps=%llu",p->vsync,p->jitter,p->load,(unsigned long long)load.ops,s.gap_n,(unsigned long long)(s.gap_n?s.gaps[(s.gap_n*95+99)/100-1]:0),(unsigned long long)(s.gap_n?s.gaps[(s.gap_n*99+99)/100-1]:0),(unsigned long long)(s.gap_n?s.gaps[s.gap_n-1]:0),s.gap_late,(unsigned long long)(elapsed?(uint64_t)s.decoded*1000000000u/elapsed:0));
    fprintf(out," buffered_io=%u hud_us=%llu",p->buffered,(unsigned long long)s.hud_us);
    fputc('\n',out);affinity_report(out);fflush(out);
    dispose(&s);checkpoint("cleanup.cpu_flags");av_force_cpu_flags(cpu_flags);if(f)fclose(f);free(readbuf);memory_snapshot("after_case");done++;
    if(rc==-20)skipped++;else if(rc<0)failed++;
    unsigned rate=elapsed?(unsigned)((uint64_t)s.decoded*1000000u/elapsed):0;
    snprintf(last,sizeof(last),"%s %u FPS - %u ERRORS",rc==0?"PASS":rc==-20?"SKIP":"FAIL",rate,failed);return rc;
}
static int selected(const LabCase *c,int mode){(void)c;(void)mode;return 1;}
static int host_selected(const LabCase *c){
    /* Both reference clips, long preload throughput and buffered storage. */
    return c->family==0 || c->profile==0 || c->profile==5;
}
static void stress(const char *root,const char *state_path,int mode){
    unsigned char states[PV_JOURNAL_N]={0};unsigned restored=0,quarantine=0;
    static LabCase cases[PV_JOURNAL_N];
    unsigned count=lab_matrix(cases,PV_JOURNAL_N);
    if(count!=PV_JOURNAL_N){fprintf(out,"MATRIX_ERROR count=%u\n",count);failed++;return;}
    if(state_path){
        if(pv_journal_load(state_path,states)<0){fprintf(out,"JOURNAL_READ_ERROR\n");failed++;return;}
        for(unsigned id=0;id<count;id++){
            if(states[id]=='B'){
                if(pv_journal_write(state_path,id,'Q')<0){failed++;return;}
                states[id]='Q';fprintf(out,"RECOVERY_QUARANTINE id=%u\n",id);
            }
            restored+=states[id]=='D';quarantine+=states[id]=='Q';
        }
        completed_before=restored;quarantined_before=quarantine;
        fprintf(out,"RESUME completed=%u quarantined=%u mode=%d\n",restored,quarantine,mode);fflush(out);
    }
    total=0;
    for(unsigned id=0;id<count;id++)if(state_path?(selected(&cases[id],mode)&&(mode==5?states[id]=='Q':states[id]==0)):host_selected(&cases[id]))total++;
    for(unsigned id=0;id<count&&!stopped();id++){
        const LabCase *c=&cases[id];char path[256];
        if(state_path?(!selected(c,mode)||(mode==5?states[id]!='Q':states[id]!=0)):!host_selected(c))continue;
        if(state_path&&pv_journal_write(state_path,id,'B')<0){fprintf(out,"JOURNAL_WRITE_ERROR id=%u\n",id);failed++;return;}
        snprintf(path,sizeof(path),"%s/%s-%ux%u-%u-%u.pvf",root,c->fixture,c->w,c->h,c->fps,c->kbps);
        fprintf(out,"CASE_ID id=%u family=%u fixture=%s repeat=%u clock=%u profile=%u\n",id,c->family,c->fixture,c->repeat,c->clock,c->profile);fflush(out);
        int rc=0;
#ifdef __vita__
        __atomic_store_n(&watch_case,id,__ATOMIC_RELEASE);pulse();__atomic_store_n(&watch_active,1,__ATOMIC_RELEASE);
        if(c->clock){
            int want[4];lab_clock(c->clock,want);want[3]=original_clocks[3];rc=clocks_set(want);
        }
#endif
        if(rc==0)rc=run(path,c->w,c->h,c->fps,c->frames,c->kbps,c->profile);
        else{done++;skipped++;fprintf(out,"CLOCK_SKIP id=%u rc=%d\n",id,rc);}
#ifdef __vita__
        if(clocks_restore()<0){
            fprintf(out,"CLOCK_RESTORE_FAILED id=%u stop=1\n",id);fflush(out);
            failed++;__atomic_store_n(&watch_active,0,__ATOMIC_RELEASE);return;
        }
        __atomic_store_n(&watch_active,0,__ATOMIC_RELEASE);
#endif
        if(state_path&&pv_journal_write(state_path,id,rc==0?'D':rc==-20||cancelled?'S':'Q')<0){fprintf(out,"JOURNAL_WRITE_ERROR id=%u\n",id);failed++;return;}
        fprintf(out,"CASE_COMMIT id=%u rc=%d\n",id,rc);fflush(out);
    }
}
#ifdef __vita__
static int gpu_init(void){
    checkpoint("gpu.sdl_init");SDL_SetMainReady();SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(SDL_Init(SDL_INIT_VIDEO)<0)return -1;
    checkpoint("gpu.window");win=SDL_CreateWindow("HEVC 720p60 Focus",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,960,544,SDL_WINDOW_SHOWN);if(!win)return -1;
    for(int i=0;i<SDL_GetNumRenderDrivers();i++){SDL_RendererInfo x={0};if(SDL_GetRenderDriverInfo(i,&x)==0&&x.name&&!strcmp(x.name,"VITA gxm"))driver_index=i;}
    SDL_DisableScreenSaver();
    return renderer_mode(0);

}
#endif
int main(int argc,char **argv){
    av_log_set_level(AV_LOG_QUIET);cpu_flags=av_get_cpu_flags();
#ifdef __vita__
    (void)argc;(void)argv;out=fopen("ux0:data/VitaPlus-HEVC-720p60-Focus.log","a");if(!out)return 1;
    clocks_read(original_clocks);orig_gpu=original_clocks[2];
    fprintf(out,"PVHEVCFOCUS schema=1 cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",scePowerGetArmClockFrequency(),orig_gpu,scePowerGetBusClockFrequency());fflush(out);
    psvDebugScreenInit();psvDebugScreenPrintf("VitaPlus HEVC 720p60 Focus\n8 targeted cases - 720p60 2 Mbps\nX or Triangle: Start / resume\nL: Retry quarantined only\nCircle: Exit\nKeep existing 500/222/222 clocks if configured.\n");
    int mode=0;
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);
        if(p.buttons&SCE_CTRL_CIRCLE){fclose(out);return 0;}
        if(p.buttons&SCE_CTRL_LTRIGGER){mode=5;break;}
        if(p.buttons&(SCE_CTRL_CROSS|SCE_CTRL_TRIANGLE))break;
        sceKernelDelayThread(20000);
    }
    fprintf(out,"CPU_FLAGS flags=%x neon=%d\n",av_get_cpu_flags(),!!(av_get_cpu_flags()&AV_CPU_FLAG_NEON));
    checkpoint("core3.probe");int available=probe_fourth(out);
    psvDebugScreenPrintf("CPU3: %s\n",available?"AVAILABLE":"UNAVAILABLE - 4-core cases skipped");
    if(gpu_init()<0){fprintf(out,"GPU unavailable: %s\n",SDL_GetError());fflush(out);if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();renderer=NULL;win=NULL;psvDebugScreenInit();}
    watchdog_start();
    stress("app0:fixtures","ux0:data/VitaPlus-HEVC-720p60-Focus.state",mode);
    (void)clocks_restore();
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=%d\n",done,total,failed,skipped,stopped());fflush(out);
    snprintf(current,sizeof(current),"%s %u / %u",cancelled?"STOPPED":"COMPLETE",done,total);snprintf(last,sizeof(last),"%u FAIL - %u SKIP",failed,skipped);
    if(renderer)dashboard(renderer,done,total,current,last,"LOG IN UX0 DATA - CIRCLE EXITS");else psvDebugScreenPrintf("\n%s\n%s\n",current,last);
    fclose(out);if(!cancelled)while(!stopped())sceKernelDelayThread(20000);
    pool_clear();if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();return failed?1:0;
#else
    if(argc!=2)return 2;out=stdout;stress(argv[1],NULL,0);
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=0\n",done,total,failed,skipped);return failed?1:0;
#endif
}

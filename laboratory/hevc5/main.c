// SPDX-License-Identifier: AGPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <libavutil/cpu.h>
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
#else
#include <time.h>
#endif
#include "../hevc4/affinity.h"
#include "ui.h"
typedef struct {const char *name;unsigned threads,frame,pin,buffers,preload,display,async;} Profile;
static const Profile profiles[]={
 {"3 CORE BASE",3,1,0,2,0,1,0},{"4 CORE BASE",4,1,2,2,0,1,0},
 {"4 CORE RAM",4,1,2,2,1,1,0},{"4 CORE PIPE 2",4,1,2,2,1,1,1},
 {"4 CORE PIPE 3",4,1,2,3,1,1,1},{"3 CORE PIPE 2",3,1,0,2,1,1,1},
 {"4 CORE PIPE IO",4,1,2,2,0,1,1},{"4 CORE SLICE PIPE",4,0,2,2,1,1,1}
};
static FILE *out;
static unsigned done,total,failed,skipped;
static char current[64],last[80]="READY";
#ifdef __vita__
static SDL_Window *win;static SDL_Renderer *renderer;
static int orig_gpu;
#endif
static void checkpoint(const char *stage){fprintf(out,"STAGE %s\n",stage);fflush(out);}
static int stopped(void){
#ifdef __vita__
    SDL_Event e;while(SDL_PollEvent(&e)){}
    SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return !!(p.buttons&SCE_CTRL_CIRCLE);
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
static void progress(void){
#ifdef __vita__
    if(renderer){dashboard(renderer,done,total,current,last,"CIRCLE CANCELS - LOG SAVED");sceKernelDelayThread(160000);}
    else psvDebugScreenPrintf("%u/%u %s %s\n",done,total,current,last);
#endif
}
static int u32(FILE *f,unsigned *v){unsigned char b[4];if(fread(b,1,4,f)!=4)return -1;*v=(unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);return 0;}
static enum AVPixelFormat pixfmt(AVCodecContext *ctx,const enum AVPixelFormat *f){(void)ctx;for(;*f!=AV_PIX_FMT_NONE;f++)if(*f==AV_PIX_FMT_YUV420P)return *f;return AV_PIX_FMT_NONE;}
typedef struct {
    const Profile *p;AVCodecContext *ctx;AVPacket *pkt;AVFrame *frame;AVPacket **cached;
    unsigned w,h,n,submitted,decoded,shown,active,first_output;
    uint64_t dec,upload,present,io,hash,start,first_us,preload_us,bytes,hash_us,first_present_us,producer_wait,consumer_wait;
    uint64_t submitted_at[240],latency[240]; unsigned lat_n,queue_peak;
    pthread_mutex_t lock; pthread_cond_t readable,writable; AVFrame *queue[3]; unsigned head,count; int finished,producer_rc,abort; FILE *input;
#ifdef __vita__
    SDL_Texture *tex[3];
#endif
} Case;
static void dispose(Case *s){
#ifdef __vita__
    for(int i=0;i<3;i++)if(s->tex[i])SDL_DestroyTexture(s->tex[i]);
#endif
    av_frame_free(&s->frame);av_packet_free(&s->pkt);avcodec_free_context(&s->ctx);
    if(s->cached){for(unsigned i=0;i<s->n;i++)av_packet_free(&s->cached[i]);free(s->cached);}
    affinity_end();
}
static int read_packet(FILE *f,AVPacket *pkt,unsigned idx,uint64_t *bytes){
    unsigned n;av_packet_unref(pkt);
    if(u32(f,&n)||!n||n>2u*1024u*1024u||*bytes+n>32u*1024u*1024u||av_new_packet(pkt,(int)n)<0||fread(pkt->data,1,n,f)!=n)return -3;
    PvHevcNal nal;if(!pv_hevc_annexb(pkt->data,n,&nal)||!nal.vcl)return -4;
    pkt->pts=idx;pkt->dts=idx;*bytes+=n;return 0;
}
static int init(Case *s){
    const AVCodec *c=avcodec_find_decoder(AV_CODEC_ID_HEVC);if(!c)return -10;
    s->ctx=avcodec_alloc_context3(c);s->pkt=av_packet_alloc();s->frame=av_frame_alloc();
    if(!s->ctx||!s->pkt||!s->frame)return -11;
    s->ctx->width=s->w;s->ctx->height=s->h;s->ctx->max_pixels=1280LL*736;s->ctx->thread_count=s->p->threads;
    s->ctx->thread_type=s->p->frame?FF_THREAD_FRAME:FF_THREAD_SLICE;
    if(!s->p->frame)s->ctx->flags|=AV_CODEC_FLAG_LOW_DELAY;
    s->ctx->get_format=pixfmt;s->ctx->err_recognition=AV_EF_EXPLODE;
    int rc=avcodec_open2(s->ctx,c,NULL);affinity_opened();if(rc<0)return rc;
    s->active=s->ctx->active_thread_type;
#ifdef __vita__
    if(s->p->display){
        if(!renderer)return -20;
        for(unsigned i=0;i<s->p->buffers;i++){
            s->tex[i]=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_IYUV,SDL_TEXTUREACCESS_STREAMING,s->w,s->h);
            if(!s->tex[i])return -21;
            SDL_SetTextureBlendMode(s->tex[i],SDL_BLENDMODE_NONE);
        }
    }
#endif
    return 0;
}
static int render_frame(Case *s,AVFrame *f){
#ifdef __vita__
    if(s->p->display){
        SDL_Texture *tex=s->tex[s->shown%s->p->buffers];
        if(s->shown==0)checkpoint("first_upload");
        uint64_t t=now();
        int rc=SDL_UpdateYUVTexture(tex,NULL,f->data[0],f->linesize[0],f->data[1],f->linesize[1],f->data[2],f->linesize[2]);
        s->upload+=now()-t;if(rc<0)return -22;
        if(s->shown==0)checkpoint("first_present");
        t=now();if(SDL_RenderClear(renderer)<0||SDL_RenderCopy(renderer,tex,NULL,NULL)<0)return -23;
        SDL_RenderPresent(renderer);s->present+=now()-t;s->shown++;
        if(s->shown==1)checkpoint("first_present_ok");
    }
#endif
    uint64_t t_done=now();
    if(!s->first_present_us)s->first_present_us=t_done-s->start;
    if(f->pts>=0&&f->pts<(int64_t)s->n&&s->lat_n<240&&s->submitted_at[f->pts])s->latency[s->lat_n++]=t_done-s->submitted_at[f->pts];
    return 0;
}
static int output(Case *s){
    AVFrame *f=s->frame; uint64_t hash_start=now();
    if(f->width!=(int)s->w||f->height!=(int)s->h||f->format!=AV_PIX_FMT_YUV420P||f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT))return -14;
    for(unsigned i=0;i<3;i++){unsigned w=i?s->w/2:s->w,h=i?s->h/2:s->h;
        if(!f->data[i]||f->linesize[i]<(int)w)return -14;
        for(unsigned y=0;y<h;y+=17)for(unsigned x=0;x<w;x+=19)s->hash=s->hash*1099511628211ULL^f->data[i][(size_t)y*f->linesize[i]+x];}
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
        if((!s->p->async&&stopped())||__atomic_load_n(&s->abort,__ATOMIC_ACQUIRE)||now()-s->start>120000000u)return -2;
        uint64_t t=now();AVPacket *pkt=s->cached?s->cached[i]:s->pkt;
        if(!s->cached){rc=read_packet(f,pkt,i,&s->bytes);if(rc<0)return rc;}s->io+=now()-t;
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
    if(pthread_create(&worker,NULL,produce,s)){rc=-31;goto cleanup;}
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
    pthread_join(worker,NULL);
cleanup:
    for(unsigned i=0;i<3;i++)av_frame_free(&s->queue[i]);
    pthread_cond_destroy(&s->writable);pthread_cond_destroy(&s->readable);pthread_mutex_destroy(&s->lock);return rc;
}
static int cmp_u64(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static uint64_t percentile(Case *s,unsigned pct){return s->lat_n?s->latency[(s->lat_n*pct+99)/100-1]:0;}
static int run(const char *path,unsigned w,unsigned h,unsigned fps,unsigned frames,unsigned bitrate,unsigned profile){
    const Profile *p=&profiles[profile];Case s={.p=p,.w=w,.h=h};FILE *f=NULL;unsigned fw,fh;int rc=-1;uint64_t elapsed=0;
    snprintf(current,sizeof(current),"%uP %uFPS %s",h,fps,p->name);progress();
    fprintf(out,"BEGIN w=%u h=%u fps=%u frames=%u target_kbps=%u profile=%u\n",w,h,fps,frames,bitrate,profile);fflush(out);
    rc=affinity_begin(p->pin);if(rc<0)goto finish;
    f=fopen(path,"rb");if(!f||u32(f,&s.n)||u32(f,&fw)||u32(f,&fh)||fw!=w||fh!=h||s.n!=frames||s.n>240){rc=-3;goto finish;}s.input=f;
    rc=init(&s);if(rc<0)goto finish;
    checkpoint("decoder_ready");
    if(p->preload){
        uint64_t t=now();s.cached=calloc(s.n,sizeof(*s.cached));if(!s.cached){rc=-12;goto finish;}
        for(unsigned i=0;i<s.n;i++){s.cached[i]=av_packet_alloc();if(!s.cached[i]){rc=-12;goto finish;}rc=read_packet(f,s.cached[i],i,&s.bytes);if(rc<0)goto finish;}
        s.preload_us=now()-t;
    }
    s.start=now();
    rc=p->async?pipeline(&s):decode_loop(&s);
    if(rc<0)goto timing;
    rc=s.decoded==s.n&&fgetc(f)==EOF?0:-5;
    if(rc==0&&!affinity_valid(p->frame?p->threads:p->threads-1))rc=-24;
#ifdef __vita__
    if(rc==0&&p->display&&s.shown!=s.n)rc=-6;
#endif
timing: elapsed=now()-s.start;
finish:
    affinity_opened();
    fprintf(out,"CASE w=%u h=%u input_fps=%u frames=%u target_kbps=%u profile=%u threads=%u frame=%u affinity_policy=%u buffers=%u preload=%u display=%u active_thread_type=%u submitted=%u decoded=%u shown=%u rc=%d decode_us=%llu upload_us=%llu present_us=%llu input_us=%llu preload_us=%llu elapsed_us=%llu first_output_packets=%u first_output_us=%llu bytes=%llu checksum=%016llx",
        w,h,fps,frames,bitrate,profile,p->threads,p->frame,p->pin,p->buffers,p->preload,p->display,s.active,s.submitted,s.decoded,s.shown,rc,
        (unsigned long long)s.dec,(unsigned long long)s.upload,(unsigned long long)s.present,(unsigned long long)s.io,(unsigned long long)s.preload_us,(unsigned long long)elapsed,s.first_output,(unsigned long long)s.first_us,(unsigned long long)s.bytes,(unsigned long long)s.hash);
#ifdef __vita__
    fprintf(out," gpu_mhz=%d",scePowerGetGpuClockFrequency());
#endif
    qsort(s.latency,s.lat_n,sizeof(s.latency[0]),cmp_u64);
    fprintf(out," async=%u queue_peak=%u producer_wait_us=%llu consumer_wait_us=%llu hash_us=%llu first_present_us=%llu latency_samples=%u service_p50_us=%llu service_p95_us=%llu service_p99_us=%llu service_max_us=%llu",p->async,s.queue_peak,(unsigned long long)s.producer_wait,(unsigned long long)s.consumer_wait,(unsigned long long)s.hash_us,(unsigned long long)s.first_present_us,s.lat_n,(unsigned long long)percentile(&s,50),(unsigned long long)percentile(&s,95),(unsigned long long)percentile(&s,99),(unsigned long long)percentile(&s,100));
    fputc('\n',out);affinity_report(out);fflush(out);
    dispose(&s);if(f)fclose(f);done++;
    if(rc==-20)skipped++;else if(rc<0)failed++;
    unsigned rate=elapsed?(unsigned)((uint64_t)s.decoded*1000000u/elapsed):0;
    snprintf(last,sizeof(last),"%s %u FPS - %u ERRORS",rc==0?"PASS":rc==-20?"SKIP":"FAIL",rate,failed);return rc;
}
static void stress(const char *root){
    const unsigned sizes[][3]={{854,480,60},{960,540,60},{1280,720,60},{960,540,30},{1280,720,30}};
    const unsigned bits[]={2000,3000,5000};
    for(unsigned i=0;i<5&&!stopped();i++)for(unsigned k=0;k<3&&!stopped();k++){
        unsigned w=sizes[i][0],h=sizes[i][1],fps=sizes[i][2];char path[256];
        snprintf(path,sizeof(path),"%s/stress-%ux%u-%u-%u.pvf",root,w,h,fps,bits[k]);
        for(unsigned p=0;p<8&&!stopped();p++)run(path,w,h,fps,fps*4,bits[k],p);
    }
}
#ifdef __vita__
static int gpu_init(void){
    checkpoint("gpu.sdl_init");SDL_SetMainReady();SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(SDL_Init(SDL_INIT_VIDEO)<0)return -1;
    checkpoint("gpu.window");win=SDL_CreateWindow("HEVC Lab 5",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,960,544,SDL_WINDOW_SHOWN);if(!win)return -1;
    int driver=-1;for(int i=0;i<SDL_GetNumRenderDrivers();i++){SDL_RendererInfo x={0};if(SDL_GetRenderDriverInfo(i,&x)==0&&x.name&&!strcmp(x.name,"VITA gxm"))driver=i;}
    if(driver<0)return -1;checkpoint("gpu.gxm_create");renderer=SDL_CreateRenderer(win,driver,SDL_RENDERER_ACCELERATED);if(!renderer)return -1;
    SDL_RendererInfo x={0};int yuv=0;if(SDL_GetRendererInfo(renderer,&x)==0&&(x.flags&SDL_RENDERER_ACCELERATED))for(unsigned i=0;i<x.num_texture_formats;i++)if(x.texture_formats[i]==SDL_PIXELFORMAT_IYUV)yuv=1;
    fprintf(out,"RENDERER name=%s native_iyuv=%d\n",x.name?x.name:"unknown",yuv);fflush(out);
    if(!yuv){SDL_DestroyRenderer(renderer);renderer=NULL;return -1;}return 0;
}
#endif
int main(int argc,char **argv){
    av_log_set_level(AV_LOG_QUIET);
#ifdef __vita__
    (void)argc;(void)argv;out=fopen("ux0:data/VitaPlus-HEVC-Lab5.log","w");if(!out)return 1;
    orig_gpu=scePowerGetGpuClockFrequency();
    fprintf(out,"PVHEVC5 schema=1 cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",scePowerGetArmClockFrequency(),orig_gpu,scePowerGetBusClockFrequency());fflush(out);
    psvDebugScreenInit();psvDebugScreenPrintf("VitaPlus HEVC Lab 5\nCPU3 / RAM / PIPELINE TEST\nX: Start full benchmark\nCIRCLE: Exit\n");
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE){fclose(out);return 0;}if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    total=120;
    fprintf(out,"CPU_FLAGS flags=%x neon=%d\n",av_get_cpu_flags(),!!(av_get_cpu_flags()&AV_CPU_FLAG_NEON));
    checkpoint("core3.probe");int available=probe_fourth(out);
    psvDebugScreenPrintf("CPU3: %s\n",available?"AVAILABLE":"UNAVAILABLE - 4-core cases skipped");
    if(gpu_init()<0){fprintf(out,"GPU unavailable: %s\n",SDL_GetError());fflush(out);if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();renderer=NULL;win=NULL;psvDebugScreenInit();}
    stress("app0:fixtures");
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=%d\n",done,total,failed,skipped,stopped());fflush(out);
    snprintf(current,sizeof(current),"COMPLETE %u / %u",done,total);snprintf(last,sizeof(last),"%u FAIL - %u SKIP",failed,skipped);
    if(renderer)dashboard(renderer,done,total,current,last,"LOG SAVED - CIRCLE EXITS");else psvDebugScreenPrintf("\n%s\n%s\n",current,last);
    fclose(out);while(!stopped())sceKernelDelayThread(20000);
    if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();return failed?1:0;
#else
    if(argc!=2)return 2;out=stdout;total=120;stress(argv[1]);
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=0\n",done,total,failed,skipped);return failed?1:0;
#endif
}

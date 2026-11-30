// SPDX-License-Identifier: AGPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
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
#include "affinity.h"
#include "ui.h"
typedef struct {const char *name;unsigned threads,frame,pin,buffers,preload,display;} Profile;
static const Profile profiles[]={
 {"SLICE 2",2,0,0,2,0,1},{"SLICE 3",3,0,0,2,0,1},
 {"FRAME 2",2,1,0,2,0,1},{"FRAME 3",3,1,0,2,0,1},
 {"FRAME 3 TRIPLE",3,1,0,3,0,1},{"FRAME 3 PIN",3,1,1,3,0,1},
 {"SLICE 3 PIN",3,0,1,3,0,1},{"FRAME 3 PRELOAD",3,1,0,3,1,1},
 {"SLICE DECODE",3,0,0,0,0,0},{"FRAME DECODE",3,1,0,0,0,0}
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
    uint64_t dec,upload,present,io,hash,start,first_us,preload_us,bytes;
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
static int output(Case *s){
    AVFrame *f=s->frame;
    if(f->width!=(int)s->w||f->height!=(int)s->h||f->format!=AV_PIX_FMT_YUV420P||f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT))return -14;
    for(unsigned i=0;i<3;i++){unsigned w=i?s->w/2:s->w,h=i?s->h/2:s->h;
        if(!f->data[i]||f->linesize[i]<(int)w)return -14;
        for(unsigned y=0;y<h;y+=17)for(unsigned x=0;x<w;x+=19)s->hash=s->hash*1099511628211ULL^f->data[i][(size_t)y*f->linesize[i]+x];}
    s->decoded++;
    if(s->decoded==1){s->first_output=s->submitted;s->first_us=now()-s->start;}
#ifdef __vita__
    if(s->p->display){
        SDL_Texture *tex=s->tex[(s->decoded-1)%s->p->buffers];
        if(s->decoded==1)checkpoint("first_upload");
        uint64_t t=now();
        int rc=SDL_UpdateYUVTexture(tex,NULL,f->data[0],f->linesize[0],f->data[1],f->linesize[1],f->data[2],f->linesize[2]);
        s->upload+=now()-t;if(rc<0)return -22;
        if(s->decoded==1)checkpoint("first_present");
        t=now();if(SDL_RenderClear(renderer)<0||SDL_RenderCopy(renderer,tex,NULL,NULL)<0)return -23;
        SDL_RenderPresent(renderer);s->present+=now()-t;s->shown++;
        if(s->shown==1)checkpoint("first_present_ok");
    }
#endif
    return 0;
}
static int receive(Case *s,int final){
    for(;;){uint64_t t=now();int rc=avcodec_receive_frame(s->ctx,s->frame);s->dec+=now()-t;
        if(rc==AVERROR_EOF)return final?0:-17;
        if(rc==AVERROR(EAGAIN))return final?-18:0;
        if(rc<0)return rc;
        rc=output(s);av_frame_unref(s->frame);if(rc<0)return rc;
    }
}
static int run(const char *path,unsigned w,unsigned h,unsigned fps,unsigned frames,unsigned bitrate,unsigned profile){
    const Profile *p=&profiles[profile];Case s={.p=p,.w=w,.h=h};FILE *f=NULL;unsigned fw,fh;int rc=-1;uint64_t elapsed=0;
    snprintf(current,sizeof(current),"%uP %uFPS %s",h,fps,p->name);progress();
    fprintf(out,"BEGIN w=%u h=%u fps=%u frames=%u target_kbps=%u profile=%u\n",w,h,fps,frames,bitrate,profile);fflush(out);
    affinity_begin(p->pin);
    f=fopen(path,"rb");if(!f||u32(f,&s.n)||u32(f,&fw)||u32(f,&fh)||fw!=w||fh!=h||s.n!=frames||s.n>240)goto finish;
    rc=init(&s);if(rc<0)goto finish;
    checkpoint("decoder_ready");
    if(p->preload){
        uint64_t t=now();s.cached=calloc(s.n,sizeof(*s.cached));if(!s.cached){rc=-12;goto finish;}
        for(unsigned i=0;i<s.n;i++){s.cached[i]=av_packet_alloc();if(!s.cached[i]){rc=-12;goto finish;}rc=read_packet(f,s.cached[i],i,&s.bytes);if(rc<0)goto finish;}
        s.preload_us=now()-t;
    }
    s.start=now();
    for(unsigned i=0;i<s.n;i++){
        if(stopped()||now()-s.start>120000000u){rc=-2;goto timing;}
        uint64_t t=now();AVPacket *pkt=s.cached?s.cached[i]:s.pkt;
        if(!s.cached){rc=read_packet(f,pkt,i,&s.bytes);if(rc<0)goto timing;}s.io+=now()-t;
        t=now();rc=avcodec_send_packet(s.ctx,pkt);s.dec+=now()-t;
        if(!s.cached)av_packet_unref(pkt);if(rc<0)goto timing;s.submitted++;
        rc=receive(&s,0);if(rc<0)goto timing;
    }
    {uint64_t t=now();rc=avcodec_send_packet(s.ctx,NULL);s.dec+=now()-t;}
    if(rc<0)goto timing;rc=receive(&s,1);if(rc<0)goto timing;
    rc=s.decoded==s.n&&fgetc(f)==EOF?0:-5;
#ifdef __vita__
    if(rc==0&&p->display&&s.shown!=s.n)rc=-6;
#endif
timing: elapsed=now()-s.start;
finish:
    affinity_opened();
    fprintf(out,"CASE w=%u h=%u input_fps=%u frames=%u target_kbps=%u profile=%u threads=%u frame=%u pinned=%u buffers=%u preload=%u display=%u active_thread_type=%u submitted=%u decoded=%u shown=%u rc=%d decode_us=%llu upload_us=%llu present_us=%llu input_us=%llu preload_us=%llu elapsed_us=%llu first_output_packets=%u first_output_us=%llu bytes=%llu checksum=%016llx",
        w,h,fps,frames,bitrate,profile,p->threads,p->frame,p->pin,p->buffers,p->preload,p->display,s.active,s.submitted,s.decoded,s.shown,rc,
        (unsigned long long)s.dec,(unsigned long long)s.upload,(unsigned long long)s.present,(unsigned long long)s.io,(unsigned long long)s.preload_us,(unsigned long long)elapsed,s.first_output,(unsigned long long)s.first_us,(unsigned long long)s.bytes,(unsigned long long)s.hash);
#ifdef __vita__
    fprintf(out," gpu_mhz=%d",scePowerGetGpuClockFrequency());
#endif
    fputc('\n',out);affinity_report(out);fflush(out);
    dispose(&s);if(f)fclose(f);done++;
    if(rc==-20)skipped++;else if(rc<0)failed++;
    unsigned rate=elapsed?(unsigned)((uint64_t)s.decoded*1000000u/elapsed):0;
    snprintf(last,sizeof(last),"%s %u FPS - %u ERRORS",rc==0?"PASS":rc==-20?"SKIP":"FAIL",rate,failed);return rc;
}
static void standard(const char *root){
    const unsigned sizes[][2]={{640,360},{854,480},{960,540},{1280,720}};
    for(unsigned i=0;i<4&&!stopped();i++)for(unsigned fps=30;fps<=60&&!stopped();fps+=30){
        unsigned w=sizes[i][0],h=sizes[i][1];char path[256];snprintf(path,sizeof(path),"%s/hevc-%ux%u-%u.pvf",root,w,h,fps);
        for(unsigned p=0;p<10&&!stopped();p++)run(path,w,h,fps,fps,0,p);
    }
}
static void stress(const char *root){
    const unsigned sizes[][2]={{854,480},{960,540},{1280,720},{1280,720}};
    const unsigned bits[]={2000,5000,10000},profiles_test[]={1,4,7};
    for(unsigned i=0;i<4&&!stopped();i++)for(unsigned k=0;k<3&&!stopped();k++){
        unsigned w=sizes[i][0],h=sizes[i][1],fps=i==3?60:30;char path[256];
        snprintf(path,sizeof(path),"%s/stress-%ux%u-%u-%u.pvf",root,w,h,fps,bits[k]);
        for(unsigned j=0;j<3&&!stopped();j++)run(path,w,h,fps,fps*4,bits[k],profiles_test[j]);
    }
}
#ifdef __vita__
static int gpu_init(void){
    checkpoint("gpu.sdl_init");SDL_SetMainReady();SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(SDL_Init(SDL_INIT_VIDEO)<0)return -1;
    checkpoint("gpu.window");win=SDL_CreateWindow("HEVC Lab 3",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,960,544,SDL_WINDOW_SHOWN);if(!win)return -1;
    int driver=-1;for(int i=0;i<SDL_GetNumRenderDrivers();i++){SDL_RendererInfo x={0};if(SDL_GetRenderDriverInfo(i,&x)==0&&x.name&&!strcmp(x.name,"VITA gxm"))driver=i;}
    if(driver<0)return -1;checkpoint("gpu.gxm_create");renderer=SDL_CreateRenderer(win,driver,SDL_RENDERER_ACCELERATED);if(!renderer)return -1;
    SDL_RendererInfo x={0};int yuv=0;if(SDL_GetRendererInfo(renderer,&x)==0&&(x.flags&SDL_RENDERER_ACCELERATED))for(unsigned i=0;i<x.num_texture_formats;i++)if(x.texture_formats[i]==SDL_PIXELFORMAT_IYUV)yuv=1;
    fprintf(out,"RENDERER name=%s native_iyuv=%d\n",x.name?x.name:"unknown",yuv);fflush(out);
    if(!yuv){SDL_DestroyRenderer(renderer);renderer=NULL;return -1;}return 0;
}
static void sweep(const char *root){
    const int mhz[]={166,222};unsigned p[]={1,4};
    if(orig_gpu<=0){fprintf(out,"CLOCK skipped original frequency unavailable\n");return;}
    for(unsigned c=0;c<2&&!stopped();c++){
        int rc=scePowerSetGpuClockFrequency(mhz[c]);int actual=scePowerGetGpuClockFrequency();
        fprintf(out,"CLOCK requested=%d actual=%d rc=%d\n",mhz[c],actual,rc);fflush(out);
        if(rc<0||actual!=mhz[c]){skipped+=8;done+=8;continue;}
        for(unsigned h=540;h<=720&&!stopped();h+=180)for(unsigned fps=30;fps<=60&&!stopped();fps+=30){
            unsigned w=h==540?960:1280;char path[256];snprintf(path,sizeof(path),"%s/hevc-%ux%u-%u.pvf",root,w,h,fps);
            for(unsigned j=0;j<2&&!stopped();j++)run(path,w,h,fps,fps,0,p[j]);
        }
    }
    int rc=scePowerSetGpuClockFrequency(orig_gpu);fprintf(out,"CLOCK restore=%d actual=%d rc=%d\n",orig_gpu,scePowerGetGpuClockFrequency(),rc);fflush(out);
}
#endif
int main(int argc,char **argv){
    av_log_set_level(AV_LOG_QUIET);
#ifdef __vita__
    (void)argc;(void)argv;out=fopen("ux0:data/VitaPlus-HEVC-Lab3.log","w");if(!out)return 1;
    orig_gpu=scePowerGetGpuClockFrequency();
    fprintf(out,"PVHEVC3 schema=1 cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",scePowerGetArmClockFrequency(),orig_gpu,scePowerGetBusClockFrequency());fflush(out);
    psvDebugScreenInit();psvDebugScreenPrintf("VitaPlus HEVC Lab 3\nX: Start standard and stress tests\nSQUARE: Include GPU clock comparison\nCIRCLE: Exit\n");
    int clocks=0;
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE){fclose(out);return 0;}if(p.buttons&SCE_CTRL_SQUARE){clocks=1;break;}if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    total=116+(clocks?16:0);
    if(gpu_init()<0){fprintf(out,"GPU unavailable: %s\n",SDL_GetError());fflush(out);if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();renderer=NULL;win=NULL;psvDebugScreenInit();}
    standard("app0:fixtures");stress("app0:fixtures");if(clocks&&!stopped())sweep("app0:fixtures");
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=%d\n",done,total,failed,skipped,stopped());fflush(out);
    snprintf(current,sizeof(current),"COMPLETE %u / %u",done,total);snprintf(last,sizeof(last),"%u FAIL - %u SKIP",failed,skipped);
    if(renderer)dashboard(renderer,done,total,current,last,"LOG SAVED - CIRCLE EXITS");else psvDebugScreenPrintf("\n%s\n%s\n",current,last);
    fclose(out);while(!stopped())sceKernelDelayThread(20000);
    if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();return failed?1:0;
#else
    if(argc!=2)return 2;out=stdout;total=116;standard(argv[1]);stress(argv[1]);
    fprintf(out,"END cases=%u planned=%u failures=%u skipped=%u cancelled=0\n",done,total,failed,skipped);return failed?1:0;
#endif
}

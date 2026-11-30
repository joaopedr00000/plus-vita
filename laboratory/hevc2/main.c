// SPDX-License-Identifier: AGPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdbool.h>
#include <libavcodec/avcodec.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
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
enum { DECODE, CPU_FULL, RGB_GPU, YUV_GPU, MODES };
static const char *names[]={"decode","cpu_full","rgb_gpu_scale","yuv_gpu"};
static FILE *out;
#ifdef __vita__
static SDL_Window *win;
static SDL_Renderer *renderer;
static int native_yuv;
static unsigned gpu_case;
static void checkpoint(const char *stage){
    fprintf(out,"STAGE %s\n",stage);fflush(out);
}
static void gpu_progress(void){
    if(!renderer)return;
    SDL_Event event;while(SDL_PollEvent(&event)){}
    SDL_SetRenderDrawColor(renderer,12,30,60,255);
    SDL_RenderClear(renderer);
    SDL_Rect track={80,240,800,48},bar={80,240,(int)(800u*gpu_case/72u),48};
    SDL_SetRenderDrawColor(renderer,45,65,90,255);SDL_RenderFillRect(renderer,&track);
    SDL_SetRenderDrawColor(renderer,45,210,155,255);SDL_RenderFillRect(renderer,&bar);
    SDL_RenderPresent(renderer);
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
}
#endif
static int stopped(void){
#ifdef __vita__
    SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return !!(p.buttons&SCE_CTRL_CIRCLE);
#else
    return 0;
#endif
}
static uint64_t tick(void){
#ifdef __vita__
    return sceKernelGetProcessTimeWide();
#else
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000u;
#endif
}
static int read32(FILE *f,unsigned *v){unsigned char b[4];if(fread(b,1,4,f)!=4)return -1;*v=(unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);return 0;}
static enum AVPixelFormat format(AVCodecContext *ctx,const enum AVPixelFormat *f){(void)ctx;for(;*f!=AV_PIX_FMT_NONE;f++)if(*f==AV_PIX_FMT_YUV420P)return *f;return AV_PIX_FMT_NONE;}
typedef struct {
    AVCodecContext *ctx;AVPacket *pkt;AVFrame *frame;struct SwsContext *sws;uint8_t *rgba;
    unsigned w,h,mode,decoded,shown,submitted,active_threads;
    uint64_t decode,convert,upload,present,io,checksum;
#ifdef __vita__
    SDL_Texture *tex[2];
#endif
} Case;
static void close_case(Case *s){
#ifdef __vita__
    for(int i=0;i<2;i++)if(s->tex[i])SDL_DestroyTexture(s->tex[i]);
#endif
    sws_freeContext(s->sws);free(s->rgba);av_frame_free(&s->frame);av_packet_free(&s->pkt);avcodec_free_context(&s->ctx);
}
static int init_case(Case *s,unsigned threads,int frame_thread){
    const AVCodec *codec=avcodec_find_decoder(AV_CODEC_ID_HEVC);
    if(!codec)return -10;
    s->ctx=avcodec_alloc_context3(codec);s->pkt=av_packet_alloc();s->frame=av_frame_alloc();
    if(!s->ctx||!s->pkt||!s->frame)return -11;
    s->ctx->width=s->w;s->ctx->height=s->h;s->ctx->max_pixels=1280LL*736;
    s->ctx->thread_count=threads;s->ctx->thread_type=frame_thread?FF_THREAD_FRAME:FF_THREAD_SLICE;
    if(!frame_thread)s->ctx->flags|=AV_CODEC_FLAG_LOW_DELAY;
    s->ctx->get_format=format;s->ctx->err_recognition=AV_EF_EXPLODE;
    if(avcodec_open2(s->ctx,codec,NULL)<0)return -12;
    s->active_threads=s->ctx->active_thread_type;
    if(s->mode==DECODE)return 0;
    unsigned ow=s->mode==CPU_FULL?960:s->w,oh=s->mode==CPU_FULL?544:s->h;
    if(s->mode!=YUV_GPU){s->rgba=malloc((size_t)ow*oh*4);if(!s->rgba)return -13;}
#ifdef __vita__
    if(!renderer)return s->mode==CPU_FULL?0:-20;
    if(s->mode==YUV_GPU&&!native_yuv)return -20;
    Uint32 pix=s->mode==YUV_GPU?SDL_PIXELFORMAT_IYUV:SDL_PIXELFORMAT_ABGR8888;
    for(int i=0;i<2;i++){
        s->tex[i]=SDL_CreateTexture(renderer,pix,SDL_TEXTUREACCESS_STREAMING,ow,oh);
        if(!s->tex[i])return -21;
        SDL_SetTextureBlendMode(s->tex[i],SDL_BLENDMODE_NONE);
    }
#else
    if(s->mode!=CPU_FULL)return -20;
#endif
    return 0;
}
static int output_frame(Case *s){
    AVFrame *f=s->frame;
    if(f->width!=(int)s->w||f->height!=(int)s->h||f->format!=AV_PIX_FMT_YUV420P||
       f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT)||!f->data[0]||!f->data[1]||!f->data[2]||
       f->linesize[0]<f->width||f->linesize[1]<(f->width+1)/2||f->linesize[2]<(f->width+1)/2)return -14;
    // Sample all three planes so comparisons can verify identical decoded content.
    for(unsigned i=0;i<3;i++){unsigned w=i?s->w/2:s->w,h=i?s->h/2:s->h;
        for(unsigned y=0;y<h;y+=17)for(unsigned x=0;x<w;x+=19)
            s->checksum=s->checksum*1099511628211ULL^f->data[i][(size_t)y*f->linesize[i]+x];}
    s->decoded++;
    if(s->mode==DECODE)return 0;
    unsigned ow=s->mode==CPU_FULL?960:s->w,oh=s->mode==CPU_FULL?544:s->h;
    uint64_t t=tick();
    if(s->mode!=YUV_GPU){
        s->sws=sws_getCachedContext(s->sws,f->width,f->height,f->format,ow,oh,AV_PIX_FMT_RGBA,SWS_FAST_BILINEAR,NULL,NULL,NULL);
        if(!s->sws)return -15;
        uint8_t *dst[4]={s->rgba,NULL,NULL,NULL};int pitch[4]={(int)ow*4,0,0,0};
        if(sws_scale(s->sws,(const uint8_t *const*)f->data,f->linesize,0,f->height,dst,pitch)!=(int)oh)return -16;
    }
    s->convert+=tick()-t;
#ifdef __vita__
    if(!renderer)return 0;
    if(s->decoded==1)checkpoint("case.first_upload");
    SDL_Texture *tex=s->tex[(s->decoded-1)%2];
    t=tick();
    int rc=s->mode==YUV_GPU?SDL_UpdateYUVTexture(tex,NULL,f->data[0],f->linesize[0],f->data[1],f->linesize[1],f->data[2],f->linesize[2]):
        SDL_UpdateTexture(tex,NULL,s->rgba,ow*4);
    s->upload+=tick()-t;if(rc<0)return -22;
    if(s->decoded==1)checkpoint("case.first_present");
    t=tick();
    if(SDL_RenderClear(renderer)<0||SDL_RenderCopy(renderer,tex,NULL,NULL)<0)return -23;
    SDL_RenderPresent(renderer);
    s->present+=tick()-t;s->shown++;
    if(s->shown==1)checkpoint("case.first_present_ok");
#endif
    return 0;
}
// Drain the decoder after each send and at EOF. Frame threading can delay
// pictures; never flush references to hide these delayed pictures.
static int receive(Case *s,int final){
    for(;;){
        uint64_t t=tick();int rc=avcodec_receive_frame(s->ctx,s->frame);s->decode+=tick()-t;
        if(rc==AVERROR_EOF)return final?0:-17;
        if(rc==AVERROR(EAGAIN))return final?-18:0;
        if(rc<0)return rc;
        rc=output_frame(s);av_frame_unref(s->frame);if(rc<0)return rc;
    }
}
static int run(const char *path,unsigned w,unsigned h,unsigned fps,unsigned threads,int frame_thread,unsigned mode){
    Case s={.w=w,.h=h,.mode=mode};unsigned n=0,fw=0,fh=0;
    FILE *f=fopen(path,"rb");int rc=-1;uint64_t elapsed=0,start=0;
    if(!f||read32(f,&n)||read32(f,&fw)||read32(f,&fh)||fw!=w||fh!=h||n!=fps||n>60)goto done;
#ifdef __vita__
    fprintf(out,"BEGIN w=%u h=%u fps=%u threads=%u frame=%d mode=%s\n",w,h,fps,threads,frame_thread,names[mode]);fflush(out);
    if(renderer){gpu_case++;gpu_progress();}
    else psvDebugScreenPrintf("%ux%u %uHz t%u %s %s\n",w,h,fps,threads,frame_thread?"frame":"slice",names[mode]);
#endif
    rc=init_case(&s,threads,frame_thread);if(rc<0)goto done;
#ifdef __vita__
    checkpoint("case.decoder_ready");
#endif
    start=tick();
    for(unsigned i=0;i<n;i++){
        if(stopped()||tick()-start>45000000u){rc=-2;goto finish;}
        unsigned size=0;uint64_t t=tick();
        if(read32(f,&size)||!size||size>2u*1024u*1024u||av_new_packet(s.pkt,(int)size)<0||
           fread(s.pkt->data,1,size,f)!=size){rc=-3;goto finish;}
        PvHevcNal nal;if(!pv_hevc_annexb(s.pkt->data,size,&nal)||!nal.vcl){rc=-4;goto finish;}
        s.io+=tick()-t;s.pkt->pts=i;s.pkt->dts=i;
        t=tick();rc=avcodec_send_packet(s.ctx,s.pkt);s.decode+=tick()-t;
        av_packet_unref(s.pkt);if(rc<0)goto finish;s.submitted++;
        rc=receive(&s,0);if(rc<0)goto finish;
    }
    {uint64_t t=tick();rc=avcodec_send_packet(s.ctx,NULL);s.decode+=tick()-t;}
    if(rc<0)goto finish;
    rc=receive(&s,1);if(rc<0)goto finish;
    rc=(s.decoded==n&&fgetc(f)==EOF)?0:-5;
#ifdef __vita__
    if(rc==0&&renderer&&mode!=DECODE&&s.shown!=n)rc=-6;
#endif
finish:elapsed=tick()-start;
done:
    fprintf(out,"CASE w=%u h=%u input_fps=%u threads=%u threading=%s active_thread_type=%u mode=%s submitted=%u decoded=%u shown=%u rc=%d decode_us=%llu convert_us=%llu upload_us=%llu present_us=%llu input_us=%llu elapsed_us=%llu checksum=%016llx\n",
        w,h,fps,threads,frame_thread?"frame":"slice",s.active_threads,names[mode],s.submitted,s.decoded,s.shown,rc,
        (unsigned long long)s.decode,(unsigned long long)s.convert,(unsigned long long)s.upload,(unsigned long long)s.present,
        (unsigned long long)s.io,(unsigned long long)elapsed,(unsigned long long)s.checksum);
    fflush(out);
#ifdef __vita__
    if(!renderer)psvDebugScreenPrintf("  result %u/%u rc=%d\n",s.decoded,n,rc);
#endif
    close_case(&s);if(f)fclose(f);return rc;
}
// phase 0: CPU-only (96 cases); phase 1: GPU (72 cases).
static int matrix(const char *root,int phase){
    const unsigned sizes[][2]={{256,144},{426,240},{640,360},{854,480},{960,540},{1280,720}};
    unsigned count=0,fail=0,skip=0;
    for(unsigned i=0;i<6&&!stopped();i++)for(unsigned fps=30;fps<=60&&!stopped();fps+=30){
        unsigned w=sizes[i][0],h=sizes[i][1];char path[256];
        snprintf(path,sizeof(path),"%s/hevc-%ux%u-%u.pvf",root,w,h,fps);
        for(unsigned th=1;th<=3&&!stopped();th++)for(unsigned mode=phase?RGB_GPU:DECODE;mode<(phase?MODES:RGB_GPU)&&!stopped();mode++){
            int rc=run(path,w,h,fps,th,0,mode);count++;if(rc==-20)skip++;else if(rc<0)fail++;
        }
        for(unsigned th=2;!phase&&th<=3&&!stopped();th++){
            int rc=run(path,w,h,fps,th,1,DECODE);count++;if(rc<0)fail++;
        }
    }
    fprintf(out,"END cases=%u failures=%u skipped=%u cancelled=%d phase=%s\n",count,fail,skip,stopped(),phase?"GPU":"CPU");fflush(out);return fail?1:0;
}
int main(int argc,char **argv){
    av_log_set_level(AV_LOG_QUIET);
#ifdef __vita__
    (void)argc;(void)argv;
    out=fopen("ux0:data/VitaPlus-HEVC-Lab2.log","w");if(!out){psvDebugScreenInit();psvDebugScreenPrintf("Cannot open log\n");return 1;}
    fprintf(out,"PVHEVC2 schema=3 build=lab2-r2 cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",scePowerGetArmClockFrequency(),scePowerGetGpuClockFrequency(),scePowerGetBusClockFrequency());fflush(out);
    checkpoint("startup.debug_init");psvDebugScreenInit();checkpoint("startup.menu");
    psvDebugScreenPrintf("VitaPlus HEVC Lab 2 R2\nX: CPU tests then GPU option\nTRIANGLE: GPU tests only\nCIRCLE: exit\n");
    int gpu_only=0;
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE){fclose(out);return 0;}if(p.buttons&SCE_CTRL_TRIANGLE){gpu_only=1;break;}if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    int rc=0;
    if(!gpu_only){
        checkpoint("cpu.begin");rc=matrix("app0:fixtures",0);checkpoint("cpu.end");
        if(stopped()){fclose(out);return rc;}
        psvDebugScreenPrintf("\nCPU complete. X starts GPU tests.\nCIRCLE saves log and exits.\n");
        // Require a new press so the startup button cannot skip the GPU confirmation.
        for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(!(p.buttons&SCE_CTRL_CROSS))break;sceKernelDelayThread(20000);}
        for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE){checkpoint("gpu.not_requested");fclose(out);return rc;}if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    }
    checkpoint("gpu.sdl_init");
    SDL_SetMainReady();SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(SDL_Init(SDL_INIT_VIDEO)==0){
        checkpoint("gpu.sdl_init_ok");
        checkpoint("gpu.window");win=SDL_CreateWindow("HEVC Lab 2",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,960,544,SDL_WINDOW_SHOWN);
        if(win){
            checkpoint("gpu.window_ok");
            int driver=-1;
            for(int i=0;i<SDL_GetNumRenderDrivers();i++){
                SDL_RendererInfo info={0};
                if(SDL_GetRenderDriverInfo(i,&info)==0){
                    fprintf(out,"DRIVER %d name=%s flags=%u\n",i,info.name?info.name:"unknown",info.flags);fflush(out);
                    if(info.name&&!strcmp(info.name,"VITA gxm"))driver=i;
                }
            }
            if(driver>=0){checkpoint("gpu.gxm_create");renderer=SDL_CreateRenderer(win,driver,SDL_RENDERER_ACCELERATED);}
            else checkpoint("gpu.gxm_missing");
        }
        if(renderer){
            SDL_RendererInfo info={0};
            if(SDL_GetRendererInfo(renderer,&info)==0&&(info.flags&SDL_RENDERER_ACCELERATED)){
                for(unsigned i=0;i<info.num_texture_formats;i++)if(info.texture_formats[i]==SDL_PIXELFORMAT_IYUV)native_yuv=1;
                fprintf(out,"RENDERER name=%s flags=%u native_iyuv=%d\n",info.name?info.name:"unknown",info.flags,native_yuv);fflush(out);
                checkpoint("gpu.first_progress");gpu_progress();checkpoint("gpu.first_progress_ok");
            }else{SDL_DestroyRenderer(renderer);renderer=NULL;}
        }
    }
    if(renderer){checkpoint("gpu.begin");if(matrix("app0:fixtures",1))rc=1;checkpoint("gpu.end");}
    else{fprintf(out,"GPU unavailable: %s\n",SDL_GetError());fflush(out);rc=1;}
    checkpoint("gpu.cleanup");if(renderer)SDL_DestroyRenderer(renderer);if(win)SDL_DestroyWindow(win);SDL_Quit();renderer=NULL;
    checkpoint("complete");fclose(out);
    psvDebugScreenInit();psvDebugScreenPrintf("HEVC Lab 2 R2 complete rc=%d\nux0:data/VitaPlus-HEVC-Lab2.log\nCIRCLE exits\n",rc);
    while(!stopped())sceKernelDelayThread(20000);return rc;
#else
    if(argc!=2)return 2;out=stdout;return matrix(argv[1],0);
#endif
}

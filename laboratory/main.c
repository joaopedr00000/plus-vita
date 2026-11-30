// SPDX-License-Identifier: AGPL-3.0-only
#include <stdint.h>
#include <debugScreen.h>
#include <psp2/ctrl.h>
#include <psp2/audioout.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video_decoder_vita.h"
#include "video_present_vita.h"

#define MAX_AU (2u*1024u*1024u)
#define MAX_SAMPLES 1024
#ifndef LAB_VARIANT
#define LAB_VARIANT "O2"
#endif
static FILE *report;
typedef struct { unsigned n; uint64_t v[MAX_SAMPLES]; } Stats;
static uint64_t now(void){return sceKernelGetProcessTimeWide();}
static void add(Stats *s,uint64_t x){if(s->n<MAX_SAMPLES)s->v[s->n++]=x;}
static int cmp(const void *a,const void *b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static void stats(const char *name,Stats *s){
    uint64_t sum=0;for(unsigned i=0;i<s->n;i++)sum+=s->v[i];
    qsort(s->v,s->n,sizeof(s->v[0]),cmp);
    unsigned n=s->n;
    fprintf(report," %s_n=%u %s_avg_us=%llu %s_p50_us=%llu %s_p95_us=%llu %s_p99_us=%llu %s_max_us=%llu",name,n,name,(unsigned long long)(n?sum/n:0),name,(unsigned long long)(n?s->v[(n-1)*50/100]:0),name,(unsigned long long)(n?s->v[(n-1)*95/100]:0),name,(unsigned long long)(n?s->v[(n-1)*99/100]:0),name,(unsigned long long)(n?s->v[n-1]:0));
}
static int u32(FILE *f,uint32_t *x){unsigned char b[4];if(fread(b,1,4,f)!=4)return -1;*x=(uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);return 0;}
static int cancelled(void){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return (p.buttons&SCE_CTRL_CIRCLE)!=0;}
static void silent(ChiakiLogLevel level,const char *msg,void *user){(void)level;(void)msg;(void)user;}
static int video(unsigned fps,unsigned rate,unsigned refs,int pipeline,int paced){
    char path[100],magic[8];uint32_t f=0,r=0,n=0,size=0;
    Stats dec={0},prep={0},wait={0},local={0};
    unsigned sent=0,shown=0,drained=0,actual=0,late=0;
    int rc=-1,ready=0,done=0;
    uint8_t *data=NULL;
    PlusVitaVideoPresent p;
    PlusVitaVideoDecoder d={.decoder_block=-1};
    ChiakiLog log;
    chiaki_log_init(&log,CHIAKI_LOG_ERROR,silent,NULL);
    snprintf(path,sizeof(path),"app0:fixtures/clip-%u-%u.pvf",fps,rate);
    FILE *in=fopen(path,"rb");
    if(!in)goto end;
    if(fread(magic,1,8,in)!=8||memcmp(magic,"PVLAB001",8)||u32(in,&f)||u32(in,&r)||u32(in,&n)||f!=fps||r!=rate||n!=fps*3)goto end;
    data=malloc(MAX_AU);if(!data)goto end;
    rc=pipeline?plus_vita_video_present_pipeline_init(&p):plus_vita_video_present_init(&p);
    if(rc<0)goto end;
    ready=1;actual=p.slots.count;
    rc=plus_vita_video_decoder_init(&d,&log,1280,720,refs);
    if(rc<0)goto end;
    uint64_t start=now();
    uint64_t pending_start=0;
    while(sent<n){
        if(cancelled()||now()-start>20000000){rc=-2;goto end;}
        if(paced){uint64_t due=start+(uint64_t)sent*1000000/fps,t=now();if(due>t)sceKernelDelayThread((unsigned)(due-t));else if(t-due>1000000/fps)late++;}
        if(u32(in,&size)||!size||size>MAX_AU||fread(data,1,size,in)!=size){rc=-3;goto end;}
        if(!plus_vita_video_present_back_buffer(&p)){
            rc=plus_vita_video_present_finish(&p);if(rc<0)goto end;
            add(&wait,p.last_wait_us);add(&local,now()-pending_start);shown++;
        }
        uint64_t t=now();bool produced=false;
        rc=plus_vita_video_decoder_decode(&d,NULL,0,data,size,plus_vita_video_present_back_buffer(&p),PLUS_VITA_SCREEN_PITCH,PLUS_VITA_SCREEN_WIDTH,PLUS_VITA_SCREEN_HEIGHT,&produced);
        if(rc<0)goto end;
        sent++;add(&dec,d.last_decode_us);add(&prep,d.last_prepare_us);
        if(p.slots.pending>=0){
            rc=plus_vita_video_present_finish(&p);if(rc<0)goto end;
            add(&wait,p.last_wait_us);add(&local,now()-pending_start);shown++;
        }
        if(produced){
            rc=plus_vita_video_present_submit(&p);if(rc<0)goto end;
            pending_start=t;
            if(!pipeline||actual<3){
                rc=plus_vita_video_present_finish(&p);if(rc<0)goto end;
                add(&wait,p.last_wait_us);add(&local,now()-pending_start);shown++;
            }
        }
    }
    if(p.slots.pending>=0){rc=plus_vita_video_present_finish(&p);if(rc<0)goto end;add(&wait,p.last_wait_us);add(&local,now()-pending_start);shown++;}
    for(unsigned i=0;i<17;i++){
        bool produced=false;
        rc=plus_vita_video_decoder_drain(&d,plus_vita_video_present_back_buffer(&p),PLUS_VITA_SCREEN_PITCH,PLUS_VITA_SCREEN_WIDTH,PLUS_VITA_SCREEN_HEIGHT,&produced);
        if(rc<0)goto end;
        if(!produced){done=1;break;}
        rc=plus_vita_video_present_frame(&p);if(rc<0)goto end;shown++;drained++;
    }
    rc=(done&&sent==n&&shown==n&&fgetc(in)==EOF)?0:-4;
    fprintf(report," elapsed_us=%llu",(unsigned long long)(now()-start));
end:
    plus_vita_video_decoder_fini(&d);
    if(ready){int cleanup=plus_vita_video_present_fini(&p);if(cleanup<0)rc=cleanup;}
    if(in)fclose(in);
    free(data);
    fprintf(report," VIDEO fps=%u target_mbps=%u refs=%u requested_slots=%u actual_slots=%u paced=%d sent=%u shown=%u drained=%u late=%u rc=%d",fps,rate,refs,pipeline?3:2,actual,paced,sent,shown,drained,late,rc);
    stats("decode",&dec);stats("prepare",&prep);stats("wait",&wait);stats("decode_start_to_confirm",&local);fputc('\n',report);fflush(report);
    psvDebugScreenPrintf("Video %u/%u refs%u slots%u: %d (%u/%u)\n",fps,rate,refs,actual,rc,shown,sent);
    return rc;
}
static void input_test(unsigned ms){
    Stats call={0},gap={0};uint64_t prev=0;
    unsigned errors=0;
    for(unsigned i=0;i<300&&!cancelled();i++){
        uint64_t t=now();SceCtrlData p={0};
        int rc=sceCtrlPeekBufferPositive(0,&p,1);
        if(rc<0)errors++;
        add(&call,now()-t);if(prev)add(&gap,t-prev);prev=t;
        sceKernelDelayThread(ms*1000);
    }
    fprintf(report,"INPUT requested_ms=%u errors=%u",ms,errors);stats("poll",&call);stats("gap",&gap);fputc('\n',report);fflush(report);
}
static void audio_test(unsigned frames){
    Stats call={0},gap={0};uint64_t prev=0;unsigned errors=0;
    int16_t *pcm=calloc(frames*2,sizeof(*pcm));
    int port=pcm?sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,frames,48000,SCE_AUDIO_OUT_MODE_STEREO):-1;
    if(port>=0){
        for(unsigned i=0;i<120&&!cancelled();i++){
            uint64_t t=now();if(prev)add(&gap,t-prev);prev=t;
            if(sceAudioOutOutput(port,pcm)<0)errors++;
            add(&call,now()-t);
        }
        if(sceAudioOutReleasePort(port)<0)errors++;
    }else errors++;
    free(pcm);fprintf(report,"AUDIO_SILENCE frames=%u errors=%u open_rc=%d",frames,errors,port);stats("output",&call);stats("gap",&gap);fputc('\n',report);fflush(report);
}
static void copy_test(void){
    const size_t n=1024*1024;uint8_t *a=malloc(n),*b=malloc(n);Stats t={0};unsigned sum=0;
    if(a&&b){memset(a,123,n);for(unsigned i=0;i<100;i++){a[i]=(uint8_t)i;uint64_t s=now();memcpy(b,a,n);add(&t,now()-s);sum+=((volatile uint8_t*)b)[i];}}
    fprintf(report,"MEMCOPY bytes=%u checksum=%u rc=%d",(unsigned)n,sum,a&&b?0:-1);stats("copy",&t);fputc('\n',report);free(a);free(b);fflush(report);
}
int main(void){
    psvDebugScreenInit();
    psvDebugScreenPrintf("VitaPlus Laboratory | %s\nOffline; no sign-in. CROSS starts. CIRCLE cancels.\n",LAB_VARIANT);
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE)return 0;if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    report=fopen("ux0:data/VitaPlus-Lab-" LAB_VARIANT ".log","w");
    if(!report){psvDebugScreenPrintf("Cannot open log.\n");sceKernelDelayThread(3000000);return 1;}
    fprintf(report,"PVLAB schema=1 compiler=%s cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",LAB_VARIANT,scePowerGetArmClockFrequency(),scePowerGetGpuClockFrequency(),scePowerGetBusClockFrequency());fflush(report);
    unsigned failures=0,tests=0;
    for(unsigned fps=30;fps<=60&&!cancelled();fps+=30){
        const unsigned rates[]={6,10,15};
        for(unsigned i=0;i<3&&!cancelled();i++)for(int pipeline=0;pipeline<2&&!cancelled();pipeline++){tests++;if(video(fps,rates[i],5,pipeline,1)<0)failures++;}
    }
    for(unsigned refs=1;refs<=8&&!cancelled();refs*=2){tests++;if(video(60,10,refs,1,0)<0)failures++;}
    for(unsigned ms=1;ms<=8&&!cancelled();ms*=2)input_test(ms);
    const unsigned blocks[]={480,960,1920};
    for(unsigned i=0;i<3&&!cancelled();i++)audio_test(blocks[i]);
    if(!cancelled())copy_test();
    fprintf(report,"END video_cases=%u video_failures=%u cancelled=%d\n",tests,failures,cancelled());fclose(report);
    psvDebugScreenPrintf("Done. video failures %u/%u\nux0:data/VitaPlus-Lab-%s.log\nPress CIRCLE to exit.\n",failures,tests,LAB_VARIANT);
    while(!cancelled())sceKernelDelayThread(20000);
    return 0;
}

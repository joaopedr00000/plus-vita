// SPDX-License-Identifier: AGPL-3.0-only
#include <stdint.h>
#include <debugScreen.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include "hevc_sw.h"
#include "video_present_vita.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static FILE *out;
static int stop(void){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);return !!(p.buttons&SCE_CTRL_CIRCLE);}
static uint64_t now(void){return sceKernelGetProcessTimeWide();}
static int u32(FILE*f,unsigned*v){unsigned char b[4];if(fread(b,1,4,f)!=4)return -1;*v=(unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);return 0;}
static int cmp(const void*a,const void*b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static int run(unsigned w,unsigned h,unsigned fps,unsigned threads,int display){
    unsigned n=0,fw=0,fh=0,submitted=0,decoded=0,shown=0,pw=0,ph=0;
    uint64_t t[60]={0},sum=0,wait=0,elapsed=0;
    char path[96];snprintf(path,sizeof(path),"app0:fixtures/hevc-%ux%u-%u.pvf",w,h,fps);
    FILE *f=fopen(path,"rb");
    uint8_t *au=NULL,*rgba=NULL;
    PvHevcSw *sw=NULL;PlusVitaVideoPresent p;int ready=0,rc=-1;
    if(!f||u32(f,&n)||u32(f,&fw)||u32(f,&fh)||n!=fps||fw!=w||fh!=h||n>60)goto done;
    au=malloc(2u*1024u*1024u);
    if(!au)goto done;
    if(display){rc=plus_vita_video_present_init(&p);if(rc<0)goto done;ready=1;}
    else {rgba=malloc(PLUS_VITA_SCREEN_PITCH*PLUS_VITA_SCREEN_HEIGHT*4u);if(!rgba)goto done;}
    sw=pv_hevc_open(w,h,threads);if(!sw){rc=-5;goto done;}
    uint64_t start=now();
    for(unsigned i=0;i<n;i++){
        if(stop()||now()-start>30000000u){rc=-2;goto timing;}
        unsigned size=0;
        if(u32(f,&size)||!size||size>2u*1024u*1024u||fread(au,1,size,f)!=size){rc=-3;goto timing;}
        bool produced=false;
        uint8_t *dst=display?(uint8_t*)plus_vita_video_present_back_buffer(&p):rgba;
        uint64_t before=now();
        rc=pv_hevc_decode(sw,NULL,0,au,size,dst,PLUS_VITA_SCREEN_PITCH,PLUS_VITA_SCREEN_WIDTH,PLUS_VITA_SCREEN_HEIGHT,&produced,&pw,&ph);
        t[submitted]=now()-before;sum+=t[submitted];submitted++;
        if(rc<0)goto timing;
        if(produced){
            decoded++;
            if(display){before=now();rc=plus_vita_video_present_frame(&p);wait+=now()-before;if(rc<0)goto timing;shown++;}
        }
    }
    rc=(decoded==n&&(!display||shown==n)&&fgetc(f)==EOF)?0:-4;
timing:elapsed=now()-start;
done:
    pv_hevc_close(sw);free(au);free(rgba);if(f)fclose(f);
    if(ready){int fin=plus_vita_video_present_fini(&p);if(fin<0)rc=fin;}
    qsort(t,submitted,sizeof(t[0]),cmp);
    fprintf(out,"HEVC width=%u height=%u fps=%u threads=%u display=%d submitted=%u decoded=%u shown=%u rc=%d decode_scale_mean_us=%llu p95_us=%llu max_us=%llu display_total_us=%llu elapsed_us=%llu\n",
        w,h,fps,threads,display,submitted,decoded,shown,rc,(unsigned long long)(submitted?sum/submitted:0),
        (unsigned long long)(submitted?t[(submitted-1)*95/100]:0),(unsigned long long)(submitted?t[submitted-1]:0),
        (unsigned long long)wait,(unsigned long long)elapsed);
    fflush(out);psvDebugScreenPrintf("%ux%u %uHz t%u %s: %u/%u rc=%d\n",w,h,fps,threads,display?"screen":"CPU",decoded,n,rc);
    return rc;
}
int main(void){
    psvDebugScreenInit();
    psvDebugScreenPrintf("VitaPlus HEVC B9 Laboratory\nNo PSN / Internet. CROSS start, CIRCLE cancel.\n");
    for(;;){SceCtrlData p={0};sceCtrlPeekBufferPositive(0,&p,1);if(p.buttons&SCE_CTRL_CIRCLE)return 0;if(p.buttons&SCE_CTRL_CROSS)break;sceKernelDelayThread(20000);}
    out=fopen("ux0:data/VitaPlus-HEVC-B9.log","w");
    if(!out){psvDebugScreenPrintf("Log open failed\n");sceKernelDelayThread(3000000);return 1;}
    fprintf(out,"PVHEVC schema=1 cpu_mhz=%d gpu_mhz=%d bus_mhz=%d\n",scePowerGetArmClockFrequency(),scePowerGetGpuClockFrequency(),scePowerGetBusClockFrequency());fflush(out);
    const unsigned sizes[][2]={{256,144},{426,240},{640,360},{854,480},{960,540},{1280,720}};
    unsigned count=0,fail=0;
    for(unsigned i=0;i<6&&!stop();i++)for(unsigned fps=30;fps<=60&&!stop();fps+=30)for(unsigned threads=1;threads<=3&&!stop();threads++)for(int display=0;display<=1&&!stop();display++){
        count++;if(run(sizes[i][0],sizes[i][1],fps,threads,display)<0)fail++;
    }
    fprintf(out,"END cases=%u failures=%u cancelled=%d\n",count,fail,stop());fclose(out);
    psvDebugScreenPrintf("Complete: %u cases, %u failures\nux0:data/VitaPlus-HEVC-B9.log\nCIRCLE exits\n",count,fail);
    while(!stop())sceKernelDelayThread(20000);
    return 0;
}

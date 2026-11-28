// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_BOOT_AUDIO_H
#define PV_BOOT_AUDIO_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
#include <psp2/audioout.h>
#define PV_BOOT_DIR "ux0:data/VitaPlus/BootSplash"
#define PV_BOOT_BLOCK 960u
typedef struct {pthread_t thread;FILE *file;int port;bool running;atomic_bool done,stop;} PvBootAudio;
static inline bool pv_boot_file_open(PvBootAudio *a){
    a->file=fopen(PV_BOOT_DIR "/boot.pcm","rb");
    if(!a->file)return false;
    long n=0;
    if(fseek(a->file,0,SEEK_END)==0)n=ftell(a->file);
    if(n<=0||n>192000L*30L||n%4||fseek(a->file,0,SEEK_SET)!=0){fclose(a->file);a->file=NULL;return false;}
    return true;
}
static void *pv_boot_audio_worker(void *arg){
    PvBootAudio *a=arg;int16_t pcm[PV_BOOT_BLOCK*2];
    while(!atomic_load(&a->stop)){
        size_t n=fread(pcm,4,PV_BOOT_BLOCK,a->file);
        if(!n)break;
        if(n<PV_BOOT_BLOCK)memset(pcm+n*2,0,(PV_BOOT_BLOCK-n)*4);
        if(sceAudioOutOutput(a->port,pcm)<0)break;
        if(n<PV_BOOT_BLOCK)break;
    }
    if(!atomic_load(&a->stop))(void)sceAudioOutOutput(a->port,NULL);
    (void)sceAudioOutReleasePort(a->port);
    fclose(a->file);a->file=NULL;atomic_store(&a->done,true);return NULL;
}
static inline bool pv_boot_audio_start(PvBootAudio *a){
    if(!a->file)return false;
    atomic_init(&a->stop,false);atomic_init(&a->done,false);
    a->port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,PV_BOOT_BLOCK,48000,SCE_AUDIO_OUT_MODE_STEREO);
    if(a->port<0){fclose(a->file);a->file=NULL;return false;}
    int vol[2]={SCE_AUDIO_OUT_MAX_VOL*7/8,SCE_AUDIO_OUT_MAX_VOL*7/8};
    (void)sceAudioOutSetVolume(a->port,SCE_AUDIO_VOLUME_FLAG_L_CH|SCE_AUDIO_VOLUME_FLAG_R_CH,vol);
    if(pthread_create(&a->thread,NULL,pv_boot_audio_worker,a)!=0){sceAudioOutReleasePort(a->port);fclose(a->file);a->file=NULL;return false;}
    a->running=true;return true;
}
static inline void pv_boot_audio_close(PvBootAudio *a){
    if(a->running){atomic_store(&a->stop,true);pthread_join(a->thread,NULL);a->running=false;}
    else if(a->file){fclose(a->file);a->file=NULL;}
}
#endif

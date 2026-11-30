// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_LAB4_AFFINITY_H
#define PV_LAB4_AFFINITY_H
#ifdef __vita__
#include <pthread.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#define PV_USER SCE_KERNEL_CPU_MASK_USER_ALL
#define PV_SYSTEM SCE_KERNEL_CPU_MASK_SYSTEM
#define PV_ALL (PV_USER|PV_SYSTEM)
typedef struct { int id,requested,actual,rc; unsigned ready; } Worker;
static Worker workers[8];
static unsigned worker_count,collect_workers,policy;
static int main_mask,main_rc,main_requested,main_actual;
static int fourth_available;
static SceKernelThreadInfo main_before;
typedef struct { void *(*fn)(void*); void *arg; unsigned slot; } WorkerStart;
static int core_probe(SceSize args,void *arg){(void)args;(void)arg;return sceKernelGetCpuId();}
static int probe_fourth(FILE *log){
    // Probe only the ordinary user-mode affinity API. Never patch the kernel.
    SceUID th=sceKernelCreateThread("PVHEVC4Probe",core_probe,0x10000100,0x10000,0,PV_SYSTEM,NULL);
    int start=-1,wait=-1,cpu=-1;
    if(th>=0){
        start=sceKernelStartThread(th,0,NULL);
        if(start>=0){SceUInt timeout=1000000;wait=sceKernelWaitThreadEnd(th,&cpu,&timeout);}
        if(start<0||wait>=0)sceKernelDeleteThread(th);
    }
    fourth_available=th>=0&&start>=0&&wait>=0&&cpu==3;
    fprintf(log,"CORE3_PROBE create=%d start=%d wait=%d observed_cpu=%d available=%d\n",th,start,wait,cpu,fourth_available);fflush(log);
    return fourth_available;
}
int __real_pthread_create(pthread_t*,const pthread_attr_t*,void*(*)(void*),void*);
static void *lab_worker(void *opaque){
    WorkerStart a=*(WorkerStart*)opaque;free(opaque);
    Worker *w=&workers[a.slot];w->id=sceKernelGetThreadId();
    int masks[]={SCE_KERNEL_CPU_MASK_USER_0,SCE_KERNEL_CPU_MASK_USER_1,SCE_KERNEL_CPU_MASK_USER_2,PV_SYSTEM};
    w->requested=policy==2?PV_ALL:policy==3?masks[a.slot%4]:policy==4?masks[a.slot%3]:PV_USER;
    w->rc=sceKernelChangeThreadCpuAffinityMask(w->id,w->requested);
    w->actual=sceKernelGetThreadCpuAffinityMask(w->id);
    __atomic_store_n(&w->ready,1,__ATOMIC_RELEASE);
    return a.fn(a.arg);
}
int __wrap_pthread_create(pthread_t *t,const pthread_attr_t *attr,void *(*fn)(void*),void *arg){
    if(!collect_workers||worker_count>=8)return __real_pthread_create(t,attr,fn,arg);
    WorkerStart *s=malloc(sizeof(*s));if(!s)return ENOMEM;
    unsigned slot=worker_count++;*s=(WorkerStart){fn,arg,slot};
    int rc=__real_pthread_create(t,attr,lab_worker,s);
    if(rc){free(s);worker_count--;}
    return rc;
}
static int affinity_begin(int mode){
    memset(workers,0,sizeof(workers));worker_count=0;policy=(unsigned)mode;
    main_mask=sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());main_requested=mode==4?PV_SYSTEM:(mode==2||mode==3)?PV_ALL:PV_USER;
    main_rc=0;main_actual=main_mask;collect_workers=0;
    if(main_mask<=0||(mode>=2&&!fourth_available))return -20;
    main_rc=sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),main_requested);
    main_actual=sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
    if(main_rc<0||main_actual!=main_requested)return -20;
    main_before=(SceKernelThreadInfo){.size=sizeof(main_before)};
    sceKernelGetThreadInfo(sceKernelGetThreadId(),&main_before);collect_workers=1;return 0;
}
static void affinity_opened(void){collect_workers=0;}
static int affinity_valid(unsigned expected){
    if(main_actual!=main_requested||main_rc<0||worker_count!=expected)return 0;
    for(unsigned i=0;i<worker_count;i++){
        Worker *w=&workers[i];
        if(!__atomic_load_n(&w->ready,__ATOMIC_ACQUIRE)||w->rc<0||w->actual!=w->requested)return 0;
    }
    return 1;
}
static void affinity_report(FILE *log){
    SceKernelThreadInfo i={.size=sizeof(i)};
    int rc=sceKernelGetThreadInfo(sceKernelGetThreadId(),&i);
    fprintf(log,"MAIN pin_rc=%d requested=%x mask=%x info_rc=%d run_clock_delta=%llu last_cpu=%d\n",main_rc,(unsigned)main_requested,(unsigned)main_actual,rc,(unsigned long long)(rc==0&&i.runClocks>=main_before.runClocks?i.runClocks-main_before.runClocks:0),rc==0?i.lastExecutedCpuId:-1);
    for(unsigned k=0;k<worker_count;k++){
        Worker *w=&workers[k];
        if(!__atomic_load_n(&w->ready,__ATOMIC_ACQUIRE)){fprintf(log,"WORKER slot=%u not_started=1\n",k);continue;}
        i=(SceKernelThreadInfo){.size=sizeof(i)};rc=sceKernelGetThreadInfo(w->id,&i);
        fprintf(log,"WORKER slot=%u id=%d requested=%x actual=%x pin_rc=%d info_rc=%d run_clocks=%llu last_cpu=%d\n",k,w->id,(unsigned)w->requested,(unsigned)w->actual,w->rc,rc,(unsigned long long)(rc==0?i.runClocks:0),rc==0?i.lastExecutedCpuId:-1);
    }
}
static void affinity_end(void){collect_workers=0;if(main_mask>0)sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),main_mask);}
#else
static int affinity_begin(int mode){(void)mode;return 0;}
static void affinity_opened(void){}
static int affinity_valid(unsigned expected){(void)expected;return 1;}
static void affinity_report(FILE *log){(void)log;}
static void affinity_end(void){}
#endif
#endif

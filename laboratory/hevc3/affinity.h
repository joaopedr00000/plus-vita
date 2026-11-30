// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_LAB3_AFFINITY_H
#define PV_LAB3_AFFINITY_H
#ifdef __vita__
#include <pthread.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/cpu.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
typedef struct { int id,requested,actual,rc; unsigned ready; } Worker;
static Worker workers[8];
static unsigned worker_count,collect_workers,pin_workers;
static int main_mask,main_rc;
static SceKernelThreadInfo main_before;
typedef struct { void *(*fn)(void*); void *arg; unsigned slot; } WorkerStart;
int __real_pthread_create(pthread_t*,const pthread_attr_t*,void*(*)(void*),void*);
static void *lab_worker(void *opaque){
    WorkerStart a=*(WorkerStart*)opaque;free(opaque);
    Worker *w=&workers[a.slot];w->id=sceKernelGetThreadId();
    // Only the three application CPU masks, never the system-reserved core.
    int masks[]={SCE_KERNEL_CPU_MASK_USER_1,SCE_KERNEL_CPU_MASK_USER_2,SCE_KERNEL_CPU_MASK_USER_0};
    w->requested=pin_workers?masks[a.slot%3]:0;
    w->rc=w->requested?sceKernelChangeThreadCpuAffinityMask(w->id,w->requested):0;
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
static void affinity_begin(int pinned){
    memset(workers,0,sizeof(workers));worker_count=0;pin_workers=!!pinned;
    main_mask=sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
    main_rc=0;
    if(pinned&&main_mask>0)main_rc=sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),SCE_KERNEL_CPU_MASK_USER_0);
    main_before=(SceKernelThreadInfo){.size=sizeof(main_before)};
    sceKernelGetThreadInfo(sceKernelGetThreadId(),&main_before);collect_workers=1;
}
static void affinity_opened(void){collect_workers=0;}
static void affinity_report(FILE *log){
    SceKernelThreadInfo i={.size=sizeof(i)};
    int rc=sceKernelGetThreadInfo(sceKernelGetThreadId(),&i);
    fprintf(log,"MAIN pin_rc=%d mask=%x info_rc=%d run_clock_delta=%llu last_cpu=%d\n",main_rc,(unsigned)sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId()),rc,(unsigned long long)(rc==0&&i.runClocks>=main_before.runClocks?i.runClocks-main_before.runClocks:0),rc==0?i.lastExecutedCpuId:-1);
    for(unsigned k=0;k<worker_count;k++){
        Worker *w=&workers[k];
        if(!__atomic_load_n(&w->ready,__ATOMIC_ACQUIRE)){fprintf(log,"WORKER slot=%u not_started=1\n",k);continue;}
        i=(SceKernelThreadInfo){.size=sizeof(i)};rc=sceKernelGetThreadInfo(w->id,&i);
        fprintf(log,"WORKER slot=%u id=%d requested=%x actual=%x pin_rc=%d info_rc=%d run_clocks=%llu last_cpu=%d\n",k,w->id,(unsigned)w->requested,(unsigned)w->actual,w->rc,rc,(unsigned long long)(rc==0?i.runClocks:0),rc==0?i.lastExecutedCpuId:-1);
    }
}
static void affinity_end(void){collect_workers=0;if(main_mask>0)sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),main_mask);}
#else
static void affinity_begin(int pinned){(void)pinned;}
static void affinity_opened(void){}
static void affinity_report(FILE *log){(void)log;}
static void affinity_end(void){}
#endif
#endif

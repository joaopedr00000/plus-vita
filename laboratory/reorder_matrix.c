// SPDX-License-Identifier: AGPL-3.0-only
/* Deterministic complete-frame arrival stress, not a transport/FEC emulation. */
#include "video_reorder.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { N=1200, START=65500 };
typedef struct { uint64_t time; unsigned seq; } Arrival;
typedef struct { unsigned ready, dropped, stale, pressure, last; uint64_t hold_sum, hold_max; unsigned char seen[N]; } Result;
static uint32_t rng;
static unsigned random32(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int order(const void *a,const void *b){const Arrival*x=a,*y=b;return x->time<y->time?-1:x->time>y->time?1:(x->seq>y->seq)-(x->seq<y->seq);}
static int poll(PlusVitaVideoReorder*w,Result*r,uint64_t t,int pressure){
    PlusVitaVideoReorderEvent e=plus_vita_video_reorder_poll(w,t,pressure);
    if(e.action==PLUS_VITA_VIDEO_REORDER_WAIT)return 0;
    if(e.action==PLUS_VITA_VIDEO_REORDER_DROP){r->dropped+=e.skipped;if(e.pressure)r->pressure++;return 1;}
    unsigned i=(uint16_t)(e.index-START);
    assert(i<N && !r->seen[i] && (!r->ready||i>r->last));
    r->seen[i]=1;r->last=i;r->ready++;
    r->hold_sum+=e.held_us;if(e.held_us>r->hold_max)r->hold_max=e.held_us;
    return 1;
}
static void drain(PlusVitaVideoReorder*w,Result*r,uint64_t t){
    unsigned n=0;while(poll(w,r,t,0)){assert(++n<16);}
}
static void scenario(unsigned jitter,unsigned loss,unsigned grace,unsigned seed){
    rng=seed;Arrival a[N*2];unsigned count=0,missing=0;
    for(unsigned i=0;i<N;i++){
        if(i&&random32()%1000<loss){missing++;continue;}
        uint64_t time=(uint64_t)i*16667+(i&&jitter?random32()%(jitter+1):0);
        a[count++]=(Arrival){time,i};
        if(i&&random32()%100<3)a[count++]=(Arrival){time+5000,i};
    }
    qsort(a,count,sizeof(*a),order);
    PlusVitaVideoReorder w={.grace_us=grace};Result r={0};
    uint64_t now=0;
    for(unsigned i=0;i<count;i++){
        while(now+1000<a[i].time){now+=1000;drain(&w,&r,now);}
        now=a[i].time;drain(&w,&r,now);
        int slot=plus_vita_video_reorder_admit(&w,(uint16_t)(START+a[i].seq),now);
        unsigned retries=0;
        while(slot==PLUS_VITA_VIDEO_REORDER_FULL){
            assert(++retries<=4);
            assert(poll(&w,&r,now,1));drain(&w,&r,now);
            slot=plus_vita_video_reorder_admit(&w,(uint16_t)(START+a[i].seq),now);
        }
        if(slot>=0){plus_vita_video_reorder_ready(&w,slot,now);drain(&w,&r,now);}
        else {assert(slot==PLUS_VITA_VIDEO_REORDER_STALE);r.stale++;}
    }
    drain(&w,&r,now+1000000);
    assert(r.ready<=N-missing);
    for(unsigned i=0;i<PLUS_VITA_VIDEO_REORDER_SLOTS;i++)assert(!w.slots[i].used);
    if(!jitter&&!loss)assert(r.ready==N&&!r.dropped);
    printf("REORDER jitter_us=%u loss_per_mille=%u grace_us=%u seed=%u generated=%u delivered=%u missing=%u skipped=%u stale=%u pressure=%u mean_held_us=%" PRIu64 " max_held_us=%" PRIu64 "\n",
        jitter,loss,grace,seed,N,r.ready,missing,r.dropped,r.stale,r.pressure,r.ready?r.hold_sum/r.ready:0,r.hold_max);
}
int main(void){
    const unsigned jitters[]={0,5000,15000,30000,60000},losses[]={0,1,10,30,50},graces[]={4000,8000,12000,20000,30000,48000};
    for(unsigned j=0;j<sizeof(jitters)/sizeof(*jitters);j++)
    for(unsigned l=0;l<sizeof(losses)/sizeof(*losses);l++)
    for(unsigned g=0;g<sizeof(graces)/sizeof(*graces);g++)
    for(unsigned s=1;s<=3;s++)scenario(jitters[j],losses[l],graces[g],s);
    return 0;
}

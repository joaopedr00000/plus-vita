// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PORTAL_LAB_TIMELINE_H
#define PV_PORTAL_LAB_TIMELINE_H
#include <stdint.h>
#include <stdbool.h>
/* Monotonic observations only; no codes, identifiers or secret material.
 * Times are relative to allocation begin and not evidence of token expiry. */
typedef struct {
    uint64_t begin_us, callbacks_us[2], ready_us, final_us;
    unsigned seen, anomalies;
} PvLabTimeline;
enum {PV_LAB_BEGIN=1,PV_LAB_FIRST=2,PV_LAB_SECOND=4,PV_LAB_READY=8,PV_LAB_FINAL=16};
static inline void pv_lab_observe(PvLabTimeline *t,unsigned event,uint64_t now){
    if(event==PV_LAB_BEGIN){*t=(PvLabTimeline){.begin_us=now,.seen=PV_LAB_BEGIN};return;}
    if(!(t->seen&PV_LAB_BEGIN)||now<t->begin_us){t->anomalies|=1u;return;}
    if(t->seen&event){t->anomalies|=2u;return;}
    if(event==PV_LAB_FIRST)t->callbacks_us[0]=now;
    else if(event==PV_LAB_SECOND){
        if(!(t->seen&PV_LAB_FIRST)||now<t->callbacks_us[0])t->anomalies|=4u;
        t->callbacks_us[1]=now;
    }else if(event==PV_LAB_READY){
        if((t->seen&(PV_LAB_FIRST|PV_LAB_SECOND))!=(PV_LAB_FIRST|PV_LAB_SECOND)||now<t->callbacks_us[1])t->anomalies|=4u;
        t->ready_us=now;
    }else if(event==PV_LAB_FINAL){
        if(!(t->seen&PV_LAB_READY)||now<t->ready_us)t->anomalies|=4u;
        t->final_us=now;
    }else return;
    t->seen|=event;
}
static inline int pv_lab_ms(uint64_t a,uint64_t b,bool known){
    if(!known||b<a)return -1;
    uint64_t ms=(b-a)/1000u;
    return ms>3600000u?3600000:(int)ms;
}
static inline int pv_lab_callback_age(const PvLabTimeline *t,unsigned i){
    if(i>1)return -1;
    unsigned bits=(i?PV_LAB_SECOND:PV_LAB_FIRST)|PV_LAB_READY;
    return pv_lab_ms(t->callbacks_us[i],t->ready_us,(t->seen&bits)==bits);
}
static inline int pv_lab_final_ms(const PvLabTimeline *t){
    return pv_lab_ms(t->ready_us,t->final_us,(t->seen&(PV_LAB_READY|PV_LAB_FINAL))==(PV_LAB_READY|PV_LAB_FINAL));
}
#endif

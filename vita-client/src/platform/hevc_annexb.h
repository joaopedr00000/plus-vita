// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_HEVC_ANNEXB_H
#define PV_HEVC_ANNEXB_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
/* Strict, bounded Annex B classification, not a substitute for codec parsing.
 * Only single-layer streams; recovery accepts IDR (19/20), not CRA. */
typedef struct { bool vps,sps,pps,vcl,idr,other_vcl; } PvHevcNal;
static inline bool pv_hevc_annexb(const uint8_t *p,size_t n,PvHevcNal *out){
    if(!p||!out||n<5)return false;
    *out=(PvHevcNal){0}; size_t i=0; unsigned units=0;
    while(i<n){
        size_t prefix=0;
        if(n-i>=4&&p[i]==0&&p[i+1]==0&&p[i+2]==0&&p[i+3]==1)prefix=4;
        else if(n-i>=3&&p[i]==0&&p[i+1]==0&&p[i+2]==1)prefix=3;
        if(!prefix||n-i-prefix<3||++units>256)return false;
        size_t h=i+prefix; unsigned type=(p[h]>>1)&63u;
        if((p[h]&0x81u)||(p[h+1]&0xf8u)||!(p[h+1]&7u))return false;
        if(type==32)out->vps=true;
        if(type==33)out->sps=true;
        if(type==34)out->pps=true;
        if(type<32){out->vcl=true;if(type==19||type==20)out->idr=true;else out->other_vcl=true;}
        size_t j=h+2;
        while(j+3<=n&&!(p[j]==0&&p[j+1]==0&&(p[j+2]==1||(j+3<n&&p[j+2]==0&&p[j+3]==1))))j++;
        if(j+3>n)j=n;
        if(j<=h+2)return false;
        i=j;
    }
    return units&&!(out->idr&&out->other_vcl);
}
static inline bool pv_hevc_header(const uint8_t*p,size_t n){
    PvHevcNal t;return pv_hevc_annexb(p,n,&t)&&t.vps&&t.sps&&t.pps&&!t.vcl;
}
#endif

// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_ORBIS_BACKGROUND_H
#define PV_ORBIS_BACKGROUND_H
#include <stdint.h>
#include <math.h>
#include <stdbool.h>
#include "custom_theme.h"
/* Port of VitaOrbis native/src/main.c ribbon() and backdrop(), pinned at
 * joaopedr00000/MyShell-PS4theme 7cec6814c2e92e93211e39d7532da2da61e74bb2.
 * Original home scene, not the intro/video. Preserve curve, motion and
 * alpha bands; adapt GPU strips to cached quarter-resolution CPU pixels.
 * No scroll-motion term: VitaPlus has a different menu navigation model. */
enum {PV_ORBIS_W=240,PV_ORBIS_H=136,PV_ORBIS_N=41,PV_ORBIS_BANDS=4};
typedef struct {float x,y,a;} PvOrbisVertex;
static inline uint32_t pv_orbis_rgb(unsigned r,unsigned g,unsigned b){
    return 0xff000000u|(b<<16)|(g<<8)|r;
}
static inline uint32_t pv_orbis_mix(uint32_t a,uint32_t b,unsigned t){
    unsigned inv=256u-t;
    unsigned rb=(((a&0x00ff00ffu)*inv+(b&0x00ff00ffu)*t)>>8)&0x00ff00ffu;
    unsigned g=((((a>>8)&255u)*inv+((b>>8)&255u)*t)>>8)<<8;
    return 0xff000000u|rb|g;
}
static inline void pv_orbis_mesh(float t,int layer,PvOrbisVertex out[PV_ORBIS_N][PV_ORBIS_BANDS+1]){
    float ph=t*.112f+layer*1.45f;
    float angle=-.40f+1.18f*sinf(ph*.83f);
    float cs=cosf(angle),sn=sinf(angle);
    float cx=480+220*sinf(ph*.66f+layer*.4f);
    float cy=395-225*sinf(ph+layer*.38f);
    float width=(layer?52.f:72.f)+18.f*sinf(ph*1.31f);
    float bend=135.f+72.f*cosf(ph*.71f);
    const float offsets[]={-1.6f,-.48f,-.09f,.14f,1.0f};
    const float alphas[]={0,.12f,.88f,.44f,0};
    for(int i=0;i<PV_ORBIS_N;i++){
        float u=2.f*i/(PV_ORBIS_N-1)-1.f;
        float xx=u*850.f,yy=bend*u*u+26.f*sinf(u*3.2f+ph);
        float local=width*(.72f+.24f*cosf(u*2.4f+ph*.5f));
        float glow=(.72f+.28f*cosf(u*2.f-ph*.35f))*(layer?.76f*.62f:1.f);
        for(int j=0;j<=PV_ORBIS_BANDS;j++){
            float v=yy+offsets[j]*local;
            out[i][j]=(PvOrbisVertex){(cx+xx*cs-v*sn)*.25f,(cy+xx*sn+v*cs)*.25f,92.f*alphas[j]*glow};
        }
    }
}
static inline float pv_orbis_edge(PvOrbisVertex a,PvOrbisVertex b,float x,float y){
    return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);
}
/* Bounded triangle rasterizer. Increment edge equations per pixel; use
 * top-left ownership to avoid double-blending a shared mesh edge. */
static inline bool pv_orbis_top_left(PvOrbisVertex a,PvOrbisVertex b){
    return b.y>a.y||(b.y==a.y&&b.x<a.x);
}
static inline void pv_orbis_triangle(uint32_t *dst,PvOrbisVertex a,PvOrbisVertex b,PvOrbisVertex c,uint32_t ink){
    float area=pv_orbis_edge(a,b,c.x,c.y);
    if(fabsf(area)<.0001f)return;
    if(area<0){PvOrbisVertex tmp=b;b=c;c=tmp;area=-area;}
    int x0=(int)floorf(fminf(a.x,fminf(b.x,c.x))),x1=(int)ceilf(fmaxf(a.x,fmaxf(b.x,c.x)));
    int y0=(int)floorf(fminf(a.y,fminf(b.y,c.y))),y1=(int)ceilf(fmaxf(a.y,fmaxf(b.y,c.y)));
    if(x0<0)x0=0;
    if(y0<0)y0=0;
    if(x1>PV_ORBIS_W)x1=PV_ORBIS_W;
    if(y1>PV_ORBIS_H)y1=PV_ORBIS_H;
    if(x0>=x1||y0>=y1)return;
    float inv=1.f/area;
    bool t0=pv_orbis_top_left(b,c),t1=pv_orbis_top_left(c,a),t2=pv_orbis_top_left(a,b);
    for(int y=y0;y<y1;y++){
        float e0=pv_orbis_edge(b,c,x0+.5f,y+.5f);
        float e1=pv_orbis_edge(c,a,x0+.5f,y+.5f);
        float e2=pv_orbis_edge(a,b,x0+.5f,y+.5f);
        for(int x=x0;x<x1;x++){
            if((e0>0||(e0==0&&t0))&&(e1>0||(e1==0&&t1))&&(e2>0||(e2==0&&t2))){
                float alpha=(e0*a.a+e1*b.a+e2*c.a)*inv;
                if(alpha>0.f){
                    unsigned v=(unsigned)fminf(alpha,255.f);
                    dst[y*PV_ORBIS_W+x]=pv_orbis_mix(dst[y*PV_ORBIS_W+x],ink,v);
                }
            }
            e0-=c.y-b.y;e1-=a.y-c.y;e2-=b.y-a.y;
        }
    }
}
static inline void pv_orbis_paint(uint32_t *dst,uint32_t ms,bool custom,uint32_t primary,uint32_t secondary){
    /* Keep the Orbis motion, never its fixed blue palette. Theme constants
     * are RGB; the painter expects Vita A8B8G8R8 pixels. Resolve defaults
     * here so every caller, including the recovery screen, uses the theme. */
    if(!custom){
        primary=pv_theme_pixel(PV_PRIMARY_DEFAULT);
        secondary=pv_theme_pixel(PV_SECONDARY_DEFAULT);
    }
    uint32_t top=pv_orbis_mix(pv_orbis_rgb(14,14,16),secondary,38);
    uint32_t bottom=pv_orbis_mix(pv_orbis_rgb(10,10,12),secondary,16);
    for(int y=0;y<PV_ORBIS_H;y++){
        uint32_t c=pv_orbis_mix(top,bottom,(unsigned)y*256u/(PV_ORBIS_H-1));
        if(y<65)c=pv_orbis_mix(c,primary,16u*(65u-(unsigned)y)/65u);
        for(int x=0;x<PV_ORBIS_W;x++)dst[y*PV_ORBIS_W+x]=c;
    }
    for(int layer=0;layer<2;layer++){
        PvOrbisVertex v[PV_ORBIS_N][PV_ORBIS_BANDS+1];
        pv_orbis_mesh((float)ms*.001f,layer,v);
        for(int j=0;j<PV_ORBIS_BANDS;j++){
            uint32_t ink=pv_orbis_mix(secondary,primary,(unsigned)(j+1)*51u);
            for(int i=0;i<PV_ORBIS_N-1;i++){
                pv_orbis_triangle(dst,v[i][j],v[i][j+1],v[i+1][j],ink);
                pv_orbis_triangle(dst,v[i][j+1],v[i+1][j+1],v[i+1][j],ink);
            }
        }
    }
}
/* Full menu paint cost, not background-only. Freeze automatic redraws
 * on slow hardware until process restart; user actions always redraw. */
static inline unsigned pv_orbis_period(uint64_t us){
    return us>=45000u?0u:us>=25000u?250000u:100000u;
}
#endif

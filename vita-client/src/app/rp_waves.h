// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_RP_WAVES_H
#define PV_RP_WAVES_H
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
/* Port of the Waves geometry and dust equations in VitaRPS5
 * vita/src/ui/ui_background.c and vita/include/ui/ui_theme.h,
 * mauricio-gg/vitaki-vitarps5 e0a2fe8da71779c3c9ccb7f7d59a68b4a53c013d.
 * Original AGPL-3.0-only with OpenSSL exception; see upstream notice.
 * Adaptation: software rasterization instead of vita2d GPU strips. */
enum {PV_WAVE_COUNT=5,PV_WAVE_COLS=69,PV_WAVE_STEP=15,PV_WAVE_DUST=36};
typedef struct {float center,thickness,highlight,line_width,alpha,line_alpha;} PvWaveSample;
static inline float pv_wave_fade(float x){
    float u=x/960.0f;
    if(u<=0.0f||u>=1.0f)return 0;
    if(u<0.30f)return u/0.30f;
    if(u<0.70f)return 1.0f-(u-0.30f)/0.40f*0.10f;
    return 0.9f*(1.0f-u)/0.30f;
}
static inline PvWaveSample pv_wave_sample(unsigned i,float x,float ms){
    float k=(float)i/4.0f,fi=(float)i,amp=40.0f+60.0f*k,speed=0.00014f+0.00022f*k;
    float center=310.0f+28.0f*fi-20.0f*k+
        sinf(x*0.0048f+ms*speed*1.3f+fi*1.7f)*amp+
        sinf(x*0.011f-ms*speed+fi)*amp*0.28f;
    float thick=34.0f+34.0f*k+sinf(x*0.0038f+fi+ms*0.0002f)*(16.0f+20.0f*k);
    float highlight=center+sinf(x*0.02f+ms*0.0005f+fi)*thick*0.1f;
    return (PvWaveSample){center,thick,highlight,1.0f+k,(0.07f+0.15f*k)*pv_wave_fade(x)*1.4f,0.05f+0.16f*k};
}
typedef struct {float x,y,radius,alpha;} PvWaveDust;
static inline PvWaveDust pv_wave_dust(unsigned i,float ms){
    float x=(float)((i*9301u+49297u)%233280u)/233280.0f*960.0f;
    float y=(float)((i*7919u+1013u)%233280u)/233280.0f*544.0f;
    float radius=0.5f+(float)((i*37u)%10u)/12.0f,phase=(float)i*1.3f;
    return (PvWaveDust){fmodf(x+ms*0.004f*radius,960.0f),y+sinf(ms*0.0004f+phase)*6.0f,
        radius,(0.3f+0.3f*sinf(ms*0.0012f+phase))*0.5f};
}
static inline unsigned pv_wave_period(uint64_t paint_us){
    return paint_us>=45000u?200000u:paint_us>=25000u?100000u:66667u;
}
#endif

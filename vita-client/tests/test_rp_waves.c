// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/app/rp_waves.h"
#include "../src/app/tabler_masks.h"
#include <assert.h>
#include <string.h>
int main(void){
    assert(PV_WAVE_COLS==69&&PV_WAVE_COUNT==5&&PV_WAVE_DUST==36);
    assert(pv_wave_fade(0)==0&&pv_wave_fade(960)==0&&pv_wave_fade(288)>0.99f);
    for(unsigned i=0;i<PV_WAVE_COUNT;i++){
        PvWaveSample a=pv_wave_sample(i,480,0),b=pv_wave_sample(i,480,12345);
        assert(fabsf(a.center-b.center)>0.001f);
        for(unsigned t=0;t<=3600000;t+=120000)for(int x=-30;x<=990;x+=15){
            PvWaveSample s=pv_wave_sample(i,(float)x,(float)t);
            assert(isfinite(s.center)&&s.thickness>0&&s.alpha>=0&&s.alpha<=1&&s.line_alpha<=1);
        }
    }
    for(unsigned i=0;i<PV_WAVE_DUST;i++){PvWaveDust d=pv_wave_dust(i,12345);assert(d.x>=0&&d.x<960&&d.alpha>=0&&d.alpha<=.31f);}
    assert(pv_wave_period(0)==66667&&pv_wave_period(25000)==100000&&pv_wave_period(45000)==200000);
    for(unsigned i=0;i<PV_ICON_COUNT;i++){
        assert(strlen(pv_icon_mask[i])==PV_ICON_SIZE*PV_ICON_SIZE);
        unsigned on=0;for(const char *p=pv_icon_mask[i];*p;p++){assert((*p>='0'&&*p<='9')||(*p>='a'&&*p<='f'));if(*p!='0')on++;}
        assert(on>20&&on<PV_ICON_SIZE*PV_ICON_SIZE);
    }
    return 0;
}

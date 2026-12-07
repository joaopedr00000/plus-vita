// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/adaptive_stream.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 assert(pv_profile_next(6000)==10000&&pv_profile_next(10000)==15000&&pv_profile_next(15000)==6000);
 assert(pv_profile_cap(0)==15000&&pv_profile_queue(6000)==4&&pv_profile_queue(15000)==8);
 assert(pv_profile_audio(6000)==8&&pv_profile_audio(10000)==8&&pv_profile_audio(15000)==10);
 assert(pv_profile_reorder(6000)==4000&&pv_profile_reorder(10000)==8000&&pv_profile_reorder(15000)==12000);
 assert(pv_profile_reorder_initial(6000)==12000&&pv_profile_reorder_initial(15000)==20000);
 assert(pv_audio_block(6000)==512&&pv_audio_block(10000)==960);
 unsigned r=12000;
 for(unsigned i=0;i<50;i++) { r=pv_reorder_adjust(4000,r,1,0); }
 assert(r==20000);
 for(unsigned i=0;i<50;i++) { r=pv_reorder_adjust(4000,r,0,0); }
 assert(r==4000);
 assert(pv_reorder_adjust(4000,16000,0,1)==12000);
 assert(pv_reorder_adjust(4000,20000,0,10)==4000);
 assert(pv_reorder_adjust(12000,30000,0,2)==16875);
 assert(pv_reorder_adjust(8000,25000,2,1)==26000);
 assert(pv_audio_queue_limit(5)==14&&pv_audio_queue_limit(8)==14&&pv_audio_queue_limit(11)==17);
 assert(pv_audio_queue_limit(0)==14&&pv_audio_queue_limit(100)==22);
 assert(pv_present_due(4,100000,1,true));
 assert(pv_present_due(0,100000,1,false));
 assert(pv_present_due(1,15999,1,false)&&!pv_present_due(1,16000,1,false));
 assert(!pv_present_due(2,0,49,false)&&pv_present_due(2,0,50,false));
 assert(!pv_input_stale(100000,0)&&!pv_input_stale(100999,1000)&&pv_input_stale(101000,1000));
 assert(!pv_input_stale(999,1000));
 assert(pv_pcm_trim(5,4,true,480)==4&&pv_pcm_trim(6,4,true,480)==9);
 assert(pv_pcm_trim(8,4,false,480)==0&&pv_pcm_trim(4,4,true,480)==0);
 int16_t pcm[960];for(unsigned j=0;j<480;j++){pcm[j*2]=(int16_t)j;pcm[j*2+1]=-(int16_t)j;}
 assert(pv_pcm_shorten(pcm,480,2,9)==471&&pcm[940]==479&&pcm[941]==-479);
 unsigned a=8;
 assert(pv_audio_adjust(8,8,true)==10&&pv_audio_adjust(8,15,true)==16);
 for(unsigned i=0;i<20;i++) { a=pv_audio_adjust(8,a,true); }
 assert(a==16);
 for(unsigned i=0;i<20;i++) { a=pv_audio_adjust(8,a,false); }
 assert(a==8&&PV_AUDIO_CLEAN_UNITS==3000u);
 assert(pv_retry_rate(15000,15000)==12000&&pv_retry_rate(6000,6000)==4800&&pv_retry_rate(6000,2500)==2500);
 assert(!pv_audio_discontinuity(0,1500000)&&!pv_audio_discontinuity(100000,99999));
 assert(!pv_audio_discontinuity(100000,349999)&&pv_audio_discontinuity(100000,350000));
 assert(pv_audio_discontinuity(100000,1440000));
 assert(!pv_wifi_expired(100,1899)&&pv_wifi_expired(100,1900)&&!pv_wifi_expired(100,99));
 PvCadence cadence={0};
 for(unsigned i=0;i<9;i++)pv_cadence_observe(&cadence,100000u+i*16667u);
 assert(pv_cadence_60(&cadence)&&pv_b429_queue(4,true)==8&&pv_b429_queue(6,false)==6);
 pv_cadence_observe(&cadence,cadence.last_us+33333u);assert(!pv_cadence_60(&cadence));
 assert(pv_b429_present(2,16666,1,false)&&!pv_b429_present(2,16667,1,false));
 assert(pv_b429_present(2,100000,50,false)&&pv_b429_present(2,100000,0,true));
 assert(pv_b429_present(0,100000,0,false));
 puts("adaptive streaming policy passed");return 0;
}

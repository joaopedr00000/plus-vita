// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/app/orbis_background.h"
#include <assert.h>
#include <string.h>
static uint32_t a[PV_ORBIS_W*PV_ORBIS_H+2],b[PV_ORBIS_W*PV_ORBIS_H+2];
int main(void){
    a[0]=a[PV_ORBIS_W*PV_ORBIS_H+1]=0x12345678;
    pv_orbis_paint(a+1,0,false,0,0);
    pv_orbis_paint(b+1,0,false,0,0);
    assert(!memcmp(a+1,b+1,PV_ORBIS_W*PV_ORBIS_H*4));
    pv_orbis_paint(b+1,9000,false,0,0);
    assert(memcmp(a+1,b+1,PV_ORBIS_W*PV_ORBIS_H*4));
    for(unsigned t=0;t<=112000;t+=7000){
        pv_orbis_paint(a+1,t,false,0,0);
        assert(a[0]==0x12345678&&a[PV_ORBIS_W*PV_ORBIS_H+1]==0x12345678);
        for(unsigned i=1;i<=PV_ORBIS_W*PV_ORBIS_H;i++)assert((a[i]>>24)==255u);
    }
    pv_orbis_paint(a+1,0,true,0xff40c0ff,0xff305080);
    pv_orbis_paint(b+1,0,false,0,0);
    assert(memcmp(a+1,b+1,PV_ORBIS_W*PV_ORBIS_H*4));
    /* Default theme must exactly equal the explicit canonical gold palette. */
    pv_orbis_paint(a+1,9000,false,0,0);
    pv_orbis_paint(b+1,9000,true,pv_theme_pixel(PV_PRIMARY_DEFAULT),pv_theme_pixel(PV_SECONDARY_DEFAULT));
    assert(!memcmp(a+1,b+1,PV_ORBIS_W*PV_ORBIS_H*4));
    for(unsigned i=1;i<=PV_ORBIS_W*PV_ORBIS_H;i++){
        unsigned r=a[i]&255u,g=(a[i]>>8)&255u,blue=(a[i]>>16)&255u;
        assert(r>=g&&g>=blue);
    }
    /* Custom colors are honored, rather than forcing the default gold. */
    pv_orbis_paint(b+1,9000,true,pv_theme_pixel(0x40a0ffu),pv_theme_pixel(0x2050b0u));
    assert(memcmp(a+1,b+1,PV_ORBIS_W*PV_ORBIS_H*4));
    assert(pv_orbis_period(1000)==100000&&pv_orbis_period(25000)==250000&&pv_orbis_period(45000)==0);
    return 0;
}

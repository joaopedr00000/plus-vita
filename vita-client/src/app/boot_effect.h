// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_BOOT_EFFECT_H
#define PV_BOOT_EFFECT_H
#include <stdint.h>
/* One continuous diagonal specular sweep every 2.4 seconds.
 * Keep the original wallpaper intact outside the central logo region. */
static inline unsigned pv_boot_highlight(int x,int y,uint64_t elapsed){
    unsigned t=(unsigned)(elapsed%2400000u);
    int center=-160+(int)(t*760ull/2400000u);
    int d=(x-320)+(y-120)/2-center;
    if(d<0)d=-d;
    return d<64?(unsigned)(64-d)*2u:0u;
}
static inline void pv_boot_sheen(uint32_t *p,int pitch,uint64_t elapsed){
    for(int y=120;y<380;y++){
        uint32_t *row=p+y*pitch;
        for(int x=320;x<645;x++){
            uint32_t c=row[x];
            unsigned r=c&255u,g=(c>>8)&255u,b=(c>>16)&255u;
            unsigned high=r>g?r:g; if(b>high)high=b;
            unsigned low=r<g?r:g; if(b<low)low=b;
            /* Saturated bright pixels are the logo, not the dark background. */
            if(high<88||high-low<42)continue;
            unsigned a=pv_boot_highlight(x,y,elapsed);
            if(!a)continue;
            r+=(255-r)*a/256;g+=(255-g)*a/256;b+=(255-b)*a/256;
            row[x]=0xff000000u|(b<<16)|(g<<8)|r;
        }
    }
}
#endif

// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_HEVC_FOCUS_MATRIX_H
#define PV_HEVC_FOCUS_MATRIX_H
#define PV_ULT_CASES 8u
typedef struct {const char *fixture;unsigned w,h,fps,kbps,frames,profile,family,repeat,clock;} LabCase;
/* No clock changes in this laboratory. The existing helper is never called. */
static inline void lab_clock(unsigned index,int out[4]){(void)index;out[0]=500;out[1]=222;out[2]=222;out[3]=166;}
static inline unsigned lab_matrix(LabCase *out,unsigned cap){
    if(cap<PV_ULT_CASES)return 0;
    const unsigned p[]={0,1,0,2,3,4,5,6};
    for(unsigned i=0;i<PV_ULT_CASES;i++)out[i]=(LabCase){i<2?"stress":"soak",1280,720,60,2000,i<2?240:3600,p[i],i<2?0:2,0,0};
    return PV_ULT_CASES;
}
#endif

// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_HEVC_ULT_MATRIX_H
#define PV_HEVC_ULT_MATRIX_H
#define PV_ULT_CASES 648u
typedef struct {const char *fixture;unsigned w,h,fps,kbps,frames,profile,family,repeat,clock;} LabCase;
static inline void lab_clock(unsigned index,int out[4]){
    unsigned i=index-1;const int arm[]={333,444,500},other[]={166,222};
    out[0]=arm[i/4];out[1]=other[(i/2)%2];out[2]=other[i%2];out[3]=166;
}
static inline unsigned lab_matrix(LabCase *out,unsigned cap){
    unsigned n=0;
#define ADD(F,W,H,FPS,K,N,P,FAM,R,C) do{if(n>=cap)return 0;out[n++]=(LabCase){F,W,H,FPS,K,N,P,FAM,R,C};}while(0)
    const unsigned sizes[][2]={{1280,720},{960,540},{854,480}};
    const unsigned rates[]={2000,3000,5000};
    const unsigned order[]={0,8,4,13,9,10,11,17,18,19,20,21,22,23,24,25,26,27,28,29,2,3,5,6,1,7,14,15,16,12};
    for(unsigned i=0;i<3;i++)for(unsigned f=0;f<(i==2?1:2);f++)for(unsigned k=0;k<3;k++)for(unsigned p=0;p<30;p++){
        unsigned fps=f?30:60;
        ADD("stress",sizes[i][0],sizes[i][1],fps,rates[k],fps*4,order[p],0,0,0);
    }
    const char *const extra[]={"easy","motion","slices4","wppoff","highrate"};
    const unsigned pick[]={2,11,13,17,18,28};
    for(unsigned i=0;i<5;i++)for(unsigned p=0;p<6;p++)ADD(extra[i],1280,720,60,i==4?8000:3000,240,pick[p],1,0,0);
    const unsigned soak_profiles[]={11,13,17,18,22,25};
    for(unsigned r=0;r<4;r++)for(unsigned i=0;i<3;i++)for(unsigned p=0;p<6;p++)
        ADD("soak",i==2?960:1280,i==2?540:720,60,i==0?2000:i==1?5000:3000,3600,soak_profiles[p],2,r,0);
    const unsigned clock_profiles[]={11,13,17,18};
    for(unsigned c=1;c<=12;c++)for(unsigned i=0;i<2;i++)for(unsigned p=0;p<4;p++)
        ADD("stress",sizes[i][0],sizes[i][1],60,3000,240,clock_profiles[p],3,0,c);
#undef ADD
    return n;
}
#endif

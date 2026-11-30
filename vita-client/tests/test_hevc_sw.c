// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/hevc_sw.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned read32(FILE *f){unsigned char b[4];assert(fread(b,1,4,f)==4);return (unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    unsigned count=read32(f),w=read32(f),h=read32(f);
    assert(count&&count<=300&&w<=1280&&h<=720);
    PvHevcSw *d=pv_hevc_open(w,h,2);assert(d);
    unsigned char *au=malloc(2u*1024u*1024u),*rgba=malloc(960u*544u*4u);
    assert(au&&rgba);unsigned displayed=0,pw=0,ph=0;
    for(unsigned i=0;i<count;i++){
        unsigned n=read32(f);assert(n&&n<=2u*1024u*1024u);
        assert(fread(au,1,n,f)==n);bool produced=false;
        assert(pv_hevc_decode(d,NULL,0,au,n,rgba,960,960,544,&produced,&pw,&ph)==0);
        if(produced){assert(pw==w&&ph==h);displayed++;}
    }
    assert(fgetc(f)==EOF);
    assert(displayed>=count-4);
    bool produced=true;assert(pv_hevc_decode(d,NULL,0,au,2,rgba,960,960,544,&produced,&pw,&ph)<0&&!produced);
    printf("HEVC decoded %u/%u pictures at %ux%u\n",displayed,count,w,h);
    free(au);free(rgba);pv_hevc_close(d);fclose(f);return 0;
}

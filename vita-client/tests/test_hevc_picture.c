// SPDX-License-Identifier: AGPL-3.0-only
#include "../src/platform/hevc_sw.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static unsigned read32(FILE *f){unsigned char b[4];assert(fread(b,1,4,f)==4);return (unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24);}
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);unsigned n=read32(f),w=read32(f),h=read32(f);
 PvHevcSw *d=pv_hevc_open_frame(w,h,3);assert(d);unsigned char *au=malloc(2u*1024u*1024u);assert(au);
 unsigned count=0;PvHevcPicture pic;bool made=false;
 for(unsigned i=0;i<n;i++){unsigned size=read32(f);assert(size<=2u*1024u*1024u&&fread(au,1,size,f)==size);
 assert(pv_hevc_decode_picture(d,NULL,0,au,size,i==0,i+1,&pic,&made)==0);
 if(made){assert(pic.width==w&&pic.height==h&&pic.pts==(int64_t)count+1);count++;}}
 for(unsigned i=0;i<4;i++){assert(pv_hevc_drain_picture(d,&pic,&made)==0);if(!made)break;assert(pic.pts==(int64_t)count+1);count++;}
 assert(count==n);pv_hevc_close(d);free(au);fclose(f);return 0;
}

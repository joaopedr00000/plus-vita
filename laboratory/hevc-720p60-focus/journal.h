// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_FOCUS_JOURNAL_H
#define PV_FOCUS_JOURNAL_H
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include "matrix.h"
#define PV_JOURNAL_N PV_ULT_CASES
// Append-only records. Ignore truncated records (no newline); never trust out-of-range IDs.
static int pv_journal_load(const char *path,unsigned char *states){
    memset(states,0,PV_JOURNAL_N);
    FILE *f=fopen(path,"r");if(!f)return errno==ENOENT?0:-1;
    char line[96],mark,extra;unsigned id;
    while(fgets(line,sizeof(line),f)){
        if(!strchr(line,'\n')){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}
        if(sscanf(line,"PVFOCUS %u %c %c",&id,&mark,&extra)!=2||id>=PV_JOURNAL_N)continue;
        if(mark=='B'||mark=='D'||mark=='Q')states[id]=(unsigned char)mark;
        else if(mark=='S')states[id]=0;
    }
    int rc=ferror(f)?-1:0;if(fclose(f)!=0)rc=-1;return rc;
}
static int pv_journal_write(const char *path,unsigned id,char mark){
    if(id>=PV_JOURNAL_N||!strchr("BDQS",mark)||!mark)return -1;
    FILE *f=fopen(path,"a");if(!f)return -1;
    // Leading newline prevents a torn previous record from swallowing this one.
    int rc=fprintf(f,"!\nPVFOCUS %u %c\n",id,mark)<0?-1:0;
    if(fflush(f)!=0)rc=-1;if(fclose(f)!=0)rc=-1;return rc;
}
#endif

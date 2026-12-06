// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_REMOTE_ACCOUNT_LINK_H
#define PV_REMOTE_ACCOUNT_LINK_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define PV_RP_ID_CAP 21
#define PV_RP_LINK_PATH "ux0:data/VitaPlusRemoteBeta/Settings/remote-account.link"
#define PV_RP_LINK_TTL 300
/* Only nonzero decimal PSN ID. Never guess an ID from an opaque identifier. */
static inline bool pv_rp_decimal_id(const char *s){
    if(!s||!*s||s[0]=='0')return false;
    uint64_t n=0;unsigned len=0;
    for(;*s;s++){
        if(++len>20||*s<'0'||*s>'9')return false;
        unsigned digit=(unsigned)(*s-'0');
        if(n>(UINT64_MAX-digit)/10u)return false;
        n=n*10u+digit;
    }
    return n!=0;
}
static inline bool pv_rp_link_fresh(uint64_t now,uint64_t issued){
    return issued>=1577836800ULL&&now>=issued&&now-issued<=PV_RP_LINK_TTL;
}
static inline bool pv_rp_link_can_import(bool paired,bool manual_selected,bool manual_valid){
    return !paired&&!manual_selected&&!manual_valid;
}
static inline void pv_rp_link_clear(void){
    remove(PV_RP_LINK_PATH ".tmp");remove(PV_RP_LINK_PATH);
}
static inline bool pv_rp_link_write(const char *id){
    pv_rp_link_clear();
    time_t now=time(NULL);
    if(!pv_rp_decimal_id(id)||now<(time_t)1577836800)return false;
    FILE *f=fopen(PV_RP_LINK_PATH ".tmp","wb");if(!f)return false;
    bool ok=fprintf(f,"PV-RP1 %llu %s\n",(unsigned long long)now,id)>0;
    if(fflush(f)!=0)ok=false;
    if(fclose(f)!=0)ok=false;
    if(ok&&rename(PV_RP_LINK_PATH ".tmp",PV_RP_LINK_PATH)==0)return true;
    pv_rp_link_clear();return false;
}
/* Consume before applying. Exact bounded format; no import if removal fails. */
static inline bool pv_rp_link_take(char id[PV_RP_ID_CAP]){
    id[0]=0;
    FILE *f=fopen(PV_RP_LINK_PATH,"rb");if(!f)return false;
    char buf[64]={0};size_t len=fread(buf,1,sizeof(buf)-1,f);
    bool ok=!ferror(f)&&feof(f)&&len>0&&!memchr(buf,0,len);
    if(fclose(f)!=0)ok=false;
    if(remove(PV_RP_LINK_PATH)!=0)ok=false;
    if(!ok||strncmp(buf,"PV-RP1 ",7)||buf[len-1]!='\n')return false;
    buf[len-1]=0;char *stamp=buf+7,*raw=strchr(stamp,' ');
    if(!raw)return false;
    *raw++=0;
    if(!pv_rp_decimal_id(stamp)||!pv_rp_decimal_id(raw))return false;
    uint64_t issued=0;
    for(const char *p=stamp;*p;p++)issued=issued*10u+(unsigned)(*p-'0');
    time_t now=time(NULL);
    if(now<(time_t)1577836800||!pv_rp_link_fresh((uint64_t)now,issued))return false;
    memcpy(id,raw,strlen(raw)+1);return true;
}
#endif

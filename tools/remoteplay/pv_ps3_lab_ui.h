// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PS3_LAB_UI_H
#define PV_PS3_LAB_UI_H
#include <psp2/net/net.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <vita2d.h>
#include "pv_ps3_probe.h"
#include "ui/ui_text.h"
/* This lab uses the already-initialized RPS5 networking and renderer.
 * Never launches a PS4/PS5 session or changes saved hosts/credentials. */
enum { PV_PS3_IDLE,PV_PS3_UDP,PV_PS3_TCP,PV_PS3_FOUND,PV_PS3_OPEN,PV_PS3_TIMEOUT,PV_PS3_ERROR };
typedef struct {
    int fd,ep,state,code;
    unsigned oct[4],selected,received,rejected;
    uint64_t started,deadline;
    char found[16];
} PvPs3Lab;
static void pv_ps3_trace(const PvPs3Lab *s,const char *stage){
    FILE *f=fopen("ux0:data/VitaPlus/Logs/PS3-RemotePlay-Lab.log","a");
    if(f){fprintf(f,"B15 %s status=%d code=0x%08X received=%u rejected=%u elapsed_ms=%llu\n",stage,s->state,(unsigned)s->code,s->received,s->rejected,(unsigned long long)(s->started?(sceKernelGetProcessTimeWide()-s->started)/1000:0));fclose(f);}
}
static void pv_ps3_close(PvPs3Lab *s){
    if(s->ep>=0){sceNetEpollDestroy(s->ep);s->ep=-1;}
    if(s->fd>=0){sceNetSocketClose(s->fd);s->fd=-1;}
}
static void pv_ps3_finish(PvPs3Lab *s,int state,int code){
    s->state=state;s->code=code;pv_ps3_close(s);pv_ps3_trace(s,"finish");
}
static void pv_ps3_ip(const PvPs3Lab *s,char out[16]){
    snprintf(out,16,"%u.%u.%u.%u",s->oct[0],s->oct[1],s->oct[2],s->oct[3]);
}
static void pv_ps3_start(PvPs3Lab *s,bool broadcast,bool tcp){
    pv_ps3_close(s);s->received=s->rejected=0;s->code=0;s->found[0]=0;
    s->started=sceKernelGetProcessTimeWide();s->deadline=s->started+3000000u;
    s->state=tcp?PV_PS3_TCP:PV_PS3_UDP;
    pv_ps3_trace(s,tcp?"tcp.start":broadcast?"udp.broadcast":"udp.direct");
    if(!broadcast&&!pv_ps3_private_ip(s->oct)){pv_ps3_finish(s,PV_PS3_ERROR,-2);return;}
    char ip[16];pv_ps3_ip(s,ip);
    SceNetSockaddrIn a={0};a.sin_len=sizeof(a);a.sin_family=SCE_NET_AF_INET;a.sin_port=sceNetHtons(PV_PS3_PORT);
    if(sceNetInetPton(SCE_NET_AF_INET,broadcast?"255.255.255.255":ip,&a.sin_addr)!=1){pv_ps3_finish(s,PV_PS3_ERROR,-3);return;}
    s->fd=sceNetSocket("pv_ps3_lab",SCE_NET_AF_INET,tcp?SCE_NET_SOCK_STREAM:SCE_NET_SOCK_DGRAM,0);
    if(s->fd<0){pv_ps3_finish(s,PV_PS3_ERROR,s->fd);return;}
    int one=1,rc=sceNetSetsockopt(s->fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&one,sizeof(one));
    if(rc<0){pv_ps3_finish(s,PV_PS3_ERROR,rc);return;}
    if(!tcp){
        if(broadcast){rc=sceNetSetsockopt(s->fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_BROADCAST,&one,sizeof(one));if(rc<0){pv_ps3_finish(s,PV_PS3_ERROR,rc);return;}}
        rc=sceNetSendto(s->fd,"SRCH",4,0,(SceNetSockaddr*)&a,sizeof(a));
        if(rc!=4)pv_ps3_finish(s,PV_PS3_ERROR,rc);
    }else{
        rc=sceNetConnect(s->fd,(SceNetSockaddr*)&a,sizeof(a));
        if(rc==0){pv_ps3_finish(s,PV_PS3_OPEN,0);return;}
        if((uint32_t)rc!=(uint32_t)SCE_NET_ERROR_EINPROGRESS&&(uint32_t)rc!=(uint32_t)SCE_NET_ERROR_EWOULDBLOCK){pv_ps3_finish(s,PV_PS3_ERROR,rc);return;}
        s->ep=sceNetEpollCreate("pv_ps3_tcp",0);
        if(s->ep<0){pv_ps3_finish(s,PV_PS3_ERROR,s->ep);return;}
        SceNetEpollEvent ev={0};ev.events=SCE_NET_EPOLLOUT|SCE_NET_EPOLLERR|SCE_NET_EPOLLHUP;
        rc=sceNetEpollControl(s->ep,SCE_NET_EPOLL_CTL_ADD,s->fd,&ev);
        if(rc<0)pv_ps3_finish(s,PV_PS3_ERROR,rc);
    }
}
static void pv_ps3_poll(PvPs3Lab *s){
    if(s->state!=PV_PS3_UDP&&s->state!=PV_PS3_TCP)return;
    if(sceKernelGetProcessTimeWide()>=s->deadline){pv_ps3_finish(s,PV_PS3_TIMEOUT,0);return;}
    if(s->state==PV_PS3_TCP){
        SceNetEpollEvent ev={0};int rc=sceNetEpollWait(s->ep,&ev,1,0);
        if(rc<0){pv_ps3_finish(s,PV_PS3_ERROR,rc);return;}
        if(rc>0){int error=0;unsigned len=sizeof(error);rc=sceNetGetsockopt(s->fd,SCE_NET_SOL_SOCKET,SCE_NET_SO_ERROR,&error,&len);
            pv_ps3_finish(s,rc==0&&error==0?PV_PS3_OPEN:PV_PS3_ERROR,rc<0?rc:error);}
        return;
    }
    /* Bound work per UI frame even on a busy LAN. */
    for(unsigned i=0;i<8;i++){
        uint8_t b[512];SceNetSockaddrIn from={0};unsigned len=sizeof(from);
        int n=sceNetRecvfrom(s->fd,b,sizeof(b),0,(SceNetSockaddr*)&from,&len);
        if(n<0){if((uint32_t)n!=(uint32_t)SCE_NET_ERROR_EWOULDBLOCK)pv_ps3_finish(s,PV_PS3_ERROR,n);break;}
        s->received++;
        if(!pv_ps3_response(b,(size_t)n)||len<sizeof(from)||from.sin_family!=SCE_NET_AF_INET){s->rejected++;continue;}
        if(!sceNetInetNtop(SCE_NET_AF_INET,&from.sin_addr,s->found,sizeof(s->found))){s->rejected++;continue;}
        unsigned a[4];if(sscanf(s->found,"%u.%u.%u.%u",&a[0],&a[1],&a[2],&a[3])!=4||!pv_ps3_private_ip(a)){s->rejected++;continue;}
        memcpy(s->oct,a,sizeof(a));pv_ps3_finish(s,PV_PS3_FOUND,0);break;
    }
}
static void pv_ps3_lab_run(void){
    PvPs3Lab s={.fd=-1,.ep=-1,.oct={192,168,1,100}};
    unsigned prev=0xffffffffu;bool done=false;pv_ps3_trace(&s,"open");
    while(!done){
        SceCtrlData pad={0};unsigned pressed=0;
        if(sceCtrlPeekBufferPositive(0,&pad,1)>0){pressed=pad.buttons&~prev;prev=pad.buttons;}
        if(pressed&SCE_CTRL_CIRCLE){done=true;continue;}
        bool busy=s.state==PV_PS3_UDP||s.state==PV_PS3_TCP;
        if(!busy){
            if(pressed&SCE_CTRL_LEFT)s.selected=(s.selected+3)%4;
            if(pressed&SCE_CTRL_RIGHT)s.selected=(s.selected+1)%4;
            if(pressed&SCE_CTRL_UP)s.oct[s.selected]=(s.oct[s.selected]+1)%256;
            if(pressed&SCE_CTRL_DOWN)s.oct[s.selected]=(s.oct[s.selected]+255)%256;
            if(pressed&SCE_CTRL_CROSS)pv_ps3_start(&s,true,false);
            if(pressed&SCE_CTRL_SQUARE)pv_ps3_start(&s,false,false);
            if(pressed&SCE_CTRL_TRIANGLE)pv_ps3_start(&s,false,true);
        }
        pv_ps3_poll(&s);
        char line[120],ip[16];pv_ps3_ip(&s,ip);
        const char *status="Ready - pairing is not implemented";
        switch(s.state){
        case PV_PS3_UDP:status="Waiting for PREMO discovery reply...";break;
        case PV_PS3_TCP:status="Checking TCP port 9293...";break;
        case PV_PS3_FOUND:status="PREMO RESP received - console candidate found";break;
        case PV_PS3_OPEN:status="TCP port open - does not prove PS3 identity";break;
        case PV_PS3_TIMEOUT:status="No reply before timeout";break;
        case PV_PS3_ERROR:status="Network error / invalid private IP";break;
        default:break;
        }
        vita2d_start_drawing();vita2d_clear_screen();
        vita2d_draw_rectangle(0,0,960,544,RGBA8(16,16,18,255));
        ui_text_draw_face(UI_FACE_T28,36,62,RGBA8(225,190,105,255),"PS3 Remote Play - B15 Lab");
        ui_text_draw_face(UI_FACE_T20_REGULAR,36,112,RGBA8(240,240,240,255),"Open Network > Remote Play on your PS3.");
        ui_text_draw_face(UI_FACE_T20,36,150,RGBA8(220,220,220,255),"X: broadcast discovery   Square: direct UDP   Triangle: TCP check");
        snprintf(line,sizeof(line),"Target: %s   Octet %u/4",ip,s.selected+1);
        ui_text_draw_face(UI_FACE_T28,36,212,RGBA8(225,190,105,255),line);
        ui_text_draw_face(UI_FACE_T20,36,248,RGBA8(220,220,220,255),"D-pad left/right: select octet; up/down: edit value");
        ui_text_draw_face(UI_FACE_T20_REGULAR,36,318,RGBA8(240,240,240,255),status);
        snprintf(line,sizeof(line),"Code: 0x%08X | packets: %u | rejected: %u",(unsigned)s.code,s.received,s.rejected);
        ui_text_draw_face(UI_FACE_T20,36,356,RGBA8(220,220,220,255),line);
        ui_text_draw_face(UI_FACE_T20,36,410,RGBA8(220,220,220,255),"Discovery only. No PIN, authentication, video or audio yet.");
        ui_text_draw_face(UI_FACE_T20,36,480,RGBA8(225,190,105,255),"Circle: back / cancel | Log: VitaPlus/Logs/PS3-RemotePlay-Lab.log");
        vita2d_end_drawing();vita2d_swap_buffers();
        sceKernelDelayThread(1000);
    }
    pv_ps3_close(&s);pv_ps3_trace(&s,"close");
    /* Do not forward the close button to the Home selector. */
    for(unsigned i=0;i<100;i++){SceCtrlData p={0};if(sceCtrlPeekBufferPositive(0,&p,1)>0&&!(p.buttons&SCE_CTRL_CIRCLE))break;sceKernelDelayThread(10000);}
}
#endif

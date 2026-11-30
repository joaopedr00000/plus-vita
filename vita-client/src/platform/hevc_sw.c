// SPDX-License-Identifier: AGPL-3.0-only
#include "hevc_sw.h"
#include "hevc_annexb.h"
#include <libavcodec/avcodec.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
struct PvHevcSw {
    AVCodecContext *ctx;
    AVPacket *packet;
    AVFrame *frame;
    struct SwsContext *scale;
    unsigned width,height;
    bool draining;
};
void pv_hevc_close(PvHevcSw *s){
    if(!s)return;
    sws_freeContext(s->scale);av_frame_free(&s->frame);
    av_packet_free(&s->packet);avcodec_free_context(&s->ctx);free(s);
}
static enum AVPixelFormat select_format(AVCodecContext *ctx,const enum AVPixelFormat *formats){
    (void)ctx;
    for(;*formats!=AV_PIX_FMT_NONE;formats++)if(*formats==AV_PIX_FMT_YUV420P)return *formats;
    return AV_PIX_FMT_NONE;
}
static PvHevcSw *open_mode(unsigned w,unsigned h,unsigned threads,bool frame){
    if(!w||!h||w>1280||h>720||threads<1||threads>3)return NULL;
    const AVCodec *codec=avcodec_find_decoder(AV_CODEC_ID_HEVC);
    if(!codec)return NULL;
    PvHevcSw *s=calloc(1,sizeof(*s));if(!s)return NULL;
    s->width=w;s->height=h;s->ctx=avcodec_alloc_context3(codec);
    s->frame=av_frame_alloc();s->packet=av_packet_alloc();
    if(!s->ctx||!s->frame||!s->packet)goto fail;
    s->ctx->width=w;s->ctx->height=h;
    s->ctx->max_pixels=1280LL*736;
    s->ctx->thread_count=threads;s->ctx->thread_type=frame?FF_THREAD_FRAME:FF_THREAD_SLICE;
    if(!frame)s->ctx->flags|=AV_CODEC_FLAG_LOW_DELAY;
    s->ctx->get_format=select_format;
    s->ctx->err_recognition=AV_EF_EXPLODE;
    av_log_set_level(AV_LOG_QUIET);
    if(avcodec_open2(s->ctx,codec,NULL)<0)goto fail;
    return s;
fail:pv_hevc_close(s);return NULL;
}
PvHevcSw *pv_hevc_open(unsigned w,unsigned h,unsigned threads){return open_mode(w,h,threads,false);}
PvHevcSw *pv_hevc_open_frame(unsigned w,unsigned h,unsigned threads){return open_mode(w,h,threads,true);}
static int receive_picture(PvHevcSw *s,PvHevcPicture *p,bool *produced){
    av_frame_unref(s->frame);
    int rc=avcodec_receive_frame(s->ctx,s->frame);
    if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)return 0;
    if(rc<0)return rc;
    AVFrame *f=s->frame;
    if(f->width<=0||f->height<=0||(unsigned)f->width>s->width||(unsigned)f->height>s->height||
       (f->width&1)||(f->height&1)||f->format!=AV_PIX_FMT_YUV420P||f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT))return -4;
    for(int i=0;i<3;i++){if(!f->data[i]||f->linesize[i]<(i?f->width/2:f->width))return -4;p->plane[i]=f->data[i];p->stride[i]=f->linesize[i];}
    p->width=f->width;p->height=f->height;p->pts=f->pts;*produced=true;return 0;
}
int pv_hevc_decode_picture(PvHevcSw *s,const uint8_t *header,size_t hn,const uint8_t *au,size_t n,
    bool reset,int64_t pts,PvHevcPicture *p,bool *produced){
    if(!produced||!p)return -1;
    *produced=false;
    if(!s||!au||!n||(hn&&!header)||hn>2048||n>2u*1024u*1024u||hn+n>INT_MAX)return -1;
    PvHevcNal info;
    if(!pv_hevc_annexb(au,n,&info)||!info.vcl||((hn||reset)&&!info.idr)||(hn&&!pv_hevc_header(header,hn)))return -2;
    if(reset){avcodec_flush_buffers(s->ctx);s->draining=false;}
    if(s->draining)return -1;
    av_packet_unref(s->packet);
    if(av_new_packet(s->packet,(int)(hn+n))<0)return -3;
    if(hn)memcpy(s->packet->data,header,hn);
    memcpy(s->packet->data+hn,au,n);s->packet->pts=pts;s->packet->dts=pts;
    int rc=avcodec_send_packet(s->ctx,s->packet);av_packet_unref(s->packet);
    if(rc<0)return rc;
    return receive_picture(s,p,produced);
}
int pv_hevc_drain_picture(PvHevcSw *s,PvHevcPicture *p,bool *produced){
    if(!s||!p||!produced)return -1;
    *produced=false;
    if(!s->draining){int rc=avcodec_send_packet(s->ctx,NULL);if(rc<0)return rc;s->draining=true;}
    return receive_picture(s,p,produced);
}
int pv_hevc_decode(PvHevcSw *s,const uint8_t *header,size_t hn,const uint8_t *au,size_t n,
    uint8_t *rgba,unsigned pitch,unsigned w,unsigned h,bool *produced,unsigned *pw,unsigned *ph){
    if(produced)*produced=false;
    if(!s||!au||!n||!rgba||!w||!h||w>1280||h>720||pitch<w||pitch>2048||
        (hn&&!header)||hn>2048||n>2u*1024u*1024u||hn+n>INT_MAX)return -1;
    PvHevcNal info;
    if(!pv_hevc_annexb(au,n,&info)||!info.vcl||(hn&&(!info.idr||!pv_hevc_header(header,hn))))return -2;
    /* Only discard buffered references at independent IDR pictures. */
    if(info.idr)avcodec_flush_buffers(s->ctx);
    av_packet_unref(s->packet);
    if(av_new_packet(s->packet,(int)(hn+n))<0)return -3;
    if(hn)memcpy(s->packet->data,header,hn);
    memcpy(s->packet->data+hn,au,n);
    int rc=avcodec_send_packet(s->ctx,s->packet);
    av_packet_unref(s->packet);
    if(rc<0)return rc;
    av_frame_unref(s->frame);
    rc=avcodec_receive_frame(s->ctx,s->frame);
    if(rc==AVERROR(EAGAIN))return 0;
    if(rc<0)return rc;
    AVFrame *f=s->frame;
    if(f->width<=0||f->height<=0||(unsigned)f->width>s->width||(unsigned)f->height>s->height||
       f->format!=AV_PIX_FMT_YUV420P||f->decode_error_flags||(f->flags&AV_FRAME_FLAG_CORRUPT))return -4;
    s->scale=sws_getCachedContext(s->scale,f->width,f->height,f->format,w,h,AV_PIX_FMT_RGBA,
        SWS_FAST_BILINEAR,NULL,NULL,NULL);
    if(!s->scale)return -5;
    uint8_t *dst[4]={rgba,NULL,NULL,NULL};int stride[4]={(int)pitch*4,0,0,0};
    if(sws_scale(s->scale,(const uint8_t *const*)f->data,f->linesize,0,f->height,dst,stride)!=(int)h)return -6;
    if(pw)*pw=(unsigned)f->width;
    if(ph)*ph=(unsigned)f->height;
    if(produced)*produced=true;
    return 0;
}

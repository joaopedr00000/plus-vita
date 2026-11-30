// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_HEVC_SW_H
#define PV_HEVC_SW_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct PvHevcSw PvHevcSw;
PvHevcSw *pv_hevc_open(unsigned width,unsigned height,unsigned threads);
int pv_hevc_decode(PvHevcSw *s,const uint8_t *header,size_t header_size,
    const uint8_t *au,size_t au_size,uint8_t *rgba,unsigned pitch,unsigned width,unsigned height,
    bool *produced,unsigned *picture_width,unsigned *picture_height);
typedef struct {const uint8_t *plane[3];int stride[3];unsigned width,height;int64_t pts;} PvHevcPicture;
PvHevcSw *pv_hevc_open_frame(unsigned width,unsigned height,unsigned threads);
int pv_hevc_decode_picture(PvHevcSw *s,const uint8_t *header,size_t header_size,const uint8_t *au,size_t au_size,
    bool reset,int64_t pts,PvHevcPicture *picture,bool *produced);
int pv_hevc_drain_picture(PvHevcSw *s,PvHevcPicture *picture,bool *produced);
void pv_hevc_close(PvHevcSw *s);
#endif

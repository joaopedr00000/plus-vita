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
void pv_hevc_close(PvHevcSw *s);
#endif

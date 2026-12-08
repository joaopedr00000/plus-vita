// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PS3_PROBE_H
#define PV_PS3_PROBE_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
/* PREMO discovery wire facts: SRCH (4 bytes), RESP (at least 156 bytes).
 * Do not retain or log the console MAC, nickname, NPX ID or raw reply. */
#define PV_PS3_PORT 9293u
#define PV_PS3_REPLY_MIN 156u
static inline bool pv_ps3_response(const uint8_t *buf,size_t n){
    return buf && n>=PV_PS3_REPLY_MIN && memcmp(buf,"RESP",4)==0;
}
static inline bool pv_ps3_private_ip(const unsigned a[4]){
    if(!a||a[0]>255||a[1]>255||a[2]>255||a[3]>255)return false;
    return a[0]==10||(a[0]==172&&a[1]>=16&&a[1]<=31)||(a[0]==192&&a[1]==168);
}
#endif

// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_MEDIA_RECOVERY_H
#define PV_MEDIA_RECOVERY_H
#include <stdbool.h>
/* Startup, capture, crypto, memory and decoder errors remain fatal. Only
 * bounded, already-validated live sessions may discard bad wire AUs. */
static inline bool pv_media_recoverable(bool playing,bool capture,bool wire_rejection){
    return playing&&!capture&&wire_rejection;
}
#endif

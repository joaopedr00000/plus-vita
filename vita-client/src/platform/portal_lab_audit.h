// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PORTAL_LAB_AUDIT_H
#define PV_PORTAL_LAB_AUDIT_H
#include "portal_lab_timeline.h"
#include <json_object.h>
#include <json_tokener.h>
#include <string.h>
/* Bounded response shape, never field names or text. */
static inline unsigned pv_lab_response_shape(const char *s){
    if(!s||!*s)return 1; /* empty */
    size_t n=strlen(s);
    if(n>8192)return 5; /* not inspected */
    struct json_tokener *tok=json_tokener_new();
    if(!tok)return 0;
    json_tokener_set_flags(tok,JSON_TOKENER_STRICT);
    struct json_object *o=json_tokener_parse_ex(tok,s,(int)n+1);
    unsigned r=json_tokener_get_error(tok)==json_tokener_success?
        (o&&json_object_is_type(o,json_type_object)?2:3):4;
    if(o)json_object_put(o);
    json_tokener_free(tok);return r;
}
/* coarse clock buckets, not an absolute time or identity fingerprint.
 * 0 unknown, 1 <=2 min, 2 <=15 min, 3 larger. */
static inline int pv_lab_clock_class(double delta){
    if(delta<0)delta=-delta;
    if(delta<=120.0)return 1;
    if(delta<=900.0)return 2;
    return 3;
}
#endif

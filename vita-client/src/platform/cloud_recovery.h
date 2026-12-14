// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_CLOUD_RECOVERY_H
#define PV_CLOUD_RECOVERY_H
#include "cloud_experimental.h"
#include <json_object.h>
static inline bool pv_recovery_unavailable(long status){return status==404||status==410;}
static inline bool pv_recovery_route(bool authorized,bool session,bool transport,bool store_resolved,long store_status,long catalog_status)
{
    return authorized&&session&&transport&&
        (store_resolved?pv_recovery_unavailable(catalog_status):pv_recovery_unavailable(store_status));
}
/* Only a successfully parsed empty catalogue, never an auth failure. */
static inline bool pv_recovery_empty(bool authorized,bool session,bool transport,bool resolved,bool complete,unsigned count){
    return authorized&&session&&transport&&resolved&&complete&&count==0;
}
static inline bool pv_recovery_success(bool complete,unsigned psnow_count){
    return complete&&psnow_count>0;
}
static inline bool pv_recovery_json_true(struct json_object *row,const char *key)
{
    struct json_object *v=NULL;
    return row&&json_object_object_get_ex(row,key,&v)&&v&&
        json_object_is_type(v,json_type_boolean)&&json_object_get_boolean(v);
}
static inline bool pv_recovery_psnow_row(const char *service,const char *platform,const char *category,const char *stream,bool owned,bool streaming,bool plus)
{
    return pv_cloud_enum_equal(service,"psnow")&&
        (pv_cloud_enum_equal(platform,"ps3")||pv_cloud_enum_equal(platform,"ps4"))&&
        (pv_cloud_enum_equal(category,"streamable")||pv_cloud_enum_equal(category,"owned"))&&
        (owned||streaming||plus)&&plus_vita_cloud_ascii_id(stream,64)&&strlen(stream)>=8;
}
#endif

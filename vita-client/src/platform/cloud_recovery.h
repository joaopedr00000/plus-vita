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
/* A valid response with a new container layout differs from an empty or malformed body. */
static inline bool pv_recovery_layout_changed(bool authorized,bool session,bool transport,bool resolved,long status,bool changed){
    return authorized&&session&&transport&&resolved&&status==200&&changed;
}
static inline const char *pv_recovery_json_string(struct json_object *row,const char *key)
{
    struct json_object *v=NULL;
    if(!row||!json_object_object_get_ex(row,key,&v)||!v||!json_object_is_type(v,json_type_string))return NULL;
    const char *s=json_object_get_string(v);
    return s&&(size_t)json_object_get_string_len(v)==strlen(s)?s:NULL;
}
/* Match the provider's structural link contract rather than guessing a display label. */
static inline bool pv_recovery_structured_root(struct json_object *root)
{
    struct json_object *links=NULL;
    if(!root||!json_object_object_get_ex(root,"links",&links)||!json_object_is_type(links,json_type_array))return false;
    size_t n=json_object_array_length(links);
    if(n==0)return false;
    for(size_t i=0;i<n;i++){
        struct json_object *row=json_object_array_get_idx(links,i);
        const char *name=pv_recovery_json_string(row,"name"),*url=pv_recovery_json_string(row,"url");
        const char *id=pv_recovery_json_string(row,"id"),*type=pv_recovery_json_string(row,"container_type");
        struct json_object *kind=NULL;
        bool numeric_type=row&&json_object_object_get_ex(row,"container_type",&kind)&&json_object_is_type(kind,json_type_int);
        if((name&&*name&&url&&*url)||(id&&*id&&((type&&*type)||numeric_type)))return true;
    }
    return false;
}
static inline bool pv_recovery_unified_authorized(struct json_object *root){
    const char *warning=pv_recovery_json_string(root,"warning");
    return warning&&!*warning;
}
static inline bool pv_recovery_owned_launch(const char *platform,bool owned,const char *entitlement){
    return owned&&(pv_cloud_enum_equal(platform,"ps3")||pv_cloud_enum_equal(platform,"ps4"))&&
        plus_vita_cloud_identifier_valid(entitlement);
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

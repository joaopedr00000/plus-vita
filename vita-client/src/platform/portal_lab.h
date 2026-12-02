// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PORTAL_LAB_H
#define PV_PORTAL_LAB_H
#include "cloud_response.h"
#include "cloud_experimental.h"
#include "stream_diagnostic.h"
#include <stdio.h>
#define PV_LAB_CASES 14u
typedef struct {unsigned passed,failed;} PvLabLocal;
typedef void (*PvLabRecord)(const char *,int);
static inline bool pv_lab_eq_free(char *v,const char *expected){
    bool ok=expected?v&&!strcmp(v,expected):!v;free(v);return ok;
}
static inline PvLabLocal pv_lab_local(PvLabRecord record){
    PvLabLocal r={0};unsigned i=0;int reason=0;bool ok;
#define CHECK(E) do{ok=(E);i++;if(ok)r.passed++;else r.failed++;if(record)record(ok?"lab.local_pass":"lab.local_fail",(int)i);}while(0)
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback_ex("gaikai://local?code=fixture%2B1","gaikai://local",&reason),"fixture+1")&&reason==1);
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback("gaikai://local/?code=fixture","gaikai://local"),"fixture"));
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback("gaikai://foreign?code=fixture","gaikai://local"),NULL));
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback("gaikai://local?error=access_denied&code=fixture","gaikai://local"),NULL));
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback("gaikai://local?code=a&code=b","gaikai://local"),NULL));
    CHECK(pv_lab_eq_free(vp_cloud_oauth_callback("gaikai://local?code=%00","gaikai://local"),NULL));
    CHECK(pv_lab_eq_free(vp_cloud_final_header("HTTP/1.1 100 Continue\r\nLocation: old\r\nHTTP/1.1 302 Found\r\nLocation: fixture\r\n","Location"),"fixture"));
    CHECK(pv_lab_eq_free(vp_cloud_final_header("HTTP/1.1 302 Found\r\nLocation: a\r\nLocation: b\r\n","Location"),NULL));
    CHECK(pv_lab_eq_free(vp_cloud_response_key("fixture-key","{\"sessionKey\":\"other\"}"),"fixture-key"));
    CHECK(pv_lab_eq_free(vp_cloud_response_key(NULL,"{\"sessionKey\":\"fixture-key\"}"),"fixture-key"));
    CHECK(vp_cloud_component("{\"componentCode\":\"002\"}")==2&&vp_cloud_event("{\"description\":\"Unauthorized\"}")==20);
    CHECK(vp_cloud_event("002.2001")==3);
    CHECK(pv_ps5_catalog_launchable("pscloud","ps5","streamable","fixture-123")&&!pv_ps5_catalog_launchable("pscloud","ps5","purchaseable","fixture-123"));
    CHECK(vp_cloud_uuid("01234567-89ab-cdef-0123-456789abcdef")&&!vp_cloud_uuid("not-a-valid-id"));
#undef CHECK
    return r;
}
typedef struct {PvLabLocal local;bool account_attempted,account_ok,online,allocated,video;int error;} PvLabRun;
static inline void pv_lab_summary(char *out,size_t cap,PvLabRun r,PlusVitaStreamDiagnostic d,const char *path,bool saved){
    const char *result=r.video?"VIDEO OUTPUT CONFIRMED (short test)":r.allocated?"SESSION ALLOCATED - no video":d.authorized?"AUTHORIZED - allocation incomplete":d.http==401||d.http==403?"ACCESS REFUSED - no bypass attempted":r.online?"LIVE TEST INCOMPLETE":r.account_ok?"NO LIVE TEST / eligible title not selected":r.account_attempted?"SIGN-IN OR CATALOGUE FAILED":"OFFLINE ONLY";
    snprintf(out,cap,"%s\nLocal checks: %u/%u passed, %u failed.\nPSN + catalogue: %s | Preflight HTTP %u\nOAuth callbacks: %u/2 | Auth inputs mask: %u\nFinal authorization: %s\nLast phase: %u | HTTP: %u | Component: %u | Error: %d\nAllocation: %s | Video: %s\n%s\n%s\nCopy the log in VitaShell and attach it to the issue.",
        result,r.local.passed,PV_LAB_CASES,r.local.failed,r.account_ok?"PASS":r.account_attempted?"FAILED / incomplete":"NOT RUN",d.preflight,
        !!(d.oauth_mask&1u)+!!(d.oauth_mask&2u),d.auth_ready,(d.authorized||r.allocated)?"PASS":(d.phase==6&&(d.http==401||d.http==403))?"REFUSED":"NOT CONFIRMED",d.phase,d.http,d.component,r.error,
        r.allocated?"PASS":"NOT CONFIRMED",r.video?"PASS":"NOT CONFIRMED",saved?"Log saved:":"Log incomplete / unavailable:",path&&*path?path:"(path unavailable)");
}
#endif

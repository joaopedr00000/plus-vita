// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_PORTAL_LAB_H
#define PV_PORTAL_LAB_H
#include "cloud_response.h"
#include "cloud_experimental.h"
#include "stream_diagnostic.h"
#include "portal_lab_audit.h"
#include <stdio.h>
#define PV_LAB_CASES 24u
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
    CHECK(pv_lab_response_shape("{\"description\":\"Unauthorized\"}")==2);
    CHECK(pv_lab_response_shape("[1,2]")==3);
    CHECK(pv_lab_response_shape("{\"bad\":")==4);
    CHECK(pv_lab_response_shape(NULL)==1);
    CHECK(pv_lab_clock_class(-120)==1&&pv_lab_clock_class(121)==2&&pv_lab_clock_class(901)==3);
    PvLabTimeline t={0};pv_lab_observe(&t,PV_LAB_BEGIN,1000000);
    pv_lab_observe(&t,PV_LAB_FIRST,2000000);pv_lab_observe(&t,PV_LAB_SECOND,3000000);
    pv_lab_observe(&t,PV_LAB_READY,3010000);pv_lab_observe(&t,PV_LAB_FINAL,4170000);
    CHECK(t.seen==31&&t.anomalies==0);
    CHECK(pv_lab_callback_age(&t,0)==1010&&pv_lab_callback_age(&t,1)==10&&pv_lab_final_ms(&t)==1160);
    pv_lab_observe(&t,PV_LAB_FINAL,4180000);CHECK((t.anomalies&2u)!=0);
    pv_lab_observe(&t,PV_LAB_BEGIN,5000000);pv_lab_observe(&t,PV_LAB_SECOND,5100000);CHECK((t.anomalies&4u)!=0);
    pv_lab_observe(&t,PV_LAB_BEGIN,6000000);CHECK(pv_lab_callback_age(&t,0)==-1&&pv_lab_final_ms(&t)==-1);
#undef CHECK
    return r;
}
typedef struct {PvLabLocal local;bool account_attempted,account_ok,online,allocated,video;int error;} PvLabRun;
static inline void pv_lab_summary(char *out,size_t cap,PvLabRun r,PlusVitaStreamDiagnostic d,const char *path,bool saved){
    unsigned final_http=d.final_http?d.final_http:d.phase==6?d.http:0;
    const char *clock=d.final_clock_class==1?"within 2 min":d.final_clock_class==2?"2-15 min difference":d.final_clock_class==3?"over 15 min difference":"unknown";
    const char *order=d.timeline.anomalies?"ANOMALY":d.timeline.seen==31?"COMPLETE":"INCOMPLETE";
    const char *result=r.video?"VIDEO OUTPUT CONFIRMED (short test)":r.allocated?"SESSION ALLOCATED - no video":d.authorized?"AUTHORIZED - allocation incomplete":final_http==401||final_http==403?"ACCESS REFUSED - no bypass attempted":r.online?"LIVE TEST INCOMPLETE":r.account_ok?"NO LIVE TEST / eligible title not selected":r.account_attempted?"SIGN-IN OR CATALOGUE FAILED":"OFFLINE ONLY";
    snprintf(out,cap,"%s\nLocal checks: %u/%u passed, %u failed.\nPSN + catalogue: %s | Preflight HTTP %u\nOAuth callbacks: %u/2 | Auth inputs mask: %u\nFinal authorization: %s\nLast phase: %u | HTTP: %u | Component: %u | Error: %d\nTimeline: %s | Auth response: %d ms\nServer Date check: %s\nAllocation: %s | Video: %s\n%s\n%s\nSend only this log via VitaShell.",
        result,r.local.passed,PV_LAB_CASES,r.local.failed,r.account_ok?"PASS":r.account_attempted?"FAILED / incomplete":"NOT RUN",d.preflight,
        !!(d.oauth_mask&1u)+!!(d.oauth_mask&2u),d.auth_ready,(d.authorized||r.allocated)?"PASS":(final_http==401||final_http==403)?"REFUSED":"NOT CONFIRMED",d.phase,final_http?final_http:d.http,d.final_component?d.final_component:d.component,r.error,order,pv_lab_final_ms(&d.timeline),clock,
        r.allocated?"PASS":"NOT CONFIRMED",r.video?"PASS":"NOT CONFIRMED",saved?"Log saved:":"Log incomplete / unavailable:",path&&*path?path:"(path unavailable)");
}
#endif

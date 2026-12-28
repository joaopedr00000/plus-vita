#include "storage_paths.h"
// SPDX-License-Identifier: AGPL-3.0-only

#include "auth_probe.h"
#include "region_policy.h"
#include "cloud_recovery.h"
#include "../app/utf8.h"
#include "cover_policy.h"
#ifdef __vita__
#include "diagnostic_log.h"
#define PV_AUTH_PHASE(n) plus_vita_diagnostic_event("auth.phase",(n))
#define PV_PS5_DIAG(name,n) plus_vita_diagnostic_event((name),(int)(n))
#else
#define PV_AUTH_PHASE(n) ((void)(n))
#define PV_PS5_DIAG(name,n) ((void)(n))
#endif

#include <chiaki/random.h>
#if PLUS_VITA_PS5_EXPERIMENTAL
#include <chiaki/cloudcatalog.h>
#endif
#include "cloud_experimental.h"
#include <curl_http.h>
#include <json_object.h>
#include <json_tokener.h>

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define AUTH_URL_PREFIX "https://ca.account.sony.com/api/v1/oauth/authorize?smcid=pc%3Apsnow&applicationId=psnow&response_type=code&scope=kamaji%3Acommerce_native%20kamaji%3Acommerce_container%20kamaji%3Alists%20kamaji%3As2s.subscriptionsPremium.get&client_id=bc6b0777-abb5-40da-92ca-e133cf18e989&redirect_uri=https%3A%2F%2Fpsnow.playstation.com%2Fapp%2F2.2.0%2F133%2F5cdcc037d%2Fgrc-response.html&service_entity=urn%3Aservice-entity%3Apsn&prompt=none&renderMode=mobilePortrait&hidePageElements=forgotPasswordLink&displayFooter=none&disableLinks=qriocityLink&mid=PSNOW&duid="
#define AUTH_URL_SUFFIX "&layout_type=popup&service_logo=ps&tp_psn=true&noEVBlock=true"
#define SESSION_URL "https://psnow.playstation.com/kamaji/api/pcnow/00_09_000/user/session"
#define STORES_URL "https://psnow.playstation.com/kamaji/api/pcnow/00_09_000/user/stores"
#define PSNOW_CLIENT_ID "bc6b0777-abb5-40da-92ca-e133cf18e989"
#define KAMAJI_REDIRECT "https://psnow.playstation.com/app/2.2.0/133/5cdcc037d/grc-response.html"
#define KAMAJI_ORIGIN "https://psnow.playstation.com"
#define KAMAJI_REFERER "https://psnow.playstation.com/app/2.2.0/133/5cdcc037d/"
#define KAMAJI_UA "Mozilla/5.0 (Windows NT 10.0; WOW64) AppleWebKit/537.36 (KHTML, like Gecko) playstation-now/0.0.0 Chrome/83.0.4103.104 Electron/9.0.4 Safari/537.36 gkApollo"
#define GENERIC_UA "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"
#define OWNED_AUTH_URL "https://ca.account.sony.com/api/v1/oauth/authorize?response_type=token&scope=kamaji%3Aget_internal_entitlements%20user%3Aaccount.attributes.validate&client_id=dc523cc2-b51b-4190-bff0-3397c06871b3&redirect_uri=https%3A%2F%2Fpsnow.playstation.com%2Fapp%2F2.2.0%2F133%2F5cdcc037d%2Fgrc-response.html&service_entity=urn%3Aservice-entity%3Apsn&prompt=none"
#define OWNED_PAGE_SIZE 300

static void secure_clear(void *value, size_t size)
{
	volatile unsigned char *p = value;
	while(size--)
		*p++ = 0;
}

static bool extract_parameter(const char *url, const char *name,
	char *out, size_t out_size)
{
	out[0] = 0;
	if(!url)
		return false;
	char pattern[64];
	snprintf(pattern, sizeof(pattern), "%s=", name);
	const char *p = strstr(url, pattern);
	while(p && !(p == url || p[-1] == '?' || p[-1] == '&' || p[-1] == '#'))
		p = strstr(p + 1, pattern);
	if(!p)
		return false;
	p += strlen(pattern);
	size_t length = 0;
	while(*p && *p != '&' && length + 1 < out_size)
		out[length++] = *p++;
	out[length] = 0;
	return length > 0;
}

static void wipe_response(CCHttpResponse *response)
{
	if(response->redirect_url)
		secure_clear(response->redirect_url, strlen(response->redirect_url));
	if(response->data)
		secure_clear(response->data, response->size);
	if(response->headers)
		secure_clear(response->headers, response->headers_size);
	cc_http_response_fini(response);
}

static bool parse_session_region(const CCHttpResponse *response,
	char *country, size_t country_size, char *language, size_t language_size, char online_id[129])
{
	if(!response->data || !response->size)
		return false;
	struct json_object *root = json_tokener_parse(response->data);
	struct json_object *header = NULL, *status = NULL, *data = NULL;
	struct json_object *country_obj = NULL, *language_obj = NULL;
	bool ok = root
		&& json_object_object_get_ex(root, "header", &header)
		&& json_object_object_get_ex(header, "status_code", &status)
		&& strcmp(json_object_get_string(status), "0x0000") == 0
		&& json_object_object_get_ex(root, "data", &data);
	if(ok && json_object_object_get_ex(data, "country", &country_obj))
		snprintf(country, country_size, "%s", json_object_get_string(country_obj));
	if(ok && json_object_object_get_ex(data, "language", &language_obj))
		snprintf(language, language_size, "%s", json_object_get_string(language_obj));
	struct json_object *name = NULL;
	if(ok && json_object_object_get_ex(data, "onlineId", &name) && json_object_is_type(name, json_type_string)) {
		const char *text = json_object_get_string(name);
		size_t length = (size_t)json_object_get_string_len(name);
		if(plus_vita_utf8_label(text, length)) { memcpy(online_id, text, length); online_id[length] = 0; }
	}
	if(root)
		json_object_put(root);
	return ok && country[0] && language[0];
}

static bool extract_jsessionid(const char *headers, char *out, size_t out_size)
{
	out[0] = 0;
	if(!headers)
		return false;
	const char *p = strstr(headers, "JSESSIONID=");
	if(!p)
		return false;
	p += strlen("JSESSIONID=");
	size_t length = 0;
	while(*p && *p != ';' && *p != '\r' && *p != '\n'
		&& length + 1 < out_size)
		out[length++] = *p++;
	out[length] = 0;
	return length > 0;
}

static bool parse_store_route(const CCHttpResponse *response,
	char *country, size_t country_size, char *language, size_t language_size,
	char *base_url, size_t base_url_size)
{
	if(!response->data || !response->size)
		return false;
	struct json_object *root = json_tokener_parse(response->data);
	struct json_object *header = NULL, *status = NULL, *data = NULL, *base_obj = NULL;
	bool ok = root
		&& json_object_object_get_ex(root, "header", &header)
		&& json_object_object_get_ex(header, "status_code", &status)
		&& strcmp(json_object_get_string(status), "0x0000") == 0
		&& json_object_object_get_ex(root, "data", &data)
		&& json_object_object_get_ex(data, "base_url", &base_obj);
	const char *base = ok ? json_object_get_string(base_obj) : NULL;
	if(base)
		snprintf(base_url, base_url_size, "%s", base);
	const char *p = base ? strstr(base, "/container/") : NULL;
	if(p)
	{
		p += strlen("/container/");
		const char *slash = strchr(p, '/');
		if(slash && slash > p && (size_t)(slash - p) < country_size)
		{
			memcpy(country, p, (size_t)(slash - p));
			country[slash - p] = 0;
			p = slash + 1;
			slash = strchr(p, '/');
			if(slash && slash > p && (size_t)(slash - p) < language_size)
			{
				memcpy(language, p, (size_t)(slash - p));
				language[slash - p] = 0;
			}
		}
	}
	if(root)
		json_object_put(root);
	return ok && country[0] && language[0];
}

static bool is_alpha_category(const char *name)
{
	static const char *const names[] = {
		"A - B", "C - D", "E - G", "H - L", "M - O", "P - R", "S", "T", "U - Z", NULL
	};
	for(size_t i = 0; names[i]; i++)
		if(strcmp(name, names[i]) == 0)
			return true;
	return false;
}

static const char *catalog_string(struct json_object *item, const char *const *keys)
{
	for(size_t i = 0; keys[i]; i++)
	{
		struct json_object *value = NULL;
		if(json_object_object_get_ex(item, keys[i], &value))
		{
			const char *text = json_object_get_string(value);
			if(text && text[0]) return text;
		}
	}
	return NULL;
}

static const char *infer_catalog_platform(const char *id)
{
	if(!id) return "Unknown";
	if(strstr(id, "CUSA")) return "PS4";
	if(strstr(id, "PPSA")) return "PS5";
	if(strstr(id, "NPUB") || strstr(id, "NPEB") || strstr(id, "NPJB")
		|| strstr(id, "NPHA") || strstr(id, "NPJA") || strstr(id, "NPUA")
		|| strstr(id, "BLES") || strstr(id, "BLUS") || strstr(id, "BCES")
		|| strstr(id, "BCUS") || strstr(id, "BLJM") || strstr(id, "BLAS"))
		return "PS3";
	return "Unknown";
}

static bool catalog_owned(struct json_object *row){
    struct json_object *owned=NULL,*feature=NULL;
    return json_object_object_get_ex(row,"isOwned",&owned)&&json_object_is_type(owned,json_type_boolean)&&json_object_get_boolean(owned)
        &&(!json_object_object_get_ex(row,"feature_type",&feature)||(json_object_is_type(feature,json_type_int)&&json_object_get_int(feature)>1));
}

static bool append_catalog_entry(PlusVitaAuthProbeResult *result,
	struct json_object *item)
{
	static const char *const name_keys[] = { "name", "title", "displayName", NULL };
	static const char *const id_keys[] = { "productId", "product_id", "id", "titleId", "url", NULL };
	static const char *const platform_keys[] = { "platform", "platformType", "console", NULL };
	if(!item || json_object_get_type(item) != json_type_object || result->native_titles_count >= 4096) return false;
	PlusVitaCatalogEntry *grown = realloc(result->native_titles,
		(result->native_titles_count + 1) * sizeof(*grown));
	if(!grown) return false;
	result->native_titles = grown;
	PlusVitaCatalogEntry *entry = &grown[result->native_titles_count++];
	memset(entry, 0, sizeof(*entry));
	entry->in_library=catalog_owned(item);
	const char *name = catalog_string(item, name_keys);
	const char *id = catalog_string(item, id_keys);
	const char *platform = catalog_string(item, platform_keys);
	struct json_object *images=NULL;
	if(json_object_object_get_ex(item,"images",&images) && !json_object_is_type(images,json_type_array))
		entry->cover_metadata=PLUS_VITA_ARTWORK_UNSUPPORTED;
	if(json_object_object_get_ex(item,"images",&images) && json_object_is_type(images,json_type_array)) {
		if(json_object_array_length(images)) entry->cover_metadata=PLUS_VITA_ARTWORK_UNSUPPORTED;
		const int types[]={10,12,13};
		for(unsigned t=0;t<3 && !entry->cover_url[0];t++)
			for(size_t i=0;i<json_object_array_length(images) && i<128;i++) {
				struct json_object *image=json_object_array_get_idx(images,i), *kind=NULL, *url=NULL;
				if(json_object_is_type(image,json_type_object) && json_object_object_get_ex(image,"type",&kind)
					&& json_object_is_type(kind,json_type_int) && json_object_get_int(kind)==types[t]
					&& json_object_object_get_ex(image,"url",&url) && json_object_is_type(url,json_type_string)) {
					const char *text=json_object_get_string(url);
					if((size_t)json_object_get_string_len(url)!=strlen(text) || !plus_vita_cover_url_allowed(text)) {
						entry->cover_metadata=PLUS_VITA_ARTWORK_REJECTED; continue;
					}
					snprintf(entry->cover_url,sizeof(entry->cover_url),"%s",text); break;
				}
			}
	}
	struct json_object *image_url=NULL;
	if(!entry->cover_url[0] && json_object_object_get_ex(item,"imageUrl",&image_url)) {
		if(!json_object_is_type(image_url,json_type_string)) entry->cover_metadata=PLUS_VITA_ARTWORK_UNSUPPORTED;
		else {
			const char *text=json_object_get_string(image_url);
			if((size_t)json_object_get_string_len(image_url)==strlen(text) && plus_vita_cover_url_allowed(text))
				snprintf(entry->cover_url,sizeof(entry->cover_url),"%s",text);
			else entry->cover_metadata=PLUS_VITA_ARTWORK_REJECTED;
		}
	}
	if(entry->cover_url[0]) entry->cover_metadata=PLUS_VITA_ARTWORK_AVAILABLE;
	if(id)
	{
		const char *slash = strrchr(id, '/');
		if(slash && slash[1]) id = slash + 1;
		const char *query = strchr(id, '?');
		size_t id_len = query ? (size_t)(query - id) : strlen(id);
		if(id_len >= sizeof(entry->id)) id_len = sizeof(entry->id) - 1;
		memcpy(entry->id, id, id_len);
		entry->id[id_len] = 0;
	}
	snprintf(entry->name, sizeof(entry->name), "%s", name ? name : "Untitled entry");
	if(!entry->id[0]) snprintf(entry->id, sizeof(entry->id), "No identifier");
	snprintf(entry->platform, sizeof(entry->platform), "%s",
		platform ? platform : infer_catalog_platform(entry->id));
    struct json_object *original=NULL;
    entry->ps2_classic=pv_cloud_enum_equal(platform,"ps2");
    if(json_object_object_get_ex(item,"originalPlatform",&original)&&json_object_is_type(original,json_type_string)){
        const char *s=json_object_get_string(original);
        if(s&&(size_t)json_object_get_string_len(original)==strlen(s)&&pv_cloud_enum_equal(s,"ps2"))entry->ps2_classic=true;
    }
	entry->launch_id_valid = strlen(entry->id) >= 8 && strlen(entry->id) < sizeof(entry->id);
	for(size_t i = 0; entry->launch_id_valid && entry->id[i]; i++)
		if(!isalnum((unsigned char)entry->id[i]) && entry->id[i] != '-'
			&& entry->id[i] != '_' && entry->id[i] != '.')
			entry->launch_id_valid = false;
    /* PS5 needs the exact unified-catalogue stream identifier, not a generic product ID. */
    if(pv_cloud_enum_equal(entry->platform,"PS5"))entry->launch_id_valid=false;
	return true;
}

#if PLUS_VITA_PS5_EXPERIMENTAL
/* Keep the audited legacy catalogue intact; add only authorized PS5 stream rows.
 * No upstream catalogue logs or account-specific cache survive this request. */
/* Strict JSON strings for the service contract. Reject embedded NUL and
 * non-string values rather than accepting JSON coercion. */
static const char *ps5_field(struct json_object *row,const char *key){
    struct json_object *v=NULL;
    if(!json_object_object_get_ex(row,key,&v)||!json_object_is_type(v,json_type_string))return NULL;
    const char *s=json_object_get_string(v);
    return s&&(size_t)json_object_get_string_len(v)==strlen(s)?s:NULL;
}
static bool append_ps5_catalog(const PlusVitaCredential *credential, PlusVitaAuthProbeResult *result,unsigned mode,bool recover_legacy)
{
	const char *cache=PV_PS5_CATALOG;
	char locale[24];
	/* Discovery must use the authenticated account's actual country, never a
	 * user-selected foreign locale. Mode only permits same-region fallback. */
	(void)mode;
	if(!pv_region_account_locale_valid(result->country,result->language))return false;
	snprintf(locale,sizeof(locale),"%.2s-%s",result->language,result->country);
	bool complete=false;
    unsigned candidates=0,accepted=0,invalid=0,visible=0,browse_only=0,rows=0,legacy_accepted=0,owned_fast=0;
	ChiakiCloudCatalogConfig config={.npsso=credential->value,.locale=locale,.cache_dir=cache,.force_refresh=true};
	ChiakiCloudCatalogResult catalog={0};
	ChiakiLog log;
	chiaki_log_init(&log,0,NULL,NULL);
	chiaki_cloudcatalog_invalidate_cache(cache);
	struct json_object *root=NULL;
#if defined(__vita__) && PLUS_VITA_ADAPTIVE_STREAM
	extern ChiakiErrorCode plus_vita_catalog_fetch_direct(const ChiakiCloudCatalogConfig *,ChiakiCloudCatalogResult *,ChiakiLog *,struct json_object **);
	ChiakiErrorCode err=plus_vita_catalog_fetch_direct(&config,&catalog,&log,&root);
#else
	ChiakiErrorCode err=chiaki_cloudcatalog_fetch_unified(&config,&catalog,&log);
	if(err==CHIAKI_ERR_SUCCESS&&catalog.json)root=json_tokener_parse(catalog.json);
#endif
	PV_AUTH_PHASE(16);
	if(err==CHIAKI_ERR_SUCCESS && root && pv_recovery_unified_authorized(root)) {
		struct json_object *games=NULL;
		if(root && json_object_object_get_ex(root,"games",&games) && json_object_is_type(games,json_type_array)) {
			complete=true;rows=(unsigned)json_object_array_length(games);
            static const char *const product_keys[]={"productId","product_id",NULL};
			for(size_t i=0;i<json_object_array_length(games);i++) {
				struct json_object *row=json_object_array_get_idx(games,i);
				if(!row || !json_object_is_type(row,json_type_object)) continue;
                const char *service=ps5_field(row,"streamServiceType"), *platform=ps5_field(row,"platform");
                const char *category=ps5_field(row,"category"), *stream=ps5_field(row,"streamIdentifier");
                const char *entitlement=ps5_field(row,"entitlementId");
                const bool owned=catalog_owned(row);
                const bool psnow=pv_recovery_psnow_row(service,platform,category,stream,owned,
                    pv_recovery_json_true(row,"streamingSupported"),pv_recovery_json_true(row,"plusCatalog"));
                const bool owned_path=psnow&&pv_recovery_owned_launch(platform,owned,entitlement);
                if(psnow&&(recover_legacy||owned_path)){
                    const char *pid=ps5_field(row,"productId"),*cat=ps5_field(row,"catalogProductId");
                    unsigned matches=0;
                    PlusVitaCatalogEntry *entry=NULL;
                    for(unsigned n=0;n<result->native_titles_count;n++){
                        PlusVitaCatalogEntry *e=&result->native_titles[n];
                        if(!strcasecmp(e->platform,platform)&&
                           (!strcmp(e->id,stream)||(pid&&!strcmp(e->id,pid))||(cat&&!strcmp(e->id,cat)))){
                            entry=e;matches++;
                            if(owned)e->in_library=true;
                        }
                    }
                    if(!matches){
                        if(!append_catalog_entry(result,row)){complete=false;break;}
                        entry=&result->native_titles[result->native_titles_count-1];
                        snprintf(entry->id,sizeof(entry->id),"%s",stream);
                        snprintf(entry->platform,sizeof(entry->platform),"%s",pv_cloud_enum_equal(platform,"ps3")?"PS3":"PS4");
                        entry->launch_id_valid=true;
                        matches=1;
                        legacy_accepted++;
                    }
                    /* Never infer a license from the catalog product ID, nor send
                     * an ambiguous match to the owned-launch route. */
                    if(matches==1&&owned_path&&entry&&entry->launch_id_valid&&!entry->psnow_entitlement_conflict){
                        if(!entry->psnow_owned_entitlement[0]){
                            snprintf(entry->psnow_owned_entitlement,sizeof(entry->psnow_owned_entitlement),"%s",entitlement);
                            owned_fast++;
                        }else if(strcmp(entry->psnow_owned_entitlement,entitlement)){
                            /* Conflicting provider records cannot select a launch license. */
                            secure_clear(entry->psnow_owned_entitlement,sizeof(entry->psnow_owned_entitlement));
                            entry->psnow_entitlement_conflict=true;
                            if(owned_fast)owned_fast--;
                        }
                    }
                    continue;
                }
                if(recover_legacy)continue; /* PS5 rows cannot satisfy PSNOW recovery. */
                 if(!pv_ps5_catalog_visible(service,platform,category))continue;
                visible++;
                bool candidate=pv_ps5_catalog_candidate(service,platform,category);
                bool launchable=pv_ps5_catalog_launchable(service,platform,category,stream);
                if(candidate){candidates++;if(!launchable)invalid++;}
                const char *pid=catalog_string(row,product_keys);
                bool duplicate=false;
                for(unsigned n=0;n<result->native_titles_count;n++){
                    PlusVitaCatalogEntry *e=&result->native_titles[n];
                    if(!pv_cloud_enum_equal(e->platform,"ps5"))continue;
                    bool same_stream=launchable&&e->ps5_stream_id[0]&&!strcmp(e->ps5_stream_id,stream);
                    bool same_product=pid&&strlen(pid)<sizeof(e->id)&&!strcmp(e->id,pid);
                    if(same_stream||same_product){
                        if(catalog_owned(row))e->in_library=true;
                        if(launchable&&!e->ps5_stream_id[0]){snprintf(e->ps5_stream_id,sizeof(e->ps5_stream_id),"%s",stream);e->launch_id_valid=true;accepted++;}
                        duplicate=true;break;
                    }
                }
                if(duplicate)continue;
				if(!append_catalog_entry(result,row)) {complete=false;break;}
				PlusVitaCatalogEntry *entry=&result->native_titles[result->native_titles_count-1];
                /* PS5 launch uses the exact streamIdentifier, not productId.
                 * Generic IDs are metadata only; retain them if valid, and
                 * never truncate a long PS5 entitlement into a launch ID. */
                if(launchable&&!entry->launch_id_valid&&strlen(stream)<sizeof(entry->id))
                    snprintf(entry->id,sizeof(entry->id),"%s",stream);
                snprintf(entry->platform,sizeof(entry->platform),"PS5");
                entry->ps2_classic=false;
                entry->launch_id_valid=launchable;
                if(launchable){snprintf(entry->ps5_stream_id,sizeof(entry->ps5_stream_id),"%s",stream);accepted++;}
                else browse_only++;
			}
		}
	}
	PV_AUTH_PHASE(17);
    PV_PS5_DIAG("catalog.ps5_rows",rows);
    PV_PS5_DIAG("catalog.ps5_visible",visible);
    PV_PS5_DIAG("catalog.ps5_browse_only",browse_only);
    PV_PS5_DIAG("catalog.ps5_fetch_rc",(unsigned)err);
    PV_PS5_DIAG("catalog.ps5_candidates",candidates);
    PV_PS5_DIAG("catalog.ps5_accepted",accepted);
    PV_PS5_DIAG("catalog.ps5_invalid_id",invalid);
    PV_PS5_DIAG("catalog.psnow_recovered",legacy_accepted);
    PV_PS5_DIAG("catalog.psnow_owned_fast",owned_fast);
    if(recover_legacy)complete=pv_recovery_success(complete,legacy_accepted);
    PV_PS5_DIAG("catalog.ps5_result",complete?1:0);
	if(root)json_object_put(root);
	chiaki_cloudcatalog_result_fini(&catalog);
	chiaki_cloudcatalog_invalidate_cache(cache);
	return complete;
}
#endif

static bool fetch_native_catalog(const char *base_url, const char *jsession,
	PlusVitaAuthProbeResult *result,long *failure_http,bool *layout_changed)
{
	*failure_http=0;
	*layout_changed=false;
	char url[1200];
	snprintf(url, sizeof(url), "%s?size=100", base_url);
	char *cookie = NULL;
	if(cc_http_make_cookie_header(&cookie, "JSESSIONID", jsession)
		!= CHIAKI_ERR_SUCCESS)
		return false;
	const char *root_headers[] = {
		"User-Agent: " KAMAJI_UA, cookie, "Origin: " KAMAJI_ORIGIN,
		"Referer: " KAMAJI_REFERER, "Accept: application/json",
	};
	CCHttpRequest root_request = {
		.url = url, .headers = root_headers, .header_count = 5, .timeout_ms = 30000,
	};
	CCHttpResponse root_response = { 0 };
	bool root_transport=cc_http_perform(NULL, &root_request, &root_response)==CHIAKI_ERR_SUCCESS;
    PV_PS5_DIAG("catalog.legacy_http",root_response.status_code);
    if(root_transport)*failure_http=root_response.status_code;
    bool ok=root_transport&&root_response.status_code==200;
	secure_clear(cookie, strlen(cookie));
	free(cookie);
	struct json_object *root = ok && root_response.data
		? json_tokener_parse(root_response.data) : NULL;
	char category_urls[16][1024] = { { 0 } };
	unsigned int count = 0;
	bool valid_empty_root=false;
	struct json_object *links = NULL;
	if(root && json_object_object_get_ex(root, "links", &links)
		&& json_object_get_type(links) == json_type_array)
	{
		size_t length = json_object_array_length(links);
		valid_empty_root=length==0;
		for(size_t i = 0; i < length && count < 16; i++)
		{
			struct json_object *link = json_object_array_get_idx(links, i);
			struct json_object *name_obj = NULL, *url_obj = NULL;
			if(link && json_object_object_get_ex(link, "name", &name_obj)
				&& json_object_object_get_ex(link, "url", &url_obj)
				&& is_alpha_category(json_object_get_string(name_obj)))
				snprintf(category_urls[count++], sizeof(category_urls[0]), "%s",
					json_object_get_string(url_obj));
		}
	}
	*layout_changed=ok&&count==0&&pv_recovery_structured_root(root);
	if(root) json_object_put(root);
	wipe_response(&root_response);
	secure_clear(url, sizeof(url));
	if(!ok || count == 0)
	{
		secure_clear(category_urls, sizeof(category_urls));
		return ok&&valid_empty_root;
	}

	result->native_category_count = count;
	result->native_title_count = 0;
	for(unsigned int i = 0; i < count; i++)
	{
		snprintf(url, sizeof(url), strchr(category_urls[i], '?')
			? "%s&start=0&size=500" : "%s?start=0&size=500", category_urls[i]);
		const char *headers[] = {
			"Content-Type: application/json", "Accept: application/json",
			"User-Agent: " GENERIC_UA,
		};
		CCHttpRequest request = {
			.url = url, .headers = headers, .header_count = 3, .timeout_ms = 30000,
		};
		CCHttpResponse response = { 0 };
		bool page_transport=cc_http_perform(NULL,&request,&response)==CHIAKI_ERR_SUCCESS;
        PV_PS5_DIAG("catalog.legacy_http",response.status_code);
        *failure_http=page_transport?response.status_code:0;
        ok=page_transport&&response.status_code==200;
		struct json_object *page = ok && response.data
			? json_tokener_parse(response.data) : NULL;
		links = NULL;
		if(page && json_object_object_get_ex(page, "links", &links)
			&& json_object_get_type(links) == json_type_array)
		{
			size_t length = json_object_array_length(links);
			result->native_title_count += (unsigned int)length;
			for(size_t j = 0; j < length; j++)
				if(!append_catalog_entry(result, json_object_array_get_idx(links, j)))
				{
					ok = false;
					break;
				}
		}
		else
			ok = false;
		if(page) json_object_put(page);
		wipe_response(&response);
		secure_clear(url, sizeof(url));
		if(!ok)
			break;
	}
	secure_clear(category_urls, sizeof(category_urls));
	return ok && result->native_titles_count == result->native_title_count;
}

static bool entitlement_is_game(struct json_object *entitlement)
{
	struct json_object *game_meta = NULL, *active = NULL, *product = NULL, *feature = NULL;
	if(!entitlement || json_object_get_type(entitlement) != json_type_object
		|| !json_object_object_get_ex(entitlement, "game_meta", &game_meta)
		|| json_object_get_type(game_meta) != json_type_object
		|| !json_object_object_get_ex(entitlement, "active_flag", &active)
		|| !json_object_get_boolean(active)
		|| !json_object_object_get_ex(entitlement, "product_id", &product)
		|| !json_object_object_get_ex(entitlement, "feature_type", &feature)
		|| json_object_get_int(feature) == 0)
		return false;
	const char *product_id = json_object_get_string(product);
	return product_id && strncmp(product_id, "IP", 2) != 0
		&& strncmp(product_id, "SUB", 3) != 0;
}

static void fetch_owned_entitlements(const PlusVitaCredential *credential,
	PlusVitaAuthProbeResult *result)
{
	char *cookie = NULL;
	if(cc_http_make_cookie_header(&cookie, "npsso", credential->value)
		!= CHIAKI_ERR_SUCCESS)
		return;
	const char *headers[] = { cookie, "User-Agent: " GENERIC_UA };
	CCHttpRequest auth_request = {
		.url = OWNED_AUTH_URL, .headers = headers, .header_count = 2,
		.capture_headers = true, .timeout_ms = 30000,
	};
	CCHttpResponse auth_response = { 0 };
	char token[2048] = { 0 };
	bool transport_ok = cc_http_perform(NULL, &auth_request, &auth_response)
		== CHIAKI_ERR_SUCCESS;
	result->owned_authorized = transport_ok && auth_response.status_code == 302
		&& extract_parameter(auth_response.redirect_url, "access_token", token,
			sizeof(token));
	secure_clear(cookie, strlen(cookie));
	free(cookie);
	wipe_response(&auth_response);
	if(!result->owned_authorized)
		goto cleanup;

	char *bearer = NULL;
	if(cc_http_make_bearer_header(&bearer, token) != CHIAKI_ERR_SUCCESS)
		goto cleanup;
	result->owned_complete = true;
	for(unsigned int page = 0; page < 200; page++)
	{
		char url[512];
		snprintf(url, sizeof(url),
			"https://commerce.api.np.km.playstation.net/commerce/api/v1/users/me/internal_entitlements?fields=game_meta&entitlement_type=5&start=%u&size=%u",
			result->owned_entitlement_count, OWNED_PAGE_SIZE);
		const char *page_headers[] = { bearer, "Accept: application/json" };
		CCHttpRequest request = {
			.url = url, .headers = page_headers, .header_count = 2, .timeout_ms = 30000,
		};
		CCHttpResponse response = { 0 };
		bool ok = cc_http_perform(NULL, &request, &response) == CHIAKI_ERR_SUCCESS
			&& response.status_code == 200;
		struct json_object *root = ok && response.data
			? json_tokener_parse(response.data) : NULL;
		struct json_object *entitlements = NULL;
		if(!root || !json_object_object_get_ex(root, "entitlements", &entitlements)
			|| json_object_get_type(entitlements) != json_type_array)
			ok = false;
		unsigned int page_count = ok
			? (unsigned int)json_object_array_length(entitlements) : 0;
        for(unsigned int i=0;i<page_count;i++){
            struct json_object *ent=json_object_array_get_idx(entitlements,i);
            if(!entitlement_is_game(ent))continue;
            result->owned_game_count++;
            struct json_object *pid=NULL,*ft=NULL;
            if(!json_object_object_get_ex(ent,"product_id",&pid)||!json_object_is_type(pid,json_type_string)||
               !json_object_object_get_ex(ent,"feature_type",&ft)||!json_object_is_type(ft,json_type_int)||json_object_get_int(ft)<=1)continue;
            const char *id=json_object_get_string(pid);
            if(!id||(size_t)json_object_get_string_len(pid)!=strlen(id))continue;
            for(unsigned n=0;n<result->native_titles_count;n++)if(!strcmp(result->native_titles[n].id,id)&&result->native_titles[n].launch_id_valid)result->native_titles[n].in_library=true;
        }
		result->owned_entitlement_count += page_count;
		result->owned_page_count++;
		if(root) json_object_put(root);
		wipe_response(&response);
		secure_clear(url, sizeof(url));
		if(!ok)
		{
			result->owned_complete = false;
			break;
		}
		if(page_count < OWNED_PAGE_SIZE)
			break;
        if(page==199)result->owned_complete=false;
	}
	secure_clear(bearer, strlen(bearer));
	free(bearer);

cleanup:
	secure_clear(token, sizeof(token));
}

#if PLUS_VITA_PS5_EXPERIMENTAL
/* Requires a verified same-account region obtained from a successful
 * authenticated session response. No reuse of an unknown or default region. */
static void recover_psnow_catalog(const PlusVitaCredential *credential,PlusVitaAuthProbeResult *result,unsigned mode,unsigned reason)
{
    if(!result->authorized||!result->session_transport_ok||
       result->session_http_status!=200||!pv_region_account_locale_valid(result->country,result->language))return;
    free(result->native_titles);
    result->native_titles=NULL;
    result->native_titles_count=result->native_title_count=0;
    result->native_catalog_complete=false;
    PV_PS5_DIAG("catalog.psnow_recovery",reason);
    snprintf(result->store_country,sizeof(result->store_country),"%s",result->country);
    snprintf(result->store_language,sizeof(result->store_language),"%s",result->language);
    PV_AUTH_PHASE(6);
    result->regional_catalog_complete=append_ps5_catalog(credential,result,mode,true);
    if(result->regional_catalog_complete){
        result->native_title_count=result->native_titles_count;
        PV_AUTH_PHASE(5);
        fetch_owned_entitlements(credential,result);
    }else{
        free(result->native_titles);
        result->native_titles=NULL;
        result->native_titles_count=result->native_title_count=0;
    }
}
#endif

static int auth_http(const CCHttpRequest *request,CCHttpResponse *response,int *raw)
{
#ifdef __vita__
	extern ChiakiErrorCode plus_vita_http_perform_detailed(ChiakiLog *,const CCHttpRequest *,CCHttpResponse *,int *);
	return plus_vita_http_perform_detailed(NULL,request,response,raw);
#else
	*raw=0;
	return cc_http_perform(NULL,request,response);
#endif
}

void plus_vita_auth_probe_region(const PlusVitaCredential *credential,
	PlusVitaAuthProbeResult *result,unsigned mode)
{
	(void)mode;
	memset(result, 0, sizeof(*result));
	if(!credential || !credential->length)
		return;
	result->format_valid = credential->length == 64;
	for(size_t i = 0; result->format_valid && i < credential->length; i++)
		result->format_valid = isalnum((unsigned char)credential->value[i]) != 0;
	if(!result->format_valid)
		return;

	uint8_t random_bytes[16];
	char duid[49] = "0000000700410080";
	if(chiaki_random_bytes_crypt(random_bytes, sizeof(random_bytes)) != CHIAKI_ERR_SUCCESS)
		return;
	for(size_t i = 0; i < sizeof(random_bytes); i++)
		snprintf(duid + 16 + i * 2, 3, "%02x", random_bytes[i]);
	secure_clear(random_bytes, sizeof(random_bytes));

	char url[2048];
	snprintf(url, sizeof(url), "%s%s%s", AUTH_URL_PREFIX, duid, AUTH_URL_SUFFIX);
	char *cookie = NULL;
	if(cc_http_make_cookie_header(&cookie, "npsso", credential->value)
		!= CHIAKI_ERR_SUCCESS)
	{
		secure_clear(duid, sizeof(duid));
		secure_clear(url, sizeof(url));
		return;
	}

	const char *headers[] = {
		"User-Agent: " KAMAJI_UA,
		cookie,
	};
	CCHttpRequest request = {
		.url = url,
		.headers = headers,
		.header_count = 2,
		.capture_headers = true,
		.timeout_ms = 30000,
	};
	CCHttpResponse response = { 0 };
	result->attempted = true;
	PV_AUTH_PHASE(1);
	result->transport_stage=1;
	result->transport_error=auth_http(&request,&response,&result->curl_error);
	if(result->transport_error==CHIAKI_ERR_PARSE_ADDR||result->transport_error==CHIAKI_ERR_HOST_UNREACH){
		wipe_response(&response);
		result->transport_error=auth_http(&request,&response,&result->curl_error);
	}
	result->transport_ok=result->transport_error==CHIAKI_ERR_SUCCESS;
	result->http_status = response.status_code;
	PV_PS5_DIAG("auth.oauth_http",result->http_status);
	char code[1024] = { 0 };
	result->authorized = result->transport_ok && response.status_code == 302
		&& extract_parameter(response.redirect_url, "code", code, sizeof(code));
	char error[64] = {0};
	bool login_error = extract_parameter(response.redirect_url, "error", error, sizeof(error))
		&& (strcmp(error, "login_required") == 0 || strcmp(error, "invalid_grant") == 0);
	result->credential_rejected = result->transport_ok && !result->authorized
		&& (response.status_code == 401 || login_error);
	secure_clear(error, sizeof(error));

	secure_clear(cookie, strlen(cookie));
	free(cookie);
	wipe_response(&response);
	if(!result->authorized)
		goto cleanup;

	char body[1536];
	snprintf(body, sizeof(body), "code=%s&client_id=%s&duid=%s",
		code, PSNOW_CLIENT_ID, duid);
	const char *session_headers[] = {
		"Content-Type: text/plain;charset=UTF-8",
		"User-Agent: " KAMAJI_UA,
		"X-Alt-Referer: " KAMAJI_REDIRECT,
		"Origin: " KAMAJI_ORIGIN,
		"Referer: " KAMAJI_REFERER,
		"Accept: */*",
	};
	CCHttpRequest session_request = {
		.method = "POST",
		.url = SESSION_URL,
		.headers = session_headers,
		.header_count = 6,
		.body = body,
		.capture_headers = true,
		.timeout_ms = 30000,
	};
	CCHttpResponse session_response = { 0 };
	char jsession[512] = { 0 };
	PV_AUTH_PHASE(2);
	result->transport_stage=2;
	result->transport_error=auth_http(&session_request,&session_response,&result->curl_error);
	result->session_transport_ok=result->transport_error==CHIAKI_ERR_SUCCESS;
	result->session_http_status = session_response.status_code;
	PV_PS5_DIAG("auth.session_http",result->session_http_status);
	bool region_verified=result->session_transport_ok
		&& session_response.status_code == 200
		&& parse_session_region(&session_response, result->country,
			sizeof(result->country), result->language, sizeof(result->language), result->online_id)
		&& pv_region_account_locale_valid(result->country,result->language);
	result->session_created=region_verified&&extract_jsessionid(session_response.headers,jsession,sizeof(jsession));
	PV_PS5_DIAG("auth.session_created",result->session_created?1:0);
	wipe_response(&session_response);
	secure_clear(body, sizeof(body));
	if(!result->session_created){
#if PLUS_VITA_PS5_EXPERIMENTAL
        /* A successful account response can survive retirement of the old
         * web-store cookie. Re-query by NPSSO using the verified account region. */
        if(region_verified)recover_psnow_catalog(credential,result,mode,4);
#endif
		goto cleanup_session;
    }

	char *session_cookie = NULL;
	if(cc_http_make_cookie_header(&session_cookie, "JSESSIONID", jsession)
		!= CHIAKI_ERR_SUCCESS)
		goto cleanup_session;
	const char *store_headers[] = {
		"User-Agent: " KAMAJI_UA,
		session_cookie,
		"Origin: " KAMAJI_ORIGIN,
		"Referer: " KAMAJI_REFERER,
		"Accept: application/json",
	};
	CCHttpRequest store_request = {
		.url = STORES_URL,
		.headers = store_headers,
		.header_count = 5,
		.timeout_ms = 30000,
	};
	CCHttpResponse store_response = { 0 };
	char store_base_url[1024] = { 0 };
	PV_AUTH_PHASE(3);
	result->transport_stage=3;
	result->transport_error=auth_http(&store_request,&store_response,&result->curl_error);
	if(result->transport_error==CHIAKI_ERR_PARSE_ADDR||result->transport_error==CHIAKI_ERR_HOST_UNREACH){
		wipe_response(&store_response);
		result->transport_error=auth_http(&store_request,&store_response,&result->curl_error);
	}
	result->store_transport_ok=result->transport_error==CHIAKI_ERR_SUCCESS;
	result->store_http_status = store_response.status_code;
	PV_PS5_DIAG("auth.store_http",result->store_http_status);
	result->store_resolved = result->store_transport_ok
		&& store_response.status_code == 200
		&& parse_store_route(&store_response, result->store_country,
			sizeof(result->store_country), result->store_language,
			sizeof(result->store_language), store_base_url, sizeof(store_base_url));
	secure_clear(session_cookie, strlen(session_cookie));
	free(session_cookie);
	wipe_response(&store_response);
	long catalog_http=0;
	bool layout_changed=false;
	if(result->store_resolved){
		PV_AUTH_PHASE(4);
		result->native_catalog_complete=fetch_native_catalog(store_base_url,jsession,result,&catalog_http,&layout_changed);
	}
	secure_clear(store_base_url, sizeof(store_base_url));
	PV_PS5_DIAG("catalog.psnow_legacy_count",result->native_titles_count);
#if PLUS_VITA_PS5_EXPERIMENTAL
	bool empty_legacy=pv_recovery_empty(result->authorized,result->session_created,result->store_transport_ok,
		result->store_resolved,result->native_catalog_complete,result->native_titles_count);
	bool reorganized=pv_recovery_layout_changed(result->authorized,result->session_created,result->store_transport_ok,
		result->store_resolved,catalog_http,layout_changed);
#else
	bool empty_legacy=false;
#endif
	if(result->native_catalog_complete&&!empty_legacy) {
		PV_AUTH_PHASE(5);
		fetch_owned_entitlements(credential, result);
#if PLUS_VITA_PS5_EXPERIMENTAL
		PV_AUTH_PHASE(6);
		(void)append_ps5_catalog(credential,result,mode,false);
#endif
	}
#if PLUS_VITA_PS5_EXPERIMENTAL
	/* Recovery beta: only after an explicit unavailable legacy route.
	 * Never retry an authorization denial, change region or fabricate a grant. */
	else if(empty_legacy||reorganized||pv_recovery_route(result->authorized,result->session_created,
            result->store_transport_ok,result->store_resolved,
            result->store_http_status,catalog_http)){
        recover_psnow_catalog(credential,result,mode,reorganized?3:empty_legacy?2:1);
	}
#endif

cleanup_session:
	secure_clear(jsession, sizeof(jsession));

cleanup:
	PV_AUTH_PHASE(7);
	secure_clear(code, sizeof(code));
	secure_clear(duid, sizeof(duid));
	secure_clear(url, sizeof(url));
}

void plus_vita_auth_probe(const PlusVitaCredential *credential,PlusVitaAuthProbeResult *result)
{
	plus_vita_auth_probe_region(credential,result,0);
}

void plus_vita_auth_probe_result_fini(PlusVitaAuthProbeResult *result)
{
	if(!result) return;
	free(result->native_titles);
	result->native_titles = NULL;
	result->native_titles_count = 0;
	secure_clear(result->online_id, sizeof(result->online_id));
}

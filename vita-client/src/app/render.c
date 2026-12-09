// SPDX-License-Identifier: AGPL-3.0-only
#include "render.h"
#include <string.h>
#include <stdio.h>
#include "../platform/build_identity.h"
#include "../platform/adaptive_stream.h"
#include "theme.h"
#include "custom_theme.h"
#if PLUS_VITA_REMOTEPLAY_BETA
#include "material_masks.h"
#include "orbis_background.h"
#include "modern_button_png.h"
#include "../../third_party/stb_image.h"
#endif
#if PLUS_VITA_ADAPTIVE_STREAM
#include "i18n.h"
#include "catalog_filter.h"
#endif
#define WIDTH 960
#define HEIGHT 544
#define RGB(r,g,b) (0xff000000u | ((uint32_t)(b)<<16) | ((uint32_t)(g)<<8) | (r))
#if PLUS_VITA_ADAPTIVE_STREAM
#define MENU_ACCENT VP_GOLD
#define MENU_BUTTON VP_BUTTON
#define MENU_PRESSED VP_GOLD_PRESSED
#define MENU_PANEL VP_PANEL
#define MENU_WHITE VP_WHITE
#define MENU_BODY VP_BODY
#define MENU_MUTED VP_MUTED
#define MENU_INK VP_DARK_INK
#else
#define MENU_ACCENT RGB(246,198,91)
#define MENU_BUTTON RGB(17,57,125)
#define MENU_PRESSED RGB(77,180,244)
#define MENU_PANEL RGB(9,29,66)
#define MENU_WHITE RGB(243,247,252)
#define MENU_BODY RGB(210,224,247)
#define MENU_MUTED RGB(195,211,239)
#define MENU_INK RGB(9,29,66)
#endif
/* Native pixel sizes from the hardware-selected A setup and tile views.
 * All screens share this painter and the system PVF path. Keep compact
 * Account/tile text at 18px and the accepted heading at 36px. */
typedef enum {
	TEXT_MICRO=14, TEXT_HINT=16, TEXT_COMPACT=18, TEXT_BODY=20,
	TEXT_CONTROL=22, TEXT_BRAND=24, TEXT_TITLE=26, TEXT_HEADING=36
} TextRole;
typedef struct { uint32_t *pixels; int pitch; PlusVitaFont *font; unsigned language; bool custom; uint32_t primary,secondary; uint32_t background_ms; } Canvas;
static const char *localized(Canvas *d,const char *s){
#if PLUS_VITA_ADAPTIVE_STREAM
	return pv_translate(d->language,s);
#else
	(void)d;return s;
#endif
}
static void rectangle(Canvas *display, int x, int y, int width, int height, uint32_t color)
{
	int right = x + width, bottom = y + height;
	if(x < 0) x = 0;
	if(y < 0) y = 0;
	if(right > WIDTH) right = WIDTH;
	if(bottom > HEIGHT) bottom = HEIGHT;
	for(int row = y; row < bottom; row++)
		for(int col = x; col < right; col++) display->pixels[row * display->pitch + col] = color;
}

static void rounded(Canvas *display, int x, int y, int width, int height, uint32_t color)
{
	for(int row = 0; row < height; row++)
	{
		int inset = row == 0 || row == height - 1 ? 5 : row < 3 || row >= height - 3 ? 2 : 0;
		rectangle(display, x + inset, y + row, width - 2 * inset, 1, color);
	}
}

static void text(Canvas *display, const char *value, int x, int y, TextRole role, int width, int height, bool wrap, uint32_t color)
{
	plus_vita_font_draw(display->font, display->pixels, display->pitch, value,
		(PlusVitaTextBox){x, y, width, height}, role, wrap, color);
}
static void cover(Canvas *display,const PlusVitaCovers *covers,const PlusVitaCatalogEntry *game,int x,int y)
{
	const PlusVitaCoverImage *image=game ? plus_vita_covers_find(covers,game->cover_url) : NULL;
	rectangle(display,x,y,128,128,MENU_PANEL);
	if(image && image->state==PLUS_VITA_COVER_READY) {
		for(int row=0;row<128;row++) for(int col=0;col<128;col++) display->pixels[(y+row)*display->pitch+x+col]=image->pixels[row*128+col];
	} else text(display,localized(display,!game || (!game->cover_url[0] && game->cover_metadata==PLUS_VITA_ARTWORK_MISSING) ? "No cover" : !game->cover_url[0] || !covers ? "Cover unavailable" : !image || image->state==PLUS_VITA_COVER_LOADING ? "Loading cover" : "Cover unavailable"),x+6,y+48,TEXT_MICRO,116,58,true,MENU_MUTED);
}

#if PLUS_VITA_ADAPTIVE_STREAM
/* Native 960x544 version of the approved reference. The actual Sony
 * artwork is always aspect-fitted in the main well; thumbnails crop to fill. */
static int corner_inset(int row,int height,int radius)
{
	int dy=row<radius?radius-1-row:row>=height-radius?row-(height-radius):0;
	if(!dy)return 0;
	int dx=radius;
	while(dx>0 && dx*dx+dy*dy>radius*radius)dx--;
	return radius-dx;
}
static uint32_t mix(uint32_t a,uint32_t b,unsigned t)
{
	uint32_t out=0xff000000u;
	for(unsigned shift=0;shift<24;shift+=8)
		out|=((((a>>shift)&255)*(255-t)+((b>>shift)&255)*t+127)/255)<<shift;
	return out;
}
static void round_gradient(Canvas *d,int x,int y,int w,int h,int radius,uint32_t top,uint32_t bottom)
{
	if(w<1||h<1)return;
	if(radius>w/2)radius=w/2;
	if(radius>h/2)radius=h/2;
	for(int row=0;row<h;row++){
		int in=corner_inset(row,h,radius);
		rectangle(d,x+in,y+row,w-2*in,1,mix(top,bottom,(unsigned)(row*255/(h>1?h-1:1))));
	}
}
static void outline(Canvas *d,int x,int y,int w,int h,int rad,uint32_t border,uint32_t top,uint32_t bottom)
{
	round_gradient(d,x,y,w,h,rad,border,border);
	round_gradient(d,x+1,y+1,w-2,h-2,rad>1?rad-1:0,top,bottom);
}
static void line(Canvas *d,int x,int y,int x1,int y1,int thick,uint32_t color)
{
	int dx=x1-x,dy=y1-y,steps=dx<0?-dx:dx,ay=dy<0?-dy:dy;
	if(ay>steps)steps=ay;
	if(!steps){rectangle(d,x,y,thick,thick,color);return;}
	for(int j=0;j<=steps;j++)rectangle(d,x+j*dx/steps,y+j*dy/steps,thick,thick,color);
}
static void ring(Canvas *d,int cx,int cy,int rad,int thick,uint32_t color)
{
	for(int y=-rad;y<=rad;y++)for(int x=-rad;x<=rad;x++){
		int q=x*x+y*y;
		if(q<=rad*rad&&q>=(rad-thick)*(rad-thick))rectangle(d,cx+x,cy+y,1,1,color);
	}
}
#if !PLUS_VITA_REMOTEPLAY_BETA
static void symbol(Canvas *d,int cx,int cy,unsigned type,uint32_t color)
{
	if(type==0){rectangle(d,cx-5,cy-5,11,2,color);rectangle(d,cx-5,cy+4,11,2,color);rectangle(d,cx-5,cy-5,2,11,color);rectangle(d,cx+4,cy-5,2,11,color);}
	else if(type==1){line(d,cx,cy-6,cx-6,cy+5,2,color);line(d,cx,cy-6,cx+6,cy+5,2,color);line(d,cx-6,cy+5,cx+6,cy+5,2,color);}
	else if(type==2){line(d,cx-5,cy-5,cx+5,cy+5,2,color);line(d,cx+5,cy-5,cx-5,cy+5,2,color);}
	else if(type==3)ring(d,cx,cy,7,2,color);
	else {
		/* Navigation: a small directional control inside the same rim. */
		rectangle(d,cx-2,cy-7,5,15,color);
		rectangle(d,cx-7,cy-2,15,5,color);
	}
}
#endif
/* The decoder letterboxes artwork into 128x128. Strip its padding for
 * both the existing aspect-fit preview and the new backdrop. */
typedef struct {int left,top,width,height;} LibraryArtBounds;
static LibraryArtBounds library_art_bounds(const PlusVitaCoverImage *image)
{
	int left=0,right=127,top=0,bottom=127;
	const uint32_t pad=0xff1f1d1du;
	while(left<right){bool blank=true;for(int k=0;k<128;k++)if(image->pixels[k*128+left]!=pad){blank=false;break;}if(!blank)break;left++;}
	while(right>left){bool blank=true;for(int k=0;k<128;k++)if(image->pixels[k*128+right]!=pad){blank=false;break;}if(!blank)break;right--;}
	while(top<bottom){bool blank=true;for(int k=0;k<128;k++)if(image->pixels[top*128+k]!=pad){blank=false;break;}if(!blank)break;top++;}
	while(bottom>top){bool blank=true;for(int k=0;k<128;k++)if(image->pixels[bottom*128+k]!=pad){blank=false;break;}if(!blank)break;bottom--;}
    return (LibraryArtBounds){left,top,right-left+1,bottom-top+1};
}
static void library_art(Canvas *d,const PlusVitaCoverImage *image,int x,int y,int w,int h,bool thumbnail)
{
	round_gradient(d,x,y,w,h,9,RGB(35,35,38),RGB(20,20,22));
	if(!image||image->state!=PLUS_VITA_COVER_READY)return;
    LibraryArtBounds bounds=library_art_bounds(image);
    int left=bounds.left,top=bounds.top,right=left+bounds.width-1,bottom=top+bounds.height-1;
	int sw=right-left+1,sh=bottom-top+1,dw=w,dh=h;
	if(thumbnail){
		if(sw*h>sh*w){int crop=sh*w/h;if(crop<1)crop=1;left+=(sw-crop)/2;sw=crop;}
		else {int crop=sw*h/w;if(crop<1)crop=1;top+=(sh-crop)/2;sh=crop;}
	}else if(sw*h>sh*w)dh=w*sh/sw;else dw=h*sw/sh;
	if(dw<1)dw=1;
	if(dh<1)dh=1;
	int ox=(w-dw)/2,oy=(h-dh)/2;
	for(int row=0;row<dh;row++){
		int in=corner_inset(row+oy,h,9);
		for(int col=0;col<dw;col++)if(col+ox>=in&&col+ox<w-in)
			d->pixels[(y+oy+row)*d->pitch+x+ox+col]=image->pixels[(top+row*sh/dh)*128+left+col*sw/dw];
	}
}
static void library_logo(Canvas *d,const uint32_t *logo)
{
	if(!logo)return;
#if PLUS_VITA_REMOTEPLAY_BETA
    /* The new square artwork: keep the actual console/symbol, not the old cloud silhouette. */
    for(int y=0;y<40;y++)for(int x=0;x<66;x++){
        int sx=20+x*88/66,sy=23+y*52/40;
        d->pixels[(10+y)*d->pitch+20+x]=logo[sy*128+sx];
    }
#else
	/* Crop only the surrounding background from the exact README logo.
	 * The bright silhouette bounds retain the dark Vita inside the cloud. */
	for(int y=0;y<47;y++){
		int sy=23+y*73/47,l=128,rr=-1;
		for(int sx=12;sx<112;sx++){
			uint32_t px=logo[sy*128+sx];unsigned red=px&255,green=(px>>8)&255,blue=(px>>16)&255;
			if(red>115&&(green>90||blue>110)){if(sx<l)l=sx;rr=sx;}
		}
		for(int x=0;x<67;x++){
			int sx=12+x*100/67;
			if(sx>=l&&sx<=rr)d->pixels[(7+y)*d->pitch+24+x]=logo[sy*128+sx];
		}
	}
#endif
}
static uint32_t primary(Canvas *d,uint32_t fallback){
#if PLUS_VITA_REMOTEPLAY_BETA
    (void)fallback;return d->custom?d->primary:pv_theme_pixel(PV_PRIMARY_DEFAULT);
#else
    return d->custom?d->primary:fallback;
#endif
}
static uint32_t secondary(Canvas *d,uint32_t fallback){
#if PLUS_VITA_REMOTEPLAY_BETA
    (void)fallback;return d->custom?d->secondary:pv_theme_pixel(PV_SECONDARY_DEFAULT);
#else
    return d->custom?d->secondary:fallback;
#endif
}
#if !PLUS_VITA_REMOTEPLAY_BETA
static uint32_t tint(Canvas *d,uint32_t fallback,unsigned amount){return d->custom?mix(RGB(18,18,20),d->secondary,amount):fallback;}
#endif
static uint32_t readable(Canvas *d,uint32_t fallback){
#if PLUS_VITA_REMOTEPLAY_BETA
    return mix(primary(d,fallback),RGB(255,255,255),105);
#else
    return d->custom?mix(d->primary,RGB(255,255,255),125):fallback;
#endif
}
static void theme_header(Canvas *d,const PlusVitaAppView *v)
{
    library_logo(d,v->library_logo);
    #if PLUS_VITA_REMOTEPLAY_BETA
    text(d,"Vita",92,11,TEXT_TITLE,56,39,false,MENU_WHITE);
    text(d,"Plus",145,11,TEXT_TITLE,77,39,false,RGB(255,207,64));
#else
    text(d,"VitaPlus",99,11,TEXT_TITLE,127,39,false,MENU_WHITE);
#endif
}
#if PLUS_VITA_REMOTEPLAY_BETA
/* Static 48x48 coverage masks, theme tint at draw time. No font, SVG parser,
 * heap allocation or texture upload in the menu. */
static unsigned icon_coverage(char c){return c>='a'?(unsigned)(c-'a'+10):(unsigned)(c-'0');}
static void material_icon(Canvas *d,PvIcon id,int x,int y,int size,uint32_t ink){
    if(id>=PV_ICON_COUNT||size<=0)return;
    const char *mask=pv_material_icon_mask[id];
    for(int dy=0;dy<size;dy++){
        int py=y+dy;if(py<0||py>=HEIGHT)continue;
        unsigned fy=(unsigned)dy*(PV_ICON_SIZE-1)*256u/(unsigned)(size>1?size-1:1),sy=fy>>8,ty=fy&255u;
        unsigned sy1=sy+(sy+1<PV_ICON_SIZE);
        for(int dx=0;dx<size;dx++){
            int px=x+dx;if(px<0||px>=WIDTH)continue;
            unsigned fx=(unsigned)dx*(PV_ICON_SIZE-1)*256u/(unsigned)(size>1?size-1:1),sx=fx>>8,tx=fx&255u;
            unsigned sx1=sx+(sx+1<PV_ICON_SIZE);
            unsigned a=icon_coverage(mask[sy*PV_ICON_SIZE+sx])*(256u-tx)+icon_coverage(mask[sy*PV_ICON_SIZE+sx1])*tx;
            unsigned b=icon_coverage(mask[sy1*PV_ICON_SIZE+sx])*(256u-tx)+icon_coverage(mask[sy1*PV_ICON_SIZE+sx1])*tx;
            unsigned alpha=(a*(256u-ty)+b*ty+32768u)/65536u*17u;
            if(alpha){uint32_t *p=d->pixels+py*d->pitch+px;*p=alpha==255?ink:mix(*p,ink,alpha);}
        }
    }
}
static PvIcon action_icon(PlusVitaAppAction a){
    switch(a){
    case PLUS_VITA_ACTION_CLOUD_MODE:case PLUS_VITA_ACTION_CATALOGUE:case PLUS_VITA_ACTION_STREAM_SETTINGS:return PV_ICON_CLOUD;
    case PLUS_VITA_ACTION_REMOTEPLAY:case PLUS_VITA_ACTION_CONTROLS:case PLUS_VITA_ACTION_CONTROL_LAYOUT:return PV_ICON_DEVICE_GAMEPAD_2;
    case PLUS_VITA_ACTION_SETTINGS:case PLUS_VITA_ACTION_STREAM_OPTIONS:return PV_ICON_SETTINGS;
    case PLUS_VITA_ACTION_ACCOUNT:case PLUS_VITA_ACTION_SETUP:case PLUS_VITA_ACTION_RESTORE:case PLUS_VITA_ACTION_SONY_LOGIN:return PV_ICON_USER;
    case PLUS_VITA_ACTION_EXIT:return PV_ICON_LOGOUT;
    case PLUS_VITA_ACTION_CHANGE_MODE:return PV_ICON_SWITCH_HORIZONTAL;
    case PLUS_VITA_ACTION_LANGUAGE:return PV_ICON_LANGUAGE;
    case PLUS_VITA_ACTION_REGION:return PV_ICON_WIFI;
    case PLUS_VITA_ACTION_SECURITY:return PV_ICON_LOCK;
    case PLUS_VITA_ACTION_THEME:return PV_ICON_PALETTE;
    case PLUS_VITA_ACTION_UPDATES:case PLUS_VITA_ACTION_UPDATE_DOWNLOAD:return PV_ICON_DOWNLOAD;
    case PLUS_VITA_ACTION_ABOUT:case PLUS_VITA_ACTION_REPORTING:return PV_ICON_INFO_CIRCLE;
    case PLUS_VITA_ACTION_BACK:return PV_ICON_ARROW_LEFT;
    case PLUS_VITA_ACTION_SEARCH:return PV_ICON_SEARCH;
    case PLUS_VITA_ACTION_CLEAR_SEARCH:return PV_ICON_X;
    default:return PV_ICON_COUNT;
    }
}
/* Render the original Orbis mesh only when animation/theme changes.
 * 127.5 KiB cached background; expand each source row once, then copy it
 * to the next three framebuffer rows. No per-frame texture allocations. */
static void orbis_background(Canvas *d){
    static uint32_t cache[PV_ORBIS_W*PV_ORBIS_H];
    static bool valid,custom;
    static uint32_t phase,p,s;
    if(!valid||phase!=d->background_ms||custom!=d->custom||p!=d->primary||s!=d->secondary){
        pv_orbis_paint(cache,d->background_ms,d->custom,d->primary,d->secondary);
        phase=d->background_ms;custom=d->custom;p=d->primary;s=d->secondary;valid=true;
    }
    for(int y=0;y<PV_ORBIS_H;y++){
        uint32_t *row=d->pixels+y*4*d->pitch;
        for(int x=0;x<PV_ORBIS_W;x++){
            uint32_t c=cache[y*PV_ORBIS_W+x];
            row[x*4]=c;row[x*4+1]=c;row[x*4+2]=c;row[x*4+3]=c;
        }
        for(int j=1;j<4;j++)memcpy(row+j*d->pitch,row,WIDTH*sizeof(uint32_t));
    }
}
#endif
static void library_background(Canvas *d)
{
#if PLUS_VITA_REMOTEPLAY_BETA
    orbis_background(d);
#else
	for(int y=0;y<HEIGHT;y++)rectangle(d,0,y,WIDTH,1,RGB(12+y*6/544,12+y*6/544,14+y*6/544));
	/* Two layered gold ribbons: precomputed integer curves, no texture I/O. */
	for(int x=397;x<960;x++){
		int delta=x-755;
		int upper=36+(delta*delta)/2600+(960-x)/14;
		int lower=485-((x-550)*(x-550))/3000+(x-400)/45;
		for(int b=0;b<14;b++){
			int shade=14-b;
			rectangle(d,x,upper+b*3,1,3,tint(d,RGB(18+shade*3,17+shade*2,19+shade),(unsigned)shade*8));
			rectangle(d,x,lower-b*3,1,3,tint(d,RGB(18+shade*3,17+shade*2,19+shade),(unsigned)shade*8));
		}
		rectangle(d,x,upper,1,1,secondary(d,RGB(186,148,66)));
		rectangle(d,x,lower,1,1,secondary(d,RGB(163,127,53)));
	}
#endif
	rectangle(d,0,497,960,47,RGB(10,10,12));
}
static void library_status(Canvas *d,const PlusVitaAppView *v)
{
	uint32_t ink=v->network_connected?MENU_WHITE:MENU_MUTED;
	if(v->network_known){
#if PLUS_VITA_REMOTEPLAY_BETA
        material_icon(d,PV_ICON_WIFI,770,5,34,ink);
#else
        /* Three concentric rounded Wi-Fi arcs with a circular dot.
         * Connection status, not an invented RSSI measurement. */
        for(int y=-17;y<=-3;y++)for(int x=-18;x<=18;x++){
            int q=x*x+y*y;
            if(y<0&&x*x<=y*y*2&&((q>=225&&q<=324)||(q>=100&&q<=144)||(q>=25&&q<=49)))
                rectangle(d,787+x,27+y,1,1,ink);
        }
        for(int y=-2;y<=2;y++)for(int x=-2;x<=2;x++)if(x*x+y*y<=5)rectangle(d,787+x,27+y,1,1,ink);
#endif
        if(!v->network_connected)line(d,775,9,799,29,2,RGB(190,100,85));
	}
	char buf[24];
	if(v->clock_valid){snprintf(buf,sizeof(buf),"%02u:%02u",v->clock_hour,v->clock_minute);text(d,buf,810,7,TEXT_HINT,60,26,false,MENU_WHITE);}
	if(v->battery_valid){
		snprintf(buf,sizeof(buf),"%u%%",v->battery_percent);text(d,buf,879,7,TEXT_HINT,44,26,false,MENU_WHITE);
		outline(d,925,9,26,14,3,MENU_WHITE,RGB(20,20,22),RGB(20,20,22));rectangle(d,951,13,3,6,MENU_WHITE);
		rectangle(d,927,11,(int)(22u*(v->battery_percent>100?100:v->battery_percent)/100u),10,readable(d,MENU_ACCENT));
	}
}
static void theme_button_text(Canvas *d,const char *value,int x,int y,TextRole role,int w,int h,bool wrap,uint32_t ink,bool filled)
{
    if(filled&&d->custom&&pv_theme_ink(d->primary)!=pv_theme_ink(d->secondary)){
        uint32_t shadow=ink==0xff0d1113u?RGB(245,245,245):RGB(12,12,14);
        text(d,value,x-1,y,role,w,h,wrap,shadow);
        text(d,value,x+1,y,role,w,h,wrap,shadow);
        text(d,value,x,y-1,role,w,h,wrap,shadow);
        text(d,value,x,y+1,role,w,h,wrap,shadow);
    }
    text(d,value,x,y,role,w,h,wrap,ink);
}
/* One native button surface for the library and every general menu.
 * Preserve the library's exact colors, corner radii and focus treatment. */
static void catalogue_button_surface(Canvas *d,const PlusVitaAppButton *b,bool focus,bool filled,int rad)
{
    uint32_t accent=primary(d,RGB(233,197,117));
    #if PLUS_VITA_REMOTEPLAY_BETA
    uint32_t edge=focus?readable(d,accent):RGB(56,56,59);
    uint32_t surface=filled?mix(RGB(34,34,37),accent,focus?90:48):RGB(27,27,30);
    outline(d,b->x,b->y,b->width,b->height,rad,edge,surface,mix(surface,RGB(15,15,17),65));
#else
    uint32_t edge=focus?accent:RGB(55,60,70);
    uint32_t surface=filled?mix(RGB(34,39,49),accent,focus?36:22):RGB(30,34,43);
    outline(d,b->x,b->y,b->width,b->height,rad>5?5:rad,edge,surface,surface);
    if(focus&&b->height>=28) rectangle(d,b->x+1,b->y+6,2,b->height-12,accent);
#endif
}
static uint32_t catalogue_button_ink(Canvas *d,bool filled)
{
    (void)d;(void)filled;
    return RGB(244,246,249);
}
static void library_button(Canvas *d,const PlusVitaAppView *v,const PlusVitaCovers *covers,size_t index)
{
	const PlusVitaAppButton *b=&v->actions[index];
	bool focus=index==v->selected,pressed=v->touch_pressed&&index==v->pressed_index;
	if(b->id==PLUS_VITA_ACTION_GAME&&index<v->list_count){
		bool chosen=v->focus==v->list_first+index;const PlusVitaCatalogEntry *game=v->games[index];
		if(chosen||focus||pressed){
            uint32_t surface=mix(RGB(31,36,46),primary(d,RGB(233,197,117)),pressed?40:22);
            outline(d,b->x,b->y,b->width,b->height,5,primary(d,RGB(233,197,117)),surface,surface);
        }
		else rectangle(d,b->x+8,b->y+b->height-1,b->width-16,1,RGB(51,51,53));
		const PlusVitaCoverImage *art=game?plus_vita_covers_find(covers,game->cover_url):NULL;
		library_art(d,art,b->x+7,b->y+4,67,42,true);
        if(!art||art->state!=PLUS_VITA_COVER_READY){
            int x=b->x+40,y=b->y+25;
            outline(d,x-12,y-9,24,18,4,RGB(91,91,96),RGB(30,30,33),RGB(25,25,27));
            line(d,x-8,y+4,x-2,y-2,1,MENU_MUTED);line(d,x-2,y-2,x+3,y+4,1,MENU_MUTED);
            line(d,x+3,y+4,x+8,y-1,1,MENU_MUTED);
        }
		const char *label=b->label;
        if(chosen&&v->preview_title_offset&&label){
            unsigned step=v->preview_title_offset;
            while(step--&&*label){label++;while(((unsigned char)*label&0xc0u)==0x80u)label++;}
            if(!*label)label=b->label;
        }
		text(d,label,b->x+87,b->y+6,TEXT_HINT,222,38,true,MENU_WHITE);
		if(game&&game->platform[0]){
			outline(d,b->x+315,b->y+13,43,23,7,chosen?readable(d,MENU_ACCENT):RGB(111,111,115),RGB(26,26,28),RGB(18,18,20));
			text(d,game->platform,b->x+323,b->y+14,TEXT_MICRO,32,22,false,MENU_WHITE);
		}
		return;
	}
	if(b->id==PLUS_VITA_ACTION_BACK)return; /* painted with footer icon; hitbox remains live */
	bool filter=b->id>=PLUS_VITA_ACTION_FILTER_ALL&&b->id<=PLUS_VITA_ACTION_FILTER_OWNED;
	bool active=filter&&(unsigned)(b->id-PLUS_VITA_ACTION_FILTER_ALL)==v->platform_filter;
	bool play=b->id==PLUS_VITA_ACTION_PLAY;
	bool filled=active||play||pressed;
	catalogue_button_surface(d,b,focus,filled,filter?14:9);
	const char *label=b->id==PLUS_VITA_ACTION_CLEAR_SEARCH?"X":b->label;
	if(b->id==PLUS_VITA_ACTION_SEARCH){
#if PLUS_VITA_REMOTEPLAY_BETA
        material_icon(d,PV_ICON_SEARCH,b->x+8,b->y+3,26,MENU_MUTED);
#else
		ring(d,b->x+19,b->y+13,7,2,MENU_MUTED);line(d,b->x+24,b->y+18,b->x+30,b->y+24,2,MENU_MUTED);
#endif
		text(d,label,b->x+45,b->y+4,TEXT_HINT,b->width-50,b->height-7,false,MENU_BODY);
	}else if(play){
#if PLUS_VITA_REMOTEPLAY_BETA
        material_icon(d,PV_ICON_PLAY,b->x+15,b->y+(b->height-28)/2,28,catalogue_button_ink(d,true));
        theme_button_text(d,label,b->x+51,b->y+8,TEXT_COMPACT,b->width-66,b->height-10,false,catalogue_button_ink(d,true),true);
#else
        theme_button_text(d,label,b->x+15,b->y+8,TEXT_CONTROL,b->width-30,b->height-10,false,catalogue_button_ink(d,true),true);
#endif
	}else {
		int inset=filter?15:10;
#if PLUS_VITA_REMOTEPLAY_BETA
        PvIcon icon=action_icon(b->id);
        if(icon!=PV_ICON_COUNT){int size=b->height<30?18:24;material_icon(d,icon,b->x+8,b->y+(b->height-size)/2,size,catalogue_button_ink(d,filled));if(b->id==PLUS_VITA_ACTION_CLEAR_SEARCH)return;inset=8+size+5;}
#endif
		theme_button_text(d,label,b->x+inset,b->y+3,filter?TEXT_HINT:TEXT_MICRO,b->width-inset-5,b->height-4,false,catalogue_button_ink(d,filled),filled);
	}
}
/* Shared native PlayStation glyph: exactly the catalogue's rim and colors. */
static void control_glyph(Canvas *d,int x,int y,unsigned type)
{
#if PLUS_VITA_REMOTEPLAY_BETA
    /* Decode original Kenney PNGs once; no hand-drawn guide glyphs. */
    static unsigned char rgba[5][64*64*4],state[5];
    if(type>=5)return;
    if(!state[type]){
        int w=0,h=0,n=0;
        unsigned char *p=stbi_load_from_memory(pv_button_png[type].bytes,(int)pv_button_png[type].size,&w,&h,&n,4);
        state[type]=2;
        if(p&&w==64&&h==64){memcpy(rgba[type],p,64*64*4);state[type]=1;}
        stbi_image_free(p);
    }
    if(state[type]!=1){
        static const char *const fallback[]={"S","T","X","O","+"};
        text(d,fallback[type],x-7,y-11,TEXT_HINT,18,24,false,MENU_WHITE);return;
    }
    enum {SIZE=28};
    for(int dy=0;dy<SIZE;dy++)for(int dx=0;dx<SIZE;dx++){
        int px=x-SIZE/2+dx,py=y-SIZE/2+dy;
        if(px<0||px>=WIDTH||py<0||py>=HEIGHT)continue;
        const unsigned char *p=rgba[type]+(((dy*64+32)/SIZE)*64+(dx*64+32)/SIZE)*4;
        if(p[3]){uint32_t *dst=d->pixels+py*d->pitch+px;*dst=mix(*dst,RGB(p[0],p[1],p[2]),p[3]);}
    }
#else
    ring(d,x,y,12,1,RGB(105,105,109));
    symbol(d,x,y,type,type==2?MENU_WHITE:readable(d,MENU_ACCENT));
#endif
}
static void footer(Canvas *d,const PlusVitaAppView *v)
{
#if PLUS_VITA_REMOTEPLAY_BETA
    material_icon(d,PV_ICON_INFO_CIRCLE,13,508,24,MENU_MUTED);
#else
	ring(d,25,520,10,1,MENU_MUTED);text(d,"i",22,511,TEXT_HINT,12,22,false,MENU_WHITE);
#endif
	text(d,v->body,50,511,TEXT_MICRO,488,28,false,MENU_MUTED);
	rectangle(d,563,507,1,26,RGB(135,135,138));
	static const char *const labels[]={"Search","Filter","Play","Back"};
	static const int starts[]={600,703,800,878};
	for(unsigned j=0;j<4;j++){
		int x=starts[j];control_glyph(d,x,520,j);
		const char *label=localized(d,labels[j]);
        int room=(j==3?960:starts[j+1])-x-18;
        text(d,label,x+17,509,strlen(label)>8?TEXT_MICRO:TEXT_HINT,room,28,false,MENU_WHITE);
	}
}
/* The selected cover is the only source for the watermark. Use the
 * existing decoded cover, crop to fill and softly scale at half resolution
 * directly into the backbuffer: no new download, texture or cache allocation.
 * Keep the original left column, footer and all input hitboxes intact. */
#if !PLUS_VITA_REMOTEPLAY_BETA
static void library_watermark(Canvas *d,const PlusVitaCoverImage *image)
{
    if(!image||image->state!=PLUS_VITA_COVER_READY)return;
    LibraryArtBounds b=library_art_bounds(image);
    enum {X=396,W=564,H=496};
    if(b.width*H>b.height*W){
        int crop=b.height*W/H;if(crop<1)crop=1;
        b.left+=(b.width-crop)/2;b.width=crop;
    }else{
        int crop=b.width*H/W;if(crop<1)crop=1;
        b.top+=(b.height-crop)/2;b.height=crop;
    }
    for(int y=0;y<H;y+=2){
        unsigned sy=(unsigned)y*(unsigned)(b.height-1)*256u/(H-2);
        unsigned iy=sy>>8,fy=sy&255u;
        int top=b.top+(int)iy,next=top+((int)iy+1<b.height);
        unsigned vertical=y<104?32u:62u;
        if(y>=456)vertical=62u*(unsigned)(H-y)/(H-456);
        for(int x=0;x<W;x+=2){
            unsigned alpha=vertical*(unsigned)(x<112?x:112)/112u;
            if(!alpha)continue;
            unsigned sx=(unsigned)x*(unsigned)(b.width-1)*256u/(W-2);
            unsigned ix=sx>>8,fx=sx&255u;
            int left=b.left+(int)ix,right=left+((int)ix+1<b.width);
            uint32_t a=mix(image->pixels[top*128+left],image->pixels[top*128+right],fx);
            uint32_t c=mix(image->pixels[next*128+left],image->pixels[next*128+right],fx);
            uint32_t art=mix(a,c,fy);
            uint32_t *p=d->pixels+y*d->pitch+X+x,*q=p+d->pitch;
            p[0]=mix(p[0],art,alpha);p[1]=mix(p[1],art,alpha);
            q[0]=mix(q[0],art,alpha);q[1]=mix(q[1],art,alpha);
        }
    }
}
/* Keep the 234x318 cover well and its exact aspect fit. The two-tone
 * frame is entirely outside it; both colors follow the active theme. */
static void library_cover_frame(Canvas *d)
{
    outline(d,415,119,240,324,4,RGB(72,78,88),RGB(15,17,22),RGB(15,17,22));
}
#endif
static void library_paint(Canvas *d,const PlusVitaAppView *v,const PlusVitaCovers *covers)
{
#if PLUS_VITA_REMOTEPLAY_BETA
    library_background(d);
    rectangle(d,0,0,960,64,RGB(12,12,14));theme_header(d,v);library_status(d,v);
    rectangle(d,228,12,1,30,RGB(63,91,130));
    text(d,localized(d,v->platform_filter==4?"My games":"Cloud Streaming"),248,10,TEXT_TITLE,490,38,false,MENU_WHITE);
    outline(d,12,72,220,418,12,RGB(60,58,54),RGB(29,29,32),RGB(16,16,19));
    outline(d,242,72,704,224,12,RGB(66,63,58),RGB(40,38,35),RGB(16,16,19));
    if(v->detail){
        const PlusVitaCatalogEntry *g=v->detail;
        const PlusVitaCoverImage *art=v->preview_eligible?plus_vita_covers_find(covers,g->cover_url):NULL;
        if(art&&art->state==PLUS_VITA_COVER_READY){
            library_art(d,art,634,78,304,210,false);
        }else{
            text(d,localized(d,g->cover_url[0]?"Loading cover":"No cover"),654,170,TEXT_HINT,264,45,true,MENU_MUTED);
        }
        text(d,g->name,264,94,TEXT_HEADING,352,96,true,MENU_WHITE);
        const char *platform=g->ps2_classic?"PS2":g->platform;
        text(d,platform,266,195,TEXT_COMPACT,100,32,false,readable(d,MENU_ACCENT));
        text(d,localized(d,g->launch_id_valid?"Check eligibility":"Unavailable"),372,195,TEXT_HINT,220,32,false,MENU_MUTED);
    }else text(d,v->title,264,120,TEXT_TITLE,640,100,true,MENU_WHITE);
    text(d,localized(d,v->platform_filter==4?"My games":"Browse games"),248,302,TEXT_BODY,420,28,false,MENU_WHITE);
    text(d,v->body,720,302,TEXT_MICRO,218,28,false,MENU_MUTED);
    for(size_t j=0;j<v->action_count;j++){
        const PlusVitaAppButton *b=&v->actions[j];
        bool focus=j==v->selected|| (v->touch_pressed&&j==v->pressed_index);
        if(b->id==PLUS_VITA_ACTION_GAME&&j<v->list_count){
            const PlusVitaCatalogEntry *g=v->games[j];
            const PlusVitaCoverImage *art=g?plus_vita_covers_find(covers,g->cover_url):NULL;
            bool chosen=v->focus==v->list_first+j;
            uint32_t edge=chosen||focus?readable(d,MENU_ACCENT):RGB(58,58,61);
            outline(d,b->x,b->y,b->width,b->height,8,edge,RGB(32,32,35),RGB(16,16,18));
            library_art(d,art,b->x+4,b->y+4,b->width-8,112,true);
            if(!art||art->state!=PLUS_VITA_COVER_READY)material_icon(d,PV_ICON_DEVICE_GAMEPAD_2,b->x+46,b->y+43,40,MENU_MUTED);
            text(d,b->label,b->x+6,b->y+120,TEXT_MICRO,b->width-12,36,true,MENU_WHITE);
        }else if(b->id==PLUS_VITA_ACTION_FILTER_PS2||(b->id>=PLUS_VITA_ACTION_FILTER_ALL&&b->id<=PLUS_VITA_ACTION_FILTER_OWNED)){
            unsigned filter=b->id==PLUS_VITA_ACTION_FILTER_PS2?5u:(unsigned)(b->id-PLUS_VITA_ACTION_FILTER_ALL);
            bool active=v->platform_filter==filter;
            uint32_t top=active?primary(d,MENU_ACCENT):RGB(26,26,29);
            outline(d,b->x,b->y,b->width,b->height,7,active?readable(d,MENU_ACCENT):RGB(42,42,45),top,active?mix(top,RGB(22,22,24),120):top);
            material_icon(d,filter==4?PV_ICON_USER:filter==0?PV_ICON_CLOUD:PV_ICON_DEVICE_GAMEPAD_2,b->x+9,b->y+8,24,MENU_WHITE);
            text(d,b->label,b->x+43,b->y+7,TEXT_HINT,b->width-49,b->height-9,false,MENU_WHITE);
        }else library_button(d,v,covers,j);
    }
    footer(d,v);
#else
    const PlusVitaCoverImage *focused_art=v->detail&&v->preview_eligible?
        plus_vita_covers_find(covers,v->detail->cover_url):NULL;
	library_background(d);library_watermark(d,focused_art);theme_header(d,v);
	rectangle(d,228,12,1,30,readable(d,MENU_ACCENT));
	text(d,localized(d,"Game Library"),248,5,TEXT_CONTROL,490,30,false,MENU_WHITE);
	text(d,v->subtitle,248,34,TEXT_MICRO,500,23,false,MENU_MUTED);
	library_status(d,v);text(d,PLUS_VITA_BUILD_LABEL,865,56,TEXT_MICRO,89,25,false,MENU_MUTED);
	rectangle(d,325,65,1,24,RGB(150,150,153));
	rectangle(d,0,104,960,1,RGB(75,75,78));rectangle(d,395,105,1,392,RGB(75,75,78));rectangle(d,0,497,960,1,RGB(75,75,78));
	if(v->list_total>v->list_count&&v->list_count){
		int thumb=(int)((size_t)v->list_height*v->list_count/v->list_total);if(thumb<8)thumb=8;
		int offset=(int)((size_t)(v->list_height-thumb)*v->list_first/(v->list_total-v->list_count));
		round_gradient(d,385,v->list_y,8,v->list_height,4,RGB(42,42,45),RGB(28,28,30));
        round_gradient(d,385,v->list_y+offset,8,thumb,4,primary(d,RGB(255,216,125)),secondary(d,RGB(185,137,44)));
	}
	bool ps5=v->detail?(v->detail->ps5_stream_id[0]||pv_catalog_platform(v->detail->platform)==3):v->platform_filter==3;
	if(v->detail){
		const PlusVitaCatalogEntry *g=v->detail;
		const PlusVitaCoverImage *art=focused_art;
        library_cover_frame(d);
		library_art(d,art,418,122,234,318,false);
		if(!art||art->state!=PLUS_VITA_COVER_READY){
			const char *status=!g->cover_url[0]?"No cover":!covers||(art&&art->state==PLUS_VITA_COVER_FAILED)?"Cover unavailable":"Loading cover";
			text(d,localized(d,status),432,263,TEXT_HINT,208,60,true,MENU_MUTED);
		}
		text(d,g->name,670,117,TEXT_TITLE,270,57,true,MENU_WHITE);
		outline(d,672,177,57,25,7,readable(d,MENU_ACCENT),RGB(24,24,26),RGB(15,15,17));
		text(d,g->ps2_classic?"PS2":g->platform[0]?g->platform:localized(d,"Not specified"),681,179,TEXT_HINT,46,23,false,readable(d,MENU_ACCENT));
		if(ps5)text(d,localized(d,"PS5 streaming is not available yet. Support is planned."),672,207,TEXT_MICRO,264,56,true,readable(d,MENU_ACCENT));
		else text(d,localized(d,"Cloud streaming"),672,210,TEXT_BODY,264,46,true,MENU_BODY);
		rectangle(d,672,270,264,1,RGB(108,108,110));
		text(d,localized(d,"Status:"),678,279,TEXT_HINT,105,23,false,MENU_MUTED);
		text(d,localized(d,g->launch_id_valid?"Check eligibility":"Unavailable"),789,279,TEXT_HINT,147,23,false,readable(d,MENU_ACCENT));
		text(d,localized(d,"Platform:"),678,303,TEXT_HINT,105,23,false,MENU_MUTED);
		text(d,g->ps2_classic?"PS2":g->platform[0]?g->platform:localized(d,"Not specified"),789,303,TEXT_HINT,147,23,false,MENU_WHITE);
		text(d,localized(d,"Game ID:"),678,326,TEXT_HINT,105,23,false,MENU_MUTED);
		text(d,g->launch_id_valid?g->id:localized(d,"Unavailable"),789,326,TEXT_MICRO,147,23,false,MENU_WHITE);
		if(g->in_library)text(d,localized(d,"In your library - access checked at launch"),678,350,TEXT_MICRO,258,34,true,readable(d,MENU_ACCENT));
	}else{
		text(d,localized(d,v->title?v->title:"No cloud games found."),24,145,TEXT_BODY,350,100,true,MENU_BODY);
		if(ps5)text(d,localized(d,"PS5 streaming is not available yet. Support is planned."),418,150,TEXT_BODY,510,100,true,readable(d,MENU_ACCENT));
	}
	for(size_t j=0;j<v->action_count;j++)library_button(d,v,covers,j);
	footer(d,v);
#endif
}
/* All non-library screens use the same header, dark cards, ribbons and footer.
 * Hitboxes come from the application model, never from a static screenshot. */
static void menu_card(Canvas *d,const PlusVitaAppView *v,size_t index)
{
    const PlusVitaAppButton *b=&v->actions[index];
    bool focus=index==v->selected,pressed=v->touch_pressed&&index==v->pressed_index;
    /* Same active fill as the library's Play/filter buttons; no extra strokes,
     * invented symbols, or decorative arrows. Touch and pad hitboxes unchanged. */
    bool filled=focus||pressed;
    catalogue_button_surface(d,b,focus,filled,9);
    int reserve=0;
    if(v->screen==PLUS_VITA_APP_STREAM_OPTIONS&&b->id>=PLUS_VITA_ACTION_OPT_REORDER&&b->id<=PLUS_VITA_ACTION_OPT_HUD){
        bool checked=b->id==PLUS_VITA_ACTION_OPT_HUD?v->stream_hud:pv_opt(v->stream_options,1u<<(b->id-PLUS_VITA_ACTION_OPT_REORDER));
        int x=b->x+b->width-44,y=b->y+(b->height-22)/2;reserve=52;
        uint32_t ink=catalogue_button_ink(d,filled);
        /* Solid state indicator: no checkmark glyph. Keep state distinct from focus. */
        uint32_t fill=checked?RGB(240,211,111):RGB(27,27,30);
        outline(d,x,y,22,22,4,ink,fill,fill);
#if PLUS_VITA_REMOTEPLAY_BETA
        if(checked)material_icon(d,PV_ICON_CHECK,x+2,y+2,18,RGB(24,24,26));
#endif
    }
    if(b->id==PLUS_VITA_ACTION_PRIMARY||b->id==PLUS_VITA_ACTION_SECONDARY){
        reserve=64;uint32_t swatch=pv_theme_pixel(b->id==PLUS_VITA_ACTION_PRIMARY?v->theme_primary:v->theme_secondary);
        outline(d,b->x+b->width-58,b->y+7,44,b->height-14,5,RGB(119,119,123),swatch,swatch);
    }
    TextRole role=b->height<32?TEXT_MICRO:b->height<40?TEXT_HINT:TEXT_COMPACT;
    /* Native PVF glyph metrics can be taller than the nominal pixel size.
     * Leave nearly the entire row available for accents and descenders. */
    int inset=b->height>=52?8:b->height>=44?5:2;
    int left=15;
#if PLUS_VITA_REMOTEPLAY_BETA
    PvIcon icon=action_icon(b->id);
    if(icon!=PV_ICON_COUNT&&b->height>=28&&b->width>=120){int size=b->height>=40?24:20;material_icon(d,icon,b->x+12,b->y+(b->height-size)/2,size,focus?readable(d,MENU_ACCENT):MENU_WHITE);left=12+size+12;}
#endif
    theme_button_text(d,b->label,b->x+left,b->y+inset,role,b->width-left-15-reserve,b->height-inset-2,false,catalogue_button_ink(d,filled),filled);
}
/* Hints are already localized in the view. Match complete known hints only;
 * informational notices are not interpreted as button commands. */
static bool hint_is(Canvas *d,const char *hint,const char *key)
{
    return hint&&(!strcmp(hint,key)||!strcmp(hint,localized(d,key)));
}
static void hint_part(char out[128],const char *begin,const char *end)
{
    if(!begin){out[0]=0;return;}
    if(!end)end=begin+strlen(begin);
    size_t n=(size_t)(end-begin);
    if(n>=128)n=127;
    memcpy(out,begin,n);out[n]=0;
}
static const char *skip_spaces(const char *p)
{
    while(*p==' ')p++;
    return p;
}
typedef struct {unsigned type;const char *label;int width;} FooterControl;
static void menu_footer(Canvas *d,const PlusVitaAppView *v)
{
    const char *h=v->hint;
    if(!h||!*h)return;
    FooterControl controls[4];unsigned count=0;
    char select[128],back[128],cancel[128],move[128];
    const char *pair=localized(d,"X  Select     O  Back");
    const char *split=strstr(pair,"     ");
    if(!split||pair[0]!='X'||split[5]!='O') {
        pair="X  Select     O  Back";split=strstr(pair,"     ");
    }
    hint_part(select,skip_spaces(pair+1),split);
    hint_part(back,skip_spaces(split+6),NULL);
    const char *cancel_hint=localized(d,"O  Cancel");
    hint_part(cancel,cancel_hint[0]=='O'?skip_spaces(cancel_hint+1):localized(d,"Cancel"),NULL);
    const char *move_hint=localized(d,"Left stick  Move     X  Select     O  Back");
    hint_part(move,move_hint,strstr(move_hint,"     "));
    bool navigation=hint_is(d,h,"Left stick  Move     X  Select     O  Back")
        ||hint_is(d,h,"D-pad / left stick  Move     X  Select     O  Back")
        ||hint_is(d,h,"D-pad / left stick  Move     X  Select     O  Cancel")
        ||hint_is(d,h,"Left stick  Move     X  Select     O  Back     Square  Save image");
    bool saving=hint_is(d,h,"Left stick  Move     X  Select     O  Back     Square  Save image");
    bool cancelling=hint_is(d,h,"D-pad / left stick  Move     X  Select     O  Cancel")
        ||hint_is(d,h,"X  Select     O  Cancel");
    if(navigation||cancelling||hint_is(d,h,"X  Select     O  Back")){
        if(navigation)controls[count++]=(FooterControl){4,move,284};
        controls[count++]=(FooterControl){2,select,172};
        controls[count++]=(FooterControl){3,cancelling?cancel:back,172};
        if(saving)controls[count++]=(FooterControl){0,localized(d,"Save image"),190};
    }else if(hint_is(d,h,"O  Cancel"))controls[count++]=(FooterControl){3,cancel,172};
    else if(hint_is(d,h,"O  Back"))controls[count++]=(FooterControl){3,back,172};
    else if(hint_is(d,h,"X / O  Exit")){
        controls[count++]=(FooterControl){2,localized(d,"Exit"),172};
        controls[count++]=(FooterControl){3,localized(d,"Exit"),172};
    }
    if(!count){
        ring(d,25,520,10,1,MENU_MUTED);
        text(d,"i",22,510,TEXT_HINT,12,25,false,MENU_WHITE);
        text(d,h,46,508,TEXT_HINT,900,30,false,MENU_WHITE);
        return;
    }
    int x=944;
    for(unsigned j=0;j<count;j++)x-=controls[j].width;
    rectangle(d,x-10,507,1,26,RGB(135,135,138));
    for(unsigned j=0;j<count;j++){
        control_glyph(d,x+12,520,controls[j].type);
        text(d,controls[j].label,x+29,509,TEXT_HINT,controls[j].width-33,28,false,MENU_WHITE);
        x+=controls[j].width;
    }
}
static void menu_chrome(Canvas *d,const PlusVitaAppView *v)
{
    library_background(d);
    /* Darken the shared header/footer independently of any custom wallpaper. */
    rectangle(d,0,0,960,64,RGB(12,12,14));
    theme_header(d,v);rectangle(d,228,12,1,30,readable(d,MENU_ACCENT));
    text(d,v->title?v->title:"VitaPlus",248,4,TEXT_COMPACT,500,31,false,MENU_WHITE);
    text(d,v->subtitle,248,34,TEXT_MICRO,500,24,false,MENU_MUTED);
    library_status(d,v);
    text(d,PLUS_VITA_BUILD_LABEL,828,34,TEXT_MICRO,126,25,false,MENU_MUTED);
    rectangle(d,0,64,960,1,RGB(105,105,109));
    rectangle(d,0,497,960,47,RGB(10,10,12));rectangle(d,0,497,960,1,RGB(105,105,109));
    menu_footer(d,v);
}
/* Twelve radial strokes, 24 animation steps per second. The cloud
 * stays stationary; only brightness travels clockwise. No textures or
 * trigonometry at runtime, no additional GPU resources. */
static void cloud_spinner(Canvas *d,int cx,int cy,unsigned phase)
{
    static const int8_t unit[12][2]={{0,-100},{50,-87},{87,-50},{100,0},{87,50},{50,87},{0,100},{-50,87},{-87,50},{-100,0},{-87,-50},{-50,-87}};
    uint32_t accent=primary(d,MENU_ACCENT);
    for(unsigned i=0;i<12;i++){
        unsigned age=(phase+24u-i*2u)%24u;
        uint32_t color=mix(RGB(49,49,54),accent,255u-age*9u);
        line(d,cx+unit[i][0]*22/100,cy+unit[i][1]*22/100,cx+unit[i][0]*29/100,cy+unit[i][1]*29/100,3,color);
    }
#if PLUS_VITA_REMOTEPLAY_BETA
    material_icon(d,PV_ICON_CLOUD,cx-17,cy-17,34,MENU_WHITE);
#else
    /* Outline cloud: union of three lobes and flat rounded base. */
    for(int y=-14;y<=13;y++)for(int x=-18;x<=18;x++){
        int l=(x+10)*(x+10)+(y-1)*(y-1);
        int m=x*x+(y+4)*(y+4);
        int rr=(x-10)*(x-10)+y*y;
        bool outer=l<=64||m<=100||rr<=81||(x>=-10&&x<=10&&y>=0&&y<=9);
        bool inner=l<=36||m<=64||rr<=49||(x>=-10&&x<=10&&y>=0&&y<=7);
        if(outer&&!inner)rectangle(d,cx+x,cy+y,1,1,MENU_WHITE);
    }
#endif
}
#if PLUS_VITA_REMOTEPLAY_BETA
/* Modern home uses native hitboxes and actual connection state. */
static void mode_paint(Canvas *d,const PlusVitaAppView *v)
{
    uint32_t accent=primary(d,MENU_ACCENT);
    const PvIcon icons[]={PV_ICON_CLOUD,PV_ICON_DEVICE_GAMEPAD_2,PV_ICON_PLAY,PV_ICON_SETTINGS};
    const char *const notes[]={"Cloud catalogue","Local consoles","Your games","Preferences"};
    if(v->action_count<6)return;
    for(size_t i=0;i<4;i++){
        const PlusVitaAppButton *b=&v->actions[i];
        bool focus=v->selected==i,pressed=v->touch_pressed&&v->pressed_index==i;
        uint32_t top=focus||pressed?mix(RGB(35,35,38),accent,65):RGB(30,30,33);
        uint32_t bottom=focus||pressed?mix(RGB(18,18,20),secondary(d,MENU_ACCENT),110):RGB(18,18,20);
        outline(d,b->x,b->y,b->width,b->height,13,focus?accent:RGB(60,60,64),top,bottom);
        if(focus)outline(d,b->x+2,b->y+2,b->width-4,b->height-4,11,mix(accent,MENU_WHITE,60),top,bottom);
        material_icon(d,icons[i],b->x+(b->width-66)/2,b->y+26,66,focus?readable(d,MENU_ACCENT):MENU_WHITE);
        text(d,b->label,b->x+12,b->y+112,TEXT_CONTROL,b->width-24,44,true,MENU_WHITE);
        text(d,localized(d,notes[i]),b->x+12,b->y+160,TEXT_MICRO,b->width-24,24,false,MENU_MUTED);
    }
    outline(d,24,299,450,120,10,RGB(57,57,61),RGB(27,27,30),RGB(16,16,18));
    outline(d,486,299,450,120,10,RGB(57,57,61),RGB(27,27,30),RGB(16,16,18));
    material_icon(d,PV_ICON_USER,42,325,36,MENU_WHITE);
    text(d,localized(d,"Account"),93,312,TEXT_CONTROL,350,36,false,MENU_WHITE);
    text(d,localized(d,v->account_connected?"Connected":"Sign in with QR code"),93,356,TEXT_HINT,350,42,true,v->account_connected?RGB(105,216,154):MENU_MUTED);
    material_icon(d,PV_ICON_WIFI,504,325,36,MENU_WHITE);
    text(d,localized(d,"Network"),555,312,TEXT_CONTROL,350,36,false,MENU_WHITE);
    const char *status=!v->network_known?"Status unavailable":v->network_connected?"Connected":"Not connected";
    text(d,localized(d,status),555,356,TEXT_HINT,350,42,true,v->network_known&&v->network_connected?RGB(105,216,154):MENU_MUTED);
    menu_card(d,v,4);menu_card(d,v,5);
}
#endif
static void menu_paint(Canvas *d,const PlusVitaAppView *v,const PlusVitaCovers *covers)
{
    menu_chrome(d,v);
#if PLUS_VITA_REMOTEPLAY_BETA
    if(v->screen==PLUS_VITA_APP_MODE_SELECT){mode_paint(d,v);return;}
    if(v->screen==PLUS_VITA_APP_THEME){
        static const uint32_t colors[]={0x439cff,0x18cbe7,0x8150ff,0x57d457,0xffa238,0xf94c61};
        outline(d,12,72,226,418,12,RGB(60,58,54),RGB(29,29,32),RGB(16,16,19));
        outline(d,244,72,704,418,12,RGB(66,63,58),RGB(26,26,29),RGB(16,16,19));
        material_icon(d,PV_ICON_PALETTE,30,100,30,readable(d,MENU_ACCENT));
        text(d,localized(d,"Appearance"),70,100,TEXT_COMPACT,160,44,false,MENU_WHITE);
        text(d,localized(d,"Modern"),266,86,TEXT_TITLE,660,42,false,MENU_WHITE);
        text(d,localized(d,"Accent Color"),266,138,TEXT_BODY,400,34,false,MENU_BODY);
        text(d,v->body,266,240,TEXT_HINT,650,44,true,MENU_MUTED);
        outline(d,694,148,232,86,8,readable(d,MENU_ACCENT),RGB(17,17,19),RGB(35,35,38));
        text(d,"Vita",706,156,TEXT_TITLE,74,32,false,MENU_WHITE);
        text(d,"Plus",751,156,TEXT_TITLE,90,32,false,RGB(255,207,64));
        for(int i=0;i<3;i++)outline(d,708+i*68,195,60,26,5,i==0?readable(d,MENU_ACCENT):RGB(58,58,61),i==0?primary(d,MENU_ACCENT):RGB(35,35,38),RGB(17,17,19));
        for(size_t i=0;i<v->action_count;i++){
            const PlusVitaAppButton *b=&v->actions[i];
            if(b->id>=PLUS_VITA_ACTION_COLOR_BLUE&&b->id<=PLUS_VITA_ACTION_COLOR_RED){
                unsigned k=(unsigned)(b->id-PLUS_VITA_ACTION_COLOR_BLUE);uint32_t swatch=pv_theme_pixel(colors[k]);
                bool chosen=v->theme_primary==colors[k],focus=v->selected==i;
                outline(d,b->x,b->y,b->width,b->height,10,focus||chosen?MENU_WHITE:RGB(62,62,65),swatch,mix(swatch,RGB(16,16,18),42));
                if(chosen)material_icon(d,PV_ICON_CHECK,b->x+14,b->y+14,32,RGB(255,255,255));
            }else menu_card(d,v,i);
        }
        return;
    }
#endif
    if(v->screen==PLUS_VITA_APP_FILTER_DIALOG){
        outline(d,242,80,476,408,12,RGB(115,115,120),RGB(30,30,33),RGB(14,14,16));
        text(d,localized(d,"Filter"),270,96,TEXT_TITLE,420,38,false,readable(d,MENU_ACCENT));
        for(size_t j=0;j<v->action_count;j++)menu_card(d,v,j);
        return;
    }
    if(v->screen==PLUS_VITA_APP_STREAM_OPTIONS){
        outline(d,592,78,348,412,12,RGB(91,91,96),RGB(30,30,33),RGB(14,14,16));
        text(d,localized(d,"About this option"),608,92,TEXT_HINT,316,30,false,readable(d,MENU_ACCENT));
        rectangle(d,608,126,316,1,RGB(73,73,77));
        if(v->selected<v->action_count)text(d,v->actions[v->selected].label,608,137,TEXT_COMPACT,316,74,true,MENU_WHITE);
        text(d,v->body,608,216,TEXT_HINT,316,226,true,MENU_BODY);
        rectangle(d,608,450,316,1,RGB(73,73,77));
        text(d,localized(d,"Applies to the next stream"),608,457,TEXT_MICRO,316,27,false,MENU_MUTED);
    }else if(v->screen==PLUS_VITA_APP_AUTHORIZING||v->screen==PLUS_VITA_APP_PREPARING){
        int bottom=v->action_count?v->actions[0].y-12:480;
        outline(d,48,84,864,bottom-84,13,RGB(87,87,92),RGB(30,30,33),RGB(16,16,18));
        if(v->detail){
            const PlusVitaCoverImage *art=plus_vita_covers_find(covers,v->detail->cover_url);
            outline(d,66,104,150,204,10,primary(d,MENU_ACCENT),RGB(22,22,24),RGB(22,22,24));
            library_art(d,art,70,108,142,196,false);
            text(d,v->detail->name,236,106,TEXT_TITLE,650,66,true,MENU_WHITE);
            cloud_spinner(d,269,207,v->spinner_phase);
            text(d,v->body,312,180,TEXT_COMPACT,574,90,true,MENU_BODY);
            if(v->play_stage<=5){
                for(unsigned i=0;i<6;i++){
                    uint32_t color=i<v->play_stage?readable(d,MENU_ACCENT):i==v->play_stage?primary(d,MENU_ACCENT):RGB(64,64,68);
                    rounded(d,238+(int)i*105,284,96,7,color);
                }
            }
        }else{
            cloud_spinner(d,96,145,v->spinner_phase);
            text(d,v->body,146,116,TEXT_BODY,730,bottom-140,true,MENU_BODY);
        }
    }else if(v->screen==PLUS_VITA_APP_DATACENTERS){
        outline(d,48,80,864,132,12,RGB(91,91,96),RGB(30,30,33),RGB(14,14,16));
        text(d,v->body,64,94,TEXT_HINT,832,108,true,MENU_BODY);
        outline(d,48,218,538,270,10,RGB(73,73,77),RGB(23,23,26),RGB(15,15,17));
        outline(d,588,218,324,270,10,RGB(73,73,77),RGB(23,23,26),RGB(15,15,17));
    }else if(v->screen==PLUS_VITA_APP_ERROR||v->screen==PLUS_VITA_APP_STREAM_STOPPED||v->screen==PLUS_VITA_APP_DETAILS){
        int bottom=v->action_count?v->actions[0].y-10:480;
        outline(d,48,80,864,bottom-80,12,RGB(91,91,96),RGB(30,30,33),RGB(14,14,16));
        char message[768];snprintf(message,sizeof(message),"%s",v->body?v->body:"");
        if(v->diagnostic){char *p=strstr(message,v->diagnostic);if(p)*p=0;}
        const char *body=message;
        if(v->detail&&v->screen==PLUS_VITA_APP_DETAILS){const char *next=strchr(body,'\n');if(next)body=next+1;}
        if(v->screen!=PLUS_VITA_APP_DETAILS||v->diagnostic){
            ring(d,82,115,15,2,RGB(222,154,91));text(d,"!",79,102,TEXT_CONTROL,18,30,false,RGB(222,154,91));
        }
        int body_height=v->diagnostic?(bottom-80)/2-24:bottom-106;
        text(d,body,112,96,TEXT_COMPACT,778,body_height,true,MENU_BODY);
        if(v->diagnostic){
            int y=96+body_height;
            rectangle(d,64,y,832,1,RGB(91,91,96));
            char diag[300];snprintf(diag,sizeof(diag),"%s",v->diagnostic);
            for(char *p=diag;*p;p++)if(*p=='|')*p='\n';
            text(d,diag,70,y+10,TEXT_HINT,820,bottom-y-13,true,readable(d,MENU_ACCENT));
        }
    }else if(v->screen==PLUS_VITA_APP_ACCOUNT||v->screen==PLUS_VITA_APP_SETUP){
        outline(d,18,78,508,412,12,RGB(91,91,96),RGB(30,30,33),RGB(14,14,16));
        text(d,v->title?v->title:"VitaPlus",36,94,TEXT_TITLE,474,68,true,MENU_WHITE);
        rectangle(d,32,170,480,1,RGB(73,73,77));
        text(d,v->body,36,185,TEXT_BODY,472,220,true,MENU_BODY);
        if(v->screen==PLUS_VITA_APP_ACCOUNT){
            uint32_t status=v->account_connected?RGB(124,220,119):MENU_MUTED;
            ring(d,48,448,7,2,status);text(d,localized(d,v->account_connected?"Connected":"Not connected"),64,434,TEXT_COMPACT,430,38,false,status);
        }
    }else{
        int bottom=v->action_count?v->actions[0].y-8:480;
        if(bottom>106&&v->body&&v->body[0]) {
            text(d,v->body,64,83,bottom<150?TEXT_MICRO:TEXT_COMPACT,832,bottom-85,true,MENU_BODY);
        }
    }
    if(v->screen==PLUS_VITA_APP_UPDATES&&v->update_downloading){
        unsigned p=v->update_progress>100?100:v->update_progress;
        char percent[12];snprintf(percent,sizeof(percent),"%u%%",p);
        outline(d,64,338,832,24,6,RGB(105,105,109),RGB(35,35,38),RGB(20,20,22));
        if(p)rectangle(d,68,342,(824*(int)p)/100,16,readable(d,MENU_ACCENT));
        text(d,percent,64,370,TEXT_CONTROL,832,30,false,MENU_WHITE);
    }
    for(size_t j=0;j<v->action_count;j++)menu_card(d,v,j);
    if(v->list_total>v->list_count&&v->list_count&&v->list_height>0){
        int height=v->list_height,thumb=(int)((size_t)height*v->list_count/v->list_total);if(thumb<8)thumb=8;
        int offset=(int)((size_t)(height-thumb)*v->list_first/(v->list_total-v->list_count));
        rectangle(d,v->list_x+v->list_width+8,v->list_y,4,height,RGB(48,48,52));
        rectangle(d,v->list_x+v->list_width+8,v->list_y+offset,4,thumb,readable(d,MENU_ACCENT));
    }
}
#endif

 #if !PLUS_VITA_ADAPTIVE_STREAM
static void wordmark(Canvas *display,const PlusVitaBranding *branding)
{
	const uint32_t *image=plus_vita_branding_wordmark(branding);
	if(!image) {
		text(display,"VitaPlus",64,25,TEXT_BRAND,400,38,false,MENU_ACCENT);
		return;
	}
	for(unsigned y=0;y<40;y++) for(unsigned x=0;x<224;x++) {
		uint32_t source=image[y*224+x], alpha=source>>24;
		uint32_t *destination=&display->pixels[(20+y)*display->pitch+64+x];
		if(alpha==255) *destination=source;
		else if(alpha) {
			uint32_t result=0xff000000u;
			for(unsigned shift=0;shift<24;shift+=8)
				result|=(((((source>>shift)&255)*alpha+((*destination>>shift)&255)*(255-alpha)+127)/255)<<shift);
			*destination=result;
		}
	}
}

#endif

void plus_vita_app_paint_with_resources(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view,const PlusVitaCovers *covers,const PlusVitaBranding *branding)
{
	Canvas canvas = {.pixels=pixels,.pitch=pitch,.font=font}; Canvas *display = &canvas;
#if PLUS_VITA_ADAPTIVE_STREAM
	canvas.language=view->ui_language;canvas.custom=view->theme_custom;canvas.background_ms=view->background_ms;
	canvas.primary=pv_theme_pixel(view->theme_primary);canvas.secondary=pv_theme_pixel(view->theme_secondary);
	(void)branding;
	if(view->screen==PLUS_VITA_APP_CATALOGUE){library_paint(display,view,covers);return;}
	if(view->screen!=PLUS_VITA_APP_FONT_COMPARISON){menu_paint(display,view,covers);return;}
    menu_chrome(display,view);
#else
	const uint32_t *background=plus_vita_branding_background(branding);
	for(int y = 0; y < HEIGHT; y++) {
		if(background) memcpy(pixels+y*pitch,background+y*WIDTH,WIDTH*sizeof(*pixels));
		else rectangle(display, 0, y, WIDTH, 1, RGB(0, 25 + y / 20, 70 + y / 6));
	}
	rectangle(display, 0, 0, WIDTH, 4, MENU_ACCENT);
	wordmark(display,branding);
#endif
	text(display, PLUS_VITA_BUILD_LABEL, 712, 32, TEXT_MICRO, 220, 24, false, MENU_MUTED);
	text(display, view->subtitle, 64, 94, TEXT_HINT, 832, 26, false, display->custom?pv_theme_pixel(view->theme_primary):MENU_ACCENT);
	text(display, view->title, 64, 128, TEXT_HEADING, 832, 54, false, MENU_WHITE);
	int body_bottom = view->action_count ? view->actions[0].y - 12 : 480;
	if(view->screen==PLUS_VITA_APP_CATALOGUE) {
		body_bottom=196;
		text(display,view->body,744,186,TEXT_MICRO,152,24,false,MENU_BODY);
	}
	if(view->screen==PLUS_VITA_APP_FONT_COMPARISON) body_bottom=view->comparison_page ? 224 : 302;
	text(display, view->body, 64, 196, (view->screen == PLUS_VITA_APP_ACCOUNT || view->screen==PLUS_VITA_APP_DETAILS || view->screen==PLUS_VITA_APP_DATACENTERS || view->screen==PLUS_VITA_APP_STREAM_STOPPED || (PLUS_VITA_ADAPTIVE_STREAM && (view->screen==PLUS_VITA_APP_ABOUT || view->screen==PLUS_VITA_APP_CONTROLS))) ? TEXT_COMPACT : TEXT_BODY,
		view->screen == PLUS_VITA_APP_WELCOME ? 520 : view->screen==PLUS_VITA_APP_DETAILS && !PLUS_VITA_ADAPTIVE_STREAM ? 624 : 832, body_bottom - 196, view->screen!=PLUS_VITA_APP_CATALOGUE, MENU_BODY);
	if(view->screen==PLUS_VITA_APP_CATALOGUE && view->detail) {
		if(view->preview_eligible || !view->detail->cover_url[0]) cover(display,covers,view->detail,744,216);
		else {
			rectangle(display,744,216,128,128,MENU_PANEL);
			text(display,localized(display,"Loading cover"),750,264,TEXT_MICRO,116,58,true,MENU_MUTED);
		}
	}
	if(!PLUS_VITA_ADAPTIVE_STREAM && view->screen==PLUS_VITA_APP_DETAILS) cover(display,covers,view->detail,744,216);
	if(view->screen==PLUS_VITA_APP_FONT_COMPARISON) {
		if(view->comparison_page) {
			static const PlusVitaCatalogEntry samples[]={
				{.name="Agjpqy: Complete letters"},{.name="Müller 日本"},
				{.name="A long game title with complete letters and deliberate overflow"}};
			for(unsigned i=0;i<3;i++) {
				int x=64+(int)i*286;
				rounded(display,x,228,260,204,i==1 ? MENU_ACCENT : MENU_BUTTON);
				cover(display,NULL,&samples[i],x+66,238);
				text(display,samples[i].name,x+12,374,TEXT_COMPACT,236,48,true,i==1 ? MENU_INK : MENU_WHITE);
			}
		} else {
			text(display,"14 px: Agjpqy é Å Müller",64,310,TEXT_MICRO,832,24,false,MENU_BODY);
			text(display,"16 px: Agjpqy é Å Müller",64,342,TEXT_HINT,832,28,false,MENU_BODY);
			text(display,"18 px: Agjpqy é Å Müller 日本",64,376,TEXT_COMPACT,832,32,false,MENU_BODY);
		}
	}
	if(view->list_total>view->list_count && view->list_count) {
		int height=view->list_height;
		int thumb=(int)((size_t)height*view->list_count/view->list_total);
		if(thumb<8) thumb=8;
		int offset=(int)((size_t)(height-thumb)*view->list_first/(view->list_total-view->list_count));
		rectangle(display,view->list_x+view->list_width+8,view->list_y,4,height,MENU_BUTTON);
		rectangle(display,view->list_x+view->list_width+8,view->list_y+offset,4,thumb,MENU_ACCENT);
	}
	for(size_t i = 0; i < view->action_count; i++)
	{
		const PlusVitaAppButton *button = &view->actions[i];
		bool selected = i == view->selected;
		bool pressed = view->touch_pressed && i == view->pressed_index;
		rounded(display, button->x, button->y, button->width, button->height,
			pressed ? (display->custom?display->secondary:MENU_PRESSED) : selected ? (display->custom?display->primary:MENU_ACCENT) : MENU_BUTTON);
#if PLUS_VITA_ADAPTIVE_STREAM
		if(view->screen==PLUS_VITA_APP_CATALOGUE && button->id==PLUS_VITA_ACTION_SEARCH && !selected && !pressed){
			/* Make the search entry visually distinct from normal menu buttons. */
			rounded(display,button->x,button->y,button->width,button->height,MENU_ACCENT);
			rounded(display,button->x+2,button->y+2,button->width-4,button->height-4,MENU_PANEL);
		}
#endif
		bool compact=button->height<48;
		int inset=button->height<=32 ? 2 : compact ? 4 : 8;
		text(display,button->label,button->x+20,button->y+inset,
			compact ? TEXT_COMPACT : TEXT_CONTROL,button->width-40,button->height-2*inset,false,
			selected || pressed ? (display->custom?pv_theme_ink(pressed?display->secondary:display->primary):MENU_INK) : MENU_WHITE);
		if(view->screen==PLUS_VITA_APP_THEME&&(button->id==PLUS_VITA_ACTION_PRIMARY||button->id==PLUS_VITA_ACTION_SECONDARY)){
			uint32_t swatch=pv_theme_pixel(button->id==PLUS_VITA_ACTION_PRIMARY?view->theme_primary:view->theme_secondary);
			rectangle(display,button->x+button->width-72,button->y+6,56,button->height-12,MENU_WHITE);
			rectangle(display,button->x+button->width-70,button->y+8,52,button->height-16,swatch);
		}
	}
#if !PLUS_VITA_ADAPTIVE_STREAM
	text(display, view->hint, 64, 509, TEXT_HINT, 832, 28, false, MENU_MUTED);
#endif
}

void plus_vita_app_paint(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view)
{ plus_vita_app_paint_with_covers(font,pixels,pitch,view,NULL); }

void plus_vita_app_paint_with_covers(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view,const PlusVitaCovers *covers)
{ plus_vita_app_paint_with_resources(font,pixels,pitch,view,covers,NULL); }

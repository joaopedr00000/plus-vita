// SPDX-License-Identifier: AGPL-3.0-only
#include "render.h"
#include <string.h>
#include "../platform/build_identity.h"
#define WIDTH 960
#define HEIGHT 544
#define RGB(r,g,b) (0xff000000u | ((uint32_t)(b)<<16) | ((uint32_t)(g)<<8) | (r))
/* Native pixel sizes from the hardware-selected A setup and tile views.
 * All screens share this painter and the system PVF path. Keep compact
 * Account/tile text at 18px and the accepted heading at 36px. */
typedef enum {
	TEXT_MICRO=14, TEXT_HINT=16, TEXT_COMPACT=18, TEXT_BODY=20,
	TEXT_CONTROL=22, TEXT_BRAND=24, TEXT_HEADING=36
} TextRole;
typedef struct { uint32_t *pixels; int pitch; PlusVitaFont *font; } Canvas;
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

/* Original monochrome glyphs inspired by the console-style reference.
 * 24x24, two-bit coverage packed per row; no extracted images or runtime assets. */
typedef enum { ICON_NONE = -1,
 ICON_LIBRARY,
 ICON_SETTINGS,
 ICON_INFO,
 ICON_POWER,
 ICON_ACCOUNT,
 ICON_SEARCH,
 ICON_PLAY,
 ICON_BACK,
 ICON_NEXT,
 ICON_CONTROLS,
 ICON_REPORT,
 ICON_FILE,
 ICON_LOCK,
 ICON_RETRY,
 ICON_EDIT,
 ICON_CANCEL,
 ICON_SAVE,
 ICON_REMOVE,
 ICON_FONT
} MenuIcon;
static const uint64_t menu_masks[][24] = {
	[ICON_LIBRARY] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x07ffffffffd0ULL,
		0x0ffffffffff0ULL, 0x0f55555555f0ULL, 0x0f7c3c3c3df0ULL, 0x0f7c3c3c3df0ULL,
		0x0f7c3c3c3df0ULL, 0x0f7c3c3c3df0ULL, 0x0f7c3c3c3df0ULL, 0x0ffffffffff0ULL,
		0x0ffffffffff0ULL, 0x0f40000001f0ULL, 0x0f40000001f0ULL, 0x0f7c3c3c3df0ULL,
		0x0f7c3c3c3df0ULL, 0x0f7c3c3c3df0ULL, 0x0f7d7d7d7df0ULL, 0x0ffffffffff0ULL,
		0x07ffffffffd0ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_SETTINGS] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
		0x00007ffd0000ULL, 0x0000ffff0000ULL, 0x0000f00f0000ULL, 0x0000f00f0000ULL,
		0x06ffffffff90ULL, 0x0bffffffffe0ULL, 0x0ffffffffff0ULL, 0x0ffffffffff0ULL,
		0x00000ff00000ULL, 0x0aaaaffaaaa0ULL, 0x0ffffffffff0ULL, 0x0ffffffffff0ULL,
		0x0ffffffffff0ULL, 0x0ffffffffff0ULL, 0x0bffffffffe0ULL, 0x06ffffffff90ULL,
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_INFO] = {
		0x000000000000ULL, 0x000000000000ULL, 0x00001bfe4000ULL, 0x0001fffff400ULL,
		0x0007fffffd00ULL, 0x001fffafff40ULL, 0x003ffe0bffc0ULL, 0x007fff0fffd0ULL,
		0x00bfffffffe0ULL, 0x00fffffffff0ULL, 0x00ffff0ffff0ULL, 0x00ffff0ffff0ULL,
		0x00ffff0ffff0ULL, 0x00ffff0fffe0ULL, 0x01ffff0fffd0ULL, 0x01fff802ffc0ULL,
		0x02fff802ff40ULL, 0x02fffffffd00ULL, 0x02e1fffff400ULL, 0x02801bfe4000ULL,
		0x020000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_POWER] = {
		0x000000000000ULL, 0x000003c00000ULL, 0x000007d00000ULL, 0x000007d00000ULL,
		0x000207d08000ULL, 0x001f07d0f400ULL, 0x007f07d0fd00ULL, 0x00fd07d07f00ULL,
		0x02f407d01f80ULL, 0x03e007d00bc0ULL, 0x07d007d007d0ULL, 0x0bc007d003e0ULL,
		0x0b8003c002e0ULL, 0x0b80000002e0ULL, 0x0bc0000003e0ULL, 0x07d0000007d0ULL,
		0x03e000000bc0ULL, 0x02f400001f80ULL, 0x00fd00007f00ULL, 0x007f9006fd00ULL,
		0x001ffebff400ULL, 0x0002ffff8000ULL, 0x00001aa40000ULL, 0x000000000000ULL,
	},
	[ICON_ACCOUNT] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000001400000ULL, 0x00002ff80000ULL,
		0x0000bffe0000ULL, 0x0000ffff0000ULL, 0x0001ffff4000ULL, 0x0001ffff4000ULL,
		0x0000ffff0000ULL, 0x0000bffe0000ULL, 0x00002ff80000ULL, 0x000001400000ULL,
		0x000000000000ULL, 0x0007ffffd000ULL, 0x002ffffff800ULL, 0x007ffffffd00ULL,
		0x00ffffffff00ULL, 0x02ffffffff80ULL, 0x03ffffffffc0ULL, 0x03ffffffffc0ULL,
		0x07ffffffffd0ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_SEARCH] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000001aa4000ULL, 0x00001ffff400ULL,
		0x00007febfd00ULL, 0x0001fd007f40ULL, 0x0003f4001fc0ULL, 0x0007d00007d0ULL,
		0x000bc00003e0ULL, 0x000b800002e0ULL, 0x000b800002e0ULL, 0x000bc00003e0ULL,
		0x0007d00007d0ULL, 0x0003f4001fc0ULL, 0x0002fd007f40ULL, 0x0007ffebfd00ULL,
		0x001feffff400ULL, 0x007f41aa4000ULL, 0x01fd00000000ULL, 0x07f400000000ULL,
		0x1fd000000000ULL, 0x1f4000000000ULL, 0x050000000000ULL, 0x000000000000ULL,
	},
	[ICON_PLAY] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000008000ULL,
		0x00000007c000ULL, 0x0000002fc000ULL, 0x000002ffc000ULL, 0x00001bffc000ULL,
		0x0000bfffc000ULL, 0x0007ffffc000ULL, 0x002fffffc000ULL, 0x01ffffffc000ULL,
		0x01ffffffc000ULL, 0x002fffffc000ULL, 0x0007ffffc000ULL, 0x0000bfffc000ULL,
		0x00001bffc000ULL, 0x000002ffc000ULL, 0x0000002fc000ULL, 0x00000007c000ULL,
		0x000000008000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_BACK] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
		0x000000f40000ULL, 0x000000fd0000ULL, 0x0000007f4000ULL, 0x0000001fd000ULL,
		0x00000007f400ULL, 0x00000001fd00ULL, 0x005555557f40ULL, 0x03ffffffffc0ULL,
		0x03ffffffffc0ULL, 0x005555557f40ULL, 0x00000001fd00ULL, 0x00000007f400ULL,
		0x0000001fd000ULL, 0x0000007f4000ULL, 0x000000fd0000ULL, 0x000000f40000ULL,
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_NEXT] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
		0x00001f000000ULL, 0x00007f000000ULL, 0x0001fd000000ULL, 0x0007f4000000ULL,
		0x001fd0000000ULL, 0x007f40000000ULL, 0x01fd55555500ULL, 0x03ffffffffc0ULL,
		0x03ffffffffc0ULL, 0x01fd55555500ULL, 0x007f40000000ULL, 0x001fd0000000ULL,
		0x0007f4000000ULL, 0x0001fd000000ULL, 0x00007f000000ULL, 0x00001f000000ULL,
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_CONTROLS] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
		0x000000000000ULL, 0x006ffffff900ULL, 0x02ffffffff80ULL, 0x0bd8000147e0ULL,
		0x1f2e0003c0f4ULL, 0x2d2e0003c078ULL, 0x3d440003c03cULL, 0x3fd001ffff7cULL,
		0x3fd001ffff7cULL, 0x3d440003c03cULL, 0x2d2e0003c078ULL, 0x1f2e0003c0f4ULL,
		0x0bd8000147e0ULL, 0x02ffffffff80ULL, 0x006ffffff900ULL, 0x000000000000ULL,
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_REPORT] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x02ffffffff80ULL,
		0x0bffffffffe0ULL, 0x0ffffffffff0ULL, 0x0ffffc3ffff0ULL, 0x0ffffc3ffff0ULL,
		0x0ffffc3ffff0ULL, 0x0ffffc3ffff0ULL, 0x0ffffc3ffff0ULL, 0x0ffffffffff0ULL,
		0x0ffffebffff0ULL, 0x0ffffc3ffff0ULL, 0x0ffffebffff0ULL, 0x0bffffffffe0ULL,
		0x02ffffffff80ULL, 0x0000007ff000ULL, 0x0000001ff000ULL, 0x00000002f000ULL,
		0x00000000b000ULL, 0x000000002000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_FILE] = {
		0x000000000000ULL, 0x000000000000ULL, 0x00000ffffc00ULL, 0x00010ffffc00ULL,
		0x00070ffffc00ULL, 0x001f0ffffc00ULL, 0x007f0ffffc00ULL, 0x00ffcffffc00ULL,
		0x00f000003c00ULL, 0x00f000003c00ULL, 0x00f000003c00ULL, 0x00f000003c00ULL,
		0x00f0fffc3c00ULL, 0x00f0fffc3c00ULL, 0x00f000003c00ULL, 0x00f000003c00ULL,
		0x00f0fffc3c00ULL, 0x00f0fffc3c00ULL, 0x00f000003c00ULL, 0x00f000003c00ULL,
		0x00fffffffc00ULL, 0x00fffffffc00ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_LOCK] = {
		0x000000000000ULL, 0x000000000000ULL, 0x00006ff90000ULL, 0x0002ffff8000ULL,
		0x0007e55bd000ULL, 0x000b8002e000ULL, 0x000f4001f000ULL, 0x000f4001f000ULL,
		0x000f4001f000ULL, 0x000f4001f000ULL, 0x01ffffffff40ULL, 0x03ffffffffc0ULL,
		0x03ffffffffc0ULL, 0x03ffffffffc0ULL, 0x03ffffffffc0ULL, 0x03fff82fffc0ULL,
		0x03fffc3fffc0ULL, 0x03fffc3fffc0ULL, 0x03fffc3fffc0ULL, 0x03ffffffffc0ULL,
		0x03ffffffffc0ULL, 0x01ffffffff40ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_RETRY] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000005500000ULL, 0x0ffffffe4000ULL,
		0x0fffbfffe000ULL, 0x0ffe1007f800ULL, 0x0ff80000be00ULL, 0x0fe000002f40ULL,
		0x0ff000000f80ULL, 0x0fd0000007c0ULL, 0x0bc0000003d0ULL, 0x07c0000003d0ULL,
		0x07c0000003d0ULL, 0x07c0000003d0ULL, 0x03d0000007c0ULL, 0x02f000000f80ULL,
		0x01f800002f40ULL, 0x00be0000be00ULL, 0x002fd007f800ULL, 0x000bffffe000ULL,
		0x0001bffe4000ULL, 0x000005500000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_EDIT] = {
		0x000000000000ULL, 0x006000000000ULL, 0x01f800000000ULL, 0x07fe00000000ULL,
		0x1ffd00000000ULL, 0x2ff460000000ULL, 0x0f81f8000000ULL, 0x0607fe000000ULL,
		0x001fff800000ULL, 0x007fffe00000ULL, 0x007ffff80000ULL, 0x001ffffe0000ULL,
		0x0007ffff8000ULL, 0x0001ffffe000ULL, 0x00007ffff800ULL, 0x00001ffffe00ULL,
		0x000007ffff00ULL, 0x000001ffff40ULL, 0x0000007fff40ULL, 0x0000001fff80ULL,
		0x00000007ff80ULL, 0x000000005ac0ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_CANCEL] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x005000000500ULL,
		0x01f400001f40ULL, 0x01fd00007f40ULL, 0x007f4001fd00ULL, 0x001fd007f400ULL,
		0x0007f41fd000ULL, 0x0001fd7f4000ULL, 0x00007ffd0000ULL, 0x00001ff40000ULL,
		0x00001ff40000ULL, 0x00007ffd0000ULL, 0x0001fd7f4000ULL, 0x0007f41fd000ULL,
		0x001fd007f400ULL, 0x007f4001fd00ULL, 0x01fd00007f40ULL, 0x01f400001f40ULL,
		0x005000000500ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_SAVE] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
		0x050000000000ULL, 0x1f4000000000ULL, 0x1fd000000000ULL, 0x07f400000000ULL,
		0x02fd00000000ULL, 0x00bf40000000ULL, 0x002f80000140ULL, 0x000be00007d0ULL,
		0x0002f8001fd0ULL, 0x0000be007f40ULL, 0x00007f81fd00ULL, 0x00001fe7f400ULL,
		0x000007ffd000ULL, 0x000001ff4000ULL, 0x0000007d0000ULL, 0x000000140000ULL,
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_REMOVE] = {
		0x000000000000ULL, 0x000000000000ULL, 0x0000bffe0000ULL, 0x0000bffe0000ULL,
		0x000000000000ULL, 0x0bffffffffe0ULL, 0x0bffffffffe0ULL, 0x000bffffe000ULL,
		0x000ffffff000ULL, 0x000f2828f000ULL, 0x000f2828f000ULL, 0x000f2828f000ULL,
		0x000f2828f000ULL, 0x000f2828f000ULL, 0x000f2828f000ULL, 0x000f2828f000ULL,
		0x000f2828f000ULL, 0x000f2828f000ULL, 0x000f2828f000ULL, 0x000f0000f000ULL,
		0x000ffffff000ULL, 0x000bffffe000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
	[ICON_FONT] = {
		0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL, 0x0000003c0000ULL,
		0x000000be0000ULL, 0x000000ff0000ULL, 0x000001ff4000ULL, 0x000003ebc000ULL,
		0x000007d7d000ULL, 0x00000bc3e000ULL, 0x00000f82f000ULL, 0x2fffaf00f800ULL,
		0x2fffbe00bc00ULL, 0x00f0bffffe00ULL, 0x00f0ffffff00ULL, 0x00f1f4001f40ULL,
		0x00f2f0000f80ULL, 0x00f7d00007d0ULL, 0x00fbc00003e0ULL, 0x00ff800002f0ULL,
		0x00af000000f0ULL, 0x000000000000ULL, 0x000000000000ULL, 0x000000000000ULL,
	},
};
static MenuIcon action_icon(PlusVitaAppAction action)
{
	switch(action) {
	case PLUS_VITA_ACTION_CATALOGUE:
		return ICON_LIBRARY;
	case PLUS_VITA_ACTION_SETTINGS:
		return ICON_SETTINGS;
	case PLUS_VITA_ACTION_ABOUT:
	case PLUS_VITA_ACTION_DISABLED:
		return ICON_INFO;
	case PLUS_VITA_ACTION_EXIT:
		return ICON_POWER;
	case PLUS_VITA_ACTION_SETUP:
	case PLUS_VITA_ACTION_ACCOUNT:
		return ICON_ACCOUNT;
	case PLUS_VITA_ACTION_SEARCH:
		return ICON_SEARCH;
	case PLUS_VITA_ACTION_PLAY:
		return ICON_PLAY;
	case PLUS_VITA_ACTION_BACK:
	case PLUS_VITA_ACTION_PREVIOUS_PAGE:
	case PLUS_VITA_ACTION_BIND_PREVIOUS:
		return ICON_BACK;
	case PLUS_VITA_ACTION_CONTINUE:
	case PLUS_VITA_ACTION_NEXT_PAGE:
	case PLUS_VITA_ACTION_BIND_NEXT:
		return ICON_NEXT;
	case PLUS_VITA_ACTION_CONTROLS:
	case PLUS_VITA_ACTION_CONTROL_LAYOUT:
	case PLUS_VITA_ACTION_BINDINGS:
		return ICON_CONTROLS;
	case PLUS_VITA_ACTION_REPORTING:
		return ICON_REPORT;
	case PLUS_VITA_ACTION_IMPORT:
		return ICON_FILE;
	case PLUS_VITA_ACTION_REMEMBER:
		return ICON_LOCK;
	case PLUS_VITA_ACTION_RESTORE:
	case PLUS_VITA_ACTION_RETRY:
	case PLUS_VITA_ACTION_CONTROL_DEFAULTS:
		return ICON_RETRY;
	case PLUS_VITA_ACTION_LABEL:
		return ICON_EDIT;
	case PLUS_VITA_ACTION_CLEAR_SEARCH:
	case PLUS_VITA_ACTION_CANCEL_CONTROLS:
		return ICON_CANCEL;
	case PLUS_VITA_ACTION_SAVE_CONTROLS:
		return ICON_SAVE;
	case PLUS_VITA_ACTION_FORGET:
	case PLUS_VITA_ACTION_CONFIRM_FORGET:
		return ICON_REMOVE;
	case PLUS_VITA_ACTION_FONT_COMPARISON:
	case PLUS_VITA_ACTION_FONT_TOGGLE:
	case PLUS_VITA_ACTION_FONT_SAMPLE:
		return ICON_FONT;
	default: return ICON_NONE;
	}
}
static void paint_icon(Canvas *display, MenuIcon icon, int x, int y, uint32_t color)
{
	if(icon == ICON_NONE) return;
	for(int row=0; row<24; row++) {
		int py=y+row;
		if(py<0 || py>=HEIGHT) continue;
		uint64_t bits=menu_masks[icon][row];
		for(int col=0; col<24; col++,bits>>=2) {
			int px=x+col;
			unsigned coverage=(unsigned)(bits&3u);
			if(px<0 || px>=WIDTH || !coverage) continue;
			uint32_t *dst=&display->pixels[py*display->pitch+px];
			if(coverage==3) { *dst=color; continue; }
			uint32_t blended=0xff000000u;
			for(unsigned shift=0; shift<24; shift+=8)
				blended|=(((((color>>shift)&255u)*coverage+((*dst>>shift)&255u)*(3u-coverage)+1u)/3u)<<shift);
			*dst=blended;
		}
	}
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
	rectangle(display,x,y,128,128,RGB(9,29,66));
	if(image && image->state==PLUS_VITA_COVER_READY) {
		for(int row=0;row<128;row++) for(int col=0;col<128;col++) display->pixels[(y+row)*display->pitch+x+col]=image->pixels[row*128+col];
	} else text(display,!game || (!game->cover_url[0] && game->cover_metadata==PLUS_VITA_ARTWORK_MISSING) ? "No cover" : !game->cover_url[0] || !covers ? "Cover unavailable" : !image || image->state==PLUS_VITA_COVER_LOADING ? "Loading cover" : "Cover unavailable",x+6,y+48,TEXT_MICRO,116,58,true,RGB(195,211,239));
}

static void wordmark(Canvas *display,const PlusVitaBranding *branding)
{
	const uint32_t *image=plus_vita_branding_wordmark(branding);
	if(!image) {
		text(display,"plus-vita",64,25,TEXT_BRAND,400,38,false,RGB(246,198,91));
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

void plus_vita_app_paint_with_resources(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view,const PlusVitaCovers *covers,const PlusVitaBranding *branding)
{
	Canvas canvas = {pixels, pitch, font}; Canvas *display = &canvas;
	const uint32_t *background=plus_vita_branding_background(branding);
	for(int y = 0; y < HEIGHT; y++) {
		if(background) memcpy(pixels+y*pitch,background+y*WIDTH,WIDTH*sizeof(*pixels));
		else rectangle(display, 0, y, WIDTH, 1, RGB(0, 25 + y / 20, 70 + y / 6));
	}
	rectangle(display, 0, 0, WIDTH, 4, RGB(246, 198, 91));
	wordmark(display,branding);
	text(display, PLUS_VITA_BUILD_LABEL, 712, 32, TEXT_MICRO, 220, 24, false, RGB(195, 211, 239));
	text(display, view->subtitle, 64, 94, TEXT_HINT, 832, 26, false, RGB(246, 198, 91));
	text(display, view->title, 64, 128, TEXT_HEADING, 832, 54, false, RGB(243, 247, 252));
	int body_bottom = view->action_count ? view->actions[0].y - 12 : 480;
	if(view->screen==PLUS_VITA_APP_CATALOGUE) {
		body_bottom=196;
		text(display,view->body,744,186,TEXT_MICRO,152,24,false,RGB(210,224,247));
	}
	if(view->screen==PLUS_VITA_APP_FONT_COMPARISON) body_bottom=view->comparison_page ? 224 : 302;
	text(display, view->body, 64, 196, (view->screen == PLUS_VITA_APP_ACCOUNT || view->screen==PLUS_VITA_APP_DETAILS) ? TEXT_COMPACT : TEXT_BODY,
		view->screen == PLUS_VITA_APP_WELCOME ? 520 : view->screen==PLUS_VITA_APP_DETAILS ? 624 : 832, body_bottom - 196, view->screen!=PLUS_VITA_APP_CATALOGUE, RGB(210, 224, 247));
	if(view->screen==PLUS_VITA_APP_CATALOGUE && view->detail) {
		if(view->preview_eligible || !view->detail->cover_url[0]) cover(display,covers,view->detail,744,216);
		else {
			rectangle(display,744,216,128,128,RGB(9,29,66));
			text(display,"Loading cover",750,264,TEXT_MICRO,116,58,true,RGB(195,211,239));
		}
	}
	if(view->screen==PLUS_VITA_APP_DETAILS) cover(display,covers,view->detail,744,216);
	if(view->screen==PLUS_VITA_APP_FONT_COMPARISON) {
		if(view->comparison_page) {
			static const PlusVitaCatalogEntry samples[]={
				{.name="Agjpqy: Complete letters"},{.name="Müller 日本"},
				{.name="A long game title with complete letters and deliberate overflow"}};
			for(unsigned i=0;i<3;i++) {
				int x=64+(int)i*286;
				rounded(display,x,228,260,204,i==1 ? RGB(246,198,91) : RGB(17,57,125));
				cover(display,NULL,&samples[i],x+66,238);
				text(display,samples[i].name,x+12,374,TEXT_COMPACT,236,48,true,i==1 ? RGB(9,29,66) : RGB(243,247,252));
			}
		} else {
			text(display,"14 px: Agjpqy é Å Müller",64,310,TEXT_MICRO,832,24,false,RGB(210,224,247));
			text(display,"16 px: Agjpqy é Å Müller",64,342,TEXT_HINT,832,28,false,RGB(210,224,247));
			text(display,"18 px: Agjpqy é Å Müller 日本",64,376,TEXT_COMPACT,832,32,false,RGB(210,224,247));
		}
	}
	if(view->list_total>view->list_count && view->list_count) {
		int height=view->list_height;
		int thumb=(int)((size_t)height*view->list_count/view->list_total);
		if(thumb<8) thumb=8;
		int offset=(int)((size_t)(height-thumb)*view->list_first/(view->list_total-view->list_count));
		rectangle(display,view->list_x+view->list_width+8,view->list_y,4,height,RGB(17,57,125));
		rectangle(display,view->list_x+view->list_width+8,view->list_y+offset,4,thumb,RGB(246,198,91));
	}
	for(size_t i = 0; i < view->action_count; i++)
	{
		const PlusVitaAppButton *button = &view->actions[i];
		bool selected = i == view->selected;
		bool pressed = view->touch_pressed && i == view->pressed_index;
		rounded(display, button->x, button->y, button->width, button->height,
			pressed ? RGB(77,180,244) : selected ? RGB(246, 198, 91) : RGB(17, 57, 125));
		bool compact=button->height<48;
		int inset=button->height<=32 ? 2 : compact ? 4 : 8;
		uint32_t foreground=selected || pressed ? RGB(9,29,66) : RGB(243,247,252);
		MenuIcon glyph=action_icon(button->id);
		int label_inset=20;
		/* Keep dense catalogue/binding rows and small controls unchanged. */
		if(glyph!=ICON_NONE && button->height>=32 && button->width>=152) {
			int icon_inset=button->width<200 ? 9 : 14;
			paint_icon(display,glyph,button->x+icon_inset,button->y+(button->height-24)/2,foreground);
			label_inset=icon_inset+32;
		}
		text(display,button->label,button->x+label_inset,button->y+inset,
			compact ? TEXT_COMPACT : TEXT_CONTROL,button->width-label_inset-20,button->height-2*inset,false,foreground);
	}
	text(display, view->hint, 64, 509, TEXT_HINT, 832, 28, false, RGB(195, 211, 239));
}

void plus_vita_app_paint(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view)
{ plus_vita_app_paint_with_covers(font,pixels,pitch,view,NULL); }

void plus_vita_app_paint_with_covers(PlusVitaFont *font,uint32_t *pixels,int pitch,const PlusVitaAppView *view,const PlusVitaCovers *covers)
{ plus_vita_app_paint_with_resources(font,pixels,pitch,view,covers,NULL); }

// SPDX-License-Identifier: AGPL-3.0-only
#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <psp2/display.h>
#include <stdlib.h>
#include <string.h>
#include "hevc_gxm.h"
struct PvHevcGxm {SDL_Window *window;SDL_Renderer *renderer;SDL_Texture *texture[2];unsigned w,h,next;SceDisplayFrameBuf saved;bool video;};
int pv_hevc_gxm_close(PvHevcGxm *g){
    if(!g)return 0;
    for(unsigned i=0;i<2;i++)if(g->texture[i])SDL_DestroyTexture(g->texture[i]);
    if(g->renderer)SDL_DestroyRenderer(g->renderer);
    if(g->window)SDL_DestroyWindow(g->window);
    if(g->video)SDL_QuitSubSystem(SDL_INIT_VIDEO);
    int rc=0;
    if(g->saved.base){rc=sceDisplaySetFrameBuf(&g->saved,SCE_DISPLAY_SETBUF_NEXTFRAME);if(rc>=0)rc=sceDisplayWaitSetFrameBuf();}
    free(g);return rc;
}
PvHevcGxm *pv_hevc_gxm_open(void){
    PvHevcGxm *g=calloc(1,sizeof(*g));if(!g)return NULL;
    g->saved.size=sizeof(g->saved);
    if(sceDisplayGetFrameBuf(&g->saved,SCE_DISPLAY_SETBUF_NEXTFRAME)<0||!g->saved.base){free(g);return NULL;}
    SDL_SetMainReady();SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"1");
    if(SDL_InitSubSystem(SDL_INIT_VIDEO)<0)goto fail;
    g->video=true;g->window=SDL_CreateWindow("VitaPlus HEVC",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,960,544,SDL_WINDOW_SHOWN);
    if(!g->window)goto fail;
    int driver=-1;
    for(int i=0;i<SDL_GetNumRenderDrivers();i++){SDL_RendererInfo v={0};if(SDL_GetRenderDriverInfo(i,&v)==0&&v.name&&!strcmp(v.name,"VITA gxm"))driver=i;}
    if(driver<0)goto fail;
    g->renderer=SDL_CreateRenderer(g->window,driver,SDL_RENDERER_ACCELERATED);
    if(!g->renderer)goto fail;
    SDL_RendererInfo v={0};bool yuv=false;
    if(SDL_GetRendererInfo(g->renderer,&v)==0&&(v.flags&SDL_RENDERER_ACCELERATED))
        for(unsigned i=0;i<v.num_texture_formats;i++)if(v.texture_formats[i]==SDL_PIXELFORMAT_IYUV)yuv=true;
    if(!yuv)goto fail;
    SDL_SetRenderDrawColor(g->renderer,0,0,0,255);return g;
fail:pv_hevc_gxm_close(g);return NULL;
}
int pv_hevc_gxm_present(PvHevcGxm *g,const PvHevcPicture *p){
    if(!g||!p)return -1;
    if(g->w!=p->width||g->h!=p->height){
        for(unsigned i=0;i<2;i++){if(g->texture[i])SDL_DestroyTexture(g->texture[i]);g->texture[i]=NULL;}
        g->w=p->width;g->h=p->height;g->next=0;
        for(unsigned i=0;i<2;i++){
            g->texture[i]=SDL_CreateTexture(g->renderer,SDL_PIXELFORMAT_IYUV,SDL_TEXTUREACCESS_STREAMING,g->w,g->h);
            if(!g->texture[i])return -2;
            SDL_SetTextureBlendMode(g->texture[i],SDL_BLENDMODE_NONE);
        }
    }
    SDL_Event event;while(SDL_PollEvent(&event)){}
    SDL_Texture *t=g->texture[g->next];
    if(SDL_UpdateYUVTexture(t,NULL,p->plane[0],p->stride[0],p->plane[1],p->stride[1],p->plane[2],p->stride[2])<0)return -3;
    if(SDL_RenderClear(g->renderer)<0||SDL_RenderCopy(g->renderer,t,NULL,NULL)<0)return -4;
    SDL_RenderPresent(g->renderer);g->next^=1;return 0;
}

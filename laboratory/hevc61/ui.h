// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PV_LAB3_UI_H
#define PV_LAB3_UI_H
#ifdef __vita__
// 5x7 bitmap glyphs. Draw only between timed cases.
static const unsigned char glyphs[37][7]={
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14},{0,0,0,0,0,0,4}};
static void label(SDL_Renderer *r,int x,int y,int scale,const char *str,int red,int green,int blue){
    SDL_SetRenderDrawColor(r,red,green,blue,255);
    for(;*str;str++,x+=6*scale){
        int ch=*str;if(ch>='a'&&ch<='z')ch-=32;
        int idx=ch>='A'&&ch<='Z'?ch-'A':ch>='0'&&ch<='9'?26+ch-'0':ch=='.'?36:-1;
        if(idx<0){if(ch=='-'||ch=='/'){SDL_Rect q={x,y+3*scale,4*scale,scale};SDL_RenderFillRect(r,&q);}continue;}
        for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(glyphs[idx][row]&(16>>col)){
            SDL_Rect q={x+col*scale,y+row*scale,scale,scale};SDL_RenderFillRect(r,&q);
        }
    }
}
static void dashboard(SDL_Renderer *r,unsigned done,unsigned total,const char *current,const char *result,const char *footer){
    if(!r)return;
    SDL_SetRenderDrawColor(r,9,18,32,255);SDL_RenderClear(r);
    label(r,40,36,5,"VITAPLUS HEVC LAB 6.1",240,246,255);
    label(r,42,108,3,"RESUME / MEMORY / LATENCY",99,205,221);
    SDL_SetRenderDrawColor(r,31,48,67,255);SDL_Rect panel={32,160,896,258};SDL_RenderFillRect(r,&panel);
    char count[48];snprintf(count,sizeof(count),"TEST %u / %u",done,total);
    label(r,54,182,4,count,240,246,255);
    SDL_Rect track={54,232,850,24},fill={54,232,(int)(850u*done/(total?total:1)),24};
    SDL_SetRenderDrawColor(r,57,75,96,255);SDL_RenderFillRect(r,&track);
    SDL_SetRenderDrawColor(r,46,206,152,255);SDL_RenderFillRect(r,&fill);
    label(r,54,282,3,current,240,246,255);label(r,54,350,3,result,99,225,167);
    label(r,42,468,3,footer,175,192,214);
    SDL_RenderPresent(r);SDL_SetRenderDrawColor(r,0,0,0,255);
}
#endif
#endif

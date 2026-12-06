// SPDX-License-Identifier: AGPL-3.0-only
// Offline generator. Input: pinned Tabler SVGs. No network or runtime SVG dependency.
import fs from 'node:fs';
const names=["cloud","device-gamepad-2","search","settings","user","logout","switch-horizontal","language","wifi","info-circle","lock","palette","download","check","x","chevron-right","arrow-left"];
function generate(names,svgs){
 const N=48,SS=3,H=N*SS,scale=H/24;
 function segments(d){
  const tokens=d.match(/[a-zA-Z]|[-+]?(?:\d*\.?\d+)(?:[eE][-+]?\d+)?/g)||[];
  let x=0,y=0,sx=0,sy=0,i=0,cmd="",out=[];
  const num=()=>{const a=Number(tokens[i++]);if(!Number.isFinite(a))throw Error("bad SVG number");return a};
  const add=(a,b)=>{out.push([x,y,a,b]);x=a;y=b};
  while(i<tokens.length){
   if(/^[a-zA-Z]$/.test(tokens[i]))cmd=tokens[i++];
   let c=cmd.toUpperCase(),rel=cmd!==c;
   if(c==="M"){let a=num(),b=num();x=rel?x+a:a;y=rel?y+b:b;sx=x;sy=y;cmd=rel?"l":"L";}
   else if(c==="L"){let a=num(),b=num();add(rel?x+a:a,rel?y+b:b);}
   else if(c==="H"){let a=num();add(rel?x+a:a,y);}
   else if(c==="V"){let b=num();add(x,rel?y+b:b);}
   else if(c==="C"){let x0=x,y0=y,a=num(),b=num(),c1=num(),d1=num(),e=num(),f=num();if(rel){a+=x0;b+=y0;c1+=x0;d1+=y0;e+=x0;f+=y0;}for(let j=1;j<=20;j++){let t=j/20,u=1-t;add(u*u*u*x0+3*u*u*t*a+3*u*t*t*c1+t*t*t*e,u*u*u*y0+3*u*u*t*b+3*u*t*t*d1+t*t*t*f);}}
   else if(c==="A"){let rx=Math.abs(num()),ry=Math.abs(num()),rot=num()*Math.PI/180,large=num(),sweep=num(),ex=num(),ey=num();let x0=x,y0=y;if(rel){ex+=x0;ey+=y0;}if(!rx||!ry){add(ex,ey);continue;}if(ex===x&&ey===y)continue;
    let co=Math.cos(rot),si=Math.sin(rot),xp=co*(x-ex)/2+si*(y-ey)/2,yp=-si*(x-ex)/2+co*(y-ey)/2;
    let l=xp*xp/(rx*rx)+yp*yp/(ry*ry);if(l>1){let s=Math.sqrt(l);rx*=s;ry*=s;}
    let den=rx*rx*yp*yp+ry*ry*xp*xp,fac=(large===sweep?-1:1)*Math.sqrt(Math.max(0,(rx*rx*ry*ry-den)/den));
    let cp=fac*rx*yp/ry,dp=-fac*ry*xp/rx,cx=co*cp-si*dp+(x+ex)/2,cy=si*cp+co*dp+(y+ey)/2;
    let a=Math.atan2((yp-dp)/ry,(xp-cp)/rx),b=Math.atan2((-yp-dp)/ry,(-xp-cp)/rx),delta=b-a;
    if(sweep&&delta<0)delta+=2*Math.PI;if(!sweep&&delta>0)delta-=2*Math.PI;
    let steps=Math.max(4,Math.ceil(Math.abs(delta)*12));for(let j=1;j<=steps;j++){let t=a+delta*j/steps;add(cx+co*rx*Math.cos(t)-si*ry*Math.sin(t),cy+si*rx*Math.cos(t)+co*ry*Math.sin(t));}x=ex;y=ey;
   }else if(c==="Z"){add(sx,sy);cmd="";}else throw Error("unsupported SVG command "+cmd);
  }
  return out;
 }
 const data=svgs.map((svg,idx)=>{
  let seg=[];for(const m of svg.matchAll(/<path\b[^>]*\bd="([^"]+)"/g))seg.push(...segments(m[1]));
  if(!seg.length)throw Error("empty "+names[idx]);
  let mask=new Uint8Array(H*H);
  for(const [a,b,c,d] of seg){let x0=a*scale,y0=b*scale,x1=c*scale,y1=d*scale,dx=x1-x0,dy=y1-y0,n=dx*dx+dy*dy,rad=scale;
   for(let y=Math.max(0,Math.floor(Math.min(y0,y1)-rad));y<Math.min(H,Math.ceil(Math.max(y0,y1)+rad));y++)
    for(let x=Math.max(0,Math.floor(Math.min(x0,x1)-rad));x<Math.min(H,Math.ceil(Math.max(x0,x1)+rad));x++){
     let t=n?Math.max(0,Math.min(1,((x+.5-x0)*dx+(y+.5-y0)*dy)/n)):0,xx=x+.5-x0-t*dx,yy=y+.5-y0-t*dy;if(xx*xx+yy*yy<=rad*rad)mask[y*H+x]=1;
    }
  }
  let rows=[],count=0;for(let y=0;y<N;y++){let row="";for(let x=0;x<N;x++){let k=0;for(let j=0;j<SS;j++)for(let i=0;i<SS;i++)k+=mask[(y*SS+j)*H+x*SS+i];count+=k;row+=Math.round(k*15/(SS*SS)).toString(16);}rows.push(row);}
  if(count<100||count>H*H*.85)throw Error("invalid coverage "+names[idx]);return rows;
 });
 let ids=names.map(n=>"PV_ICON_"+n.toUpperCase().replace(/-/g,"_"));
 return `/* Generated from Tabler Icons, MIT; see third_party/tabler-icons/LICENSE. */\n#ifndef PV_TABLER_MASKS_H\n#define PV_TABLER_MASKS_H\n#define PV_ICON_SIZE ${N}\ntypedef enum { ${ids.join(", ")}, PV_ICON_COUNT } PvIcon;\nstatic const char pv_icon_mask[PV_ICON_COUNT][PV_ICON_SIZE*PV_ICON_SIZE+1]={\n${data.map((rows,i)=>`/* ${names[i]} */\n`+rows.map(s=>`"${s}"`).join("\n")).join(",\n")}\n};\n#endif\n`;
}
const base=new URL('../third_party/tabler-icons/',import.meta.url);
const result=generate(names,names.map(n=>fs.readFileSync(new URL(n+'.svg',base),'utf8')));
const out=new URL('../vita-client/src/app/tabler_masks.h',import.meta.url);
if(process.argv.includes('--check')){if(fs.readFileSync(out,'utf8')!==result)throw Error('stale Tabler masks');}else fs.writeFileSync(out,result);

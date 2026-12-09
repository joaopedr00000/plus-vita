#!/usr/bin/env python3
"""Prepare the user-supplied app icon and licensed console photographs for the VPK."""
from pathlib import Path
from PIL import Image
import io, sys, time, urllib.request, struct, shutil, math
root=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
logo=root/"vita-client/assets/branding/modern-icon-source.jpg"
with Image.open(logo) as im:
    assert im.size==(128,128)
    source=im.convert("RGB")
    source.quantize(colors=256,method=Image.Quantize.MEDIANCUT).save(out/"icon0.png",optimize=True)
shutil.copyfile(logo,out/"modern-icon.jpg")
def branding_canvas(size, art_size):
    w,h=size
    canvas=Image.new("RGB",size)
    pixels=canvas.load()
    for y in range(h):
        for x in range(w):
            k=math.exp(-(((x-w/2)/(w*.48))**2+((y-h/2)/(h*.6))**2)*2)
            pixels[x,y]=(int(8+11*k),int(12+22*k),int(19+35*k))
    art=source.resize((art_size,art_size),Image.Resampling.LANCZOS)
    mask=Image.new("L",art.size)
    m=mask.load()
    for y in range(art_size):
        for x in range(art_size):
            m[x,y]=int(255*min(1,min(x,y,art_size-1-x,art_size-1-y)/max(1,art_size*.12)))
    canvas.paste(art,((w-art_size)//2,(h-art_size)//2),mask)
    return canvas
for name,size,art_size in (("bg.png",(840,500),256),("startup.png",(280,158),152)):
    branding_canvas(size,art_size).quantize(colors=256).save(out/name,optimize=True)
splash=branding_canvas((960,544),280).convert("RGBA")
(out/"splash.pvi").write_bytes(b"PVIMAGE1"+struct.pack("<II",960,544)+splash.tobytes())
word=source.crop((22,81,106,98)).resize((194,40),Image.Resampling.LANCZOS).convert("RGBA")
canvas=Image.new("RGBA",(224,40))
canvas.paste(word,(15,0))
(out/"wordmark.pvi").write_bytes(b"PVIMAGE1"+struct.pack("<II",224,40)+canvas.tobytes())
photos={
 "ps3":"https://upload.wikimedia.org/wikipedia/commons/4/40/PS3-slim-console.png",
 "ps4":"https://upload.wikimedia.org/wikipedia/commons/8/8c/PS4-Console-wDS4.png",
 "ps5":"https://upload.wikimedia.org/wikipedia/commons/1/1b/PlayStation_5_and_DualSense_with_transparent_background.png",
}
for model,url in photos.items():
    for attempt in range(3):
        try:
            request=urllib.request.Request(url,headers={"User-Agent":"VitaPlusModern/1.0 (https://github.com/joaopedr00000/plus-vita; open-source PS Vita UI assets)"})
            with urllib.request.urlopen(request,timeout=45) as response:
                data=response.read(24*1024*1024+1)
            assert data[:8]==b"\x89PNG\r\n\x1a\n" and len(data)<=24*1024*1024
            with Image.open(io.BytesIO(data)) as source:
                assert source.width>200 and source.height>200
                im=source.convert("RGBA")
                alpha=im.getchannel("A")
                assert alpha.getextrema()[0]<255, "Expected transparent photograph"
                im=im.crop(alpha.getbbox())
                im.thumbnail((248,192),Image.Resampling.LANCZOS)
                canvas=Image.new("RGBA",(248,192))
                canvas.alpha_composite(im,((248-im.width)//2,(192-im.height)//2))
                canvas.save(out/(model+".png"),optimize=True)
            break
        except Exception:
            if attempt==2:raise
            time.sleep(3*(attempt+1))
    print("Prepared real photo", model)
(out/"CONSOLE-PHOTOS-NOTICE.txt").write_text(
 "PS3 and PS4: Evan-Amos, public domain; resized and alpha cropped.\n"
 "https://commons.wikimedia.org/wiki/File:PS3-slim-console.png\n"
 "https://commons.wikimedia.org/wiki/File:PS4-Console-wDS4.png\n"
 "PS5: Osh33m, background removal by Soberian, CC BY-SA 4.0; resized and alpha cropped.\n"
 "https://commons.wikimedia.org/wiki/File:PlayStation_5_and_DualSense_with_transparent_background.png\n"
 "https://creativecommons.org/licenses/by-sa/4.0/\n",encoding="utf-8")

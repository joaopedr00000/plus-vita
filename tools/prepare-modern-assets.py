#!/usr/bin/env python3
"""Prepare the user-supplied app icon and licensed console photographs for the VPK."""
from pathlib import Path
from PIL import Image
import io, sys, time, urllib.request
root=Path(__file__).resolve().parents[1]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
logo=root/"vita-client/assets/branding/modern-icon-source.jpg"
with Image.open(logo) as im:
    assert im.size==(128,128)
    im.convert("RGB").quantize(colors=256,method=Image.Quantize.MEDIANCUT).save(out/"icon0.png",optimize=True)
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

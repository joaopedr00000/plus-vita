#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
import pathlib,re,struct,subprocess,sys
out=pathlib.Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
for w,h,fps in [(854,480,60),(960,540,60),(1280,720,60),(960,540,30),(1280,720,30)]:
    for kbps in (2000,3000,5000):
        n=fps*4
        data=subprocess.check_output(["ffmpeg","-hide_banner","-loglevel","error","-f","lavfi","-i",f"testsrc2=size={w}x{h}:rate={fps}","-vf","noise=alls=8:allf=t+u:all_seed=1234","-frames:v",str(n),"-pix_fmt","yuv420p","-c:v","libx265","-preset","ultrafast","-tune","zerolatency","-b:v",f"{kbps}k","-maxrate",f"{kbps}k","-bufsize",f"{kbps*2}k","-x265-params",f"aud=1:repeat-headers=1:bframes=0:open-gop=0:keyint={n}:min-keyint={n}:scenecut=0:pools=1:frame-threads=1:log-level=error","-f","hevc","-"])
        starts=[m.start() for m in re.finditer(rb"\x00\x00(?:\x00)?\x01\x46[\x01-\x07]",data)]
        assert len(starts)==n and starts[0]==0,(w,h,fps,kbps,len(starts))
        starts.append(len(data));assert len(data)<32*1024*1024
        with (out/f"stress-{w}x{h}-{fps}-{kbps}.pvf").open("wb") as f:
            f.write(struct.pack("<III",n,w,h))
            for a,b in zip(starts,starts[1:]):
                assert b-a<=2*1024*1024
                f.write(struct.pack("<I",b-a)+data[a:b])
        print(w,h,fps,kbps,"actual_kbps",round(len(data)*8/4000))

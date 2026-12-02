#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
import pathlib, re, struct, subprocess, sys
out=pathlib.Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.check_call([sys.executable,str(pathlib.Path(__file__).parent.parent/"hevc5/generate.py"),str(out)])
specs=[("easy",1280,720,3000,4,"",0),("motion",1280,720,3000,4,"",20),("slices4",1280,720,3000,4,":slices=4:wpp=1",8),("wppoff",1280,720,3000,4,":wpp=0",8),("highrate",1280,720,8000,4,"",8),("soak",1280,720,2000,60,"",8),("soak",1280,720,5000,60,"",8),("soak",960,540,3000,60,"",8)]
for name,w,h,kbps,seconds,extra,noise in specs:
    n=seconds*60
    gop=min(n,120) if seconds==60 else n
    cmd=["ffmpeg","-hide_banner","-loglevel","error","-f","lavfi","-i",f"testsrc2=size={w}x{h}:rate=60"]
    if noise:cmd+=["-vf",f"noise=alls={noise}:allf=t+u:all_seed=1234"]
    cmd+=["-frames:v",str(n),"-pix_fmt","yuv420p","-c:v","libx265","-preset","ultrafast","-tune","zerolatency","-b:v",f"{kbps}k","-maxrate",f"{kbps}k","-bufsize",f"{kbps*2}k","-x265-params",f"aud=1:repeat-headers=1:bframes=0:open-gop=0:keyint={gop}:min-keyint={gop}:scenecut=0:pools=1:frame-threads=1:log-level=error{extra}","-f","hevc","-"]
    data=subprocess.check_output(cmd)
    starts=[m.start() for m in re.finditer(rb"\x00\x00(?:\x00)?\x01\x46[\x01-\x07]",data)]
    assert len(starts)==n and starts[0]==0 and len(data)<64*1024*1024,(name,n,len(starts),len(data))
    starts.append(len(data))
    path=out/f"{name}-{w}x{h}-60-{kbps}.pvf"
    with path.open("wb") as f:
        f.write(struct.pack("<III",n,w,h))
        for a,b in zip(starts,starts[1:]):
            assert 0<b-a<=2*1024*1024
            f.write(struct.pack("<I",b-a)+data[a:b])
    print(path.name,"actual_kbps",round(len(data)*8/(seconds*1000)),flush=True)
